/* Prints NetHack's object and monster tables, one per line, for the
 * Fendeep tileset generator (tools/tileset/fendeep.py):
 *   O <index> <class> <material> <color> <subtype> <name>|<description>
 *   M <index> <class letter> <color> <size> <name>
 * Built on the build machine against NetHack's monst.c and objects.c. */
#include "config.h"
#include "permonst.h"
#include "objclass.h"
#include "monsym.h"

extern struct permonst mons[];
extern struct objclass objects[];
extern struct objdescr obj_descr[];

int main(void)
{
    int i;
    for (i = 0; i == 0 || objects[i].oc_class != ILLOBJ_CLASS; i++)
        printf("O %d %d %d %d %d %s|%s\n", i, objects[i].oc_class, objects[i].oc_material,
               objects[i].oc_color, objects[i].oc_subtyp, obj_descr[i].oc_name ? obj_descr[i].oc_name : "",
               obj_descr[i].oc_descr ? obj_descr[i].oc_descr : "");
    for (i = 0; mons[i].mlet; i++)
        printf("M %d %d %d %d %s\n", i, mons[i].mlet, mons[i].mcolor, mons[i].msize, mons[i].mname);
    return 0;
}
