# Minecraft LCE for Xbox 360, PS3 and PSVita

## About

This is the original and (almost) untouched leaked source code of Minecraft Legacy Console Edition.
The goal of this repository is to keep it able to build for the 7th Generation Consoles (Xbox 360, PS3 and PSVita).

Feel free to open a pull request to fix any issue in the source code. However, I won't accept any that adds new
features or that breaks Xbox 360 / PS3 / PSVita builds.

## Building for the 7th Generation

### Requirements

1. Visual Studio 2010 Professional
2. DirectX 9c SDK
3. SDK of Xbox 360 / PS3 / PSVita

### Build

1. Open `MinecraftConsoles.sln` on VS2010.
2. Set configuration to `Release`.
3. Set platform to the one you wish to build it for (Xbox 360, PS3 or PSVita).
4. On the top bar, select `Build -> Build Solution`.

For a command-line Xbox 360 build on Windows, run `Minecraft.Client\Xbox\ReleaseBuild\ReleaseAutobuild.cmd`. The script builds `Release | Xbox 360` using the Visual Studio 2010 and Xbox 360 XDK toolchain. It expects the development XEX at `Minecraft.Client\bin\Xbox 360\Release\Minecraft.Client.xex`.

### Experimental workstation blocks

The workstation prototype is off by default. To build the development XEX with it enabled on Xbox 360, run this command from the repository root.

```bat
Minecraft.Client\Xbox\ReleaseBuild\ReleaseAutobuild.cmd true
```

The eleven placeholder blocks appear under Decorations in Creative mode. Use a copy of a TU18 world with this prototype. The first save from an enabled build records its workstation block and item IDs in `data/lce114_registry.map`. This checkout checks that map before opening the world. Patched feature-off builds and patched builds with a different mapping refuse the save. The check also refuses older experimental saves that contain POI data without an ID map.

IDs 244–254 are provisional. Keep the enabled build and a backup for any worlds saved with it. Retail title updates do not read the map, and older experimental worlds without saved POI data may be indistinguishable from stock worlds. Moving a world to a title update that uses the same IDs for different blocks or items requires a migration.

With the flag enabled, villages form around complete beds discovered near players and villagers. Bed and workstation positions are stored separately from door villages, under `lce114_poi_<dimension>`. Breeding requires a free bed beyond the present villager population.

Villagers claim nearby stations and beds. The prototype stations use the existing five profession families. Villagers restock during two daily work windows after reaching their station, gather near the village center in the afternoon, and use their claimed bed at night. The enabled build uses a separate login protocol version. Use the same enabled build on every console for multiplayer testing.

Successful trades award villager XP and advance five ranks from Novice to Master. The trading menu shows rank and progress above the offer description. Newly unlocked offers appear when you reopen the menu. Older villagers keep their saved offers and start at Novice with zero XP.

### Build and stage a TU18 update

On Windows with Python 3, Visual Studio 2010, and the Xbox 360 XDK installed, pass the clean base executable for your installed copy. The supplied XLAST project targets base version `1.0.0010.0` of title `584111F7`.

```bat
"Minecraft.Client\Xbox\Title Update\TUAutobuild.cmd" true "C:\path\to\clean\default.xex"
```

The script rebuilds `ContentPackage | Xbox 360` with Village & Pillage enabled and stages the XLAST inputs in a fresh directory under `build\xbox360-title-updates`. The Xbox 360 update packager uses that directory to produce the TU package that Aurora can load.

## Building for PC and 8th Generation

> [!CAUTION]
> Building for Xbox One, PS4 was **NOT** tested!</br>
> Compiling to 32-bit Windows is **NOT** working!

### Requirements
1. Visual Studio 2012 Professional (or Ultimate)
2. Windows 10 SDK
3. (Consoles ONLY) SDK of Xbox One / PS4

### Build

1. Open `MinecraftPC.sln` on VS2012.
2. Set configuration to `Release`.
3. Set platform to the one you wish to build it for (x86, x64, Durango, Orbis).
4. On the top bar, select `Build -> Build Solution`.
