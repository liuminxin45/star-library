static void ui_check(Buffer *report, const char *label, bool ok) {
    buf_add(report, ok ? "PASS " : "FAIL ");
    buf_add(report, label);
    buf_add(report, "\n");
    if (!ok)
        a.ui_failures++;
}
static int target_index(int action, uint64_t id) {
    for (int i = 0; i < a.target_count; i++)
        if (a.targets[i].action == action && a.targets[i].id == id)
            return i;
    return -1;
}
static void ui_cleanup_dir(const wchar_t *rel_dir) {
    wchar_t *buf = mem_alloc(4u * 32768u * sizeof(wchar_t));
    if (!buf)
        return;
    wchar_t *full = buf, *root_dir = buf + 32768, *pattern = buf + 65536, *child = buf + 98304;
    if (!GetFullPathNameW(L"artifacts", 32768, root_dir, NULL) ||
        !GetFullPathNameW(rel_dir, 32768, full, NULL)) {
        mem_free(buf);
        return;
    }
    size_t root_len = wcslen(root_dir);
    if (_wcsnicmp(full, root_dir, root_len) || full[root_len] != L'\\') {
        mem_free(buf);
        return;
    }
    if (_snwprintf_s(pattern, 32768, _TRUNCATE, L"%s\\*", full) < 0) {
        mem_free(buf);
        return;
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L".."))
                continue;
            if (_snwprintf_s(child, 32768, _TRUNCATE, L"%s\\%s", full, fd.cFileName) >= 0) {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    RemoveDirectoryW(child);
                else
                    DeleteFileW(child);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(full);
    mem_free(buf);
}
static void run_ui_tests(void) {
    Buffer report = {0};
    set_page(PAGE_LIBRARY);
    paint();
    ui_check(&report, "native window renders", IsWindow(a.window) && a.gfx.target != NULL);
    wchar_t render_path[32768];
    swprintf_s(render_path, 32768, L"%s.bmp", a.ui_test_report);
    capture_window(render_path);
    size_t render_size = 0;
    char *render_bytes = file_read(render_path, &render_size);
    unsigned expected_sidebar = colors().sidebar;
    size_t sample = 54 + ((size_t)8 * (size_t)(a.width * a.dpi / 96) + 8) * 4;
    bool pixels_valid = render_bytes && render_size > sample + 3 &&
                        (unsigned char)render_bytes[sample] == (expected_sidebar & 255) &&
                        (unsigned char)render_bytes[sample + 1] == ((expected_sidebar >> 8) & 255) &&
                        (unsigned char)render_bytes[sample + 2] == ((expected_sidebar >> 16) & 255);
    ui_check(&report, "native capture contains rendered pixels without compositor contents", pixels_valid);
    mem_free(render_bytes);
    ui_check(&report, "command centering never leaks into content text",
             COM_CALL(a.gfx.formats[1], 11, int(STDMETHODCALLTYPE *)(void *))(a.gfx.formats[1]) == 0);
    gfx_text_height(&a.gfx, "多行文本测高", 120.0f, 1);
    ui_check(&report, "shared DirectWrite format restores no-wrap after text height and wrapped draw",
             COM_CALL(a.gfx.formats[1], 13, int(STDMETHODCALLTYPE *)(void *))(a.gfx.formats[1]) == 1 &&
                 COM_CALL(a.gfx.formats[1], 12, int(STDMETHODCALLTYPE *)(void *))(a.gfx.formats[1]) == 2);
    ui_check(&report, "narrow sidebar", a.side == 144);
    ui_check(&report, "responsive three-column grid", card_columns() == 3 && card_width() >= 300);
    ui_check(&report, "five isolated demo cards", a.visible_count == 5 && a.storage.demo);
    ui_check(&report, "batch AI action", target_index(ACT_SUMMARY, 0) >= 0);
    HMENU summary_menu = summary_menu_create();
    wchar_t menu_text[96];
    GetMenuStringW(summary_menu, 1, menu_text, 96, MF_BYCOMMAND);
    ui_check(&report, "summary menu exposes incremental and full counts",
             GetMenuItemCount(summary_menu) == 2 && wcsstr(menu_text, L"增量整理") &&
                 wcsstr(menu_text, L"5 项"));
    DestroyMenu(summary_menu);
    Library before_menu = {0};
    library_clone(&before_menu, &a.library);
    J *menu_repo;
    size_t mi, mn;
    yyjson_mut_arr_foreach(jget(root(&a.library), "repos"), mi, mn, menu_repo) {
        char stamp[17];
        repo_fingerprint(menu_repo, stamp);
        jtext(&a.library, menu_repo, "summary_language", "zh");
        jtext(&a.library, menu_repo, "summary_source", stamp);
        jtext(&a.library, menu_repo, "summary_status", "ready");
        jtext(&a.library, menu_repo, "ai_summary", "已有中文概括。");
    }
    summary_menu = summary_menu_create();
    ui_check(&report, "current summaries disable incremental but keep full enabled",
             (GetMenuState(summary_menu, 1, MF_BYCOMMAND) & MF_GRAYED) &&
                 !(GetMenuState(summary_menu, 2, MF_BYCOMMAND) & MF_GRAYED));
    DestroyMenu(summary_menu);
    char requested[17];
    repo_fingerprint(find_repo(&a.library, 1001), requested);
    jtext(&a.library, find_repo(&a.library, 1001), "summary_requested", requested);
    a.filter = 1;
    rebuild_visible();
    ui_check(&report, "pending full work stays visible in incremental filter",
             summary_count(&a.library, false) == 1 && a.visible_count == 1);
    a.filter = 0;
    library_free(&a.library);
    a.library = before_menu;
    rebuild_visible();
    ui_dialog_command = IDCANCEL;
    ui_check(&report, "full summary confirmation can cancel without starting work",
             !summary_confirm(5) && !a.job);
    ui_dialog_command = IDYES;
    ui_check(&report, "full summary requires explicit confirmation", summary_confirm(5) && !a.job);
    Job busy_profile = {0};
    busy_profile.kind = JOB_PROFILE;
    a.job = &busy_profile;
    ui_check(&report, "profile activity belongs to AI action instead of Sync",
             !strcmp(library_ai_label(), "AI 整理中…") && !strcmp(library_sync_label(), "同步"));
    busy_profile.kind = JOB_SYNC;
    ui_check(&report, "Sync activity does not mark AI as running",
             !strcmp(library_ai_label(), "AI 整理 ▾") && !strcmp(library_sync_label(), "同步中…"));
    a.job = NULL;
    int edits = 0, checks = 0;
    for (HWND h = GetWindow(a.window, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT)) {
        wchar_t cls[40];
        GetClassNameW(h, cls, 40);
        if (!wcscmp(cls, L"Edit"))
            edits++;
        if (!wcscmp(cls, L"Button"))
            checks++;
    }
    ui_check(&report, "only five inputs and no authorization checkbox", edits == 5 && checks == 0);
    J *r = find_repo(&a.library, 1001);
    ui_check(&report, "unprocessed card uses original About",
             !strcmp(repo_caption(r), jstr(r, "description")));
    char stamp[17];
    repo_fingerprint(r, stamp);
    jtext(&a.library, r, "ai_summary", "中文项目概括");
    jtext(&a.library, r, "summary_status", "ready");
    jtext(&a.library, r, "summary_language", "zh");
    jtext(&a.library, r, "summary_source", stamp);
    ui_check(&report, "Chinese summary takes precedence", !strcmp(repo_caption(r), "中文项目概括"));
    jtext(&a.library, r, "summary_status", "insufficient");
    ui_check(&report, "insufficient summary falls back to About",
             !strcmp(repo_caption(r), jstr(r, "description")));
    yyjson_mut_arr_append(jget(r, "topics"), yyjson_mut_strcpy(a.library.doc, "win32-topic-probe"));
    SetWindowTextW(a.search, L"win32-topic-probe");
    ui_check(&report, "native search matches topics",
             a.visible_count == 1 && jnum(a.visible[0], "id") == 1001);
    yyjson_mut_arr_remove_last(jget(r, "topics"));
    SetWindowTextW(a.search, L"Pulse");
    a.hovered_card = 0;
    a.hover = a.focus = -1;
    paint();
    ui_check(&report, "native search finds card", a.visible_count == 1);
    int body = target_index(ACT_OPEN, 1001), star = target_index(ACT_STAR, 1001),
        summary = target_index(ACT_SUMMARY, 1001);
    ui_check(&report, "card has direct GitHub action and independent commands",
             body >= 0 && star >= 0 && summary >= 0);
    ui_check(&report, "hidden commands cannot be clicked",
             star >= 0 && a.targets[star].mouse_hidden &&
                 hit(a.targets[star].r.left + 20, a.targets[star].r.top + 10) == body);
    a.hover = body;
    paint();
    ui_check(&report, "hover survives target rebuild", card_active(1001));
    body = target_index(ACT_OPEN, 1001);
    star = target_index(ACT_STAR, 1001);
    ui_check(&report, "visible body excludes command hit areas",
             body >= 0 && star >= 0 && a.targets[body].r.bottom <= a.targets[star].r.top);
    LPARAM gap_point =
        MAKELPARAM((int)((a.targets[body].r.left + 4) * a.dpi / 96),
                   (int)((a.targets[body].r.bottom + 3) * a.dpi / 96));
    SendMessageW(a.window, WM_LBUTTONDOWN, MK_LBUTTON, gap_point);
    ui_check(&report, "card action-strip margin never triggers repository open", a.pressed_action == 0);
    SendMessageW(a.window, WM_LBUTTONUP, 0, gap_point);
    Target command = a.targets[star];
    LPARAM command_point =
        MAKELPARAM((int)((command.r.left + 20) * a.dpi / 96), (int)((command.r.top + 12) * a.dpi / 96));
    SendMessageW(a.window, WM_LBUTTONDOWN, MK_LBUTTON, command_point);
    paint(); /* Hidden QA windows do not receive compositor-driven WM_PAINT. */
    ui_check(&report, "card command press stays separate from repository open",
             a.pressed_action == ACT_STAR && a.pressed_id == 1001 && pressed(ACT_STAR, 1001));
    SendMessageW(a.window, WM_LBUTTONUP, 0, MAKELPARAM(2, 2));
    ui_check(&report, "card command canceled outside never starts a task", !a.job && !a.pressed_action);
    a.focus = target_index(ACT_SUMMARY, 1001);
    a.hover = -1;
    SetFocus(a.window);
    paint();
    ui_check(&report, "keyboard focus exposes card actions", card_active(1001));
    SetWindowTextW(a.search, L"不存在的项目");
    paint();
    ui_check(&report, "empty search exposes clear and reset filter actions",
             a.visible_count == 0 && target_index(ACT_CLEAR_SEARCH, 0) >= 0 &&
                 target_index(ACT_RESET_FILTER, 0) >= 0);
    perform(ACT_CLEAR_SEARCH, 0);
    ui_check(&report, "clear search restores matching cards", !*a.search_text && a.visible_count == 5);
    a.filter = 2;
    rebuild_visible();
    paint();
    ui_check(&report, "empty filter exposes reset action",
             a.visible_count == 0 && target_index(ACT_RESET_FILTER, 0) >= 0);
    perform(ACT_RESET_FILTER, 0);
    ui_check(&report, "reset filter restores default library view", a.filter == 0 && a.visible_count == 5);
    SetWindowTextW(a.search, L"");
    a.focus = a.hover = -1;
    set_page(PAGE_PROFILE);
    paint();
    unsigned counts[6];
    ui_check(&report, "portrait ratios retained",
             profile_counts(jget(root(&a.library), "profile"), counts) == 5 && counts[1] == 2);
    unsigned profile_commands = 0;
    for (int i = 0; i < a.target_count; i++)
        profile_commands += a.targets[i].action == ACT_PROFILE;
    char *reflection = profile_reflection(jget(root(&a.library), "profile"));
    ui_check(&report, "portrait has one update command and one connected paragraph",
             profile_commands == 1 && reflection && !strchr(reflection, '\n') &&
                 !strstr(reflection, "Pulse"));
    mem_free(reflection);
    perform(ACT_DIMENSION, 1);
    paint();
    ui_check(&report, "portrait evidence still expands", a.expanded_dimension == 1 && a.scroll_limit > 0);
    a.profile_scroll = a.scroll_limit;
    perform(ACT_DIMENSION, 1);
    paint();
    ui_check(&report, "collapsing portrait dimension clamps profile scroll",
             a.expanded_dimension == -1 && a.profile_scroll <= a.scroll_limit);
    perform(ACT_EVIDENCE, 1005);
    paint();
    ui_check(&report, "portrait evidence reveals a card",
             a.page == PAGE_LIBRARY && a.selected == 1005 && a.visible_count == 5);
    set_page(PAGE_SETTINGS);
    paint();
    ui_check(&report, "default AI concurrency is five", a.concurrency == 5);
    perform(ACT_CONCURRENCY, 10);
    ui_check(&report, "concurrency changes apply without Save",
             a.concurrency == 10 && ai_concurrency(&a.library) == 10 && !a.settings_dirty);
    bool light = a.light;
    uint64_t rev_before_theme = a.library.revision;
    perform(ACT_THEME, 0);
    ui_check(&report, "theme retains automatic settings and bumps revision",
             a.light != light && a.concurrency == 10 && !a.settings_dirty &&
                 a.library.revision == rev_before_theme + 1);
    SetFocus(a.aiurl);
    SetWindowTextW(a.aiurl, L"https://model.example");
    SendMessageW(a.window, WM_TIMER, 5, 0);
    ui_check(&report, "typing automatically persists without rewriting input",
             !strcmp(jstr(jget(root(&a.library), "settings"), "ai_url"), "https://model.example") &&
                 GetWindowTextLengthW(a.aiurl) == 21 && !a.settings_dirty);
    SetFocus(a.window);
    ui_check(&report, "API address completes on leaving input",
             !strcmp(jstr(jget(root(&a.library), "settings"), "ai_url"),
                     "https://model.example/v1/chat/completions"));
    SendMessageW(a.window, WM_SETCURSOR, (WPARAM)a.window, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    ui_check(&report, "arrow cursor over application", GetCursor() == LoadCursorW(NULL, IDC_ARROW));
    SendMessageW(a.aiurl, WM_SETCURSOR, (WPARAM)a.aiurl, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    ui_check(&report, "arrow cursor over native inputs", GetCursor() == LoadCursorW(NULL, IDC_ARROW));
    SettingsFrame frame = settings_frame();
    ui_check(&report, "settings column centered in content area",
             frame.x - a.side == a.width - frame.x - frame.w && frame.w <= 720);
    float previous_width = a.width;
    a.width = 1920;
    frame = settings_frame();
    ui_check(&report, "fullscreen settings keep equal side margins",
             frame.w == 720 && frame.x - a.side == a.width - frame.x - frame.w);
    a.width = previous_width;
    int theme_target = target_index(ACT_THEME, 0);
    if (theme_target >= 0) {
        Target t = a.targets[theme_target];
        LPARAM point = MAKELPARAM((int)((t.r.left + 20) * a.dpi / 96), (int)((t.r.top + 12) * a.dpi / 96));
        bool previous = a.light;
        SendMessageW(a.window, WM_LBUTTONDOWN, MK_LBUTTON, point);
        paint();
        ui_check(&report, "button down has feedback before activation",
                 a.light == previous && a.pressed_action == ACT_THEME && pressed(ACT_THEME, 0));
        SendMessageW(a.window, WM_LBUTTONUP, 0, point);
        ui_check(&report, "button activates on release", a.light != previous && !a.pressed_action);
        SendMessageW(a.window, WM_LBUTTONDOWN, MK_LBUTTON, point);
        SendMessageW(a.window, WM_LBUTTONUP, 0, MAKELPARAM(2, 2));
        ui_check(&report, "releasing outside cancels click", a.light != previous && !a.pressed_action);
    }
    paint();
    int token = -1, url = -1, connect = target_index(ACT_CONNECT, 0);
    for (int i = 0; i < a.target_count; i++) {
        if (a.targets[i].child == a.ghkey)
            token = i;
        if (a.targets[i].child == a.aiurl)
            url = i;
    }
    ui_check(&report, "settings keyboard follows visible order",
             token >= 0 && connect > token && url > connect);
    scroll_by(400);
    paint();
    ui_check(&report, "settings scroll remains usable", a.setting_scroll > 0 && a.scroll_limit > 0);
    paint();
    ui_check(&report, "settings hide updates until newer version and expose Star me",
             target_index(ACT_RELEASE, 0) < 0 && target_index(ACT_STAR_ME, 0) >= 0);
    int test_link = target_index(ACT_AI_TEST, 0), theme_link = target_index(ACT_THEME, 0);
    int data_link = target_index(ACT_DIR, 0), star_link = target_index(ACT_STAR_ME, 0);
    ui_check(&report, "settings right actions share width and alignment",
             test_link >= 0 && theme_link >= 0 && data_link >= 0 && star_link >= 0 &&
                 a.targets[test_link].r.right == a.targets[theme_link].r.right &&
                 a.targets[test_link].r.right == a.targets[data_link].r.right &&
                 a.targets[test_link].r.right == a.targets[star_link].r.right &&
                 a.targets[test_link].r.right - a.targets[test_link].r.left == 112);
    update_start();
    ui_check(&report, "isolated previews never check real releases", a.update == NULL);
    a.update = mem_alloc(sizeof(*a.update));
    a.update->cancel = CreateEventW(NULL, TRUE, FALSE, NULL);
    a.update->ok = true;
    strcpy_s(a.update->latest, 32, "v99.0.0");
    SendMessageW(a.window, WM_UPDATE, 0, (LPARAM)a.update);
    ui_check(&report, "new version result reaches settings and releases worker state",
             !a.update && version_newer(a.latest, APP_VERSION));
    paint();
    ui_check(&report, "newer version alone exposes update action", target_index(ACT_RELEASE, 0) >= 0);
    strcpy_s(a.latest, sizeof(a.latest), APP_VERSION);
    paint();
    ui_check(&report, "current version has no update action", target_index(ACT_RELEASE, 0) < 0);
    a.settings_dirty = false;
    set_page(PAGE_DISCOVER);
    preview_discoveries();
    rebuild_visible();
    paint();
    ui_check(&report, "discovery uses six identical card layouts",
             a.visible_count == 6 && card_columns() == 3);
    ui_check(&report, "discovery has no sorting or saved filter",
             target_index(ACT_SORT, 0) < 0 && target_index(ACT_FILTER, 2) < 0);
    uint64_t id = jnum(a.visible[0], "id");
    ui_check(&report, "discovery card commands",
             target_index(ACT_OPEN, id) >= 0 && target_index(ACT_STAR, id) >= 0 &&
                 target_index(ACT_SUMMARY, id) >= 0 && target_index(ACT_IGNORE, id) >= 0);
    size_t before = a.visible_count;
    perform(ACT_IGNORE, id);
    ui_check(&report, "ignore removes only chosen card", a.visible_count + 1 == before);
    Job blocked = {0};
    a.job = &blocked;
    layout();
    paint();
    ui_check(&report, "settings and Star mutations blocked while a task runs",
             target_index(ACT_STAR, jnum(a.visible[0], "id")) < 0);
    a.job = NULL;
    layout();
    a.settings_dirty = false;
    set_page(PAGE_LIBRARY);
    a.scroll = 0;
    rebuild_visible();
    Job batch = {0};
    batch.kind = JOB_SUMMARY;
    batch.cancel = CreateEventW(NULL, TRUE, FALSE, NULL);
    batch.base_revision = a.library.revision;
    library_clone(&batch.library, &a.library);
    char resume_stamp[17];
    repo_fingerprint(find_repo(&batch.library, 1001), resume_stamp);
    jtext(&batch.library, find_repo(&batch.library, 1001), "summary_requested", resume_stamp);
    library_touch(&batch.library);
    a.job = &batch;
    ui_check(&report, "complete summary batch commits on UI thread",
             SendMessageW(a.window, WM_BATCH, 0, (LPARAM)&batch) &&
                 a.library.revision == batch.library.revision);
    uint64_t revision = a.library.revision;
    SetEvent(batch.cancel);
    ui_check(&report, "canceled late batch never commits",
             !SendMessageW(a.window, WM_BATCH, 0, (LPARAM)&batch) && a.library.revision == revision);
    ResetEvent(batch.cancel);
    Storage previous_storage = a.storage, isolated = {0};
    char save_error[1024] = {0};
    wchar_t test_dir[512], locked_path[32768];
    swprintf_s(test_dir, 512, L"artifacts\\ui-save-%lu", GetCurrentProcessId());
    bool prepared =
        storage_init(&isolated, test_dir, save_error) && storage_save(&isolated, &a.library, save_error);
    storage_path(&isolated, L"library.json", locked_path);
    HANDLE locked =
        CreateFileW(locked_path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    a.storage = isolated;
    library_touch(&batch.library);
    ui_check(&report, "failed batch save preserves previously committed data",
             prepared && locked != INVALID_HANDLE_VALUE &&
                 !SendMessageW(a.window, WM_BATCH, 0, (LPARAM)&batch) && a.library.revision == revision);
    if (locked != INVALID_HANDLE_VALUE)
        CloseHandle(locked);
    Library restarted = {0};
    bool restart_ok = storage_load(&isolated, &restarted, save_error);
    ui_check(&report, "restart restores unfinished full-summary intent",
             restart_ok && !strcmp(jstr(find_repo(&restarted, 1001), "summary_requested"), resume_stamp));
    ui_check(&report, "restart restores saved repositories and profile",
             restart_ok &&
                 yyjson_mut_arr_size(jget(root(&restarted), "repos")) ==
                     yyjson_mut_arr_size(jget(root(&a.library), "repos")) &&
                 !strcmp(jstr(jget(root(&restarted), "profile"), "summary"),
                         jstr(jget(root(&a.library), "profile"), "summary")));
    if (restart_ok) {
        library_free(&a.library);
        a.library = restarted;
        memset(&restarted, 0, sizeof(restarted));
        set_settings_edits();
        rebuild_visible();
        ui_check(&report, "restarted native cards match persisted data", a.visible_count > 0);
    }
    library_free(&restarted);
    a.storage = previous_storage;
    ui_cleanup_dir(test_dir);
    a.job = NULL;
    library_free(&batch.library);
    CloseHandle(batch.cancel);
    a.storage.github_key = str_copy("ui-test-token");
    a.storage.ai_key = str_copy("ui-model-key");
    perform(ACT_DISCONNECT, 0);
    ui_check(&report, "disconnect retains model key and data",
             !*a.storage.github_key && !strcmp(a.storage.ai_key, "ui-model-key") &&
                 a.library.revision == revision);
    ui_check(&report, "native tooltip exists", IsWindow(a.tooltip));
    ui_check(&report, "preview avatar pixels available", avatar_pixels(123, "", false) != NULL);
    LOGFONTW font = {0};
    GetObjectW(a.font, sizeof(font), &font);
    ui_check(&report, "native font respects DPI", font.lfHeight == -MulDiv(14, a.dpi, 96));
    a.focus = -1;
    SetFocus(a.window);
    keyboard_tab(false);
    ui_check(&report, "Tab moves target focus", a.focus >= 0);
    Job *completed = mem_alloc(sizeof(*completed));
    completed->kind = JOB_AI_TEST;
    error_set(completed->error, sizeof(completed->error), "UI race fixture");
    a.job = completed;
    PostMessageW(a.window, WM_JOB, 0, (LPARAM)completed);
    SetTimer(a.window, 4, 120, NULL);
    SendMessageW(a.window, WM_CLOSE, 0, 0);
    ui_check(&report, "completion during close confirmation", !IsWindow(a.window) && a.job == NULL);
    buf_add(&report, a.ui_failures ? "UI RESULT FAIL\n" : "UI RESULT PASS\n");
    file_write(a.ui_test_report, report.data, report.len);
    buf_drop(&report);
}
