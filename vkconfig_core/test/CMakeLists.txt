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

set(CMAKE_AUTORCC ON)

if (NOT DEFINED CMAKE_INSTALL_BINDIR)
    include(GNUInstallDirs)
endif()

# All the tests are built into a single executable. Linking against static Qt with debug info is expensive, so it is
# done once rather than once per test file.
set(TESTS_EXECUTABLE vkconfig_tests)

file(GLOB FILES_LAYER_JSON ./layers/*.json)
file(GLOB FILES_JSON ./*.json)
file(GLOB FILES_TEXT ./*.txt)
source_group("Test Files" FILES ${FILES_JSON} ${FILES_TEXT} ${FILES_LAYER_JSON})

# test_main.cpp isolates each test from the user system and from the other tests
add_executable(${TESTS_EXECUTABLE} test_main.cpp ${FILES_JSON} ${FILES_TEXT} resources.qrc)
set_target_properties(${TESTS_EXECUTABLE} PROPERTIES FOLDER "vkconfig/tests")
if(Qt6_FOUND)
  target_link_libraries(${TESTS_EXECUTABLE} vkconfig-core Vulkan::LayerSettings GTest::gtest Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)
endif()

if (RUN_ON_CI)
    target_compile_definitions(${TESTS_EXECUTABLE} PRIVATE RUN_ON_CI)
endif()

# Each test file runs as its own ctest test by filtering on the gtest suites the file defines.
function(vkConfigTest NAME)
    set(TEST_FILE ${CMAKE_CURRENT_SOURCE_DIR}/${NAME}.cpp)
    set(TEST_NAME vkconfig_${NAME})

    target_sources(${TESTS_EXECUTABLE} PRIVATE ${TEST_FILE})

    # Re-run CMake when a test file changes, so that a new suite is never left out of the filter
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${TEST_FILE})

    file(STRINGS ${TEST_FILE} TEST_LINES REGEX "^TEST(_F|_P)?\\(")
    set(TEST_SUITES)
    foreach(TEST_LINE ${TEST_LINES})
        string(REGEX REPLACE "^TEST(_F|_P)?\\( *([A-Za-z0-9_]+).*" "\\2.*" TEST_SUITE "${TEST_LINE}")
        list(APPEND TEST_SUITES ${TEST_SUITE})
    endforeach()

    # An empty --gtest_filter would run every test, so a file without any test filters on its own name instead
    if(NOT TEST_SUITES)
        set(TEST_SUITES ${NAME}.*)
    endif()

    list(REMOVE_DUPLICATES TEST_SUITES)
    list(JOIN TEST_SUITES ":" TEST_FILTER)

    add_test(NAME ${TEST_NAME} COMMAND ${TESTS_EXECUTABLE} --gtest_filter=${TEST_FILTER})
endfunction()

vkConfigTest(test_date)
vkConfigTest(test_util)
vkConfigTest(test_version)
vkConfigTest(test_command_line)
vkConfigTest(test_generate_settings)
vkConfigTest(test_json)
vkConfigTest(test_layer)
vkConfigTest(test_layer_manager)
vkConfigTest(test_layer_preset)
vkConfigTest(test_setting)
vkConfigTest(test_setting_type_bool)
vkConfigTest(test_setting_type_bool_numeric)
vkConfigTest(test_setting_type_enum)
vkConfigTest(test_setting_type_file_load)
vkConfigTest(test_setting_type_file_save)
vkConfigTest(test_setting_type_folder_save)
vkConfigTest(test_setting_type_flags)
vkConfigTest(test_setting_type_float)
vkConfigTest(test_setting_type_frames)
vkConfigTest(test_setting_type_group)
vkConfigTest(test_setting_type_int)
vkConfigTest(test_setting_type_list)
vkConfigTest(test_setting_type_string)
vkConfigTest(test_header)
vkConfigTest(test_bitfield)
vkConfigTest(test_parameter)
vkConfigTest(test_path)
vkConfigTest(test_configuration)
vkConfigTest(test_configuration_built_in)
vkConfigTest(test_configuration_manager)
vkConfigTest(test_configurator)
vkConfigTest(test_executable)
vkConfigTest(test_executable_manager)
vkConfigTest(test_override)
vkConfigTest(test_application_singleton)
vkConfigTest(test_type_hide_message)
vkConfigTest(test_type_layer_control)
vkConfigTest(test_type_layer_type)
vkConfigTest(test_type_log)
vkConfigTest(test_type_platform)
vkConfigTest(test_type_status)
vkConfigTest(test_type_tab)
vkConfigTest(test_ui)
vkConfigTest(test_vulkan)



