# TU75 Villager Editor for Xbox 360 RGH

This separate XBGuard module edits a selected villager's profession and trade offers in the original XBLA game with TU75 active. It works alongside the TU75 workstation module and uses the standard TU75 villager save fields.

The standalone editor loads at `0x91550000`, below `ximecore.xex` on kernel 17559. The combined build includes the editor and workstations in one module at `0x91540000`. Reboot before replacing an editor from v0.6.2 or earlier.

1. Load `tu75_villagers_combined.xex` from the combined ZIP or `tu75_villager_editor.xex` from the editor ZIP through XBGuard's Module Explorer.
2. In an offline world, switch your player to **Creative** and put the items you want to offer in your hotbar or main inventory. Crouch and press **LT** on an adult villager, or press **LT** while holding a golden hoe. In Survival, these gestures follow the normal villager interaction.
3. Use **Previous** and **Next** to select an offer. Choose **Edit trade**, or select the **Mob Spawner x1 → Mob Spawner x1** placeholder and choose **Add trade**. Pick the **First cost**, optional **Second cost**, and **Result** from your inventory. Select **Use item**, set the quantity, and select **Done**. **Clear cost** makes the second cost empty.
4. Open **Trade options** and select **Keep trade**. To give that offer 32,767 uses, choose **Max uses → Set to max → Done** before keeping it. You can also select **Remove trade** for an existing offer. Use **Edit profession** on the first row to choose a profession by name.
5. Choose **Finish** and **Save draft**, then repeat the editor interaction in Creative with the same player on the same villager to apply it. Keep the sampled items in their slots until you apply the draft. Stand up and interact with an empty hand to check the offers, then save your world.

The picker copies the items, including their variants, durability and saved tags. It leaves the source stacks in your inventory. The list supports up to 12 offers and keeps the stock of rows you leave alone. **B** backs out of the current menu. Pressing **B** on the main editor screen discards the draft.

For a free offer, open **First cost** and select **Make free**. This clears both costs. Choose the result and save and apply the draft as usual. Players can claim the offer in the normal trading menu with an empty inventory, including in Survival. Each claim counts toward the offer's **Max uses**.

To unload, close the editor, save and exit Minecraft, then run `UnloadTU75Villagers.xex` in Aurora. Wait for the unload confirmation before replacing the module.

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

Check `Hdd1:\TU75VillagerEditor.log` for the standalone editor or `Hdd1:\TU75Villagers.log` for the combined module. The log records when you save a draft and when your next editor interaction applies it. When normal trading opens for an edited villager, the log records how many offers the module hands to TU75.
