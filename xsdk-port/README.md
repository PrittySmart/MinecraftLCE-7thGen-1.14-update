# xsdk Minecraft 360 port

This target is the first hosted-buildable port target for the repository.

It intentionally starts with real, platform-neutral Minecraft.World source:
- `Facing.cpp`
- `Direction.cpp`

The target defines `XSDK_PORT`, which selects a minimal compatibility branch in
`Minecraft.World/stdafx.h` instead of pulling in the Microsoft Xbox 360 XDK.

On console:
- xsdk/vulkan4xenon splash appears first
- green screen = imported Minecraft.World probe passed
- red screen = imported Minecraft.World probe failed
- Back exits

This is an incremental port target, not the full game yet.
