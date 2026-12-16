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

cmake_minimum_required(VERSION 3.22.1)

# The VERSION field is generated with the "--generated-version" flag in the generate_source.py script
project(VULKAN_TOOLS VERSION 1.4.371 LANGUAGES CXX)

if (WIN32)
    option(STATIC_LINK_MSVC_RUNTIME_LIBRARY "Forces linking to the static MSVC CRT library")
    if (STATIC_LINK_MSVC_RUNTIME_LIBRARY)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        message(STATUS "INFO: linking against static MSVC CRT")
    endif()
endif()

add_subdirectory(scripts)

find_package(VulkanHeaders ${PROJECT_VERSION} REQUIRED CONFIG)
find_package(VulkanLoader CONFIG)
find_package(VulkanUtilityLibraries REQUIRED CONFIG)
find_package(valijson REQUIRED CONFIG)

find_package(Qt6 COMPONENTS Core Gui Widgets Network QUIET)
if(Qt6_FOUND)
  get_target_property(QT_TARGET_TYPE Qt6::Core TYPE)
endif()

# Workaround AppleClang using the wrong headers when there are headers in /usr/local/include
if (CMAKE_CXX_COMPILER_ID STREQUAL AppleClang AND TARGET Vulkan::Headers AND TARGET Vulkan::UtilityHeaders AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.25)
    set_target_properties(Vulkan::Headers PROPERTIES SYSTEM OFF)
    set_target_properties(Vulkan::UtilityHeaders PROPERTIES SYSTEM OFF)
    set_target_properties(Vulkan::LayerSettings PROPERTIES SYSTEM OFF)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET "hidden")
set(CMAKE_VISIBILITY_INLINES_HIDDEN "YES")

include(GNUInstallDirs)

set_property(GLOBAL PROPERTY USE_FOLDERS ON) # Remove when CMake min is 3.26

option(BUILD_WERROR "Treat compiler warnings as errors")
if (BUILD_WERROR)
    add_compile_options("$<IF:$<CXX_COMPILER_ID:MSVC>,/WX,-Werror>")
    # MSVC only: turns link.exe warnings (e.g. LNK4098, mismatched Debug/Release runtimes) into
    # build failures too. There's no cross-platform link.exe/ld equivalent to add here.
    # TODO: replace with CMAKE_LINK_WARNING_AS_ERROR once the minimum CMake version is >= 4.0.
    #
    # LNK4099 (PDB for a prebuilt dependency .lib not found) is ignored: it's a pre-existing,
    # benign issue independent of this fix - our dependencies' static libraries don't carry
    # their compiler-generated PDBs (CMake's COMPILE_PDB_NAME isn't installable for STATIC_LIBRARY
    # targets via $<TARGET_PDB_FILE:...>), so the linker always falls back to no debug info for
    # those objects. It was already happening before /WX was added to the linker; /WX would just
    # newly turn it into a hard failure. Fixing it for real means installing each dependency's own
    # PDB, which requires patching that dependency's CMakeLists.txt, not something to do here.
    add_link_options("$<$<CXX_COMPILER_ID:MSVC>:/WX;/IGNORE:4099>")
endif()

option(BUILD_TESTS "Build tests")
option(RUN_ON_CI "Build only tests that can run on C.I." ON)

if(BUILD_TESTS)
    if (WIN32 AND (QT_TARGET_TYPE STREQUAL STATIC_LIBRARY))
        if (UPDATE_DEPS AND (NOT STATIC_LINK_MSVC_RUNTIME_LIBRARY))
            message(FATAL_ERROR "Static Qt detected! When UPDATE_DEPS is on, using a static Qt without setting
                STATIC_LINK_MSVC_RUNTIME_LIBRARY is not supported due to dependencies not using a static CRT.
                Either set BUILD_TESTS to OFF or set STATIC_LINK_MSVC_RUNTIME_LIBRARY to ON.
                This ensures vkconfig, tests, and their dependencies all uniformly link to the static CRT.")
        elseif(NOT UPDATE_DEPS)
            message(WARNING "Static Qt detected! Dependencies must use the static runtime too. "
            "Please re-run update_deps.py with:  '--gtest-shared-libs=OFF', "
            "'--gtest-force-shared-crt=OFF' and "
            "'--cmake_var 'CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>''")
        endif()
    endif()
    enable_testing()
    find_package(GTest REQUIRED CONFIG)
endif()

# NOTE: Our custom code generation target isn't desirable for system package managers or add_subdirectory users.
# So this target needs to be off by default to avoid obtuse build errors or patches.
option(VT_CODEGEN "Enable vulkantools code generation")
if (VT_CODEGEN)
    find_package(Python3 REQUIRED)
    add_custom_target(vt_codegen
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/scripts/generate_source.py"
            "${VULKAN_HEADERS_INSTALL_DIR}/${CMAKE_INSTALL_DATADIR}/vulkan/registry"
            --incremental --generated-version ${VulkanHeaders_VERSION}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/layersvt/generated
    )

    file(GLOB VT_GENERATED_FILES "${CMAKE_SOURCE_DIR}/layersvt/generated/*.cpp" "${CMAKE_SOURCE_DIR}/layersvt/generated/*.h")
    add_custom_command(OUTPUT ${VT_GENERATED_FILES}
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/scripts/generate_source.py"
            "${VULKAN_HEADERS_INSTALL_DIR}/${CMAKE_INSTALL_DATADIR}/vulkan/registry"
            --incremental --generated-version ${VulkanHeaders_VERSION}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/layersvt/generated
        DEPENDS ${CMAKE_SOURCE_DIR}/scripts/generators/api_dump_generator.py ${VULKAN_HEADERS_INSTALL_DIR}/${CMAKE_INSTALL_DATADIR}/vulkan/registry/vk.xml
    )

    add_custom_target(vt_codegen_as_needed DEPENDS ${VT_GENERATED_FILES})
endif()

if (MSVC)
    # Not with add_compile_options(): CMake only looks for /Zi in these flags to decide whether the debug info file must be
    # copied when a target reuses the precompiled header of another target.
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " /Zi")
    add_link_options("$<$<CONFIG:Release>:/DEBUG:FULL>")
endif()

option(BUILD_APIDUMP "Build api_dump layer" ON)
option(BUILD_MONITOR "Build monitor layer" ON)
option(BUILD_SCREENSHOT "Build screenshot layer" ON)

if (CMAKE_SYSTEM_NAME MATCHES "Windows|Linux|BSD|Darwin")
    option(BUILD_LAYERMGR "Build Vulkan Configurator" ON)
else()
    message(DEBUG "VkConfig only supported on desktop platforms")
    set(BUILD_LAYERMGR OFF)
endif()

if(BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(BUILD_APIDUMP OR BUILD_MONITOR OR BUILD_SCREENSHOT)
    add_subdirectory(layersvt)
endif()

if(BUILD_LAYERMGR)
    # Provided when building SDK to get the Vulkan SDK version for the Vulkan Configurator
    # Useful metadata to have for the Vulkan Configurator build
    set(SDK_VERSION "" CACHE STRING "Vulkan SDK version")

    if(NOT Qt6_FOUND)
        message("WARNING: Vulkan Configurator will be excluded from the build because Qt6 was not found. Please add Qt6 into the PATH environment variable")
    else()
        if(Qt6_VERSION VERSION_LESS 6.9)
            message("WARNING: Qt 6.9 or newer is required to build Vulkan Configurator but the found version was Qt " ${Qt6_VERSION})
        endif()

        message(STATUS "INFO: Building Vulkan Configurator")

        if (WIN32)
            # Minimize what Windows.h leaks
            add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)

            # If the Qt we are linking against was built as a static library then we need to ensure everything uses the static CRT.
            if (QT_TARGET_TYPE STREQUAL STATIC_LIBRARY AND NOT STATIC_LINK_MSVC_RUNTIME_LIBRARY)
                set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
                message(STATUS "INFO: Using a static Qt, linking vkconfig against static MSVC CRT. ")
            endif()
        endif()

        add_subdirectory(vkconfig_core)
        add_subdirectory(vkconfig_cmd)
        add_subdirectory(vkconfig_gui)


    endif()
endif()
