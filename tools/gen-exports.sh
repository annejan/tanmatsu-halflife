#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Write the export list of a game library for the static build: every C
# function the host build of the same library exports. The engine looks up
# entities by their class name (LINK_ENTITY_TO_CLASS), so the list has to
# be complete; C++ names are left out, the engine never asks for them.
#
#   tools/gen-exports.sh <host hl.so or client.so> > components/xash3d/exports/<name>.txt
set -e
nm -D --defined-only "$1" | awk '$2 == "T" || $2 == "W" { print $3 }' | grep -v '^_Z' | grep -v '^_init$\|^_fini$' | LC_ALL=C sort -u
