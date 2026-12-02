#pragma once

#ifdef ENABLE_VILLAGE_PILLAGE

#include "../TilePos.h"

class CompoundTag;
class Level;

namespace VillagePoi
{
	enum BedState { Unloaded, Missing, Occupied, Free };

	BedState bedState(Level *level, const TilePos &head);
	const wchar_t *stockWorkstationKey(int tile);
	bool isValidPosition(const TilePos &pos);
	CompoundTag *savePosition(const TilePos &pos);
	bool loadPosition(CompoundTag *tag, TilePos &pos);
}

#endif
