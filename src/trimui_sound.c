/* Trimhack: NetHack 5.0's sound interface (sndprocs.h).
 *
 * 5.0 names its sounds as they happen (se_door_open, se_splash,
 * se_canine_bark, ...) and reports achievements. This is the sound library
 * that receives them: each effect is played through Trimhack's mixer by the
 * @lines of sounds/sounds.txt, which say which recording an effect uses.
 * Effects with no line stay quiet, and the message sounds still cover the
 * rest (5.0 has no effects for fighting, eating or stairs).
 *
 * NetHack 3.6.7 has no such interface: this file is empty there. */
#ifdef TRIMHACK_NH5
#include "hack.h"
#include "tui.h"

/* se_<name> -> "<name>", from the same list NetHack's enum is made from */
#define SEFFECTS_AUTOMAP
static const struct {
    enum sound_effect_entries id;
    const char *name;
} se_names[] = {
#include "seffects.h"
};
#undef SEFFECTS_AUTOMAP

static const char *se_name(int32_t seid)
{
    size_t i;
    for (i = 0; i < SIZE(se_names); i++)
        if (se_names[i].id == seid)
            return se_names[i].name;
    return NULL;
}

static void trimui_init_nhsound(void)
{
}

static void trimui_exit_nhsound(const char *reason UNUSED)
{
}

static void trimui_soundeffect(char *desc UNUSED, int32_t seid, int32_t volume)
{
    const char *n = se_name(seid);
    if (n)
        (void) tui_sound_effect(n, volume);
}

/* achievements: NetHack's own (entering the Mines' End, the Sokoban prize,
 * the Bell, ...) the first time, and levelling up or down */
static void trimui_achievement(schar ach, schar arg2, int32_t repeat)
{
    if (ach > 0) {
        if (!repeat)
            (void) tui_sound_effect("achievement", 100);
        return;
    }
    switch (arg2) {
    case sa2_xpleveldown:
        (void) tui_sound_effect("xp_level_down", 100);
        break;
    default: /* level up is played by the window port as the status changes */
        break;
    }
}

struct sound_procs trimui_sound_procs = {
    SOUNDID(trimui),
    SOUND_TRIGGER_SOUNDEFFECTS | SOUND_TRIGGER_ACHIEVEMENTS,
    trimui_init_nhsound,
    trimui_exit_nhsound,
    trimui_achievement,
    trimui_soundeffect,
    (void (*)(int32_t, const char *, int32_t)) 0, /* hero_playnotes */
    (void (*)(char *, int32_t, int32_t)) 0,       /* play_usersound */
    (void (*)(int32_t, int32_t, int32_t)) 0,      /* ambience */
    (void (*)(char *, int32_t, int32_t, int32_t, int32_t)) 0, /* verbal */
};
#endif
