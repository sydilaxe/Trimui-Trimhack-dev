/* Renders every ambience and every effect through SDL's "disk" audio driver,
 * for checking without a device:
 *   make build/audiotest && cd build/desktop && SDL_AUDIODRIVER=disk \
 *     SDL_DISKAUDIOFILE=out.raw ../audiotest   (48 kHz float stereo) */
#include "tui.h"
#include <stdio.h>

int main(void)
{
    int p;
    static const char *const fx[] = {"hit", "miss", "kill", "hurt", "door_open", "door_close", "door_locked",
                                     "kick", "stairs", "levelup", "eat", "drink", "pray", "death",
                                     "pickup", "coins",
                                     /* NetHack 5.0's effects (sounds.txt's @lines) */
                                     "bark", "growl", "whine", "howl", "meow", "roar", "hiss", "grunt",
                                     "cough", "laugh", "splash", "bubble", "glass", "explosion", "rock",
                                     "thunder", "chain", "paper", "squelch"};
    tui_cfg_load();
    tui_cfg.sfx = 10;
    tui_cfg.amb = 10;
    if (!tui_audio_init())
        return 1;
    tui_audio_volumes();
    for (p = 1; p < AMB_COUNT; p++) { /* 4 s each: 2.5 s fading in, then steady */
        tui_ambience(p);
        printf("ambience %d at %u\n", p, SDL_GetTicks());
        fflush(stdout);
        SDL_Delay(4000);
    }
    tui_ambience(AMB_NONE);
    SDL_Delay(3000);
    for (p = 0; p < (int) (sizeof fx / sizeof fx[0]); p++) {
        tui_sound_turn();
        tui_sfx(fx[p]);
        printf("effect %s at %u\n", fx[p], SDL_GetTicks());
        fflush(stdout);
        SDL_Delay(p >= 12 && p <= 13 ? 2600 : 900);
    }
    tui_audio_quit();
    SDL_Quit();
    return 0;
}
