#pragma once

#ifdef ENABLE_VILLAGE_PILLAGE

namespace WorkstationRegistry
{
	enum { Count = 11 };

	// Run after stock tile registration and before the generic TileItem loop.
	void registerTiles();
	// Run after the built-in item registry is initialized.
	void registerItemKeys();
	// Returns 0 for an invalid index or a rejected registration.
	int tileIdAt(int index);
	const char *keyForTile(int tile);
	int professionForTile(int tile);
}

#endif
