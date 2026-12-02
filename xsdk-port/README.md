# xsdk Minecraft 360 port

LCE Sandbox is a playable offline prototype for the Xbox 360 xsdk port. It generates a 64 by 64 block area using the TU18 random generator, noise, and compressed chunk storage. The first-person view, controls, and original procedural colors use a low-resolution software renderer. The nearby farmer uses the same trade catalog and five-rank XP rules as the port's villager code, with a starter inventory for trying the trades.

The sandbox starts a fresh world and inventory each launch. Full Minecraft gameplay, complete villager AI, and world saves are still in development.

## Play on Xbox 360

Extract the release ZIP into its own folder on a homebrew-enabled Xbox 360. Launch `default.xex` from Aurora's File Manager.

- Use the left stick to walk, the right stick to look, and A to jump. B returns you to the starting position.
- Use RT to break a block and LT to place one. Use the D-pad left and right or LB and RB to choose a block.
- Press X near the farmer to trade. In the trade panel, choose an offer with the D-pad or bumpers, press A to trade, and press B to close.
- Press Start to run the port checks and see the first failing step in each group. Press Start again to return to the sandbox.
- Press Back to return to the dashboard.

The Xbox display uses xsdk's native presenter. If that display interface is unavailable, the kernel swap path can show the game in Xenia. In Xenia Canary, use controller emulation with `--hid=keyboard --keyboard_mode=1` if you are playing with a keyboard. Default mappings include WASD to walk, arrow keys to look, Q to place, E to break, L to open trading, and X to open the checks.

## Port checks

The in-game report covers direction tables, block-coordinate math, villager trade progression, the original game tick timer, file streams, and Minecraft's NBT reader and writer. A failed check remains visible in its report while the sandbox can still launch. xsdk writes `default.log` beside the XEX on a writable game volume or to its logging fallback.

`XSDK_PORT` enables the clock and file adapters. `System::nanoTime()` uses a monotonic clock, and the wall clock preserves the Xbox 360 save timestamp epoch. `compat/FileHandle.cpp` backs `FileInputStream` and `FileOutputStream` with xsdk's POSIX filesystem. Paths use the legacy ASCII encoding and accept both slash styles on Xbox 360. Output starts at byte zero and preserves the rest of an existing file. Reads return `-1` at EOF. The stream's `error()` reports the first I/O error. The check creates and removes a scratch file in the game's launch directory or the Xbox cache. Directory management, save containers, and the full rendering, audio, and UI stacks still need ports.

The NBT checks exercise a fixed TU18-format villager record, big-endian numeric fields, modified UTF-8, and a file round trip using `NbtIo`. `Villager.cpp` and the diagnostic use the same code to save and load trade XP and unlocked ranks. The xsdk reader rejects malformed input and limits the size and depth of each decoded tree. Decoded and copied array payloads live as long as their tags. The original XDK build keeps its existing array ownership. The legacy `readCompressed` and `writeCompressed` entry points read and write raw NBT within this layer.

The terrain checks compare the original seeded random number generator, Perlin terrain noise, and simplex climate noise against TU18 reference values. The diagnostic and `FlatLevelSource.cpp` share the superflat block generator, and the diagnostic round-trips all 32,768 blocks through the legacy `Blocks` NBT field. Full biome selection, structures, caves, lighting, and gameplay need the remaining world and client code.

The chunk check uses `CompressedTileStorage`, the original block storage class called by `LevelChunk`. xsdk uses the Xbox kernel physical allocator with a lock for each chunk. The record keeps its big-endian length, little-endian indices, and 0/1/2/4/8-bit palettes. The reader validates the length and payload ranges before replacing a chunk. The checks cover all palette widths, edits and deep copies, high workstation tile IDs, and the full superflat chunk, whose serialized record is 1,348 bytes. The full save container and sparse metadata and lighting storage still need porting.

## Test on the host

Use CMake 3.25 or newer and a C++17-capable compiler. The shared legacy sources build in C++14 mode to avoid a conflict between the global `byte` typedef and `std::byte`. The host test runs the same checks as the Xbox 360 executable.

```sh
cmake -S xsdk-port -B build-world-probe -DCMAKE_BUILD_TYPE=Release
cmake --build build-world-probe
ctest --test-dir build-world-probe --output-on-failure
```

## Build for Xbox 360

Use the xsdk revision pinned in the GitHub Actions workflow. Build its PowerPC cross-compiler following the SDK’s setup instructions, then build `build/libxsdk.a` in the SDK checkout. In the commands below, `xsdk_dir` is that checkout and `xsdk_gcc` is the toolchain installation prefix.

```sh
make -C "$xsdk_dir" build/libxsdk.a TOOLCHAIN="$xsdk_gcc/bin/powerpc-xsdk-elf-"
cmake -S xsdk-port -B build-xsdk-port -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$xsdk_dir/cmake/xsdk.cmake" \
  -DXSDK_TOOLCHAIN="$xsdk_gcc" -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-xsdk-port
```

The console executable is `build-xsdk-port/minecraft360_port.xex`. Name it `default.xex` when copying it into an Aurora launch folder.
