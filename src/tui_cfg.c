/* Trimhack: settings (trimhack.cfg in the game folder) and the list of
 * commands the X popup offers. Any command can be put on L1, R1, L2, R2, F1
 * or F2 from the popup; the choice is saved. */
#include "tui.h"
#include "safefile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CFG_FILE "trimhack.cfg"

TuiCfg tui_cfg;

const char *const tui_hk_names[HK_COUNT] = {"L1", "R1", "L2", "R2", "F1", "F2"};
const int tui_hk_button[HK_COUNT] = {BI_L1, BI_R1, BI_L2, BI_R2, BI_F1, BI_F2};

/* map cell sizes, smallest (whole map) to largest */
const TuiZoom tui_zooms[] = {
    {12, 28, "Whole map"},
    {16, 30, "Small"},
    {20, 34, "Medium"},
    {24, 40, "Large"},
    {30, 46, "Huge"},
};
const int tui_nzooms = sizeof tui_zooms / sizeof tui_zooms[0];

const char *const tui_cat_names[] = {"Common", "Items", "Actions", "Magic", "Info", "Game"};
const int tui_ncats = sizeof tui_cat_names / sizeof tui_cat_names[0];

/* keys: what NetHack is sent ("#name" runs the extended command name;
 * "!x" is one of Trimhack's own) */
const TuiCmd tui_cmds[] = {
    /* Common */
    {"context", "Context action (A)", "!ctx", 0},
    {"search", "Search", "s", 0},
    {"search20", "Search / rest 20 turns", "20s", 0},
    {"pickup", "Pick up", ",", 0},
    {"inventory", "Inventory", "i", 0},
    {"fire", "Fire quiver", "f", 0},
    {"throw", "Throw", "t", 0},
    {"apply", "Apply / use", "a", 0},
    {"travel", "Travel to...", "_", 0},
    {"down", "Go down (>)", ">", 0},
    {"up", "Go up (<)", "<", 0},
    {"kick", "Kick", "\004", 0},
    {"pray", "Pray", "#pray", 0},
    {"msglog", "Message log", "\020", 0},
    /* Items */
    {"eat", "Eat", "e", 1},
    {"quaff", "Quaff (drink)", "q", 1},
    {"read", "Read", "r", 1},
    {"wield", "Wield weapon", "w", 1},
    {"swap", "Swap weapons", "x", 1},
    {"quiver", "Fill quiver", "Q", 1},
    {"wear", "Wear armor", "W", 1},
    {"takeoff", "Take off armor", "T", 1},
    {"puton", "Put on accessory", "P", 1},
    {"remove", "Remove accessory", "R", 1},
    {"zap", "Zap wand", "z", 1},
    {"drop", "Drop", "d", 1},
    {"dropmany", "Drop many", "D", 1},
    {"loot", "Loot box / bag", "#loot", 1},
    {"dip", "Dip", "#dip", 1},
    {"rub", "Rub", "#rub", 1},
    {"invoke", "Invoke artifact", "#invoke", 1},
    {"tip", "Tip container", "#tip", 1},
    {"adjust", "Adjust letters", "#adjust", 1},
    {"name", "Name / call", "#name", 1},
    {"equip", "Equipment worn", "*", 1},
    {"gold", "Count gold", "$", 1},
    /* Actions */
    {"open", "Open door", "o", 2},
    {"close", "Close door", "c", 2},
    {"fight", "Fight (attack)", "F", 2},
    {"force", "Force lock", "#force", 2},
    {"untrap", "Untrap", "#untrap", 2},
    {"engrave", "Engrave", "E", 2},
    {"sit", "Sit", "#sit", 2},
    {"jump", "Jump", "#jump", 2},
    {"ride", "Ride", "#ride", 2},
    {"chat", "Chat", "#chat", 2},
    {"pay", "Pay shopkeeper", "p", 2},
    {"offer", "Offer sacrifice", "#offer", 2},
    {"wipe", "Wipe face", "#wipe", 2},
    {"pickall", "Toggle autopickup", "@", 2},
    /* Magic */
    {"cast", "Cast spell", "Z", 3},
    {"spells", "List spells", "+", 3},
    {"enhance", "Enhance skills", "#enhance", 3},
    {"turn", "Turn undead", "#turn", 3},
    {"monster", "Monster ability", "#monster", 3},
    {"teleport", "Teleport", "\024", 3},
    {"pray2", "Pray", "#pray", 3},
    /* Info */
    {"character", "Character page", "!character", 4},
    {"look", "Look here", ":", 4},
    {"farlook", "Look at...", ";", 4},
    {"whatis", "What is a symbol", "/", 4},
    {"attributes", "Attributes", "\030", 4},
    {"overview", "Dungeon overview", "\017", 4},
    {"discoveries", "Discoveries", "\\", 4},
    {"conduct", "Conduct", "#conduct", 4},
    {"terrain", "Show terrain", "#terrain", 4},
    {"msglog2", "Message log", "\020", 4},
    {"overview2", "Map overview (whole level)", "!overview", 4},
    {"help", "NetHack help", "?", 4},
    /* Game */
    {"controls", "Trimhack controls", "!controls", 5},
    {"overview", "Map overview (whole level)", "!overview", 5},
    {"tiles", "Map style (tiles / Fendeep / Lamplit / 3D / text)", "!tiles", 5},
    {"look3d", "3D look (Fendeep / plain)", "!look3d", 5},
    {"zoom", "Map zoom +", "!zoom", 5},
    {"zoomout", "Map zoom -", "!zoomout", 5},
    {"walls", "Toggle line walls", "!walls", 5},
    {"fade", "Toggle fade to dark", "!fade", 5},
    {"sound", "Sound volumes", "!sound", 5},
    {"update", "Check for updates", "!update", 5},
    {"options", "NetHack options", "O", 5},
    {"save", "Save and exit", "S", 5},
    {"quit", "Quit (lose game)", "#quit", 5},
    {"redraw", "Redraw screen", "\022", 5},
};
const int tui_ncmds = sizeof tui_cmds / sizeof tui_cmds[0];

const TuiCmd *tui_cmd_find(const char *id)
{
    int i;
    for (i = 0; i < tui_ncmds; i++)
        if (!strcmp(tui_cmds[i].id, id))
            return &tui_cmds[i];
    return NULL;
}

static void defaults(void)
{
    static const char *def[HK_COUNT] = {"fire", "apply", "travel", "cast", "zoom", "msglog"};
    int i;

    memset(&tui_cfg, 0, sizeof tui_cfg);
    for (i = 0; i < HK_COUNT; i++)
        snprintf(tui_cfg.hotkey[i], sizeof tui_cfg.hotkey[i], "%s", def[i]);
    tui_cfg.zoom = 2;
    tui_cfg.tiles = 1;
    tui_cfg.flat = 1;
    tui_cfg.look3d = 1;
    tui_cfg.tzoom = 1;
    tui_cfg.boxwalls = 1;
    tui_cfg.fade = 1;
    tui_cfg.msglines = 2;
    tui_cfg.sfx = 7;
    tui_cfg.amb = 5;
}

void tui_cfg_load(void)
{
    FILE *f;
    char line[256], *v;
    int i;

    defaults();
    f = fopen(CFG_FILE, "r");
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '#' || !(v = strchr(line, '=')))
            continue;
        *v++ = 0;
        for (i = 0; i < HK_COUNT; i++)
            if (!strcmp(line, tui_hk_names[i]) && tui_cmd_find(v))
                snprintf(tui_cfg.hotkey[i], sizeof tui_cfg.hotkey[i], "%s", v);
        if (!strcmp(line, "zoom"))
            tui_cfg.zoom = atoi(v);
        else if (!strcmp(line, "sfx"))
            tui_cfg.sfx = atoi(v);
        else if (!strcmp(line, "ambience"))
            tui_cfg.amb = atoi(v);
        else if (!strcmp(line, "tiles") || !strcmp(line, "mapstyle"))
            tui_cfg.tiles = atoi(v); /* tui.h */
        else if (!strcmp(line, "flatstyle"))
            tui_cfg.flat = atoi(v);
        else if (!strcmp(line, "look3d"))
            tui_cfg.look3d = atoi(v) != 0;
        else if (!strcmp(line, "tzoom"))
            tui_cfg.tzoom = atoi(v);
        else if (!strcmp(line, "boxwalls"))
            tui_cfg.boxwalls = atoi(v);
        else if (!strcmp(line, "fade"))
            tui_cfg.fade = atoi(v);
        else if (!strcmp(line, "msglines"))
            tui_cfg.msglines = atoi(v);
        else if (!strcmp(line, "lastname"))
            snprintf(tui_cfg.lastname, sizeof tui_cfg.lastname, "%s", v);
    }
    fclose(f);
    if (tui_cfg.zoom < 0 || tui_cfg.zoom >= tui_nzooms)
        tui_cfg.zoom = 2;
    if (tui_cfg.sfx < 0 || tui_cfg.sfx > 10)
        tui_cfg.sfx = 7;
    if (tui_cfg.amb < 0 || tui_cfg.amb > 10)
        tui_cfg.amb = 5;
    if (tui_cfg.tiles < 0 || tui_cfg.tiles > 4)
        tui_cfg.tiles = 1;
    if (tui_cfg.tiles < 4) /* what "Traditional" goes back to: the last flat style */
        tui_cfg.flat = tui_cfg.tiles;
    if (tui_cfg.flat < 0 || tui_cfg.flat > 3)
        tui_cfg.flat = 1;
    if (tui_cfg.tzoom < 0 || tui_cfg.tzoom > 4)
        tui_cfg.tzoom = 1;
    if (tui_cfg.msglines < 1 || tui_cfg.msglines > 4)
        tui_cfg.msglines = 2;
}

void tui_cfg_save(void)
{
    SafeFile sf;
    FILE *f = safe_open(&sf, CFG_FILE);
    int i;

    if (!f)
        return;
    fprintf(f, "# Trimhack settings (written by the game)\n");
    for (i = 0; i < HK_COUNT; i++)
        fprintf(f, "%s=%s\n", tui_hk_names[i], tui_cfg.hotkey[i]);
    fprintf(f, "mapstyle=%d\nflatstyle=%d\nlook3d=%d\ntzoom=%d\n", tui_cfg.tiles, tui_cfg.flat, tui_cfg.look3d, tui_cfg.tzoom);
    fprintf(f, "sfx=%d\nambience=%d\n", tui_cfg.sfx, tui_cfg.amb);
    fprintf(f, "fade=%d\n", tui_cfg.fade);
    fprintf(f, "zoom=%d\nboxwalls=%d\nmsglines=%d\nlastname=%s\n", tui_cfg.zoom, tui_cfg.boxwalls,
            tui_cfg.msglines, tui_cfg.lastname);
    safe_close(&sf, 0);
}
