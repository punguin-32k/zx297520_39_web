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

/* Runtime web NV optimizations.
 *
 * Some SDKs ship stock web features that duplicate the z39ext pages (band
 * selection, IMEI editor, ...). For those profiles we flip the stock web
 * feature switches in runtime NV via /bin/nv set (<key>=0); the flash copy is
 * untouched and is restored on the next boot, so the optimization is applied
 * again every time z39webd starts with the matching -o/--optimize profile. */

struct opt_profile {
    const char *name;
    const char *const *keys;
};

static const char *const szxf_keys[] = {
    "band_select_enable",
    "cstm_webui_bandselect",
    "cstm_webui_imei",
    "cstm_webui_ttl",
    0
};

/* REMO profile carries no stock NV overrides: it selects the REMO DM remote
 * backend (and its web page rendering) via optimize_active(). */
static const char *const remo_keys[] = { 0 };

/* QRZL profile carries no stock NV overrides: it selects the QRZL cloud
 * control configuration backend (qrzl_app / qrzl_vsim) via optimize_active(). */
static const char *const qrzl_keys[] = { 0 };

/* ALK profile carries no stock NV overrides: it selects the ALK cloud control
 * configuration backend (iccid_check) via optimize_active(). */
static const char *const alk_keys[] = { 0 };

static const struct opt_profile g_opt_profiles[] = {
    { "szxf", szxf_keys },
    { "remo", remo_keys },
    { "remo-a", remo_keys },
    { "remo-b", remo_keys },
    { "remo-c", remo_keys },
    { "qrzl", qrzl_keys },
    { "alk", alk_keys },
    { 0, 0 }
};

static const char *g_active_profile = "";

const char *optimize_active(void) {
    return g_active_profile;
}

static const struct opt_profile *opt_find(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; g_opt_profiles[i].name; i++) {
        if (seq(name, g_opt_profiles[i].name) == 0) return &g_opt_profiles[i];
    }
    return 0;
}

int optimize_valid(const char *profile) {
    return opt_find(profile) != 0;
}

static int nv_set_zero(const char *key) {
    char arg[96], out[64], *p = arg;
    char *argv[4];
    p = append(p, key);
    p = append(p, "=0");
    *p = 0;
    argv[0] = "/bin/nv";
    argv[1] = "set";
    argv[2] = arg;
    argv[3] = 0;
    if (run_capture(argv, out, (int)sizeof(out)) < 0) return -1;
    return 0;
}

int optimize_apply(const char *profile) {
    const struct opt_profile *pr = opt_find(profile);
    int i, fails = 0;
    if (!pr) return -1;
    g_active_profile = pr->name;
    if (!pr->keys[0]) {
        logmsg("[z39webd] optimize ");
        logmsg(pr->name);
        logmsg(": active\n");
    }
    for (i = 0; pr->keys[i]; i++) {
        int rc = nv_set_zero(pr->keys[i]);
        if (rc != 0) fails++;
        logmsg("[z39webd] optimize ");
        logmsg(pr->name);
        logmsg(": ");
        logmsg(pr->keys[i]);
        logmsg("=0 ");
        logmsg(rc == 0 ? "ok\n" : "failed\n");
    }
    return fails == 0 ? 0 : -1;
}
