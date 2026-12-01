/* Conservative sizing without a tokenizer or provider SDK. */
static unsigned ai_estimate_body(const char *text) {
    unsigned ascii = 0, unicode = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p < 128)
            ascii++;
        else if ((*p & 0xc0) != 0x80)
            unicode++;
    }
    return (ascii + 2) / 3 + unicode * 2;
}
static unsigned ai_estimate(const char *text) {
    return ai_estimate_body(text) + 32;
}
static unsigned ai_budget_output(size_t count, bool summary) {
    return 128 + (unsigned)count * (summary ? 128 : 256);
}
static uint64_t ai_budget_key(const char *url, const char *model) {
    uint64_t hash = UINT64_C(14695981039346656037);
    const char *parts[] = {url, model};
    for (unsigned k = 0; k < 2; k++) {
        for (const unsigned char *p = (const unsigned char *)parts[k]; *p; p++)
            hash = (hash ^ *p) * UINT64_C(1099511628211);
        hash = (hash ^ 255) * UINT64_C(1099511628211);
    }
    return hash;
}
static unsigned ai_budget_input(unsigned context) {
    return context * 3 / 8;
}
static bool ai_pack_item(Buffer *out, J *repo, bool summary, size_t description_limit) {
    buf_add(out, "{\"id\":");
    buf_num(out, jnum(repo, "id"));
    buf_add(out, ",\"n\":");
    buf_json_string(out, jstr(repo, "full_name"));
    bool use_readme = summary && !repo_has_material(repo);
    const char *description = use_readme ? jstr(repo, "readme_excerpt") : jstr(repo, "description");
    if (*description) {
        size_t dlimit = (use_readme && description_limit >= 1600) ? 2400 : description_limit;
        buf_add(out, ",\"d\":");
        append_data_string(out, description, dlimit);
    }
    const char *lang = jstr(repo, "language");
    if (*lang) {
        buf_add(out, ",\"l\":");
        buf_json_string(out, lang);
    }
    const char *from[] = {"topics", "tags"}, *to[] = {"t", "g"};
    for (unsigned k = 0; k < (summary ? 1u : 2u); k++) {
        J *arr = jget(repo, from[k]), *v;
        size_t x, count, written = 0;
        yyjson_mut_arr_foreach(arr, x, count, v) {
            if (written == 8)
                break;
            const char *s = yyjson_mut_get_str(v);
            if (!s)
                continue;
            if (!written) {
                buf_add(out, ",\"");
                buf_add(out, to[k]);
                buf_add(out, "\":[");
            } else {
                buf_add(out, ",");
            }
            append_data_string(out, s, 128);
            written++;
        }
        if (written)
            buf_add(out, "]");
    }
    buf_add(out, "}");
    return !out->failed;
}
static bool ai_pack(Buffer *out, J *repos, bool summary, size_t description_limit) {
    buf_add(out, "[");
    J *repo;
    size_t i, n;
    yyjson_mut_arr_foreach(repos, i, n, repo) {
        if (i)
            buf_add(out, ",");
        if (!ai_pack_item(out, repo, summary, description_limit))
            return false;
    }
    buf_add(out, "]");
    return !out->failed;
}
