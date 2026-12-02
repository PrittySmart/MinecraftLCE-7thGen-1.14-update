cmake_minimum_required(VERSION 3.25)
project(minecraft360_port C CXX)

add_library(minecraft_world_probe STATIC
    world_probe.cpp
    platform_probe.cpp
    nbt_probe.cpp
    terrain_probe.cpp
    chunk_storage_probe.cpp
    play/Sandbox.cpp
    play/GameFrame.cpp
    play/Trader.cpp
    compat/FileHandle.cpp
    ../Minecraft.Client/Timer.cpp
    ../Minecraft.World/Facing.cpp
    ../Minecraft.World/Direction.cpp
    ../Minecraft.World/Pos.cpp
    ../Minecraft.World/Random.cpp
    ../Minecraft.World/Mth.cpp
    ../Minecraft.World/ImprovedNoise.cpp
    ../Minecraft.World/PerlinNoise.cpp
    ../Minecraft.World/SimplexNoise.cpp
    ../Minecraft.World/PerlinSimplexNoise.cpp
    ../Minecraft.World/FlatChunk.cpp
    ../Minecraft.World/CompressedTileStorage.cpp
    ../Minecraft.World/File.cpp
    ../Minecraft.World/FileInputStream.cpp
    ../Minecraft.World/FileOutputStream.cpp
    ../Minecraft.World/BufferedOutputStream.cpp
    ../Minecraft.World/ByteArrayInputStream.cpp
    ../Minecraft.World/ByteArrayOutputStream.cpp
    ../Minecraft.World/DataInputStream.cpp
    ../Minecraft.World/DataOutputStream.cpp
    ../Minecraft.World/NbtIo.cpp
    ../Minecraft.World/Tag.cpp
    ../Minecraft.World/system.cpp
    ../Minecraft.World/Villager114/TradeProgressCore.cpp
    ../Minecraft.World/Villager114/TradeProgressSave.cpp
)

# The legacy headers use a global byte typedef and unqualified std names.
set_target_properties(minecraft_world_probe PROPERTIES CXX_STANDARD 14 CXX_STANDARD_REQUIRED YES)
target_compile_definitions(minecraft_world_probe PRIVATE XSDK_PORT=1 ENABLE_VILLAGE_PILLAGE=1)
target_include_directories(minecraft_world_probe PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../Minecraft.World
    ${CMAKE_CURRENT_SOURCE_DIR}/../Minecraft.Client
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(minecraft_world_probe PRIVATE -Wall -Wextra -Werror)
endif()

if(XSDK)
    add_executable(minecraft360_port main.cpp compat/Presenter.cpp compat/KernelSwap.c)
    target_compile_features(minecraft360_port PRIVATE cxx_std_17)
    target_include_directories(minecraft360_port PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${XSDK_ROOT}/src)
    target_link_libraries(minecraft360_port PRIVATE minecraft_world_probe)
    target_compile_options(minecraft_world_probe PRIVATE -ffunction-sections -fdata-sections)
    target_compile_options(minecraft360_port PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)
    target_link_options(minecraft360_port PRIVATE -Wl,--gc-sections)
    xsdk_add_xex(minecraft360_port NAME "LCE Sandbox" VERSION "0.6.0.0")
else()
    enable_testing()
    add_executable(minecraft_world_probe_test world_probe_test.cpp play/SandboxProbe.cpp)
    target_link_libraries(minecraft_world_probe_test PRIVATE minecraft_world_probe)
    add_test(NAME minecraft_world_probe COMMAND minecraft_world_probe_test)
endif()
