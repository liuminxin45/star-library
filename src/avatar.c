#define COBJMACROS
#include "star.h"
#include <objbase.h>
#include <initguid.h>
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define AVATAR_BYTES (256u * 1024u)
#define AVATAR_ENTRIES 128
typedef struct {
    uint64_t owner, tick, tag;
    ULONGLONG failed_at;
    char url[1024];
    unsigned char *pixels;
    int state; /* 0 empty, 1 queued, 2 decoding, 3 complete (including failure) */
    bool allow_network;
} Avatar;
static struct {
    CRITICAL_SECTION lock, disk_lock;
    HANDLE cancel, queue, threads[2];
    HWND notify;
    wchar_t *dir;
    bool demo, initialized;
    uint64_t next_tag;
    Avatar entries[AVATAR_ENTRIES];
} cache;
bool avatar_url_valid(const char *url) {
    const char *prefix = "https://avatars.githubusercontent.com/";
    if (!url || strlen(url) >= 1024 || strncmp(url, prefix, strlen(prefix)))
        return false;
    for (const char *p = url; *p; p++)
        if ((unsigned char)*p < 33 || *p == '\\' || *p == '#')
            return false;
    return true;
}
const char *repo_avatar_url(J *repo, char fallback[1024]) {
    fallback[0] = 0;
    const char *url = jstr(repo, "avatar_url");
    if (avatar_url_valid(url))
        return url;
    /* Legacy discoveries predate avatar metadata. GitHub's public image CDN
       also resolves owner logins, without a repository API request or Token. */
    const char *name = jstr(repo, "full_name"), *slash = strchr(name, '/');
    if (!slash || slash == name || slash - name > 100 || !slash[1])
        return fallback;
    for (const char *p = name; p < slash; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9') || *p == '-'))
            return fallback;
    sprintf_s(fallback, 1024, "https://avatars.githubusercontent.com/%.*s?s=64", (int)(slash - name), name);
    return fallback;
}
unsigned char *avatar_decode(const void *data, size_t size) {
    if (!data || !size || size > AVATAR_BYTES)
        return NULL;
    IWICImagingFactory *factory = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICBitmapScaler *scaler = NULL;
    IWICFormatConverter *converter = NULL;
    IStream *stream = NULL;
    unsigned char *pixels = NULL;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory)
        return NULL;
    void *bytes = GlobalLock(memory);
    if (!bytes) {
        GlobalFree(memory);
        return NULL;
    }
    memcpy(bytes, data, size);
    GlobalUnlock(memory);
    if (FAILED(CreateStreamOnHGlobal(memory, TRUE, &stream))) {
        GlobalFree(memory);
        return NULL;
    }
    HRESULT hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                  &IID_IWICImagingFactory, (void **)&factory);
    if (FAILED(hr))
        goto done;
    hr = IWICImagingFactory_CreateDecoderFromStream(factory, stream, NULL, WICDecodeMetadataCacheOnDemand,
                                                    &decoder);
    if (FAILED(hr) || FAILED(IWICBitmapDecoder_GetFrame(decoder, 0, &frame)))
        goto done;
    UINT w = 0, h = 0;
    if (FAILED(IWICBitmapFrameDecode_GetSize(frame, &w, &h)) || !w || !h || w > 1024 || h > 1024)
        goto done;
    if (FAILED(IWICImagingFactory_CreateBitmapScaler(factory, &scaler)) ||
        FAILED(IWICBitmapScaler_Initialize(scaler, (IWICBitmapSource *)frame, 64, 64,
                                           WICBitmapInterpolationModeFant)))
        goto done;
    if (FAILED(IWICImagingFactory_CreateFormatConverter(factory, &converter)) ||
        FAILED(IWICFormatConverter_Initialize(converter, (IWICBitmapSource *)scaler,
                                              &GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, NULL,
                                              0, WICBitmapPaletteTypeCustom)))
        goto done;
    pixels = mem_alloc(64 * 64 * 4);
    if (!pixels || FAILED(IWICFormatConverter_CopyPixels(converter, NULL, 256, 64 * 64 * 4, pixels))) {
        mem_free(pixels);
        pixels = NULL;
        goto done;
    }
    /* Round the cached image, keeping the Direct2D path small and free of layers. */
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int dx = x < 10 ? 10 - x : x > 53 ? x - 53 : 0, dy = y < 10 ? 10 - y : y > 53 ? y - 53 : 0;
            if (dx * dx + dy * dy > 100)
                memset(pixels + (y * 64 + x) * 4, 0, 4);
        }
done:
    if (converter)
        IWICFormatConverter_Release(converter);
    if (scaler)
        IWICBitmapScaler_Release(scaler);
    if (frame)
        IWICBitmapFrameDecode_Release(frame);
    if (decoder)
        IWICBitmapDecoder_Release(decoder);
    if (factory)
        IWICImagingFactory_Release(factory);
    IStream_Release(stream);
    return pixels;
}
static bool avatar_path(const char *url, wchar_t *path) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (const unsigned char *p = (const unsigned char *)url; *p; p++)
        hash = (hash ^ *p) * UINT64_C(1099511628211);
    return _snwprintf_s(path, 32768, _TRUNCATE, L"%s\\avatars\\%016llx.img", cache.dir,
                        (unsigned long long)hash) >= 0;
}
typedef struct {
    wchar_t name[64];
    uint64_t size, time;
} DiskAvatar;
static int disk_avatar_compare(const void *one, const void *two) {
    const DiskAvatar *a = one, *b = two;
    return a->time < b->time ? -1 : a->time > b->time ? 1 : 0;
}
static void trim_disk(void) {
    wchar_t *path = mem_alloc(32768u * sizeof(wchar_t));
    if (!path)
        return;
    if (_snwprintf_s(path, 32768, _TRUNCATE, L"%s\\avatars\\*.img", cache.dir) < 0) {
        mem_free(path);
        return;
    }
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(path, &data);
    if (find == INVALID_HANDLE_VALUE) {
        mem_free(path);
        return;
    }
    size_t count = 0, cap = 64;
    DiskAvatar *items = mem_alloc(cap * sizeof(*items));
    uint64_t total = 0;
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        uint64_t fsize = ((uint64_t)data.nFileSizeHigh << 32) | data.nFileSizeLow;
        total += fsize;
        if (!items || wcslen(data.cFileName) >= 64)
            continue;
        if (count == cap) {
            size_t next_cap = cap * 2;
            DiskAvatar *grown = mem_resize(items, next_cap * sizeof(*items));
            if (!grown)
                continue;
            items = grown;
            cap = next_cap;
        }
        wcscpy_s(items[count].name, 64, data.cFileName);
        items[count].size = fsize;
        items[count].time =
            ((uint64_t)data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime;
        count++;
    } while (FindNextFileW(find, &data));
    FindClose(find);
    if (items && total > 20u * 1024u * 1024u) {
        qsort(items, count, sizeof(*items), disk_avatar_compare);
        for (size_t i = 0; i < count && total > 20u * 1024u * 1024u; i++) {
            if (_snwprintf_s(path, 32768, _TRUNCATE, L"%s\\avatars\\%s", cache.dir, items[i].name) >= 0 &&
                DeleteFileW(path))
                total -= items[i].size;
        }
    }
    mem_free(items);
    mem_free(path);
}
static DWORD WINAPI avatar_thread(void *unused) {
    (void)unused;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    wchar_t *path = mem_alloc(32768u * sizeof(wchar_t));
    wchar_t *tmp = mem_alloc(32768u * sizeof(wchar_t));
    HANDLE waits[] = {cache.cancel, cache.queue};
    while (path && tmp && WaitForMultipleObjects(2, waits, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        Avatar *entry = NULL;
        char url[1024];
        bool allow_network = false;
        EnterCriticalSection(&cache.lock);
        for (int i = 0; i < AVATAR_ENTRIES; i++)
            if (cache.entries[i].state == 1) {
                entry = &cache.entries[i];
                entry->state = 2;
                allow_network = entry->allow_network;
                strcpy_s(url, sizeof(url), entry->url);
                break;
            }
        LeaveCriticalSection(&cache.lock);
        if (!entry)
            continue;
        bool has_path = avatar_path(url, path);
        size_t size = 0;
        char *data = NULL;
        if (has_path) {
            EnterCriticalSection(&cache.disk_lock);
            data = file_read(path, &size);
            LeaveCriticalSection(&cache.disk_lock);
        }
        unsigned char *pixels = avatar_decode(data, size);
        mem_free(data);
        if (pixels && has_path) {
            EnterCriticalSection(&cache.disk_lock);
            HANDLE f = CreateFileW(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (f != INVALID_HANDLE_VALUE) {
                FILETIME now;
                GetSystemTimeAsFileTime(&now);
                SetFileTime(f, NULL, NULL, &now);
                CloseHandle(f);
            }
            LeaveCriticalSection(&cache.disk_lock);
        }
        if (!pixels && allow_network && WaitForSingleObject(cache.cancel, 0) != WAIT_OBJECT_0) {
            Request req = {L"GET", url, NULL, NULL, false, AVATAR_BYTES};
            Response response = {0};
            if (network_transport(&req, &response, cache.cancel)) {
                pixels = avatar_decode(response.body, response.size);
                if (pixels && has_path &&
                    _snwprintf_s(tmp, 32768, _TRUNCATE, L"%s.tmp.%lu", path, GetCurrentThreadId()) >= 0) {
                    EnterCriticalSection(&cache.disk_lock);
                    if (file_write(tmp, response.body, response.size) &&
                        MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING))
                        trim_disk();
                    else
                        DeleteFileW(tmp);
                    LeaveCriticalSection(&cache.disk_lock);
                }
            }
            response_free(&response);
        }
        EnterCriticalSection(&cache.lock);
        entry->pixels = pixels;
        entry->tag = ++cache.next_tag;
        entry->failed_at = (!pixels && allow_network) ? GetTickCount64() : 0;
        entry->state = 3;
        LeaveCriticalSection(&cache.lock);
        if (cache.notify && WaitForSingleObject(cache.cancel, 0) != WAIT_OBJECT_0)
            PostMessageW(cache.notify, WM_AVATAR, 0, 0);
    }
    mem_free(tmp);
    mem_free(path);
    CoUninitialize();
    return 0;
}
void avatars_init(Storage *storage, HWND notify) {
    memset(&cache, 0, sizeof(cache));
    size_t dir_len = wcslen(storage->dir);
    cache.dir = mem_alloc((dir_len + 1) * sizeof(wchar_t));
    if (!cache.dir)
        return;
    memcpy(cache.dir, storage->dir, (dir_len + 1) * sizeof(wchar_t));
    cache.demo = storage->demo;
    cache.notify = notify;
    InitializeCriticalSection(&cache.lock);
    InitializeCriticalSection(&cache.disk_lock);
    if (cache.demo) {
        cache.initialized = true;
        return;
    }
    wchar_t *path = mem_alloc(32768u * sizeof(wchar_t));
    if (!path)
        goto failed;
    if (_snwprintf_s(path, 32768, _TRUNCATE, L"%s\\avatars", cache.dir) >= 0)
        CreateDirectoryW(path, NULL);
    mem_free(path);
    cache.cancel = CreateEventW(NULL, TRUE, FALSE, NULL);
    cache.queue = CreateSemaphoreW(NULL, 0, AVATAR_ENTRIES, NULL);
    if (!cache.cancel || !cache.queue)
        goto failed;
    cache.initialized = true;
    for (int i = 0; i < 2; i++)
        cache.threads[i] = CreateThread(NULL, 0, avatar_thread, NULL, 0, NULL);
    return;
failed:
    if (cache.cancel)
        CloseHandle(cache.cancel);
    if (cache.queue)
        CloseHandle(cache.queue);
    DeleteCriticalSection(&cache.lock);
    DeleteCriticalSection(&cache.disk_lock);
    mem_free(cache.dir);
    memset(&cache, 0, sizeof(cache));
}
const unsigned char *avatar_pixels_ex(uint64_t owner, const char *url, bool connected, uint64_t *tag) {
    if (tag)
        *tag = 0;
    if (!cache.initialized || (!cache.demo && !avatar_url_valid(url)))
        return NULL;
    EnterCriticalSection(&cache.lock);
    Avatar *slot = NULL, *old = NULL;
    ULONGLONG now = GetTickCount64();
    for (int i = 0; i < AVATAR_ENTRIES; i++) {
        Avatar *e = &cache.entries[i];
        bool match = e->state && (cache.demo ? e->owner == owner : !strcmp(e->url, url));
        if (match) {
            e->tick = now;
            if (e->state == 3 && !e->pixels && connected &&
                (!e->allow_network || (e->failed_at && now - e->failed_at >= 60000))) {
                e->allow_network = true;
                e->failed_at = 0;
                e->state = 1;
                ReleaseSemaphore(cache.queue, 1, NULL);
            }
            const unsigned char *p = e->pixels;
            if (tag)
                *tag = e->tag;
            LeaveCriticalSection(&cache.lock);
            return p;
        }
        if (!e->state)
            slot = e;
        else if (e->state == 3 && (!old || e->tick < old->tick))
            old = e;
    }
    if (!slot)
        slot = old;
    if (!slot) {
        LeaveCriticalSection(&cache.lock);
        return NULL;
    }
    /* Disk reads and optional downloads both belong to the background workers. */
    mem_free(slot->pixels);
    memset(slot, 0, sizeof(*slot));
    slot->owner = owner;
    slot->allow_network = connected;
    slot->tick = now;
    if (url)
        strcpy_s(slot->url, sizeof(slot->url), url);
    if (cache.demo) {
        slot->pixels = mem_alloc(64 * 64 * 4);
        slot->tag = ++cache.next_tag;
        slot->state = 3;
        if (slot->pixels) {
            static const unsigned char bg1[6][3] = {{28, 58, 122}, {22, 92, 98},  {64, 48, 134},
                                                    {126, 76, 30}, {24, 96, 68},  {128, 52, 68}};
            static const unsigned char bg2[6][3] = {{56, 108, 204}, {44, 152, 158}, {114, 86, 206},
                                                    {188, 128, 52}, {48, 154, 108}, {190, 92, 104}};
            unsigned pal = (unsigned)(owner % 6);
            unsigned seed = (unsigned)(owner * 2654435761u + 17u);
            for (int y = 0; y < 64; y++) {
                for (int x = 0; x < 64; x++) {
                    int dx = x < 12 ? 12 - x : x > 51 ? x - 51 : 0;
                    int dy = y < 12 ? 12 - y : y > 51 ? y - 51 : 0;
                    int d2 = dx * dx + dy * dy;
                    if (d2 >= 169)
                        continue;
                    int alpha = d2 <= 121 ? 255 : (169 - d2) * 255 / 48;
                    int t = (x + y) * 255 / 126;
                    int r = bg1[pal][0] + (bg2[pal][0] - bg1[pal][0]) * t / 255;
                    int g = bg1[pal][1] + (bg2[pal][1] - bg1[pal][1]) * t / 255;
                    int b = bg1[pal][2] + (bg2[pal][2] - bg1[pal][2]) * t / 255;
                    int gx = (x - 12) / 8, gy = (y - 12) / 8;
                    if (x >= 12 && x < 52 && y >= 12 && y < 52) {
                        int mx = gx > 2 ? 4 - gx : gx;
                        unsigned bit = ((seed >> (gy * 3 + mx)) & 1u) || (gx == 2 && gy == 2);
                        int lx = (x - 12) % 8, ly = (y - 12) % 8;
                        if (bit && lx >= 1 && lx <= 6 && ly >= 1 && ly <= 6) {
                            int mix = (gx == 2 && gy == 2) ? 88 : 56;
                            r = r + (248 - r) * mix / 255;
                            g = g + (250 - g) * mix / 255;
                            b = b + (255 - b) * mix / 255;
                        }
                    }
                    unsigned char *p = slot->pixels + (y * 64 + x) * 4;
                    p[0] = (unsigned char)(b * alpha / 255);
                    p[1] = (unsigned char)(g * alpha / 255);
                    p[2] = (unsigned char)(r * alpha / 255);
                    p[3] = (unsigned char)alpha;
                }
            }
        }
    } else {
        slot->state = 1;
        ReleaseSemaphore(cache.queue, 1, NULL);
    }
    const unsigned char *pixels = slot->pixels;
    if (tag)
        *tag = slot->tag;
    LeaveCriticalSection(&cache.lock);
    return pixels;
}
const unsigned char *avatar_pixels(uint64_t owner, const char *url, bool connected) {
    return avatar_pixels_ex(owner, url, connected, NULL);
}
void avatars_free(void) {
    if (!cache.initialized)
        return;
    if (cache.cancel)
        SetEvent(cache.cancel);
    for (int i = 0; i < 2; i++)
        if (cache.threads[i]) {
            WaitForSingleObject(cache.threads[i], INFINITE);
            CloseHandle(cache.threads[i]);
        }
    for (int i = 0; i < AVATAR_ENTRIES; i++)
        mem_free(cache.entries[i].pixels);
    if (cache.cancel)
        CloseHandle(cache.cancel);
    if (cache.queue)
        CloseHandle(cache.queue);
    DeleteCriticalSection(&cache.lock);
    DeleteCriticalSection(&cache.disk_lock);
    mem_free(cache.dir);
    memset(&cache, 0, sizeof(cache));
}
