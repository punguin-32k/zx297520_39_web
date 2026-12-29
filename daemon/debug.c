/*
 * z39webd - device-side helper daemon for ZX297520 / MZ805 MiFi devices: JSON HTTP APIs, standalone web console and remote control
 * Copyright (C) punguin-32k 2010~2028
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published
 * by the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Contact us at punguin2023@163.com
 */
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
