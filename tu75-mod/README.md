# Villager mod for Minecraft Xbox 360 TU75

This mod targets the original XBLA title `584111F7`, media `7CD33B56`, with TU75 active. The update reports XEX version `0.0.80.1`. Xenia Canary identifies the updated executable by module hash `BDE547F889706D91`.

Villager spawn eggs produce nitwits. Untraded adults also become nitwits when they have no supported workstation within four blocks. Nitwits do not open the trading menu. Place or remove a workstation and wait about six seconds for an idle villager's job to update. The closest eligible block selects the stock TU75 career. Completing a trade or assigning a career through the editor locks the profession. This build uses the stock block IDs and villager save fields.

| Villager career | Workstation in TU75 |
| --- | --- |
| Farmer | Hay bale |
| Fisherman | Chest |
| Shepherd | Note block |
| Fletcher | Tripwire hook |
| Librarian | Bookshelf |
| Cartographer | Crafting table |
| Cleric | Brewing stand |
| Armorer | Furnace, lit or unlit |
| Weaponsmith | Anvil |
| Toolsmith | Iron block |
| Butcher | Coal block |
| Leatherworker | Cauldron |

The mason needs a new trade table. Villager bed claiming, work schedules, and trade XP are outside this build. Cartographers use the crafting table pending a separate appearance plugin.

New merchant offers that use the default stock have 16 uses. Offers with an explicit limit use that limit.

## Xbox 360 RGH

Use an RGH console and your installed XBLA Minecraft with TU75 active. The bundle includes a launcher and a native module. The included launcher uses DashLaunch. You can also load the module through XBGuard.

1. Extract the RGH ZIP to its own folder on the console. Keep `EnableTU75Villagers.xex` and `tu75_villagers_rgh.xex` together.
2. Load `tu75_villagers_rgh.xex` in XBGuard's Module Explorer, or open `EnableTU75Villagers.xex` from Aurora's File Manager. When the launcher says **Armed**, close the message. Start Minecraft normally with TU75 enabled.
3. Check `Usb1:\TU75Villagers-v0.9.5.log` for `Installed expanded TU75 village generation.` If you use the included launcher, its own log is next to `EnableTU75Villagers.xex`.

The module checks the running title ID, media ID, TU version, image layout and original instructions before applying the hooks. A world saved after generating patched careers and offers keeps those stock career and offer records.

The module targets kernel 17559. The hooks were verified to attach in Xenia against the original TU75 executable. In-world testing on RGH hardware is pending.

## Updated village generation

Village centers generate with an open, paved well courtyard. Cottages and huts get pitched roofs, timber corners, furnished interiors, and beds. L-shaped longhouses get raised roof trim and a timber entrance around their original door. The expanded building set includes librarian and cartographer libraries, shepherd longhouses, butcher pens, smithies, and cleric chapels. The generator also adds hay bales and lights to single and double farms and rebuilds the base and cap of roadside lights.

Load the mod before creating a world with **Generate Structures** enabled. A Creative Superflat world makes it easy to find and inspect a village. TU75 chooses village locations, connects roads, and selects the building footprints. Its village palette adjusts compatible blocks by biome. The changes run when a village's chunks are first populated. Abandoned villages use their stock generation.

## Feed villagers to breed

Keep two adult villagers close together. Hold bread, carrots, potatoes, or beetroot in your main hand and press **LT** on each adult. Hearts show that the villager is ready to breed. Survival uses three bread or twelve of one crop per adult. Creative feeding keeps the held items. Food interactions skip trading, even when a villager is too young or the stack is too small. Use an empty hand to trade.

Fed villagers can court and breed without beds or a village. TU75 handles their courtship, baby spawning, and cooldown. The log records `Installed TU75 food check before the trading menu.` and `Installed TU75 bed-free villager breeding.` when both hooks are ready. It also records when a villager accepts food.

The optional developer build flag `TU75_USB_VILLAGE_PROBE=ON` enables the executable capture from v0.8.9 on the RGH module.

## Villager editor

The optional `tu75_villager_editor.xex` is in a separate ZIP on the draft release. It can run on its own or alongside this module. Players in Creative can use the editor to pick trade items from their hotbar and inventory. The ZIP includes instructions and a sample preset.

The combined ZIP has both features in `tu75_villagers_combined.xex`. To use it, reboot, then load that XEX through XBGuard as your sole villager module. The combined module writes workstation, feeding, and editor messages to `Usb1:\TU75Villagers-v0.9.5.log`.

## Safe unload from Aurora

Close the editor, save and leave your world, then exit Minecraft to Aurora. Run `UnloadTU75Villagers.xex` from Aurora's File Manager. Wait for the utility to report that the modules are unloaded. You can then load a new build through XBGuard.

This utility unloads v0.7.0 and newer builds once Minecraft has exited. XBGuard's force-unload command can crash a running game when it frees a callback. Reboot to clear older builds.

## Xenia Canary

1. Install your complete copy of the Xbox 360 game and its matching TU75 in Xenia. Enable title updates.
2. Copy the `.patch.toml` file into the `patches` folder under Xenia's storage root. Enable `apply_patches`, then restart the game.
3. Look for `TU75 Villagers - 16 uses for new default offers` in the Xenia log. Restart with `is_enabled = false` or remove the patch file to restore the stock default. Any offers saved while the patch was enabled can retain their saved limit.

The Xenia ZIP contains the default-offer patch and these instructions. Xenia loaded the original TU75 executable and verified the expected instruction change from `39600007` to `39600010`. Workstation assignment is in the RGH module.

## Loader development

`rgh/launcher.c` is the Aurora entry point. `rgh/plugin.c` applies the session patch, `rgh/villager.c` holds the TU75 native addresses and hook, and `rgh/workstations.c` selects the nearby block. `TU75_XENIA_ATTACH_TEST=ON` builds a synchronous test entry point for attachment without DashLaunch. The Linux Xenia Canary plugin loader used in development can abort after attachment. For Xenia gameplay with increased default offer stock, install the `.patch.toml` file.

To cross-build the RGH bundle, use xsdk commit `9e6de98f6b5d737bce0fecd2864edae94bdd2637`. Build `build/libxsdk.a` and `build/libxsdk_plugin.a`, then configure from the repository root.

```sh
cmake -S tu75-mod -B build-tu75-mod -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$XSDK_ROOT/cmake/xsdk.cmake" \
  -DXSDK_TOOLCHAIN="$XSDK_TOOLCHAIN" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-tu75-mod
```
