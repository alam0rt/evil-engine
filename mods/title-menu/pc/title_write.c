/* title_write.c  --  a line of text for the pages of the menu: from the keyboard, or letter by letter with a controller. */
#include <string.h>

#include "host_options.h"
#include "title.h"

static char *s_text;
static unsigned s_most;
static void (*s_done)(int ok);

int port_title_letter(int c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c && strchr(" .,:!?-'", c)) ? c : 0;
}
static void end(int ok) {
    size_t n = strlen(s_text);
    while (n && s_text[n - 1] == ' ') s_text[--n] = 0;
    s_text = 0;
    g_portTyping = 0;
    if (s_done) s_done(ok);
}
static void typed(int c) {
    size_t n;
    if (!s_text) return;
    n = strlen(s_text);
    if (c == 8) {
        if (n) s_text[n - 1] = 0;
    } else if (c == 13 || c == 27) end(c == 13);
    else if ((c = port_title_letter(c)) && n < s_most && (n || c != ' ')) {
        s_text[n] = (char)c;
        s_text[n + 1] = 0;
    }
}
void port_title_write(char *text, unsigned most, void (*done)(int ok)) {
    s_text = text;
    s_most = most;
    s_done = done;
    g_portTyping = typed;
}
int port_title_writing(unsigned pressed) {
    static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ .,:!?-'0123456789";
    enum { UP = 0x1000, RIGHT = 0x2000, DOWN = 0x4000, LEFT = 0x8000, START = 0x800, BUTTONS = 0xF0, LETTERS = sizeof(k) - 1 };
    size_t n;
    if (!s_text) return 0;
    n = strlen(s_text);
    if (pressed & (UP | DOWN)) {
        const char *last = n ? strchr(k, s_text[n - 1]) : 0;
        if (!last) typed('A');
        else {
            int at = (int)(last - k), by = pressed & DOWN ? 1 : LETTERS - 1;
            do at = (at + by) % LETTERS; while (n == 1 && k[at] == ' ');
            s_text[n - 1] = k[at];
        }
    } else if (pressed & RIGHT) typed('A');
    else if (pressed & LEFT) typed(8);
    else if (pressed & (START | BUTTONS)) end(1);
    return 1;
}
