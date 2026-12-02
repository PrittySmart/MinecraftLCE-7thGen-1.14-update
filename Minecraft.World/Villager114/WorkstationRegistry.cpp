#include "stdafx.h"

#ifdef ENABLE_VILLAGE_PILLAGE

#include "Item.h"
#include "ItemRegistry.h"
#include "Material.h"
#include "Tile.h"
#include "Villager.h"
#include "WorkstationRegistry.h"
#include "WorkstationTile.h"

namespace
{
	struct Workstation
	{
		int id;
		const char *key;
		const wchar_t *name;
		const wchar_t *texture;
		bool wooden;
		int descriptionId;
		int profession;
	};

	// Provisional IDs for this checkout. Keep stable keys when rebasing the mapping.
	const Workstation workstations[WorkstationRegistry::Count] =
	{
		{ 244, "lce114:workstation/lectern",           L"Lectern",           L"bookshelf",       true,  IDS_TILE_BOOKSHELF, Villager::PROFESSION_LIBRARIAN },
		{ 245, "lce114:workstation/composter",         L"Composter",         L"farmland_dry",    true,  IDS_TILE_DIRT, Villager::PROFESSION_FARMER },
		{ 246, "lce114:workstation/barrel",            L"Barrel",            L"wood",            true,  IDS_TILE_OAKWOOD_PLANKS, Villager::PROFESSION_BUTCHER },
		{ 247, "lce114:workstation/blast_furnace",     L"Blast Furnace",     L"furnace_front",   false, IDS_TILE_FURNACE, Villager::PROFESSION_SMITH },
		{ 248, "lce114:workstation/smoker",            L"Smoker",            L"furnace_side",    false, IDS_TILE_FURNACE, Villager::PROFESSION_BUTCHER },
		{ 249, "lce114:workstation/cartography_table", L"Cartography Table", L"workbench_top",   true,  IDS_TILE_WORKBENCH, Villager::PROFESSION_LIBRARIAN },
		{ 250, "lce114:workstation/fletching_table",   L"Fletching Table",   L"workbench_front", true,  IDS_TILE_WORKBENCH, Villager::PROFESSION_FARMER },
		{ 251, "lce114:workstation/grindstone",        L"Grindstone",        L"stoneslab_top",   false, IDS_TILE_STONESLAB, Villager::PROFESSION_SMITH },
		{ 252, "lce114:workstation/loom",              L"Loom",              L"cloth_0",         true,  IDS_TILE_CLOTH, Villager::PROFESSION_BUTCHER },
		{ 253, "lce114:workstation/smithing_table",    L"Smithing Table",    L"anvil_base",      false, IDS_TILE_ANVIL, Villager::PROFESSION_SMITH },
		{ 254, "lce114:workstation/stonecutter",       L"Stonecutter",       L"stonebrick",      false, IDS_TILE_STONE_BRICK, Villager::PROFESSION_SMITH }
	};

	bool registered = false;
}

void WorkstationRegistry::registerTiles()
{
	if (registered) return;

	// Check the whole range before touching either registry.
	for (int i = 0; i < Count; ++i)
	{
		const int id = workstations[i].id;
		if (id != 244 + i || Tile::tiles[id] != NULL || Item::items[id] != NULL)
		{
			app.DebugPrintf("Workstation prototype registration rejected at ID %d\n", id);
			return;
		}
	}

	for (int i = 0; i < Count; ++i)
	{
		const Workstation &entry = workstations[i];
		createPlaceholder(entry.id, entry.wooden ? Material::wood : Material::stone,
			entry.texture, entry.name, entry.descriptionId);
	}
	registered = true;
}

void WorkstationRegistry::registerItemKeys()
{
	if (!registered) return;
	for (int i = 0; i < Count; ++i)
	{
		const Workstation &entry = workstations[i];
		if (!ItemRegistry::registerKey(entry.key, entry.id))
		{
			app.DebugPrintf("Could not register workstation item key %s\n", entry.key);
		}
	}
}

int WorkstationRegistry::tileIdAt(int index)
{
	return registered && index >= 0 && index < Count ? workstations[index].id : 0;
}

const char *WorkstationRegistry::keyForTile(int tile)
{
	const int index = tile - 244;
	if (index < 0 || index >= Count || tileIdAt(index) != tile) return NULL;
	return workstations[index].key;
}

int WorkstationRegistry::professionForTile(int tile)
{
	const int index = tile - 244;
	if (index < 0 || index >= Count || tileIdAt(index) != tile) return Villager::PROFESSION_UNEMPLOYED;
	return workstations[index].profession;
}

#endif
