#include "z39.h"

char g_dbg_out[DBG_OUT_MAX];
char g_dbg_json[DBG_JSON_MAX];
/* strip libatutils debug lines, blank lines and the duplicated parsed value that
 * gsmtty prints after the raw response; keep the AT transcript up to final OK */
void clean_at_output(char *buf) {
    char *r = buf, *w = buf;
    while (*r) {
        char *ls = r, *le, *p;
        int n, keep = 1, is_ok = 0;
        while (*r && *r != '\n') r++;
        le = r;
        if (*r == '\n') r++;
        while (le > ls && (le[-1] == '\r' || le[-1] == ' ' || le[-1] == '\t')) le--;
        n = (int)(le - ls);
        if (n == 0) keep = 0;
        else if (n == 12 && !memcmp(ls, "send_app_req", 12)) keep = 0;
        else if (n >= 5 && ls[0] == '[' && ls[1] == 'n' && ls[2] == 'e' && ls[3] == 't' && ls[4] == ']') keep = 0;
        else if (n == 2 && ls[0] == 'O' && ls[1] == 'K') is_ok = 1;
        if (keep && n > 0) {
            for (p = ls; p < le; p++) *w++ = *p;
            *w++ = '\n';
        }
        if (is_ok) break;
    }
    *w = 0;
}
