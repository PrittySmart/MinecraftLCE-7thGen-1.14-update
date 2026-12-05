# TU75 Villager Editor for Xbox 360 RGH

This separate XBGuard module edits a selected villager's profession and trade offers in the original XBLA game with TU75 active. It works alongside the TU75 workstation module and uses the standard TU75 villager save fields.

The standalone editor loads at `0x91550000`, below `ximecore.xex` on kernel 17559. The combined build includes the editor and workstations in one module at `0x91540000`. Reboot before replacing an editor from v0.6.2 or earlier.

1. Extract the editor ZIP and load `tu75_villager_editor.xex` through XBGuard's Module Explorer.
2. In your offline world, crouch with an empty hand and press **LT** on an adult villager. You can also hold a **golden hoe** and press **LT**. The editor supports nitwits as well as villagers with trades. Use **Previous** and **Next** to move between rows. The edit button shows the action for the selected row. Press **B** to close the editor and discard the draft.
3. Select the **Mob Spawner x1 → Mob Spawner x1** row and choose **Add trade**. The spawner row is a placeholder inside the editor. Type `-` on an existing row to remove it.
4. Choose **Finish** and **Save draft**, then repeat the editor interaction on the same villager to apply it. Stand up and interact with an empty hand to view the offers. Save your world to keep the edits.

The Xbox keyboard accepts numeric TU75 item IDs, counts, and data values. Each row can contain up to two costs and one result. The selected villager's original item data and stock are retained for rows you leave alone. The list supports up to 12 offers. Close any open trade before using the editor.

To unload, close the editor and keyboard, save and exit Minecraft, then run `UnloadTU75Villagers.xex` in Aurora. Wait for the unload confirmation before replacing the module.

## Preset format

To use a preset, copy `TU75VillagerEditor.example.txt` to `Hdd1:\TU75VillagerEditor.txt`, edit it, and select **Use preset** under **Finish**. Repeat the editor interaction on the selected villager to apply it. A preset containing trade rows replaces the full offer list.

Write one command per line. Lines beginning with `#` are comments. The example makes a librarian sell three bread for one emerald.

```text
profession 1 1
trade 388 1 0   0 0 0   297 3 0   16
```

The numbers on each `trade` row are the **first cost**, **second cost**, **result**, and **maximum uses**. Write each item as numeric TU75 item ID, count, and data value. Use `0 0 0` for an empty second cost. You can enter up to 12 trade rows. Start with data value `0` for items without variants.

| Profession | Career numbers |
| --- | --- |
| 0 | 1 Farmer, 2 Fisherman, 3 Shepherd, 4 Fletcher |
| 1 | 1 Librarian, 2 Cartographer |
| 2 | 1 Cleric |
| 3 | 1 Armorer, 2 Weaponsmith, 3 Toolsmith |
| 4 | 1 Butcher, 2 Leatherworker |
| 5 | 0 Nitwit |

Use `profession 5 0` alone to make the villager a nitwit and clear their offers. Use `profession 0 0` alone to generate the stock offers for a randomly selected career in profession group 0. The same format applies to groups 1–4. With custom trade rows, use a specific career or enter career 0 to select the first career in the group. Omit the profession line to keep the villager's current profession while replacing their offers.

Check `Hdd1:\TU75VillagerEditor.log` for the standalone editor or `Hdd1:\TU75Villagers.log` for the combined module. Look for `Installed TU75 villager editor hook.` after launch, `The native editor frame callback is running.` once Minecraft starts drawing, and `Opened the Minecraft villager editor menu.` after interacting with a villager. If installation fails, the preceding message identifies which check failed. In-world testing and saving on physical RGH hardware are pending.
