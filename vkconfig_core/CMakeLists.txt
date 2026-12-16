# ~~~
# Copyright (c) 2020-2026 LunarG, Inc.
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
# ~~~

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

file(GLOB FILES_SOURCE ./*.cpp)
file(GLOB FILES_HEADER ./*.h)

file(GLOB FILES_CONFIGURATIONS ./configurations/3.0.0/*.json)
source_group("Configurations Files" FILES ${FILES_CONFIGURATIONS})

# The layer manifest schema is maintained by Vulkan-Utility-Libraries. It is copied into the source tree, where the Qt
# resource files and the qmake project expect it. The copy is ignored by git. configure_file() copies it again when the
# Vulkan-Utility-Libraries schema changes.
# Vulkan-Utility-Libraries installs it in <prefix>/share/vulkan, its package config is in <prefix>/lib/cmake/<name> or
# <prefix>/lib/<multiarch>/cmake/<name>.
find_file(VUL_LAYERS_SCHEMA layers_settings_schema.json
    HINTS "${VulkanUtilityLibraries_DIR}/../../../share/vulkan" "${VulkanUtilityLibraries_DIR}/../../../../share/vulkan"
    PATH_SUFFIXES share/vulkan
    NO_CACHE)
if(NOT VUL_LAYERS_SCHEMA)
    message(FATAL_ERROR "Vulkan-Utility-Libraries layer manifest schema 'layers_settings_schema.json' not found")
endif()
configure_file("${VUL_LAYERS_SCHEMA}" "${CMAKE_CURRENT_SOURCE_DIR}/layers/layers_schema.json" COPYONLY)

file(GLOB FILES_LAYERS_SCHEMA ./layers/layers_schema.json)
source_group("Schema Files" FILES ${FILES_LAYERS_SCHEMA})

set(FILES_RESOURCES 
    ${FILES_CONFIGURATIONS}
    ${FILES_LAYERS_SCHEMA})

set(FILES_ALL ${FILES_SOURCE} ${FILES_HEADER} ${FILES_RESOURCES})

add_library(vkconfig-core STATIC ${FILES_ALL})
target_compile_options(vkconfig-core PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/MP>)
target_compile_definitions(vkconfig-core PRIVATE QT_NO_DEBUG_OUTPUT QT_NO_WARNING_OUTPUT)
target_compile_definitions(vkconfig-core PRIVATE INSTALL_FULL_SYSCONFDIR="${CMAKE_INSTALL_FULL_SYSCONFDIR}")
target_compile_definitions(vkconfig-core PRIVATE INSTALL_FULL_DATAROOTDIR="${CMAKE_INSTALL_FULL_DATAROOTDIR}")
target_compile_definitions(vkconfig-core PRIVATE SDK_VERSION="${SDK_VERSION}")
add_definitions( -DVERSION_LIBINTERFACE=${LIBINTERFACE_VERSION} )
set_target_properties(vkconfig-core PROPERTIES FOLDER "vkconfig")

if(WIN32)
    target_compile_definitions(vkconfig-core PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(vkconfig-core Cfgmgr32)
endif()

if(Qt6_FOUND)
    target_link_libraries(vkconfig-core Vulkan::Headers valijson Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)

    # Most of the compile time is spent parsing these headers. Source files must still include what they use, the qmake
    # project doesn't use the precompiled header.
    target_precompile_headers(vkconfig-core PRIVATE
        <algorithm> <array> <cassert> <cstdio> <cstring> <map> <memory> <set> <string> <vector>
        <QCheckBox> <QDir> <QFile> <QFileInfo> <QJsonArray> <QJsonDocument> <QJsonObject> <QMessageBox> <QString> <QStringList>
        <QTextStream>)
endif()

if(BUILD_TESTS)
    add_subdirectory(test)
endif()

