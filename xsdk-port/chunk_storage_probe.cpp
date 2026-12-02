#include "stdafx.h"
#include "ByteArrayInputStream.h"
#include "ByteArrayOutputStream.h"
#include "CompressedTileStorage.h"
#include "DataInputStream.h"
#include "DataOutputStream.h"
#include "FlatChunk.h"
#include "world_probe.h"

namespace {
const unsigned int ChunkTiles = 16 * 16 * 128;
const int HighTile = 252;

unsigned int tileOffset(int x, int y, int z)
{
    return (x * 16 + z) * 128 + y;
}

bool equalTiles(CompressedTileStorage &chunk, byteArray tiles)
{
    std::vector<byte> decoded(ChunkTiles);
    chunk.getData(byteArray(decoded.data(), decoded.size()), 0);
    return memcmp(tiles.data, decoded.data(), ChunkTiles) == 0;
}

bool readChunk(CompressedTileStorage &chunk, byteArray record)
{
    const byteArray owned(record.length, false);
    memcpy(owned.data, record.data, record.length);
    ByteArrayInputStream input(owned);
    try {
        DataInputStream stream(&input);
        chunk.read(&stream);
    } catch (const DataFormatError &) {
        return false;
    }
    return true;
}

bool checkSuperflatStorage()
{
    std::vector<byte> blocks(ChunkTiles);
    const byteArray tiles(blocks.data(), blocks.size());
    if (!FlatChunk::fill(tiles, 7, 3, 2)) return false;

    CompressedTileStorage chunk(tiles, 0);
    if (chunk.isCompressed()) return false;
    chunk.compress();
    if (!chunk.isCompressed() || !equalTiles(chunk, tiles)) return false;
    if (chunk.isRenderChunkEmpty(0) || !chunk.isRenderChunkEmpty(16) || chunk.getHighestNonEmptyY() != 4) return false;

    ByteArrayOutputStream output;
    DataOutputStream stream(&output);
    chunk.write(&stream);
    // 1,024 index bytes plus 16 palettes with 20 bytes each, preceded by a 4-byte size.
    if (output.size() != 1348) return false;

    CompressedTileStorage loaded;
    return readChunk(loaded, byteArray(output.buf.data, output.size())) && equalTiles(loaded, tiles);
}

bool checkPaletteWidths()
{
    const int paletteSizes[] = {1, 2, 4, 16, 17};
    std::vector<byte> blocks(ChunkTiles, 0);
    for (unsigned int section = 0; section < sizeof(paletteSizes) / sizeof(paletteSizes[0]); ++section) {
        for (int i = 0; i < 64; ++i) {
            const int index = i % paletteSizes[section];
            blocks[tileOffset(i >> 4, section * 4 + (i & 3), (i >> 2) & 3)] = index == 0 ? HighTile : index;
        }
    }

    const byteArray tiles(blocks.data(), blocks.size());
    CompressedTileStorage chunk(true);
    chunk.setData(tiles, 0);
    int plain, one, two, four, eight;
    chunk.getAllocatedSize(&plain, &one, &two, &four, &eight);
    if (plain != 508 || one != 1 || two != 1 || four != 1 || eight != 1) return false;
    if (!equalTiles(chunk, tiles)) return false;

    ByteArrayOutputStream output;
    DataOutputStream stream(&output);
    chunk.write(&stream);
    CompressedTileStorage loaded;
    if (!readChunk(loaded, byteArray(output.buf.data, output.size())) || !equalTiles(loaded, tiles)) return false;
    return loaded.get(0, 0, 0) == HighTile && loaded.get(3, 19, 3) == 12;
}

bool checkChunkEdits()
{
    CompressedTileStorage chunk;
    for (int i = 0; i < 18; ++i) chunk.set(i >> 4, i & 3, (i >> 2) & 3, i + 1);

    CompressedTileStorage copy(&chunk);
    if (!copy.isSameAs(&chunk)) return false;
    byte column[] = {HighTile, 2, 3, 4};
    const byteArray update(column, sizeof(column));
    if (!copy.testSetDataRegion(update, 0, 0, 0, 1, 4, 1, 0)) return false;
    if (copy.setDataRegion(update, 0, 0, 0, 1, 4, 1, 0, nullptr, nullptr, 0) != 4) return false;
    if (copy.testSetDataRegion(update, 0, 0, 0, 1, 4, 1, 0) || copy.isSameAs(&chunk)) return false;
    byte result[4] = {};
    if (copy.getDataRegion(byteArray(result, sizeof(result)), 0, 0, 0, 1, 4, 1, 0) != 4 ||
        memcmp(result, column, sizeof(result)) != 0) return false;

    for (int i = 0; i < 18; ++i) {
        if (chunk.get(i >> 4, i & 3, (i >> 2) & 3) != i + 1) return false;
    }
    return true;
}

bool checkStoredBytes()
{
    // TU18 stores the 32-bit size in big endian and the 16-bit indices in little endian.
    byte fixture[4 + 1024] = {0, 0, 4, 0};
    for (unsigned int i = 4; i < sizeof(fixture); i += 2) fixture[i] = 7;
    fixture[5] = HighTile;

    CompressedTileStorage chunk;
    if (!readChunk(chunk, byteArray(fixture, sizeof(fixture)))) return false;
    if (chunk.get(3, 3, 3) != HighTile || chunk.get(3, 4, 3) != 0) return false;

    ByteArrayOutputStream output;
    DataOutputStream stream(&output);
    chunk.write(&stream);
    if (output.size() != sizeof(fixture) || memcmp(fixture, output.buf.data, sizeof(fixture)) != 0) return false;

    byte oversized[] = {0, 1, 0, 0};
    if (readChunk(chunk, byteArray(oversized, sizeof(oversized)))) return false;
    if (readChunk(chunk, byteArray(fixture, sizeof(fixture) - 1))) return false;
    fixture[4] = 3; // An 8-bit index requires payload bytes that the record lacks.
    fixture[5] = 0;
    if (readChunk(chunk, byteArray(fixture, sizeof(fixture))) || chunk.get(3, 3, 3) != HighTile) return false;

    byte overlapping[4 + 1024 + 64] = {};
    memcpy(overlapping, fixture, sizeof(fixture));
    overlapping[3] = 64;
    overlapping[6] = 3;
    if (readChunk(chunk, byteArray(overlapping, sizeof(overlapping)))) return false;

    byte empty[4] = {};
    return readChunk(chunk, byteArray(empty, sizeof(empty))) && chunk.get(3, 3, 3) == 0 &&
        chunk.isRenderChunkEmpty(0) && chunk.getHighestNonEmptyY() == -1;
}
}

const char *checkChunkStorageCode()
{
    if (!checkSuperflatStorage()) return "Superflat blocks changed during compression or reload";
    if (!checkPaletteWidths()) return "Chunk palette compaction changed tile IDs";
    if (!checkChunkEdits()) return "Compressed chunk edits or copy changed unrelated tiles";
    if (!checkStoredBytes()) return "TU18 chunk bytes changed or invalid records were accepted";
    return nullptr;
}
