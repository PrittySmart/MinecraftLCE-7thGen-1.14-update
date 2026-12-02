#include "stdafx.h"

#ifdef ENABLE_VILLAGE_PILLAGE

#include "Level.h"
#include "BedTile.h"
#include "com.mojang.nbt.h"
#include "VillagePoi.h"

bool VillagePoi::isValidPosition(const TilePos &pos)
{
	return pos.x >= -Level::MAX_LEVEL_SIZE && pos.x < Level::MAX_LEVEL_SIZE &&
		pos.z >= -Level::MAX_LEVEL_SIZE && pos.z < Level::MAX_LEVEL_SIZE &&
		pos.y >= Level::minBuildHeight && pos.y < Level::maxBuildHeight;
}

VillagePoi::BedState VillagePoi::bedState(Level *level, const TilePos &head)
{
	if (!isValidPosition(head)) return Missing;
	if (!level->reallyHasChunk(head.x >> 4, head.z >> 4)) return Unloaded;
	if (level->getTile(head.x, head.y, head.z) != Tile::bed_Id) return Missing;

	const int headData = level->getData(head.x, head.y, head.z);
	if (!BedTile::isHeadPiece(headData)) return Missing;
	const int direction = BedTile::getDirection(headData);
	const TilePos foot(head.x - BedTile::HEAD_DIRECTION_OFFSETS[direction][0],
		head.y, head.z - BedTile::HEAD_DIRECTION_OFFSETS[direction][1]);
	if (!isValidPosition(foot)) return Missing;
	if (!level->reallyHasChunk(foot.x >> 4, foot.z >> 4)) return Unloaded;
	if (level->getTile(foot.x, foot.y, foot.z) != Tile::bed_Id) return Missing;
	const int footData = level->getData(foot.x, foot.y, foot.z);
	if (BedTile::isHeadPiece(footData) || BedTile::getDirection(footData) != direction) return Missing;

	return BedTile::isOccupied(headData) ? Occupied : Free;
}

const wchar_t *VillagePoi::stockWorkstationKey(int tile)
{
	switch (tile)
	{
	case Tile::farmland_Id: return L"lce:tile/farmland";
	case Tile::bookshelf_Id: return L"lce:tile/bookshelf";
	case Tile::brewingStand_Id: return L"lce:tile/brewing_stand";
	case Tile::furnace_Id:
	case Tile::furnace_lit_Id: return L"lce:tile/furnace";
	case Tile::cauldron_Id: return L"lce:tile/cauldron";
	default: return NULL;
	}
}

CompoundTag *VillagePoi::savePosition(const TilePos &pos)
{
	CompoundTag *tag = new CompoundTag();
	tag->putInt(L"X", pos.x);
	tag->putInt(L"Y", pos.y);
	tag->putInt(L"Z", pos.z);
	return tag;
}

bool VillagePoi::loadPosition(CompoundTag *tag, TilePos &pos)
{
	if (tag == NULL || dynamic_cast<IntTag *>(tag->get(L"X")) == NULL ||
		dynamic_cast<IntTag *>(tag->get(L"Y")) == NULL ||
		dynamic_cast<IntTag *>(tag->get(L"Z")) == NULL) return false;

	pos = TilePos(tag->getInt(L"X"), tag->getInt(L"Y"), tag->getInt(L"Z"));
	return isValidPosition(pos);
}

#endif
