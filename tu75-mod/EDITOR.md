# TU75 Villager Editor for Xbox 360 RGH

This separate XBGuard module edits a selected villager's profession and trade offers in the original XBLA game with TU75 active. It works alongside the TU75 workstation module and uses the standard TU75 villager save fields.

The v0.4.1 editor loads at `0x91550000`, below `ximecore.xex` on kernel 17559. Reboot before replacing the previous editor XEX.

1. Extract the editor ZIP and load `tu75_villager_editor.xex` through XBGuard's Module Explorer.
2. Copy `TU75VillagerEditor.example.txt` to `Hdd1:\TU75VillagerEditor.txt`. Edit that text file to set the profession and offers you want.
3. In your offline world, hold a **golden hoe** and use it on an adult villager. Then switch to an empty hand and interact again to view the trade list. Use the game's normal save command to keep the changes.

The module rereads the preset on each interaction with the hoe. Keep the file only while you want the editor active. The edit applies to the targeted villager and replaces their full offer list when the preset includes trade rows. Close any open trade with that villager before applying an edit. Keep the module loaded during play and reboot to remove or replace it.

## Preset format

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

Check `TU75VillagerEditor.log`, usually beside the dashboard executable when loaded through XBGuard. `Installed TU75 villager editor hook.` confirms attachment and `Applied villager edit.` confirms an edit. The hook was tested for attachment in Xenia. In-world testing and saving on physical RGH hardware are pending.
