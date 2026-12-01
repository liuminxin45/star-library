#pragma once

enum {
    ICON_NONE = 0,
    ICON_BRAND,
    ICON_STAR,
    ICON_STAR_FILL,
    ICON_LIBRARY,
    ICON_PROFILE,
    ICON_DISCOVER,
    ICON_SETTINGS,
    ICON_SEARCH,
    ICON_SPARKLE,
    ICON_SYNC,
    ICON_CHEVRON_RIGHT,
    ICON_CHEVRON_DOWN,
    ICON_EXTERNAL,
    ICON_DISMISS,
    ICON_SUN,
    ICON_MOON
};

static void gfx_icon(Graphics *g, int icon, float x, float y, float size, unsigned color, float alpha) {
    if (!icon || size <= 0)
        return;
    float s = size / 16.0f, sw = 1.45f * s;
#define PT(u, v) ((D2D1_POINT_2F){x + (u) * s, y + (v) * s})
    switch (icon) {
    case ICON_BRAND: {
        D2D1_POINT_2F star[] = {PT(8, 1.2f),  PT(9.5f, 5.2f), PT(13.5f, 6.7f), PT(9.5f, 8.2f),
                                PT(8, 12.2f), PT(6.5f, 8.2f), PT(2.5f, 6.7f),  PT(6.5f, 5.2f)};
        gfx_poly(g, star, 8, true, true, color, alpha, sw);
        D2D1_POINT_2F arc[] = {PT(3.2f, 13.4f), PT(8, 14.7f), PT(12.8f, 13.4f)};
        gfx_poly(g, arc, 3, false, false, color, alpha * 0.85f, sw);
        break;
    }
    case ICON_STAR:
    case ICON_STAR_FILL: {
        D2D1_POINT_2F p[] = {
            PT(8.0f, 1.6f),  PT(9.9f, 5.6f),  PT(14.3f, 6.2f), PT(11.1f, 9.3f), PT(11.9f, 13.7f),
            PT(8.0f, 11.6f), PT(4.1f, 13.7f), PT(4.9f, 9.3f),  PT(1.7f, 6.2f),  PT(6.1f, 5.6f)};
        gfx_poly(g, p, 10, true, icon == ICON_STAR_FILL, color, alpha, sw);
        break;
    }
    case ICON_LIBRARY: {
        D2D1_POINT_2F p[] = {PT(3.2f, 2.2f), PT(12.8f, 2.2f), PT(12.8f, 14.0f), PT(8.0f, 10.6f),
                             PT(3.2f, 14.0f)};
        gfx_poly(g, p, 5, true, false, color, alpha, sw);
        gfx_line_a(g, x + 5.6f * s, y + 6.0f * s, x + 10.4f * s, y + 6.0f * s, color, alpha, sw, true);
        break;
    }
    case ICON_PROFILE: {
        gfx_line_a(g, x + 4.0f * s, y + 11.4f * s, x + 8.0f * s, y + 4.4f * s, color, alpha * 0.85f, sw, true);
        gfx_line_a(g, x + 8.0f * s, y + 4.4f * s, x + 12.2f * s, y + 10.2f * s, color, alpha * 0.85f, sw, true);
        gfx_line_a(g, x + 4.0f * s, y + 11.4f * s, x + 12.2f * s, y + 10.2f * s, color, alpha * 0.55f, sw, true);
        gfx_circle_fill(g, x + 8.0f * s, y + 4.0f * s, 2.0f * s, color, alpha);
        gfx_circle_fill(g, x + 3.8f * s, y + 11.6f * s, 1.8f * s, color, alpha);
        gfx_circle_fill(g, x + 12.4f * s, y + 10.4f * s, 1.8f * s, color, alpha);
        break;
    }
    case ICON_DISCOVER: {
        gfx_circle_stroke(g, x + 8.0f * s, y + 8.0f * s, 5.8f * s, color, alpha, sw);
        D2D1_POINT_2F needle[] = {PT(10.6f, 5.4f), PT(9.2f, 9.2f), PT(5.4f, 10.6f), PT(6.8f, 6.8f)};
        gfx_poly(g, needle, 4, true, true, color, alpha, sw);
        break;
    }
    case ICON_SETTINGS: {
        gfx_line_a(g, x + 2.2f * s, y + 5.0f * s, x + 4.4f * s, y + 5.0f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 8.6f * s, y + 5.0f * s, x + 13.8f * s, y + 5.0f * s, color, alpha, sw, true);
        gfx_circle_stroke(g, x + 6.5f * s, y + 5.0f * s, 2.0f * s, color, alpha, sw);
        gfx_line_a(g, x + 2.2f * s, y + 11.0f * s, x + 8.2f * s, y + 11.0f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 12.4f * s, y + 11.0f * s, x + 13.8f * s, y + 11.0f * s, color, alpha, sw, true);
        gfx_circle_stroke(g, x + 10.3f * s, y + 11.0f * s, 2.0f * s, color, alpha, sw);
        break;
    }
    case ICON_SEARCH:
        gfx_circle_stroke(g, x + 6.8f * s, y + 6.8f * s, 4.4f * s, color, alpha, sw);
        gfx_line_a(g, x + 10.1f * s, y + 10.1f * s, x + 13.6f * s, y + 13.6f * s, color, alpha, sw, true);
        break;
    case ICON_SPARKLE: {
        D2D1_POINT_2F main[] = {PT(7.2f, 1.8f), PT(8.6f, 6.4f), PT(13.2f, 7.8f), PT(8.6f, 9.2f),
                                PT(7.2f, 13.8f), PT(5.8f, 9.2f), PT(1.2f, 7.8f),  PT(5.8f, 6.4f)};
        gfx_poly(g, main, 8, true, true, color, alpha, sw);
        gfx_circle_fill(g, x + 12.8f * s, y + 3.2f * s, 1.3f * s, color, alpha);
        break;
    }
    case ICON_SYNC: {
        D2D1_POINT_2F top[] = {PT(3.2f, 6.6f), PT(4.8f, 3.6f), PT(8.4f, 2.8f), PT(11.8f, 4.4f),
                               PT(12.8f, 6.4f)};
        gfx_poly(g, top, 5, false, false, color, alpha, sw);
        D2D1_POINT_2F head1[] = {PT(10.0f, 6.2f), PT(13.0f, 6.6f), PT(13.4f, 3.6f)};
        gfx_poly(g, head1, 3, false, false, color, alpha, sw);
        D2D1_POINT_2F bot[] = {PT(12.8f, 9.4f), PT(11.2f, 12.4f), PT(7.6f, 13.2f), PT(4.2f, 11.6f),
                               PT(3.2f, 9.6f)};
        gfx_poly(g, bot, 5, false, false, color, alpha, sw);
        D2D1_POINT_2F head2[] = {PT(6.0f, 9.8f), PT(3.0f, 9.4f), PT(2.6f, 12.4f)};
        gfx_poly(g, head2, 3, false, false, color, alpha, sw);
        break;
    }
    case ICON_CHEVRON_RIGHT: {
        D2D1_POINT_2F p[] = {PT(5.6f, 3.4f), PT(10.6f, 8.0f), PT(5.6f, 12.6f)};
        gfx_poly(g, p, 3, false, false, color, alpha, sw);
        break;
    }
    case ICON_CHEVRON_DOWN: {
        D2D1_POINT_2F p[] = {PT(3.4f, 5.6f), PT(8.0f, 10.6f), PT(12.6f, 5.6f)};
        gfx_poly(g, p, 3, false, false, color, alpha, sw);
        break;
    }
    case ICON_EXTERNAL: {
        D2D1_POINT_2F corner[] = {PT(6.2f, 3.6f), PT(12.4f, 3.6f), PT(12.4f, 9.8f)};
        gfx_poly(g, corner, 3, false, false, color, alpha, sw);
        gfx_line_a(g, x + 3.6f * s, y + 12.4f * s, x + 12.2f * s, y + 3.8f * s, color, alpha, sw, true);
        break;
    }
    case ICON_DISMISS:
        gfx_line_a(g, x + 4.0f * s, y + 4.0f * s, x + 12.0f * s, y + 12.0f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 12.0f * s, y + 4.0f * s, x + 4.0f * s, y + 12.0f * s, color, alpha, sw, true);
        break;
    case ICON_SUN:
        gfx_circle_stroke(g, x + 8.0f * s, y + 8.0f * s, 3.0f * s, color, alpha, sw);
        gfx_line_a(g, x + 8.0f * s, y + 1.8f * s, x + 8.0f * s, y + 3.2f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 8.0f * s, y + 12.8f * s, x + 8.0f * s, y + 14.2f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 1.8f * s, y + 8.0f * s, x + 3.2f * s, y + 8.0f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 12.8f * s, y + 8.0f * s, x + 14.2f * s, y + 8.0f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 3.6f * s, y + 3.6f * s, x + 4.6f * s, y + 4.6f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 11.4f * s, y + 11.4f * s, x + 12.4f * s, y + 12.4f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 12.4f * s, y + 3.6f * s, x + 11.4f * s, y + 4.6f * s, color, alpha, sw, true);
        gfx_line_a(g, x + 4.6f * s, y + 11.4f * s, x + 3.6f * s, y + 12.4f * s, color, alpha, sw, true);
        break;
    case ICON_MOON: {
        D2D1_POINT_2F m[] = {PT(10.2f, 2.6f),  PT(7.4f, 4.2f),  PT(6.4f, 7.6f),  PT(7.6f, 11.0f),
                             PT(10.8f, 12.8f), PT(13.2f, 12.2f), PT(10.6f, 14.0f), PT(6.6f, 13.8f),
                             PT(3.6f, 11.0f),  PT(3.2f, 6.8f),  PT(5.6f, 3.6f)};
        gfx_poly(g, m, 11, true, true, color, alpha, sw);
        break;
    }
    }
#undef PT
}

static unsigned language_color(const char *lang, bool light) {
    static const struct {
        const char *name;
        unsigned color;
    } table[] = {{"C", 0x6c7a89},      {"C++", 0xf34b7d},        {"C#", 0x178600},
                 {"Python", 0x3572a5}, {"JavaScript", 0xf1e05a}, {"TypeScript", 0x3178c6},
                 {"Rust", 0xdea584},   {"Go", 0x00add8},         {"Java", 0xb07219},
                 {"Shell", 0x89e051},  {"HTML", 0xe34c26},       {"CSS", 0x663399},
                 {"Vue", 0x41b883},    {"Swift", 0xf05138},      {"Kotlin", 0xa97bff},
                 {"Ruby", 0x701516},   {"PHP", 0x4f5d95},        {"Dart", 0x00b4ab},
                 {"Zig", 0xec915c},    {"Lua", 0x3b66d4}};
    if (!lang || !*lang)
        return light ? 0x626d80 : 0x7c8698;
    for (unsigned i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (!_stricmp(lang, table[i].name))
            return table[i].color;
    }
    static const unsigned fallback[] = {0x5b9cff, 0x3ecf8e, 0xe8b954, 0xa78bfa, 0x38bdf8, 0xf472b6};
    unsigned h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)lang; *p; p++)
        h = (h ^ *p) * 16777619u;
    return fallback[h % 6];
}
