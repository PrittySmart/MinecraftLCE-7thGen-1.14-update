#pragma once

#include <string>

class Item;

namespace ItemRegistry
{
	// Called once during world bootstrap, after the legacy tile and item constructors.
	void registerBuiltins();

	// Bind an existing item after the built-in catalog is initialized, before gameplay.
	// A key and an ID may each have one binding.
	bool registerKey(const std::string &key, int legacyId);

	Item *findByKey(const char *key);
	Item *findByKey(const std::string &key);
	Item *findByLegacyId(int legacyId);
	// The returned string is owned by the registry, or NULL when the ID has no key.
	const char *keyForLegacyId(int legacyId);
}
