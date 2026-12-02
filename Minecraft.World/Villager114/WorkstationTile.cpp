#include "stdafx.h"

#ifdef ENABLE_VILLAGE_PILLAGE

#include "Material.h"
#include "Tile.h"
#include "TileItem.h"
#include "WorkstationTile.h"

namespace
{
	class WorkstationTile : public Tile
	{
	public:
		WorkstationTile(int id, Material *material, const wchar_t *texture, int descriptionId)
			: Tile(id, material)
		{
			setDestroyTime(2.0f);
			setSoundType(material == Material::wood ? Tile::SOUND_WOOD : Tile::SOUND_STONE);
			setTextureName(texture);
			setDescriptionId(descriptionId);
			setUseDescriptionId(-1);
			setNotCollectStatistics();
		}
	};

	class WorkstationTileItem : public TileItem
	{
	private:
		const wchar_t *name;

	public:
		WorkstationTileItem(int tileId, const wchar_t *name)
			: TileItem(tileId - 256), name(name)
		{
		}

		virtual wstring getHoverName(shared_ptr<ItemInstance>)
		{
			return name;
		}
	};
}

void WorkstationRegistry::createPlaceholder(int id, Material *material, const wchar_t *texture,
	const wchar_t *name, int descriptionId)
{
	new WorkstationTile(id, material, texture, descriptionId);
	new WorkstationTileItem(id, name);
}

#endif
