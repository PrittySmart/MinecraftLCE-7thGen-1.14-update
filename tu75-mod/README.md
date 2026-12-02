# Villager mod for Minecraft Xbox 360 TU75

This mod targets the original XBLA title `584111F7`, media `7CD33B56`, with TU75 active. The update reports XEX version `0.0.80.1`. Xenia Canary identifies the updated executable by module hash `BDE547F889706D91`.

The first patch changes the default stock of newly created merchant offers from 7 to 16. It changes one instruction in the default recipe initializer. Offers with an explicit limit continue to use that limit. Existing saved offers retain their saved stock. The mod uses the stock item IDs and save format.

## Xbox 360 RGH

Use an RGH console running DashLaunch and your installed XBLA Minecraft with TU75 active. The bundle includes a launcher and a native patch module. The launcher calls DashLaunch to keep the module loaded while you switch from Aurora to Minecraft.

1. Extract the RGH ZIP to its own folder on the console. Keep `EnableTU75Villagers.xex` and `tu75_villagers_rgh.xex` together.
2. Open `EnableTU75Villagers.xex` from Aurora's File Manager. When it says **Armed**, close the message and start Minecraft normally with TU75 enabled.
3. After Minecraft starts, check `TU75Villagers.log` in the extracted folder. A successful run reports `Applied TU75 trade patch. New default offers have 16 uses.` If the loader itself reports an error, check `EnableTU75Villagers.log`.

The module checks the running title ID, media ID, TU version, image layout and the original instructions before changing one byte. It handles the first Minecraft launch after arming. Run the launcher again for another session. Exiting Minecraft clears the applied change in memory. Rebooting also clears any pending module. A world saved after generating patched offers may keep their saved limits.

The RGH build uses an existing DashLaunch installation. You can start it on the console without a Windows PC. The build targets a module address in the system plugin range free on kernel 17559. The patch logic was verified in Xenia against the original TU75 executable. The DashLaunch session handoff and writes on physical hardware still need a console test.

## Xenia Canary

1. Install your complete copy of the Xbox 360 game and its matching TU75 in Xenia. Enable title updates.
2. Copy the `.patch.toml` file into the `patches` folder under Xenia's storage root. Enable `apply_patches`, then restart the game.
3. Look for `TU75 Villagers - 16 uses for new default offers` in the Xenia log. Restart with `is_enabled = false` or remove the patch file to restore the stock default. Any offers saved while the patch was enabled can retain their saved limit.

The Xenia ZIP contains the patch and these instructions. Xenia loaded the original TU75 executable and the expected instruction changed from `39600007` to `39600010`. The adjacent instructions matched the stock image. The game reached its main menu with the patch enabled and the missing base resources staged locally. In-game trading, workstations, employment, and XP levels are still pending.

## Loader development

`rgh/launcher.c` is the Aurora entry point and `rgh/plugin.c` applies the session patch. `TU75_XENIA_ATTACH_TEST=ON` builds a synchronous test entry point for the same patch routine without DashLaunch. The Linux Xenia Canary plugin loader used in development can abort after attachment. For Xenia gameplay, install the `.patch.toml` file.

To cross-build the RGH bundle, use xsdk commit `9e6de98f6b5d737bce0fecd2864edae94bdd2637`. Build `build/libxsdk.a` and `build/libxsdk_plugin.a`, then configure from the repository root.

```sh
cmake -S tu75-mod -B build-tu75-mod -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$XSDK_ROOT/cmake/xsdk.cmake" \
  -DXSDK_TOOLCHAIN="$XSDK_TOOLCHAIN" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-tu75-mod
```
