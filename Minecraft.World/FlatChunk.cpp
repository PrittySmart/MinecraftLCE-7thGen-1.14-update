#include "stdafx.h"
#include "FlatChunk.h"

bool FlatChunk::fill(byteArray blocks, byte bedrock, byte dirt, byte grass)
{
	const unsigned int columns = Width * Width;
	const unsigned int height = blocks.length / columns;
	if (blocks.data == NULL || height == 0 || blocks.length % columns != 0) return false;

	// The chunk stores each vertical column contiguously in x, z, y order.
	byte *const column = blocks.data;
	memset(column, 0, height);
	column[0] = bedrock;
	if (height > 1) column[1] = dirt;
	if (height > 2) column[2] = dirt;
	if (height > 3) column[3] = grass;

	for (unsigned int i = 1; i < columns; ++i)
	{
		memcpy(blocks.data + height * i, column, height);
	}
	return true;
}
