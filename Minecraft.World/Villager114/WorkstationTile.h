#pragma once

#ifdef ENABLE_VILLAGE_PILLAGE

class Material;

namespace WorkstationRegistry
{
	void createPlaceholder(int id, Material *material, const wchar_t *texture,
		const wchar_t *name, int descriptionId);
}

#endif
