#pragma once
#include "star.h"
#include <d2d1.h>

/* The Windows SDK exposes Direct2D's complete interfaces only to C++.
   These narrow C ABI wrappers use the published COM vtable order from d2d1.h
   and dwrite.h (base interfaces only). STDMETHODCALLTYPE is required on x86.
   No C++ translation unit or C++ runtime is used. */
typedef struct ComObject {
    void **v;
} ComObject;
#define COM_CALL(o, slot, type) ((type)((ComObject *)(o))->v[slot])
typedef void *Com;
static void com_release(Com p) {
    if (p)
        COM_CALL(p, 2, ULONG(STDMETHODCALLTYPE *)(void *))(p);
}
typedef struct {
    const unsigned char *pixels;
    uint64_t tag, tick;
    Com bitmap;
} BitmapSlot;
typedef struct {
    Com factory, write, stroke_round, target, brush, formats[8];
    BitmapSlot bitmaps[64];
    uint64_t bitmap_tick;
    float scale;
    UINT dpi;
} Graphics;
static const GUID d2d_factory_iid = {
    0x06152247, 0x6f50, 0x465a, {0x92, 0x45, 0x11, 0x8b, 0xfd, 0x3b, 0x60, 0x07}};
static const GUID dwrite_factory_iid = {
    0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};
__declspec(dllimport) HRESULT WINAPI DWriteCreateFactory(int type, REFIID iid, IUnknown **factory);
static D2D1_COLOR_F rgba(unsigned color, float alpha) {
    D2D1_COLOR_F c = {(float)((color >> 16) & 255) / 255, (float)((color >> 8) & 255) / 255,
                      (float)(color & 255) / 255, alpha};
    return c;
}
static D2D1_RECT_F rectf(float x, float y, float w, float h) {
    D2D1_RECT_F r = {x, y, x + w, y + h};
    return r;
}
static void gfx_target_free(Graphics *g) {
    for (int i = 0; i < 64; i++) {
        com_release(g->bitmaps[i].bitmap);
        g->bitmaps[i].bitmap = NULL;
        g->bitmaps[i].pixels = NULL;
        g->bitmaps[i].tag = g->bitmaps[i].tick = 0;
    }
    com_release(g->brush);
    com_release(g->target);
    g->brush = g->target = NULL;
}
static void gfx_free(Graphics *g) {
    gfx_target_free(g);
    for (int i = 0; i < 8; i++)
        com_release(g->formats[i]);
    com_release(g->stroke_round);
    com_release(g->write);
    com_release(g->factory);
    memset(g, 0, sizeof(*g));
}
static bool gfx_init(Graphics *g) {
    HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_factory_iid, NULL, &g->factory);
    if (FAILED(hr))
        return false;
    D2D1_STROKE_STYLE_PROPERTIES sp = {0};
    sp.startCap = D2D1_CAP_STYLE_ROUND;
    sp.endCap = D2D1_CAP_STYLE_ROUND;
    sp.dashCap = D2D1_CAP_STYLE_ROUND;
    sp.lineJoin = D2D1_LINE_JOIN_ROUND;
    sp.miterLimit = 10.0f;
    hr = COM_CALL(g->factory, 11,
                  HRESULT(STDMETHODCALLTYPE *)(void *, const D2D1_STROKE_STYLE_PROPERTIES *, const float *,
                                               UINT32, void **))(g->factory, &sp, NULL, 0, &g->stroke_round);
    if (FAILED(hr))
        return false;
    hr = DWriteCreateFactory(0, &dwrite_factory_iid, (IUnknown **)&g->write);
    if (FAILED(hr))
        return false;
    /* Refined typographic scale:
       0: 12 regular (compact metadata), 1: 13 regular + 20px line spacing (card summaries, labels),
       2: 14 regular (inactive nav, empty copy), 3: 15 semibold (card titles, active nav),
       4: 20 semibold (page titles & section headers), 5: 15 regular + 25px line spacing (narrative),
       6: 14.5 bold (sidebar brand wordmark), 7: 13 semibold (primary/active controls). */
    const float sizes[] = {12.0f, 13.0f, 14.0f, 15.0f, 20.0f, 15.0f, 14.5f, 13.0f};
    const int weights[] = {400, 400, 400, 600, 600, 400, 700, 600};
    for (int i = 0; i < 8; i++) {
        hr = COM_CALL(g->write, 15,
                      HRESULT(STDMETHODCALLTYPE *)(void *, const wchar_t *, void *, int, int, int, float,
                                                   const wchar_t *, void **))(
            g->write, L"Segoe UI", NULL, weights[i], 0, 5, sizes[i], L"zh-CN", &g->formats[i]);
        if (FAILED(hr))
            return false;
        COM_CALL(g->formats[i], 4, HRESULT(STDMETHODCALLTYPE *)(void *, int))(
            g->formats[i], 2); /* DWRITE_PARAGRAPH_ALIGNMENT_CENTER */
        COM_CALL(g->formats[i], 5, HRESULT(STDMETHODCALLTYPE *)(void *, int))(
            g->formats[i], 1); /* no wrap; call sites opt in */
        if (i == 1)
            COM_CALL(g->formats[i], 10, HRESULT(STDMETHODCALLTYPE *)(void *, int, float, float))(
                g->formats[i], 1, 20.0f, 15.5f);
        else if (i == 5)
            COM_CALL(g->formats[i], 10, HRESULT(STDMETHODCALLTYPE *)(void *, int, float, float))(
                g->formats[i], 1, 25.0f, 19.5f);
        struct {
            int granularity;
            UINT32 delimiter, count;
        } trimming = {1, 0, 0};
        Com ellipsis = NULL;
        hr = COM_CALL(g->write, 20, HRESULT(STDMETHODCALLTYPE *)(void *, void *, void **))(
            g->write, g->formats[i], &ellipsis);
        if (SUCCEEDED(hr)) {
            COM_CALL(g->formats[i], 9, HRESULT(STDMETHODCALLTYPE *)(void *, const void *, void *))(
                g->formats[i], &trimming, ellipsis);
            com_release(ellipsis);
        }
    }
    return true;
}
static bool gfx_target(Graphics *g, HWND hwnd, UINT dpi) {
    RECT r;
    GetClientRect(hwnd, &r);
    g->dpi = dpi;
    g->scale = dpi / 96.0f;
    if (r.right <= 0 || r.bottom <= 0)
        return false;
    if (g->target)
        return true;
    D2D1_RENDER_TARGET_PROPERTIES props = {0};
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_UNKNOWN;
    props.dpiX = props.dpiY = (float)dpi;
    D2D1_HWND_RENDER_TARGET_PROPERTIES window = {0};
    window.hwnd = hwnd;
    window.pixelSize.width = r.right;
    window.pixelSize.height = r.bottom;
    HRESULT hr = COM_CALL(g->factory, 14,
                          HRESULT(STDMETHODCALLTYPE *)(void *, const D2D1_RENDER_TARGET_PROPERTIES *,
                                                       const D2D1_HWND_RENDER_TARGET_PROPERTIES *,
                                                       void **))(g->factory, &props, &window, &g->target);
    if (FAILED(hr))
        return false;
    D2D1_COLOR_F c = rgba(0xffffff, 1);
    hr = COM_CALL(g->target, 8,
                  HRESULT(STDMETHODCALLTYPE *)(void *, const D2D1_COLOR_F *, const D2D1_BRUSH_PROPERTIES *,
                                               void **))(g->target, &c, NULL, &g->brush);
    if (FAILED(hr)) {
        gfx_target_free(g);
        return false;
    }
    return true;
}
static void gfx_resize(Graphics *g, UINT width, UINT height) {
    if (g->target) {
        D2D1_SIZE_U s = {width, height};
        HRESULT hr =
            COM_CALL(g->target, 58, HRESULT(STDMETHODCALLTYPE *)(void *, const D2D1_SIZE_U *))(g->target, &s);
        if (FAILED(hr))
            gfx_target_free(g);
    }
}
static bool gfx_dc_target(Graphics *g, HDC dc, const RECT *bounds, UINT dpi) {
    D2D1_RENDER_TARGET_PROPERTIES props = {0};
    props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
    props.dpiX = props.dpiY = (float)dpi;
    HRESULT hr = COM_CALL(g->factory, 16,
                          HRESULT(STDMETHODCALLTYPE *)(void *, const D2D1_RENDER_TARGET_PROPERTIES *,
                                                       void **))(g->factory, &props, &g->target);
    if (SUCCEEDED(hr))
        hr = COM_CALL(g->target, 57, HRESULT(STDMETHODCALLTYPE *)(void *, HDC, const RECT *))(g->target, dc,
                                                                                              bounds);
    D2D1_COLOR_F color = rgba(0xffffff, 1);
    if (SUCCEEDED(hr))
        hr =
            COM_CALL(g->target, 8,
                     HRESULT(STDMETHODCALLTYPE *)(void *, const D2D1_COLOR_F *, const D2D1_BRUSH_PROPERTIES *,
                                                  void **))(g->target, &color, NULL, &g->brush);
    if (FAILED(hr)) {
        gfx_target_free(g);
        return false;
    }
    return true;
}
static void gfx_color(Graphics *g, unsigned c, float a) {
    D2D1_COLOR_F v = rgba(c, a);
    COM_CALL(g->brush, 8, void(STDMETHODCALLTYPE *)(void *, const D2D1_COLOR_F *))(g->brush, &v);
}
static void gfx_begin(Graphics *g, unsigned color) {
    D2D1_COLOR_F c = rgba(color, 1);
    COM_CALL(g->target, 48, void(STDMETHODCALLTYPE *)(void *))(g->target);
    COM_CALL(g->target, 47, void(STDMETHODCALLTYPE *)(void *, const D2D1_COLOR_F *))(g->target, &c);
}
static bool gfx_end(Graphics *g) {
    HRESULT hr = COM_CALL(g->target, 49,
                          HRESULT(STDMETHODCALLTYPE *)(void *, UINT64 *, UINT64 *))(g->target, NULL, NULL);
    if (FAILED(hr)) {
        gfx_target_free(g);
        return false;
    }
    return true;
}
static void gfx_fill(Graphics *g, float x, float y, float w, float h, float radius, unsigned color,
                     float alpha) {
    if (w <= 0 || h <= 0)
        return;
    D2D1_ROUNDED_RECT r = {rectf(x, y, w, h), radius, radius};
    gfx_color(g, color, alpha);
    COM_CALL(g->target, 19,
             void(STDMETHODCALLTYPE *)(void *, const D2D1_ROUNDED_RECT *, void *))(g->target, &r, g->brush);
}
static void gfx_border_w(Graphics *g, float x, float y, float w, float h, float radius, unsigned color,
                         float alpha, float stroke_w) {
    if (w <= 0 || h <= 0)
        return;
    D2D1_ROUNDED_RECT r = {rectf(x, y, w, h), radius, radius};
    gfx_color(g, color, alpha);
    COM_CALL(g->target, 18,
             void(STDMETHODCALLTYPE *)(void *, const D2D1_ROUNDED_RECT *, void *, float, void *))(
        g->target, &r, g->brush, stroke_w, NULL);
}
static void gfx_border(Graphics *g, float x, float y, float w, float h, float radius, unsigned color,
                       float alpha) {
    gfx_border_w(g, x, y, w, h, radius, color, alpha, 1.0f);
}
static void gfx_line_a(Graphics *g, float x1, float y1, float x2, float y2, unsigned color, float alpha,
                       float width, bool round_cap) {
    D2D1_POINT_2F a = {x1, y1}, b = {x2, y2};
    gfx_color(g, color, alpha);
    COM_CALL(g->target, 15,
             void(STDMETHODCALLTYPE *)(void *, D2D1_POINT_2F, D2D1_POINT_2F, void *, float, void *))(
        g->target, a, b, g->brush, width, round_cap ? g->stroke_round : NULL);
}
static void gfx_line(Graphics *g, float x1, float y1, float x2, float y2, unsigned color, float width) {
    gfx_line_a(g, x1, y1, x2, y2, color, 1.0f, width, false);
}
static void gfx_circle_fill(Graphics *g, float cx, float cy, float radius, unsigned color, float alpha) {
    D2D1_ELLIPSE e = {{cx, cy}, radius, radius};
    gfx_color(g, color, alpha);
    COM_CALL(g->target, 21, void(STDMETHODCALLTYPE *)(void *, const D2D1_ELLIPSE *, void *))(g->target, &e,
                                                                                              g->brush);
}
static void gfx_circle_stroke(Graphics *g, float cx, float cy, float radius, unsigned color, float alpha,
                              float width) {
    D2D1_ELLIPSE e = {{cx, cy}, radius, radius};
    gfx_color(g, color, alpha);
    COM_CALL(g->target, 20, void(STDMETHODCALLTYPE *)(void *, const D2D1_ELLIPSE *, void *, float, void *))(
        g->target, &e, g->brush, width, g->stroke_round);
}
static void gfx_poly(Graphics *g, const D2D1_POINT_2F *pts, unsigned count, bool closed, bool fill,
                     unsigned color, float alpha, float width) {
    if (!pts || count < 2)
        return;
    Com path = NULL, sink = NULL;
    if (FAILED(COM_CALL(g->factory, 10, HRESULT(STDMETHODCALLTYPE *)(void *, void **))(g->factory, &path)))
        return;
    if (SUCCEEDED(COM_CALL(path, 17, HRESULT(STDMETHODCALLTYPE *)(void *, void **))(path, &sink))) {
        COM_CALL(sink, 5, void(STDMETHODCALLTYPE *)(void *, D2D1_POINT_2F, int))(
            sink, pts[0], fill ? 0 /* FILLED */ : 1 /* HOLLOW */);
        COM_CALL(sink, 6, void(STDMETHODCALLTYPE *)(void *, const D2D1_POINT_2F *, UINT32))(sink, pts + 1,
                                                                                            count - 1);
        COM_CALL(sink, 8, void(STDMETHODCALLTYPE *)(void *, int))(sink, closed ? 1 /* CLOSED */ : 0);
        if (SUCCEEDED(COM_CALL(sink, 9, HRESULT(STDMETHODCALLTYPE *)(void *))(sink))) {
            gfx_color(g, color, alpha);
            if (fill)
                COM_CALL(g->target, 23,
                         void(STDMETHODCALLTYPE *)(void *, void *, void *, void *))(g->target, path,
                                                                                    g->brush, NULL);
            else
                COM_CALL(g->target, 22,
                         void(STDMETHODCALLTYPE *)(void *, void *, void *, float, void *))(
                    g->target, path, g->brush, width, g->stroke_round);
        }
        com_release(sink);
    }
    com_release(path);
}
static void gfx_text_w(Graphics *g, const wchar_t *s, float x, float y, float w, float h, int font,
                       unsigned color, bool wrap) {
    if (!s || w <= 0 || h <= 0)
        return;
    D2D1_RECT_F r = rectf(x, y, w, h);
    Com f = g->formats[font];
    if (wrap) {
        COM_CALL(f, 4, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 0); /* top-align wrapped prose */
        COM_CALL(f, 5, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 0); /* wrap */
    }
    gfx_color(g, color, 1);
    COM_CALL(g->target, 27,
             void(STDMETHODCALLTYPE *)(void *, const wchar_t *, UINT32, void *, const D2D1_RECT_F *, void *,
                                       int, int))(g->target, s, (UINT32)wcslen(s), f, &r, g->brush, 6, 0);
    if (wrap) {
        COM_CALL(f, 5, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 1); /* restore no-wrap */
        COM_CALL(f, 4, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 2); /* restore center */
    }
}
static void gfx_text(Graphics *g, const char *s, float x, float y, float w, float h, int font, unsigned color,
                     bool wrap) {
    wchar_t *t = wide(s);
    gfx_text_w(g, t, x, y, w, h, font, color, wrap);
    mem_free(t);
}
static void gfx_text_right(Graphics *g, const char *s, float x, float y, float w, float h, int font,
                           unsigned color) {
    Com f = g->formats[font];
    COM_CALL(f, 3, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 1);
    gfx_text(g, s, x, y, w, h, font, color, false);
    COM_CALL(f, 3, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 0);
}
static void gfx_text_center(Graphics *g, const char *s, float x, float y, float w, float h, int font,
                            unsigned color) {
    Com f = g->formats[font];
    COM_CALL(f, 3, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 2);
    gfx_text(g, s, x, y, w, h, font, color, false);
    COM_CALL(f, 3, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 0);
}
static void gfx_avatar(Graphics *g, const unsigned char *pixels, uint64_t tag, float x, float y, float size) {
    if (!pixels)
        return;
    BitmapSlot *slot = NULL, *old = NULL;
    for (int i = 0; i < 64; i++) {
        BitmapSlot *b = &g->bitmaps[i];
        if (b->bitmap && b->pixels == pixels && b->tag == tag) {
            slot = b;
            break;
        }
        if (!b->bitmap && !slot)
            slot = b;
        else if (b->bitmap && (!old || b->tick < old->tick))
            old = b;
    }
    if (!slot)
        slot = old;
    if (!slot->bitmap || slot->pixels != pixels || slot->tag != tag) {
        com_release(slot->bitmap);
        slot->bitmap = NULL;
        D2D1_SIZE_U dimensions = {64, 64};
        D2D1_BITMAP_PROPERTIES props = {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        HRESULT hr = COM_CALL(g->target, 4,
                              HRESULT(STDMETHODCALLTYPE *)(void *, D2D1_SIZE_U, const void *, UINT32,
                                                           const D2D1_BITMAP_PROPERTIES *, void **))(
            g->target, dimensions, pixels, 256, &props, &slot->bitmap);
        if (FAILED(hr))
            return;
        slot->pixels = pixels;
        slot->tag = tag;
    }
    slot->tick = ++g->bitmap_tick;
    D2D1_RECT_F dest = rectf(x, y, size, size);
    COM_CALL(g->target, 26,
             void(STDMETHODCALLTYPE *)(void *, void *, const D2D1_RECT_F *, float, int,
                                       const D2D1_RECT_F *))(g->target, slot->bitmap, &dest, 1.0f, 1, NULL);
}
static float gfx_text_width(Graphics *g, const char *s, int font) {
    wchar_t *t = wide(s);
    if (!t)
        return 0;
    Com layout = NULL, f = g->formats[font];
    HRESULT hr = COM_CALL(g->write, 18,
                          HRESULT(STDMETHODCALLTYPE *)(void *, const wchar_t *, UINT32, void *, float, float,
                                                       void **))(g->write, t, (UINT32)wcslen(t), f, 10000.0f,
                                                                 1000.0f, &layout);
    mem_free(t);
    if (FAILED(hr))
        return 0;
    struct {
        float left, top, width, trailing_width, height, layout_width, layout_height;
        UINT32 bidi_depth, lines;
    } metrics = {0};
    hr = COM_CALL(layout, 60, HRESULT(STDMETHODCALLTYPE *)(void *, void *))(layout, &metrics);
    com_release(layout);
    return SUCCEEDED(hr) ? metrics.width : 0;
}
static float gfx_text_height(Graphics *g, const char *s, float width, int font) {
    if (!s || !*s || width <= 0)
        return 0;
    wchar_t *t = wide(s);
    if (!t)
        return 24;
    Com layout = NULL, f = g->formats[font];
    COM_CALL(f, 5, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 0);
    HRESULT hr = COM_CALL(g->write, 18,
                          HRESULT(STDMETHODCALLTYPE *)(void *, const wchar_t *, UINT32, void *, float, float,
                                                       void **))(g->write, t, (UINT32)wcslen(t), f, width,
                                                                 1000000.0f, &layout);
    COM_CALL(f, 5, HRESULT(STDMETHODCALLTYPE *)(void *, int))(f, 1);
    mem_free(t);
    if (FAILED(hr))
        return 24;
    struct {
        float left, top, width, trailing_width, height, layout_width, layout_height;
        UINT32 bidi_depth, lines;
    } metrics = {0};
    hr = COM_CALL(layout, 60, HRESULT(STDMETHODCALLTYPE *)(void *, void *))(layout, &metrics);
    com_release(layout);
    return SUCCEEDED(hr) ? metrics.height + 6 : 24;
}
static void gfx_clip(Graphics *g, float x, float y, float w, float h) {
    D2D1_RECT_F r = rectf(x, y, w, h);
    COM_CALL(g->target, 45, void(STDMETHODCALLTYPE *)(void *, const D2D1_RECT_F *, int))(g->target, &r, 0);
}
static void gfx_unclip(Graphics *g) {
    COM_CALL(g->target, 46, void(STDMETHODCALLTYPE *)(void *))(g->target);
}
