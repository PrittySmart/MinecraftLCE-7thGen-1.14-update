cmake_minimum_required(VERSION 3.25)
project(minecraft360_port CXX)

add_executable(minecraft360_port
    main.cpp
    ../Minecraft.World/Facing.cpp
    ../Minecraft.World/Direction.cpp
)

set_target_properties(minecraft360_port PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS ON
)

target_compile_definitions(minecraft360_port PRIVATE XSDK_PORT=1)

target_include_directories(minecraft360_port PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../Minecraft.World
)

target_compile_options(minecraft360_port PRIVATE
    -Wall
    -Wextra
)

xsdk_add_xex(minecraft360_port)
