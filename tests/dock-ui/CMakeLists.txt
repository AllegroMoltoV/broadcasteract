# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.24)
project(dock-ui LANGUAGES CXX)
find_package(Qt6 REQUIRED COMPONENTS Widgets)
add_executable(dock-ui ui.cpp ../../src/dock.cpp)
target_include_directories(dock-ui PRIVATE .)
target_compile_features(dock-ui PRIVATE cxx_std_17)
target_link_libraries(dock-ui PRIVATE Qt6::Widgets)

enable_testing()
add_test(NAME dock-ui COMMAND dock-ui -platform minimal)
set_tests_properties(dock-ui PROPERTIES TIMEOUT 20)
if(WIN32)
    set_tests_properties(dock-ui PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>;QT_PLUGIN_PATH=set:$<TARGET_FILE_DIR:Qt6::Core>/../plugins")
endif()
