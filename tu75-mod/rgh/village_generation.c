#include "village_generation.h"
#include "native.h"

enum {
    PostProcessSlot = 0x1C,
    PlaceBlockSlot = 0x28,
    BiomePaletteSlot = 0xA0,
    GroundHeight = 0x1C,
    Abandoned = 0x28,

    VillageStartVtable = 0x8208F7BC,
    WellVtable = 0x8208F8DC,
    LibraryVtable = 0x8208FB04,
    StockWellPostProcess = 0x825D1420,
    StockLibraryPostProcess = 0x8260A5D0,
    PlaceBlock = 0x825A5F78,
    BiomePalette = 0x825DAF68,
    DefaultBlockState = 0x822316E0,

    AirBlock = 0x82C64580,
    BookshelfBlock = 0x82C64644,
    TorchBlock = 0x82C64650,
    StoneBrickBlock = 0x82C64738,
    HayBaleBlock = 0x82C64850,
    CarpetBlock = 0x82C64854,
};

typedef bool (*PostProcess)(void *piece, void *level, void *random, const void *chunk_bounds);
typedef const void *(*DefaultState)(const void *block);
typedef const void *(*SelectBiomeState)(void *piece, const void *state);
typedef void (*PlaceStructureBlock)(void *piece, void *level, const void *state,
    int x, int y, int z, const void *chunk_bounds);

static const void *default_state(uintptr_t block_slot)
{
    const void *const block = *(const void *const *)block_slot;
    return block ? ((DefaultState)(uintptr_t)DefaultBlockState)(block) : NULL;
}

static void place(void *piece, void *level, const void *state, int x, int y, int z, const void *chunk_bounds)
{
    // The stock routine transforms piece-local coordinates and clips each write
    // to the population box for this call, including structures spanning chunks.
    ((PlaceStructureBlock)(uintptr_t)PlaceBlock)(piece, level, state, x, y, z, chunk_bounds);
}

static bool can_furnish(const void *piece, const void *level)
{
    return !((const uint8_t *)level)[LevelIsClient] && int_at(piece, GroundHeight) >= 0 &&
        !((const uint8_t *)piece)[Abandoned];
}

static bool generate_meeting_point(void *piece, void *level, void *random, const void *chunk_bounds)
{
    const bool generated = ((PostProcess)(uintptr_t)StockWellPostProcess)(piece, level, random, chunk_bounds);
    if (!generated || !can_furnish(piece, level)) return generated;

    const void *const air = default_state(AirBlock);
    const void *const brick = default_state(StoneBrickBlock);
    const void *const light = default_state(TorchBlock);
    const void *const hay = default_state(HayBaleBlock);
    if (!air || !brick || !light || !hay) return generated;
    const void *const paving = ((SelectBiomeState)(uintptr_t)BiomePalette)(piece, brick);
    if (!paving) return generated;

    // The original reservoir ends at y=12. Open the roof and put standing
    // torches on the four existing fence posts, one level above the well rim.
    for (int x = 1; x <= 4; ++x) {
        for (int z = 1; z <= 4; ++z) {
            place(piece, level, air, x, 15, z, chunk_bounds);
        }
    }
    for (int x = 1; x <= 4; x += 3) {
        for (int z = 1; z <= 4; z += 3) {
            place(piece, level, light, x, 14, z, chunk_bounds);
        }
    }

    // Pave the perimeter within the original 6-by-6 footprint. Keep the
    // middle of each side clear for access from the stock village paths.
    for (int i = 0; i < 6; ++i) {
        place(piece, level, paving, i, 11, 0, chunk_bounds);
        place(piece, level, paving, i, 11, 5, chunk_bounds);
        if (i > 0 && i < 5) {
            place(piece, level, paving, 0, 11, i, chunk_bounds);
            place(piece, level, paving, 5, 11, i, chunk_bounds);
        }
    }
    place(piece, level, hay, 0, 12, 0, chunk_bounds);
    place(piece, level, hay, 5, 12, 5, chunk_bounds);
    return true;
}

static bool generate_library(void *piece, void *level, void *random, const void *chunk_bounds)
{
    const bool generated = ((PostProcess)(uintptr_t)StockLibraryPostProcess)(piece, level, random, chunk_bounds);
    if (!generated || !can_furnish(piece, level)) return generated;

    const void *const shelf = default_state(BookshelfBlock);
    const void *const light = default_state(TorchBlock);
    const void *const carpet = default_state(CarpetBlock);
    if (!shelf || !light || !carpet) return generated;

    // Ground-level bookshelves use this mod's librarian workstation mapping.
    // The stock crafting table remains in the opposite corner.
    place(piece, level, shelf, 1, 1, 3, chunk_bounds);
    place(piece, level, shelf, 1, 1, 4, chunk_bounds);
    place(piece, level, light, 1, 2, 4, chunk_bounds);
    for (int x = 3; x <= 6; ++x) {
        place(piece, level, carpet, x, 1, 2, chunk_bounds);
    }
    return true;
}

bool tu75_install_village_generation(HANDLE title)
{
    static const uint32_t well[] = {0x7D8802A6, 0x485BD241, 0x9421FF20, 0x8163001C};
    static const uint32_t library[] = {0x7D8802A6, 0x4858406D, 0x9421FE90, 0x8163001C};
    static const uint32_t place_block[] = {0x7D8802A6, 0x485E86ED, 0x9421FF50, 0x81630008};
    static const uint32_t default_block_state[] = {0x80630074, 0x4E800020};
    static const uint32_t biome_palette[] = {0x7D8802A6, 0x485B370D, 0x9421FF80, 0x81630024};
    if (!tu75_matches(StockWellPostProcess, well, 4) || !tu75_matches(StockLibraryPostProcess, library, 4) ||
        !tu75_matches(PlaceBlock, place_block, 4) || !tu75_matches(DefaultBlockState, default_block_state, 2) ||
        !tu75_matches(BiomePalette, biome_palette, 4)) return false;

    const struct {
        uintptr_t vtable;
        uint32_t original;
        uint32_t replacement;
    } hooks[] = {
        {VillageStartVtable, StockWellPostProcess, (uintptr_t)generate_meeting_point},
        {WellVtable, StockWellPostProcess, (uintptr_t)generate_meeting_point},
        {LibraryVtable, StockLibraryPostProcess, (uintptr_t)generate_library},
    };
    const size_t hook_count = sizeof hooks / sizeof hooks[0];
    const uint32_t expected_place = PlaceBlock;
    const uint32_t expected_palette = BiomePalette;
    for (size_t i = 0; i < hook_count; ++i) {
        if (*XexExecutableModuleHandle != title ||
            !tu75_matches(hooks[i].vtable + PostProcessSlot, &hooks[i].original, 1) ||
            !tu75_matches(hooks[i].vtable + PlaceBlockSlot, &expected_place, 1) ||
            !tu75_matches(hooks[i].vtable + BiomePaletteSlot, &expected_palette, 1)) return false;
    }
    for (size_t i = 0; i < hook_count; ++i) {
        if (*XexExecutableModuleHandle != title) return false;
        const uintptr_t slot = hooks[i].vtable + PostProcessSlot;
        tu75_write_instruction(slot, hooks[i].replacement);
        if (tu75_matches(slot, &hooks[i].replacement, 1)) continue;
        for (size_t done = i + 1; done && *XexExecutableModuleHandle == title; --done) {
            const size_t n = done - 1;
            const uintptr_t applied = hooks[n].vtable + PostProcessSlot;
            if (tu75_matches(applied, &hooks[n].replacement, 1)) {
                tu75_write_instruction(applied, hooks[n].original);
            }
        }
        return false;
    }
    return true;
}
