#include "stdafx.h"
#include "FlatChunk.h"
#include "NbtIo.h"
#include "PerlinNoise.h"
#include "PerlinSimplexNoise.h"
#include "Random.h"
#include "world_probe.h"

namespace {
const __int64 TerrainSeed = 8675309;
const unsigned int ChunkHeight = 128;
const unsigned int ChunkBlocks = FlatChunk::Width * FlatChunk::Width * ChunkHeight;

bool checkSeededRandom()
{
    Random random(0);
    if (random.nextInt() != -1155484576) return false;
    random.setSeed(0);
    if (random.nextLong() != -4962768465676381896LL) return false;
    random.setSeed(0);
    // The first two draws exceed the unbiased range for this bound.
    if (random.nextInt(1073741825) != 516548029) return false;
    random.setSeed(-420);
    return random.nextInt() == 1019283465;
}

bool matches(double sample, double expected)
{
    // The Xbox compiler can fuse multiplies and adds that the reference ran separately.
    return fabs(sample - expected) <= 1e-10 * std::max(1.0, fabs(expected));
}

bool checkNoise()
{
    Random random(TerrainSeed);
    PerlinNoise terrain(&random, 16);
    const doubleArray density = terrain.getRegion(doubleArray(), -48, 0, 20, 5, 17, 5, 684.412, 684.412, 684.412);
    const std::unique_ptr<double[]> densityStorage(density.data);
    // Samples from the original code built with signed wraparound and unfused arithmetic.
    const unsigned int positions[] = {0, 1, 8, 42, 142, 424};
    const double expected[] = {-13621.58829828944, -15591.741906018633, -19585.672501320831,
        -20694.587934097366, -19403.522817948615, -27489.547141449795};
    if (density.length != 425) return false;
    for (unsigned int i = 0; i < sizeof(positions) / sizeof(positions[0]); ++i) {
        if (!matches(density[positions[i]], expected[i])) return false;
    }

    const doubleArray surface = terrain.getRegion(doubleArray(), -48, 20, 5, 5, 1.121, 1.121, 0.5);
    const std::unique_ptr<double[]> surfaceStorage(surface.data);
    if (surface.length != 25 || !matches(surface[0], -14388.728223222268) ||
        !matches(surface[24], -14397.282171977451)) return false;

    PerlinSimplexNoise climate(new Random(TerrainSeed), 4);
    const doubleArray temperatures = climate.getRegion(doubleArray(), -48.0, 20.0, 5, 5, 0.25, 0.25, 2.0);
    const std::unique_ptr<double[]> climateStorage(temperatures.data);
    return temperatures.length == 25 && matches(temperatures[0], -0.39692572236591206) &&
        matches(temperatures[24], 0.52831838852246182);
}

bool checkFlatChunk()
{
    const std::unique_ptr<byte[]> storage(new byte[ChunkBlocks]);
    const byteArray blocks(storage.get(), ChunkBlocks);
    memset(blocks.data, 0xFF, blocks.length);
    if (!FlatChunk::fill(blocks, 7, 3, 2)) return false;

    for (unsigned int offset = 0; offset < blocks.length; offset += ChunkHeight) {
        const byte *column = blocks.data + offset;
        if (column[0] != 7 || column[1] != 3 || column[2] != 3 || column[3] != 2) return false;
        for (unsigned int y = 4; y < ChunkHeight; ++y) {
            if (column[y] != 0) return false;
        }
    }

    CompoundTag chunk;
    chunk.putByteArray(L"Blocks", blocks);
    const byteArray encoded = NbtIo::compress(&chunk);
    const std::unique_ptr<byte[]> encodedStorage(encoded.data);
    const std::unique_ptr<CompoundTag> decoded(NbtIo::decompress(encoded));
    return decoded != nullptr && chunk.equals(decoded.get());
}
}

const char *checkTerrainCode()
{
    if (!checkSeededRandom()) return "Seeded random sequence differs from TU18";
    if (!checkNoise()) return "Terrain or climate noise samples differ from TU18";
    if (!checkFlatChunk()) return "Superflat chunk or its NBT data differs from TU18";
    return nullptr;
}
