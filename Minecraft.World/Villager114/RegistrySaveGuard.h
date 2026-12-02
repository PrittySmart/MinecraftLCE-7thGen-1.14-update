#pragma once

class ConsoleSaveFile;

namespace RegistrySaveGuard
{
	extern const wchar_t DataPrefix[];

	// Check the map before decoding world data. Stamp unmarked saves in memory in enabled builds.
	// Returns NULL on success or an error message that can be logged by the caller.
	const char *prepareSave(ConsoleSaveFile &save);
}
