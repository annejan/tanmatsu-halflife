#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Write the export list of a library for the static build: every C
# function the host build of the same library exports. The engine looks up
# entities by their class name (LINK_ENTITY_TO_CLASS), so the list has to
# be complete; C++ names are left out, the engine never asks for them.
#
#   tools/gen-exports.sh <host library .so> > components/xash3d/exports/<name>.txt
#
# Do this for every library, not only the game: upstream's own lists
# (filesystem/exports.txt, mainui exports.txt) miss names the engine looks up
# (CreateInterface, AddTouchButtonToList).
#
# One name is added by hand to client.txt: InitVGUISupportAPI. The badge
# links freevgui into the client (INTERNAL_VGUI_SUPPORT); the host build
# loads it as vgui.so, so its client.so does not export it.
set -e
nm -D --defined-only "$1" | awk '$2 == "T" || $2 == "W" { print $3 }' | grep -v '^_Z' | grep -v '^_init$\|^_fini$' | LC_ALL=C sort -u
