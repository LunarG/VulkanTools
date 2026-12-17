#!/bin/sh
# Copyright (c) 2026 Valve Corporation
# Copyright (c) 2026 LunarG, Inc.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Build the vkconfig-gui test driver with the Qt version vkconfig-gui was built with.
# Usage: build_driver_linux.sh <Qt6_DIR of the vkconfig build, e.g. /usr/lib64/cmake/Qt6> <output .so>
set -e
QT_PREFIX=$(cd "$1/../../.." && pwd)
SOURCE_DIR=$(cd "$(dirname "$0")" && pwd)
QT_LIBDIR="$QT_PREFIX/lib64"
[ -d "$QT_LIBDIR/cmake/Qt6" ] || QT_LIBDIR="$QT_PREFIX/lib"
# Distribution packages install the headers in include/qt6, the Qt installer in include
QT_INCLUDE="$QT_PREFIX/include/qt6"
[ -d "$QT_INCLUDE" ] || QT_INCLUDE="$QT_PREFIX/include"

set -- "$2"
for MODULE in Core Gui Widgets Network; do
    set -- "$@" "-I$QT_INCLUDE/Qt$MODULE" "-lQt6$MODULE"
done
OUTPUT=$1
shift

g++ -std=c++17 -g -fPIC -shared -x c++ -o "$OUTPUT" "$SOURCE_DIR/vkconfig_driver.mm" -I"$QT_INCLUDE" -L"$QT_LIBDIR" "$@" \
    -Wl,-rpath,"$QT_LIBDIR"
