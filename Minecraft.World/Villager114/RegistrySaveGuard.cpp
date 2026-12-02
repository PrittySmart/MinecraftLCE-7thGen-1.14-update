#include "stdafx.h"
#include "ConsoleSaveFile.h"
#include "RegistrySaveGuard.h"

#ifdef ENABLE_VILLAGE_PILLAGE
#include "ItemRegistry.h"
#include "Tile.h"
#include "WorkstationRegistry.h"
#include <cstring>
#include <locale>
#include <sstream>
#endif

const wchar_t RegistrySaveGuard::DataPrefix[] = L"data/lce114_";

#ifdef ENABLE_VILLAGE_PILLAGE
namespace
{
	std::string workstationIdMap()
	{
		std::ostringstream map;
		map.imbue(std::locale::classic());
		map << "LCE-VILLAGER114-ID-MAP 1\n";
		for (int i = 0; i < WorkstationRegistry::Count; ++i)
		{
			const int id = WorkstationRegistry::tileIdAt(i);
			if (id <= 0 || id >= Tile::TILE_NUM_COUNT || Tile::tiles[id] == NULL) return std::string();
			const char *tileKey = WorkstationRegistry::keyForTile(id);
			const char *itemKey = ItemRegistry::keyForLegacyId(id);
			if (tileKey == NULL || itemKey == NULL || std::strcmp(tileKey, itemKey) != 0 ||
				ItemRegistry::findByLegacyId(id) == NULL)
			{
				return std::string();
			}
			map << id << ' ' << tileKey << '\n';
		}
		return map.str();
	}

	bool hasMatchingMap(ConsoleSaveFile &save, const ConsoleSavePath &path, const std::string &expected)
	{
		FileEntry *file = save.createFile(path);
		if (file == NULL || file->getFileSize() != expected.size()) return false;

		std::vector<char> bytes(expected.size());
		save.setFilePointer(file, 0, NULL, FILE_BEGIN);
		DWORD count = 0;
		return save.readFile(file, &bytes[0], static_cast<DWORD>(bytes.size()), &count) &&
			count == bytes.size() && std::memcmp(&bytes[0], expected.data(), bytes.size()) == 0;
	}
}
#endif

const char *RegistrySaveGuard::prepareSave(ConsoleSaveFile &save)
{
	const ConsoleSavePath path(std::wstring(DataPrefix) + L"registry.map");
	const bool hasMap = save.doesFileExist(path);
	if (!hasMap)
	{
		std::vector<FileEntry *> *files = save.getFilesWithPrefix(DataPrefix);
		const bool hasUnmarkedData = files != NULL && !files->empty();
		delete files;
		if (hasUnmarkedData) return "Village & Pillage save data has no workstation ID map";
	}

#ifdef ENABLE_VILLAGE_PILLAGE
	const std::string expected = workstationIdMap();
	if (expected.empty()) return "Village & Pillage workstation registry failed to initialize";
	if (hasMap)
	{
		return hasMatchingMap(save, path, expected) ? NULL : "Village & Pillage workstation ID map is incompatible";
	}

	FileEntry *file = save.createFile(path);
	if (file == NULL) return "Could not create the Village & Pillage workstation ID map";
	DWORD count = 0;
	const bool written = save.writeFile(file, expected.data(), static_cast<DWORD>(expected.size()), &count) &&
		count == expected.size();
	const bool closed = save.closeHandle(file) != 0;
	if (!written || !closed) return "Could not write the Village & Pillage workstation ID map";
#else
	if (hasMap) return "Save requires a Village & Pillage enabled build";
#endif

	return NULL;
}
