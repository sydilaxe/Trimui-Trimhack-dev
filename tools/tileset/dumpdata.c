/* Prints NetHack's object and monster tables, one per line, for the
 * Fendeep tileset generator (tools/tileset/fendeep.py):
 *   O <index> <class> <material> <color> <subtype> <name>|<description>
 *   M <index> <class letter> <color> <size> <name>[|<male name>|<female name>|<sex>]
 * (from NetHack 5.0: <name> is the neutral name; <sex> is m or f for a monster
 * that is always male or female, n for neuter, - for either)
 * Built on the build machine against NetHack's monst.c and objects.c. */
#ifdef TRIMHACK_NH5
#include "hack.h"
#else
#include "config.h"
#include "permonst.h"
#include "objclass.h"
#include "monsym.h"

extern struct permonst mons[];
extern struct objclass objects[];
extern struct objdescr obj_descr[];
#endif

int main(void)
{
    int i;
#ifdef TRIMHACK_NH5
    objects_globals_init();
    monst_globals_init();
    for (i = 0; i < NUM_OBJECTS; i++)
#else
    for (i = 0; i == 0 || objects[i].oc_class != ILLOBJ_CLASS; i++)
#endif
        printf("O %d %d %d %d %d %s|%s\n", i, objects[i].oc_class, objects[i].oc_material,
               objects[i].oc_color, objects[i].oc_subtyp, obj_descr[i].oc_name ? obj_descr[i].oc_name : "",
               obj_descr[i].oc_descr ? obj_descr[i].oc_descr : "");
    for (i = 0; mons[i].mlet; i++)
#ifdef TRIMHACK_NH5
        printf("M %d %d %d %d %s|%s|%s|%c\n", i, mons[i].mlet, mons[i].mcolor, mons[i].msize,
               mons[i].pmnames[NEUTRAL], mons[i].pmnames[MALE] ? mons[i].pmnames[MALE] : "",
               mons[i].pmnames[FEMALE] ? mons[i].pmnames[FEMALE] : "",
               (mons[i].mflags2 & M2_MALE) ? 'm' : (mons[i].mflags2 & M2_FEMALE) ? 'f'
               : (mons[i].mflags2 & M2_NEUTER) ? 'n' : '-');
#else
        printf("M %d %d %d %d %s\n", i, mons[i].mlet, mons[i].mcolor, mons[i].msize, mons[i].mname);
#endif
    return 0;
}
