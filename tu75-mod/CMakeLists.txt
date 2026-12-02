cmake_minimum_required(VERSION 3.20)
project(tu75_villager_mod C)

if(NOT XSDK)
    message(FATAL_ERROR "Configure with the xsdk CMake toolchain")
endif()

add_library(tu75_villager_mod OBJECT plugin.c)
target_compile_features(tu75_villager_mod PRIVATE c_std_17)
target_compile_options(tu75_villager_mod PRIVATE -Wall -Wextra -Werror)
xsdk_add_plugin(tu75_villager_mod BASE 0x91680000)
