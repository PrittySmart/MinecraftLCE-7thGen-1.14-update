cmake_minimum_required(VERSION 3.20)
project(tu75_villager_mod C)

if(NOT XSDK)
    message(FATAL_ERROR "Configure with the xsdk CMake toolchain")
endif()

# Fixed-base system DLLs must fit between hud.xex and ximecore.xex on kernel 17559.
set(TU75_WORKSTATION_BASE 0x91540000)
set(TU75_EDITOR_BASE 0x91550000)
set(TU75_XENIA_PLUGIN_BASE 0x91560000)

add_library(tu75_villager_mod OBJECT plugin.c)
target_compile_features(tu75_villager_mod PRIVATE c_std_17)
target_compile_options(tu75_villager_mod PRIVATE -Wall -Wextra -Werror)
xsdk_add_plugin(tu75_villager_mod BASE ${TU75_XENIA_PLUGIN_BASE})

add_executable(EnableTU75Villagers rgh/launcher.c)
target_compile_features(EnableTU75Villagers PRIVATE c_std_17)
target_compile_options(EnableTU75Villagers PRIVATE -Wall -Wextra -Werror)
xsdk_add_xex(EnableTU75Villagers TITLE_ID 0x58565475 NAME "TU75 Villager Mod Loader" VERSION 0.5.0.0)

set(TU75_RGH_SOURCES rgh/plugin.c rgh/native.c rgh/villager.c rgh/workstations.c)
add_library(tu75_villagers_rgh OBJECT ${TU75_RGH_SOURCES})
target_compile_features(tu75_villagers_rgh PRIVATE c_std_17)
target_compile_options(tu75_villagers_rgh PRIVATE -Wall -Wextra -Werror)
xsdk_add_plugin(tu75_villagers_rgh BASE ${TU75_WORKSTATION_BASE})

set(TU75_EDITOR_SOURCES rgh/plugin.c rgh/native.c rgh/editor.c rgh/editor_config.c rgh/editor_ui.c rgh/editor_menu.c)
add_library(tu75_villager_editor OBJECT ${TU75_EDITOR_SOURCES})
target_compile_features(tu75_villager_editor PRIVATE c_std_17)
target_compile_options(tu75_villager_editor PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(tu75_villager_editor PRIVATE TU75_EDITOR_PLUGIN)
xsdk_add_plugin(tu75_villager_editor BASE ${TU75_EDITOR_BASE})

option(TU75_XENIA_ATTACH_TEST "Build a synchronous loader for emulator testing" OFF)
if(TU75_XENIA_ATTACH_TEST)
    add_library(tu75_attach_test OBJECT ${TU75_RGH_SOURCES})
    target_compile_features(tu75_attach_test PRIVATE c_std_17)
    target_compile_options(tu75_attach_test PRIVATE -Wall -Wextra -Werror)
    target_compile_definitions(tu75_attach_test PRIVATE TU75_TEST_ATTACH)
    xsdk_add_plugin(tu75_attach_test BASE ${TU75_WORKSTATION_BASE})

    add_library(tu75_editor_attach_test OBJECT ${TU75_EDITOR_SOURCES})
    target_compile_features(tu75_editor_attach_test PRIVATE c_std_17)
    target_compile_options(tu75_editor_attach_test PRIVATE -Wall -Wextra -Werror)
    target_compile_definitions(tu75_editor_attach_test PRIVATE TU75_TEST_ATTACH TU75_EDITOR_PLUGIN)
    xsdk_add_plugin(tu75_editor_attach_test BASE ${TU75_EDITOR_BASE})
endif()
