#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Write the source lists and the server export list of a game branch of
hlsdk-portable (opfor, bshift), from the lists of master.

    tools/gen-game-lists.py <game> <branch checkout> [<master checkout>]

writes components/xash3d/games/<game>.cmake (HLSDK_<GAME>_SERVER_SRCS,
HLSDK_<GAME>_CLIENT_SRCS) and components/xash3d/exports/server-<game>.txt.

The master lists in components/xash3d/sources.cmake come from a host build
(tools/gen-sources.py). A branch differs from master in a few files: the
server list follows the branch's dlls/CMakeLists.txt, the client list gets
the files the branch adds to cl_dll/ and to the client's explicit list of
weapons in cl_dll/wscript. The server exports are the API functions plus
every LINK_ENTITY_TO_CLASS in a compiled file, outside #if _DEBUG and #if 0: the
engine looks entities up by their class name.
"""
import glob
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), ".."))
API = ["GetEntityAPI", "GetEntityAPI2", "GiveFnptrsToDll", "Server_GetPhysicsInterface"]


def cmake_list(text, var):
    m = re.search(r"set\(" + var + r"\s*\n(.*?)\)", text, re.S)
    return m.group(1).split()


def server_cmake(root):
    """The server's sources from dlls/CMakeLists.txt, as paths from the root."""
    text = open(os.path.join(root, "dlls", "CMakeLists.txt")).read()
    out = []
    for m in re.finditer(r"set\s*\(\s*\w+\s+(.*?)\)", text, re.S):
        for tok in m.group(1).split():
            tok = tok.strip('"')
            if tok.endswith((".cpp", ".c")):
                p = os.path.normpath(os.path.join("dlls", tok))
                if p not in out:
                    out.append(p)
    return out


def client_explicit(root):
    text = open(os.path.join(root, "cl_dll", "wscript")).read()
    i = text.index("source += bld.path.parent.ant_glob([")
    return re.findall(r"'([^']+)'", text[i:text.index("])", i)])


def cl_dll_files(root):
    return {os.path.relpath(p, root) for p in glob.glob(os.path.join(root, "cl_dll", "**", "*.c*"), recursive=True)
            if p.endswith((".cpp", ".c"))}


def entities(root, files):
    names = set()
    for f in files:
        path = os.path.join(root, f)
        if not path.endswith(".cpp") or not os.path.exists(path):
            continue
        debug = 0
        for line in open(path, errors="replace"):
            s = line.strip()
            if re.match(r"#\s*if\s+(_DEBUG|0)\b", s):
                debug += 1
            elif debug and re.match(r"#\s*if", s):
                debug += 1
            elif debug and re.match(r"#\s*endif", s):
                debug -= 1
            elif not debug:
                m = re.match(r"LINK_ENTITY_TO_CLASS\s*\(\s*(\w+)\s*,", s)
                if m:
                    names.add(m.group(1))
    return names


def main():
    game, branch = sys.argv[1], sys.argv[2]
    master = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, "components/xash3d/hlsdk-portable")
    ours = open(os.path.join(ROOT, "components/xash3d/sources.cmake")).read()
    m_server, m_client = cmake_list(ours, "HLSDK_SERVER_SRCS"), cmake_list(ours, "HLSDK_CLIENT_SRCS")

    b_cmake, m_cmake = server_cmake(branch), server_cmake(master)
    server = [f for f in m_server if f in b_cmake or f not in m_cmake]  # keeps vcs_info.c
    server += [f for f in b_cmake if f not in server]

    added = sorted((cl_dll_files(branch) - cl_dll_files(master)) |
                   (set(client_explicit(branch)) - set(client_explicit(master))))
    client = [f for f in m_client if os.path.exists(os.path.join(branch, f))] + added

    for f in server + client:
        if not os.path.exists(os.path.join(branch, f)):
            sys.exit(f"gen-game-lists: {f} is not in {branch}")

    up = game.upper()
    out = os.path.join(ROOT, "components/xash3d/games", game + ".cmake")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w") as f:
        f.write(f"# Written by tools/gen-game-lists.py {game}: do not edit.\n")
        f.write(f"set(HLSDK_{up}_SERVER_SRCS\n" + "".join(f"    {s}\n" for s in server) + ")\n")
        f.write(f"set(HLSDK_{up}_CLIENT_SRCS\n" + "".join(f"    {s}\n" for s in client) + ")\n")
    exports = sorted(set(API) | entities(branch, server), key=lambda s: s.encode())
    with open(os.path.join(ROOT, "components/xash3d/exports", f"server-{game}.txt"), "w") as f:
        f.write("".join(e + "\n" for e in exports))
    print(f"{game}: server {len(server)} files, client {len(client)} files ({len(added)} added), "
          f"{len(exports)} server exports")


if __name__ == "__main__":
    main()
