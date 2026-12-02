# Villager mod for Minecraft Xbox 360 TU75

This mod targets the original XBLA title `584111F7`, media `7CD33B56`, with TU75 active. The update reports XEX version `0.0.80.1`. Xenia Canary identifies the updated executable by module hash `BDE547F889706D91`.

The first patch changes the default stock of newly created merchant offers from 7 to 16. It changes one instruction in the default recipe initializer. Offers with an explicit limit continue to use that limit. Existing saved offers retain their saved stock. The mod uses the stock item IDs and save format.

## Xenia Canary

1. Install your complete copy of the Xbox 360 game and its matching TU75 in Xenia. Enable title updates.
2. Copy the `.patch.toml` file into the `patches` folder under Xenia's storage root. Enable `apply_patches`, then restart the game.
3. Look for `TU75 Villagers - 16 uses for new default offers` in the Xenia log. Restart with `is_enabled = false` or remove the patch file to restore the stock default. Any offers saved while the patch was enabled can retain their saved limit.

The ZIP contains the patch and these instructions. It requires an existing game installation. Xenia loaded the original TU75 executable and the expected instruction changed from `39600007` to `39600010`. The adjacent instructions matched the stock image. The game reached its startup screens in a separate run with the patch enabled and the missing base resources staged locally. In-game trading and loading a mod through Aurora on original hardware still need verification. Workstations, employment, and XP levels are still pending.

## Loader development

`plugin.c` is a read-only DLL entry check for a future console loader. It verifies the running title, media and version via Xam. It is independent of the Xenia patch. The Linux Xenia Canary plugin loader used in development logged a successful attachment and then aborted. Use the `.patch.toml` route for this release.

To cross-build the check, use xsdk commit `9e6de98f6b5d737bce0fecd2864edae94bdd2637`. Build the SDK runtime and `build/libxsdk_plugin.a`, then configure from the repository root.

```sh
cmake -S tu75-mod -B build-tu75-mod -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$XSDK_ROOT/cmake/xsdk.cmake" \
  -DXSDK_TOOLCHAIN="$XSDK_TOOLCHAIN" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-tu75-mod
```
