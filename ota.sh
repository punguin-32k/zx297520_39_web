#!/bin/sh
# zx297520_39_web - on-device update script (ota.sh)
# Copyright (C) punguin-32k 2010~2028
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published
# by the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#
# Contact us at punguin2023@163.com
#
# Invoked by z39webd as a separate process after it downloaded this script to
# /etc_rw/ota.sh, so the daemon never overwrites its own running binary:
#   sh /etc_rw/ota.sh <new_version> <current_version> <version_url> [repo_base]
#
# The script downloads the release payload (wget/curl when present, otherwise
# `z39webd --fetch`), replaces the installed files, then stops and restarts
# z39webd with the same arguments. Progress goes to stdout (z39webd redirects
# it to /tmp/z39_ota.log) and the final result to /tmp/z39_ota.result
# (`ok` or `fail: <reason>`).

NEW="${1:-}"
CUR="${2:-}"
VURL="${3:-}"
REPO="${4:-https://github.com/punguin-32k/zx297520_39_web}"
RESULT=/tmp/z39_ota.result
TMPDIR=/tmp

log() { echo "[ota] $*"; }
fail() {
    echo "[ota] FAIL: $*"
    echo "fail: $*" > "$RESULT"
    exit 1
}
ok() {
    echo "[ota] OK: $*"
    echo "ok" > "$RESULT"
    exit 0
}

[ -n "$NEW" ] || fail "missing_new_version"
log "update start: current=$CUR new=$NEW repo=$REPO version_url=$VURL"

DL_KIND=""
DL_BIN=""
for p in /bin/wget /usr/bin/wget /sbin/wget /usr/sbin/wget /mnt/userdata/bin/wget /mnt/oem/bin/wget; do
    if [ -x "$p" ]; then DL_KIND="wget"; DL_BIN="$p"; break; fi
done
if [ -z "$DL_KIND" ]; then
    for p in /bin/curl /usr/bin/curl /mnt/userdata/bin/curl; do
        if [ -x "$p" ]; then DL_KIND="curl"; DL_BIN="$p"; break; fi
    done
fi
log "downloader: ${DL_KIND:-none} ${DL_BIN}"

# locate the running z39webd (process name must be exactly z39webd; the update
# worker process renames itself to z39upd so it is not matched here)
Z39_BIN=""
Z39_ARGS=""
for d in /proc/[0-9]*; do
    [ -r "$d/comm" ] || continue
    comm=$(cat "$d/comm" 2>/dev/null)
    [ "$comm" = "z39webd" ] || continue
    cmd=$(tr '\0' ' ' < "$d/cmdline" 2>/dev/null)
    Z39_BIN=${cmd%% *}
    Z39_ARGS=${cmd#* }
    [ "$Z39_ARGS" = "$cmd" ] && Z39_ARGS=""
    break
done
[ -n "$Z39_BIN" ] || Z39_BIN=$(command -v z39webd 2>/dev/null)
log "running z39webd: binary=$Z39_BIN args=$Z39_ARGS"

dl() {
    _url="$1"
    _out="$2"
    rm -f "$_out"
    if [ "$DL_KIND" = "wget" ]; then
        "$DL_BIN" -q -T 30 -O "$_out" "$_url"
        return $?
    fi
    if [ "$DL_KIND" = "curl" ]; then
        "$DL_BIN" -fsSL --max-time 30 -o "$_out" "$_url"
        return $?
    fi
    if [ -n "$Z39_BIN" ] && [ -x "$Z39_BIN" ]; then
        "$Z39_BIN" --fetch "$_url" "$_out"
        return $?
    fi
    return 1
}

blob_ok() {
    [ -s "$1" ] || return 1
    sz=$(wc -c < "$1")
    [ "$sz" -gt 50000 ] || return 1
    unzip -l "$1" 2>/dev/null | grep -q "bin/z39webd" || return 1
    return 0
}

# Fetch a specific blob variant (z39blob.zip or z39blob_tmpl.zip): prefer the
# release asset, fall back to payload/<name> inside the installer archive.
get_blob() {
    _name="$1"
    _out="$2"
    log "downloading $REL/$_name"
    if dl "$REL/$_name" "$_out" && blob_ok "$_out"; then
        return 0
    fi
    log "$_name asset unavailable, falling back to installer archive"
    _iz="$TMPDIR/z39_ota_inst.zip"
    rm -f "$_iz"
    if ! dl "$REL/Z39WebInstaller-v$NEW-win.zip" "$_iz" || [ ! -s "$_iz" ]; then
        log "installer archive unavailable"
        rm -f "$_iz"
        return 1
    fi
    if ! unzip -p "$_iz" "payload/$_name" > "$_out" 2>/dev/null; then
        log "payload/$_name not found in installer archive"
        rm -f "$_iz" "$_out"
        return 1
    fi
    rm -f "$_iz"
    if ! blob_ok "$_out"; then
        log "payload/$_name from installer archive is invalid"
        rm -f "$_out"
        return 1
    fi
    return 0
}

restart_blob_mode() {
    log "unpacking new blob"
    rm -rf /tmp/z39unpack /tmp/z39web
    mkdir -p /tmp/z39unpack /tmp/z39web/js /tmp/z39web/subpg /tmp/z39web/tmpl
    unzip -oq /etc_rw/z39blob.zip -d /tmp/z39unpack || fail "unpack_blob_failed"
    chmod 755 /tmp/z39unpack/bin/z39webd || fail "chmod_webd_failed"
    log "remounting stock web overlay"
    umount /etc_ro/web 2>/dev/null
    umount /etc_rw/orig_web 2>/dev/null
    umount /etc_ro/default/default_parameter_user 2>/dev/null
    if [ -f /etc_rw/z39_bak/default_parameter_user.z39 ] && [ -e /etc_ro/default/default_parameter_user ]; then
        mount -o bind /etc_rw/z39_bak/default_parameter_user.z39 /etc_ro/default/default_parameter_user
    fi
    rm -f /tmp/z39webd.log
    mount -o bind /etc_ro/web /etc_rw/orig_web
    for f in /etc_rw/orig_web/js/*; do
        [ -e "$f" ] || continue
        n=${f##*/}
        ln -s "$f" "/tmp/z39web/js/$n"
    done
    for f in /etc_rw/orig_web/subpg/*; do
        [ -e "$f" ] || continue
        n=${f##*/}
        ln -s "$f" "/tmp/z39web/subpg/$n"
    done
    for f in /etc_rw/orig_web/tmpl/*; do
        [ -e "$f" ] || continue
        n=${f##*/}
        ln -s "$f" "/tmp/z39web/tmpl/$n"
    done
    ln -s /tmp/z39unpack/web/hook/js/z39ext /tmp/z39web/js/z39ext
    ln -s /tmp/z39unpack/web/hook/subpg/z39ext /tmp/z39web/subpg/z39ext
    ln -s /tmp/z39unpack/web/hook/tmpl/z39ext /tmp/z39web/tmpl/z39ext
    cat /etc_rw/orig_web/index.html > /tmp/z39web/index.html 2>/dev/null
    grep -q 'z39ext/hook.js' /tmp/z39web/index.html || echo '<script src="js/z39ext/hook.js"></script>' >> /tmp/z39web/index.html
    mount -o bind /etc_rw/etc_ro/web /etc_ro/web
    args="$Z39_ARGS"
    [ -n "$args" ] || args="-s /tmp/z39unpack/web/console"
    log "starting new z39webd: /tmp/z39unpack/bin/z39webd $args"
    (sh -c "trap '' HUP; /tmp/z39unpack/bin/z39webd $args >/tmp/z39webd.log 2>&1 </dev/null &")
    sleep 2
    ps | grep '/tmp/z39unpack/bin/z39webd' | grep -v grep >/dev/null || fail "restart_failed"
    sync
    ok "blob mode restarted with z39webd $NEW"
}

if [ -f /etc_rw/z39blob.zip ]; then
    MODE="blob"
elif [ -x /usr/bin/z39webd ]; then
    MODE="jffs"
else
    fail "unknown_install_mode"
fi
log "install mode: $MODE"

REL="$REPO/releases/download/v$NEW"

if [ "$MODE" = "blob" ]; then
    NB="$TMPDIR/z39_ota_blob.zip"
    # Keep the installed blob variant: firmware with stock /etc_ro/web/tmpl
    # (REMO / UFI) is installed with z39blob_tmpl.zip, so OTA must fetch the
    # tmpl blob or the web/hook/tmpl/z39ext pages disappear. Detect from the
    # installed blob itself (the installer always creates the /tmp/z39web/tmpl
    # symlink, so directory checks on /etc_ro/web/tmpl are not reliable),
    # falling back to the stock web mirror when the zip cannot be listed.
    TMPL=0
    if unzip -l /etc_rw/z39blob.zip 2>/dev/null | grep -q "web/hook/tmpl/"; then
        TMPL=1
    elif [ -d /etc_rw/orig_web/tmpl ] && ls /etc_rw/orig_web/tmpl 2>/dev/null | grep -q .; then
        TMPL=1
    fi
    if [ "$TMPL" = "1" ]; then BLOB_NAME="z39blob_tmpl.zip"; else BLOB_NAME="z39blob.zip"; fi
    log "installed blob variant: $BLOB_NAME (tmpl=$TMPL)"
    if ! get_blob "$BLOB_NAME" "$NB"; then
        if [ "$TMPL" = "1" ] && get_blob "z39blob.zip" "$NB"; then
            log "WARN: $BLOB_NAME unavailable, installed slim z39blob.zip (tmpl pages will be missing)"
        else
            fail "download_failed"
        fi
    fi
    log "new blob downloaded: $(wc -c < "$NB") bytes"
    log "stopping z39webd"
    killall z39webd 2>/dev/null
    sleep 2
    rm -f /tmp/z39webd.lock
    log "replacing /etc_rw/z39blob.zip"
    cat "$NB" > /etc_rw/z39blob.zip || fail "replace_blob_failed"
    sync
    newsz=$(wc -c < "$NB")
    cursz=$(wc -c < /etc_rw/z39blob.zip)
    [ "$newsz" = "$cursz" ] || fail "blob_size_mismatch"
    rm -f "$NB"
    restart_blob_mode
fi

if [ "$MODE" = "jffs" ]; then
    BIN="$TMPDIR/z39_ota_z39webd"
    log "downloading $REL/z39webd.armv7"
    dl "$REL/z39webd.armv7" "$BIN" || fail "download_failed"
    bsz=$(wc -c < "$BIN" 2>/dev/null)
    [ -n "$bsz" ] && [ "$bsz" -gt 20000 ] || fail "invalid_webd_binary"
    log "stopping z39webd"
    killall z39webd 2>/dev/null
    sleep 2
    rm -f /tmp/z39webd.lock
    cp "$BIN" /usr/bin/z39webd.new || fail "install_binary_failed"
    chmod 755 /usr/bin/z39webd.new
    mv -f /usr/bin/z39webd.new /usr/bin/z39webd || fail "install_binary_failed"
    rm -f "$BIN"
    args="$Z39_ARGS"
    [ -n "$args" ] || args="-s /etc_ro/z39_web"
    log "starting new z39webd: /usr/bin/z39webd $args"
    (sh -c "trap '' HUP; /usr/bin/z39webd $args >/tmp/z39webd.log 2>&1 </dev/null &")
    sleep 2
    ps | grep '/usr/bin/z39webd' | grep -v grep >/dev/null || fail "restart_failed"
    sync
    ok "jffs mode restarted with z39webd $NEW"
fi

fail "unreachable"
