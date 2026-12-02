#pragma once

// Returns the first failed check, or nullptr when all checks pass.
const char *checkWorldCode();
const char *checkPlatformCode();
const char *checkTerrainCode();
const char *checkChunkStorageCode();
