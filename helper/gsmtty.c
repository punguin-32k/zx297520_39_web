/*
 * zx297520_39_web - tiny AT helper compatible with the stock /bin/gsmtty CLI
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
/* Some ZX297520 firmwares (REMO / R1869X) do not ship /bin/gsmtty but still
 * expose the get_modem_info() AT bridge in /lib/libatutils.so. This helper
 * links dynamically against the device libraries (uClibc ABI) and behaves
 * like the stock tool: gsmtty <AT command> -> raw response + parsed value.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int get_modem_info(char *at_cmd, const char *info_fmt, void *pval);

int main(int argc, char **argv)
{
    char *rsp;
    char *cmd;

    if (argc != 2) {
        puts("gsmtty by jrf");
        return 0;
    }
    if (strncmp(argv[1], "at", 2) != 0 && strncmp(argv[1], "AT", 2) != 0) {
        puts("command error");
        return 0;
    }

    rsp = (char *)malloc(0x400);
    cmd = (char *)malloc(0x40);
    if (!rsp || !cmd) {
        return 1;
    }

    sprintf(cmd, "%s\r\n", argv[1]);
    get_modem_info(cmd, "%s", &rsp);
    puts(rsp);
    return 0;
}
