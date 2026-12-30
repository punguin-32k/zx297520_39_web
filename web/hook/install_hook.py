#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# zx297520_39_web z39ext web hook - web extension for the stock ZTE web UI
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
"""Apply the z39ext external hook to a stock ZTE web directory.

Copies the hook payload (js/z39ext/*, subpg/z39ext/* and, for REMO/UFI
web roots with a tmpl/ directory, tmpl/z39ext/*) into the target web root
and appends a single <script src="js/z39ext/hook.js"></script> tag to
index.html. All stock files are left untouched.

Usage:
    python install_hook.py <path-to-web-root>
"""
import os
import shutil
import sys

HOOK_TAG = '<script src="js/z39ext/hook.js"></script>'
HERE = os.path.dirname(os.path.abspath(__file__))


def copy_tree(src, dst):
    for root, dirs, files in os.walk(src):
        rel = os.path.relpath(root, src)
        target = os.path.join(dst, rel) if rel != "." else dst
        os.makedirs(target, exist_ok=True)
        for fn in files:
            shutil.copy2(os.path.join(root, fn), os.path.join(target, fn))


def install(web_root):
    index = os.path.join(web_root, "index.html")
    if not os.path.isfile(index):
        raise SystemExit("index.html not found in: " + web_root)
    is_std = os.path.isdir(os.path.join(web_root, "js", "3rd"))
    is_remo = (os.path.isfile(os.path.join(web_root, "js", "config", "ufi", "menu.js"))
               or os.path.isdir(os.path.join(web_root, "tmpl")))
    if not is_std and not is_remo:
        raise SystemExit("not a ZTE web root (js/3rd or REMO tmpl/ missing): " + web_root)

    copy_tree(os.path.join(HERE, "js", "z39ext"), os.path.join(web_root, "js", "z39ext"))
    copy_tree(os.path.join(HERE, "subpg", "z39ext"), os.path.join(web_root, "subpg", "z39ext"))
    if is_remo:
        copy_tree(os.path.join(HERE, "tmpl", "z39ext"), os.path.join(web_root, "tmpl", "z39ext"))

    with open(index, "r", encoding="utf-8", errors="surrogateescape") as f:
        html = f.read()
    if "js/z39ext/hook.js" not in html:
        pos = html.lower().rfind("</body>")
        if pos < 0:
            html = html + HOOK_TAG
        else:
            html = html[:pos] + HOOK_TAG + html[pos:]
        with open(index, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
            f.write(html)
        print("index.html: hook script injected")
    else:
        print("index.html: hook script already present")
    print("installed z39ext hook into", web_root)


def main():
    if len(sys.argv) != 2:
        print("usage: python install_hook.py <path-to-web-root>")
        raise SystemExit(2)
    install(os.path.abspath(sys.argv[1]))


if __name__ == "__main__":
    main()
