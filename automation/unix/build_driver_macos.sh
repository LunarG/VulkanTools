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
# Usage: build_driver_macos.sh <Qt macOS folder, e.g. ~/Qt/6.12.0/macos> <output .dylib>
set -e
QT_LIB="$1/lib"
SOURCE_DIR=$(cd "$(dirname "$0")" && pwd)

set -- "$2"
for MODULE in Core Gui Widgets Network; do
    set -- "$@" "-I$QT_LIB/Qt$MODULE.framework/Headers" -framework "Qt$MODULE"
done
OUTPUT=$1
shift

clang++ -std=c++17 -g -dynamiclib -o "$OUTPUT" "$SOURCE_DIR/vkconfig_driver.mm" -framework AppKit -F"$QT_LIB" "$@" \
    -Wl,-rpath,@executable_path/../Frameworks
