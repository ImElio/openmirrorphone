#!/usr/bin/env bash
# OpenMirrorPhone, a screen mirroring receiver for Windows and its Android companion
# Copyright (c) 2026 ImElio and contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 3,
# as published by the Free Software Foundation.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see <https://www.gnu.org/licenses/>.

# Build OpenMirrorPhone with the MSYS2 UCRT64 toolchain. Usage: ./build.sh [target]
set -euo pipefail
cd "$(dirname "$0")"
export MSYSTEM=UCRT64
exec /c/msys64/usr/bin/bash -lc "cd '$(pwd -W 2>/dev/null || pwd)' && cmake -S . -B builds/build -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null && cmake --build builds/build ${1:+--target $1}"
