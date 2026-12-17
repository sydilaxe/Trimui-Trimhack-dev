/* Trimhack: stands in for NetHack's sys/share/unixtty.c. The game has no
 * terminal (it draws with SDL2), so there are no tty modes to set, and the
 * real file needs curses.h, which the device build has no use for. */
#include "hack.h"

#include <stdarg.h>

char erase_char = '\b', intr_char = '\003', kill_char = '\025';

void gettty(void)
{
}

void settty(const char *s)
{
    if (s && *s)
        raw_print(s);
}

void setftty(void)
{
#ifndef TRIMHACK_NH5 /* 5.0 dropped start_screen() */
    start_screen();
#endif
}

void intron(void)
{
}

void introff(void)
{
}

void check_linux_console(void)
{
}

void init_linux_cons(void)
{
}

void linux_mapon(void)
{
}

void linux_mapoff(void)
{
}

/* fatal error */
void error(const char *s, ...)
{
    char buf[BUFSZ];
    va_list ap;

    va_start(ap, s);
    (void) vsnprintf(buf, sizeof buf, s, ap);
    va_end(ap);
    if (iflags.window_inited)
        exit_nhwindows((char *) 0);
    fprintf(stderr, "trimhack: %s\n", buf);
    exit(EXIT_FAILURE);
}
