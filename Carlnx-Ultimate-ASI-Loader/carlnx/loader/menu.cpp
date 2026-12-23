// The plugins' lines at the bottom left of the game's menu, where CLEO has its version on PC, and in its style
// (CLEO5/source/CGameMenu.cpp).
#include "../sdk/carlnx_asi.h"
#include "loader.h"

#include <string.h>

// the start of CarlNX's RsGlobalType (skeleton.h)
struct Screen { const char *name; int width, height; };

static struct {
    void (*background)(uint8_t, uint8_t);
    void (*wrap)(float);
    void (*style)(uint8_t);
    void (*proportional)(uint8_t);
    void (*orientation)(uint8_t);
    void (*color)(const uint8_t *); // the game's CRGBA has a destructor, so it goes by its address
    void (*edge)(int8_t);
    void (*dropColor)(const uint8_t *);
    void (*scale)(float, float);
    void (*print)(float, float, const char *);
    const Screen *screen;
    void (*menus)(void *, uint8_t);
} g_menu;

static asi_menu_writer g_writers[8];
static int g_numWriters;

static void draw_lines()
{
    static const uint8_t color[4] = {0xAD, 0xCE, 0xC4, 0xFF}, black[4] = {0, 0, 0, 0xFF};
    g_menu.background(0, 0);
    g_menu.wrap((float)g_menu.screen->width);
    g_menu.style(2); // the menu's
    g_menu.proportional(1);
    g_menu.orientation(1); // left
    g_menu.color(color);
    g_menu.edge(1);
    g_menu.dropColor(black);

    float height = 0.5f / 448 * g_menu.screen->height, width = height * 0.5f, line = 15 * height;
    float y = g_menu.screen->height - line;
    for (int i = 0; i < g_numWriters; i++) { // upwards
        char text[256] = "", *lines[8];
        int count = 0;
        g_writers[i](text, sizeof(text));
        for (char *next = text; next && *next && count < 8;) {
            lines[count++] = next;
            if ((next = strchr(next, '\n')))
                *next++ = '\0';
        }
        while (count--) {
            float size = count ? 0.75f : 1;
            y -= line;
            g_menu.scale(width * size, height * size);
            g_menu.print(25 * width, y, lines[count]);
        }
    }
    g_menu.edge(0);
}

static void DrawStandardMenus(void *manager, uint8_t current)
{
    draw_lines();
    g_menu.menus(manager, current);
}

static bool start()
{
    struct { void *to; const char *name; } const parts[] = {
        {&g_menu.background, "_ZN5CFont13SetBackgroundEhh"}, {&g_menu.wrap, "_ZN5CFont8SetWrapxEf"},
        {&g_menu.style, "_ZN5CFont12SetFontStyleEh"}, {&g_menu.proportional, "_ZN5CFont15SetProportionalEh"},
        {&g_menu.orientation, "_ZN5CFont14SetOrientationEh"}, {&g_menu.color, "_ZN5CFont8SetColorE5CRGBA"},
        {&g_menu.edge, "_ZN5CFont7SetEdgeEa"}, {&g_menu.dropColor, "_ZN5CFont12SetDropColorE5CRGBA"},
        {&g_menu.scale, "_ZN5CFont8SetScaleEff"}, {&g_menu.print, "_ZN5CFont11PrintStringEffPc"},
        {&g_menu.screen, "RsGlobal"}};
    for (const auto &part : parts) {
        void *address = asi_sym(part.name);
        if (!address) {
            asi_log("no text in the menu: the game has no %s", part.name);
            return false;
        }
        memcpy(part.to, &address, sizeof(address));
    }
    return asi_hook(asi_sym("_ZN12CMenuManager17DrawStandardMenusEh"), (void *)DrawStandardMenus, (void **)&g_menu.menus);
}

extern "C" int asi_menu_text(asi_menu_writer writer)
{
    if (g_numWriters == sizeof(g_writers) / sizeof(*g_writers) || (!g_menu.menus && !start()))
        return 0;
    g_writers[g_numWriters++] = writer;
    return 1;
}
