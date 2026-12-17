/* Trimhack: one window port for NetHack 3.6.7 and 5.0.
 * 5.0 keeps its globals in structs (svp.plname, gi.invent, ...); NH_name
 * is the global in either. Include after hack.h. */
#ifndef NHCOMPAT_H
#define NHCOMPAT_H

#ifdef TRIMHACK_NH5
#define NH5_ARG(a) , a          /* an argument only 5.0 passes */
#define NH5_ARG1(a) a           /* the same, as the only argument */
#define NH5_ONLY(x) x
#define NH_COORD coordxy
#define NH_BOOL_P boolean
#define NH_CHAR_P char
#define NH_TILEMAP_DECL extern glyph_map glyphmap[]
#define NH_GLYPH2TILE(g) (glyphmap[g].tileidx)
#define NH_plname svp.plname
#define NH_invent gi.invent
#define NH_moves svm.moves
#define NH_urole gu.urole
#define NH_urace gu.urace
#define NH_dungeons svd.dungeons
#define NH_viz_array gv.viz_array
#define NH_MNAME(ptr) pmname((ptr), flags.female ? FEMALE : MALE)
#define NH_DESCRIBE_LEVEL(buf) describe_level((buf), 0)
/* windows.c keeps get_menu_coloring() to itself in 5.0 */
static inline boolean nh_menu_coloring(const char *str, int *color, int *attr)
{
    struct menucoloring *mc;
    if (iflags.use_menu_color)
        for (mc = gm.menu_colorings; mc; mc = mc->next)
            if (regex_match(str, mc->match)) {
                *color = mc->color;
                *attr = mc->attr;
                return TRUE;
            }
    return FALSE;
}

static inline void nh_mapglyph(int glyph, int *ch, int *color, unsigned *special, int x, int y)
{
    glyph_info gi;
    map_glyphinfo((coordxy) x, (coordxy) y, glyph, 0, &gi);
    *ch = gi.ttychar;
    *color = gi.gm.sym.color;
    *special = gi.gm.glyphflags;
}
#else
#define NH5_ARG(a)
#define NH5_ARG1(a) void
#define NH5_ONLY(x)
#define NH_COORD int
#define NH_BOOL_P BOOLEAN_P
#define NH_CHAR_P CHAR_P
#define NH_TILEMAP_DECL extern short glyph2tile[]
#define NH_GLYPH2TILE(g) (glyph2tile[g])
#define nh_mapglyph(g, ch, color, special, x, y) ((void) mapglyph(g, ch, color, special, x, y, 0))
#define nh_menu_coloring get_menu_coloring
#define NH_plname plname
#define NH_invent invent
#define NH_moves moves
#define NH_urole urole
#define NH_urace urace
#define NH_dungeons dungeons
#define NH_viz_array viz_array
#define NH_MNAME(ptr) ((ptr)->mname)
#define NH_DESCRIBE_LEVEL(buf) describe_level(buf)
#endif

#endif
