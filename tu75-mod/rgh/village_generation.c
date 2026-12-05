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
    LegacyBlockState = 0x82230990,
    WorldX = 0x825A5E30,
    WorldZ = 0x825A5EE8,

    AirBlock = 0x82C64580,
    BookshelfBlock = 0x82C64644,
    TorchBlock = 0x82C64650,
    StoneBrickBlock = 0x82C64738,
    HayBaleBlock = 0x82C64850,
    CarpetBlock = 0x82C64854,
};

enum {
    Air = 0, Planks = 5, Log = 17, Bed = 26, NoteBlock = 25, IronBlock = 42,
    StoneSlab = 44, Torch = 50, WoodStairs = 53, StainedGlass = 95, StoneBrick = 98,
    Fence = 85, BrewingStand = 117, Cauldron = 118, Anvil = 145,
    WoodSlab = 126, HayBale = 170, Carpet = 171, CoalBlock = 173,
};

typedef struct {
    void *piece;
    void *level;
    const void *bounds;
} BuildSite;

typedef struct {
    uint8_t block, data, x, y, z;
} BlockPlacement;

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

static void legacy_block(BuildSite site, unsigned id, unsigned data, int x, int y, int z)
{
    typedef const void *(*GetLegacyState)(unsigned packed);
    const void *state = ((GetLegacyState)(uintptr_t)LegacyBlockState)(id | (data << 12));
    if (state) state = ((SelectBiomeState)(uintptr_t)BiomePalette)(site.piece, state);
    if (state) place(site.piece, site.level, state, x, y, z, site.bounds);
}

static void place_layout(BuildSite site, const BlockPlacement *blocks, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const BlockPlacement *block = &blocks[i];
        legacy_block(site, block->block, block->data, block->x, block->y, block->z);
    }
}

static void meeting_point(BuildSite site)
{
    const void *const air = default_state(AirBlock);
    const void *const brick = default_state(StoneBrickBlock);
    const void *const light = default_state(TorchBlock);
    const void *const hay = default_state(HayBaleBlock);
    if (!air || !brick || !light || !hay) return;
    const void *const paving = ((SelectBiomeState)(uintptr_t)BiomePalette)(site.piece, brick);
    if (!paving) return;

    // The original reservoir ends at y=12. Open the roof and put standing
    // torches on the four existing fence posts, one level above the well rim.
    for (int x = 1; x <= 4; ++x) {
        for (int z = 1; z <= 4; ++z) {
            place(site.piece, site.level, air, x, 15, z, site.bounds);
        }
    }
    for (int x = 1; x <= 4; x += 3) {
        for (int z = 1; z <= 4; z += 3) {
            place(site.piece, site.level, light, x, 14, z, site.bounds);
        }
    }

    // Pave the perimeter within the original 6-by-6 footprint. Keep the
    // middle of each side clear for access from the stock village paths.
    for (int i = 0; i < 6; ++i) {
        place(site.piece, site.level, paving, i, 11, 0, site.bounds);
        place(site.piece, site.level, paving, i, 11, 5, site.bounds);
        if (i > 0 && i < 5) {
            place(site.piece, site.level, paving, 0, 11, i, site.bounds);
            place(site.piece, site.level, paving, 5, 11, i, site.bounds);
        }
    }
    place(site.piece, site.level, hay, 0, 12, 0, site.bounds);
    place(site.piece, site.level, hay, 5, 12, 5, site.bounds);
}

static void library(BuildSite site)
{
    const void *const shelf = default_state(BookshelfBlock);
    const void *const light = default_state(TorchBlock);
    const void *const carpet = default_state(CarpetBlock);
    if (!shelf || !light || !carpet) return;

    // Ground-level bookshelves use this mod's librarian workstation mapping.
    // The stock crafting table remains in the opposite corner.
    place(site.piece, site.level, shelf, 1, 1, 3, site.bounds);
    place(site.piece, site.level, shelf, 1, 1, 4, site.bounds);
    place(site.piece, site.level, light, 1, 2, 4, site.bounds);
    for (int x = 3; x <= 6; ++x) {
        place(site.piece, site.level, carpet, x, 1, 2, site.bounds);
    }
}

static void bed(BuildSite site, int x, int z)
{
    typedef int (*WorldCoordinate)(void *, int, int);
    const WorldCoordinate world_x = (WorldCoordinate)(uintptr_t)WorldX;
    const WorldCoordinate world_z = (WorldCoordinate)(uintptr_t)WorldZ;
    const int x0 = int_at(site.bounds, 0);
    const int z0 = int_at(site.bounds, 8);
    // Test against the 16-block population grid, including its offset from the
    // chunk grid. Every pass picks the same pair, even across the boundary.
    const uint32_t a_x = (uint32_t)(world_x(site.piece, x, z) - x0) >> 4;
    const uint32_t b_x = (uint32_t)(world_x(site.piece, x, z + 1) - x0) >> 4;
    const uint32_t a_z = (uint32_t)(world_z(site.piece, x, z) - z0) >> 4;
    const uint32_t b_z = (uint32_t)(world_z(site.piece, x, z + 1) - z0) >> 4;
    if (a_x != b_x || a_z != b_z) ++z;
    legacy_block(site, Bed, 0, x, 1, z);
    legacy_block(site, Bed, 8, x, 1, z + 1);
}

static void gable_roof(BuildSite site, int last_x)
{
    for (int z = 0; z <= 4; ++z) {
        legacy_block(site, WoodStairs, 0, 0, 5, z);
        legacy_block(site, WoodStairs, 1, last_x, 5, z);
        for (int x = 1; x < last_x; ++x) {
            legacy_block(site, Planks, 0, x, 5, z);
        }
        legacy_block(site, WoodStairs, 0, 1, 6, z);
        legacy_block(site, WoodStairs, 1, last_x - 1, 6, z);
        if (last_x == 4) {
            legacy_block(site, Planks, 0, 2, 6, z);
            legacy_block(site, WoodSlab, 0, 2, 7, z);
        }
    }
}

static void cottage(BuildSite site)
{
    static const BlockPlacement trim[] = {
        {Carpet, 14, 1, 1, 2}, {Carpet, 14, 1, 1, 3},
    };
    for (int x = 0; x <= 4; x += 4) {
        for (int z = 0; z <= 4; z += 4) {
            for (int y = 2; y <= 4; ++y) legacy_block(site, Log, 0, x, y, z);
        }
    }
    // Close the optional roof ladder now that the terrace is enclosed.
    for (int y = 1; y < 4; ++y) legacy_block(site, Air, 0, 3, y, 3);
    legacy_block(site, Planks, 0, 3, 4, 3);
    gable_roof(site, 4);
    place_layout(site, trim, sizeof trim / sizeof trim[0]);
    bed(site, 2, 1);
}

static void hut(BuildSite site)
{
    static const BlockPlacement room[] = {
        {Planks, 1, 1, 0, 1}, {Planks, 1, 1, 0, 2}, {Planks, 1, 1, 0, 3},
        {Planks, 1, 2, 0, 1}, {Planks, 1, 2, 0, 2}, {Planks, 1, 2, 0, 3},
        {Air, 0, 2, 2, 3}, {Air, 0, 2, 1, 3}, {Carpet, 4, 1, 1, 1},
        {StoneBrick, 0, 0, 1, 0}, {StoneBrick, 0, 3, 1, 0},
        {StoneBrick, 0, 0, 1, 4}, {StoneBrick, 0, 3, 1, 4},
    };
    gable_roof(site, 3);
    place_layout(site, room, sizeof room / sizeof room[0]);
    bed(site, 2, 1);
}

static void longhouse(BuildSite site)
{
    static const BlockPlacement room[] = {
        {NoteBlock, 0, 6, 1, 8}, {Carpet, 11, 4, 1, 7}, {Carpet, 11, 4, 1, 8},
        {StoneBrick, 0, 0, 1, 0}, {StoneBrick, 0, 8, 1, 0},
        {Log, 0, 0, 2, 0}, {Log, 0, 0, 3, 0}, {Log, 0, 8, 2, 0}, {Log, 0, 8, 3, 0},
        // Frame the entry above the stock door at (2, 1–2, 0).
        {Log, 4, 1, 3, 0}, {Log, 4, 2, 3, 0}, {Log, 4, 3, 3, 0},
    };
    for (int x = 0; x <= 8; ++x) legacy_block(site, WoodSlab, 0, x, 6, 2);
    for (int z = 3; z <= 10; ++z) legacy_block(site, WoodSlab, 0, 5, 7, z);
    place_layout(site, room, sizeof room / sizeof room[0]);
    bed(site, 3, 7);
}

static void pen(BuildSite site)
{
    static const BlockPlacement yard[] = {
        {CoalBlock, 0, 6, 1, 4}, {StoneSlab, 0, 5, 1, 4},
        {HayBale, 0, 3, 1, 9}, {HayBale, 0, 4, 1, 9}, {Cauldron, 3, 7, 1, 9},
    };
    place_layout(site, yard, sizeof yard / sizeof yard[0]);
}

static void forge(BuildSite site)
{
    static const BlockPlacement equipment[] = {
        {Anvil, 0, 7, 1, 2}, {IronBlock, 0, 8, 1, 2},
        {StoneBrick, 0, 5, 0, 1}, {StoneBrick, 0, 6, 0, 1},
        {StoneBrick, 0, 7, 0, 1}, {StoneBrick, 0, 8, 0, 1},
    };
    place_layout(site, equipment, sizeof equipment / sizeof equipment[0]);
}

static void chapel(BuildSite site)
{
    static const BlockPlacement furniture[] = {
        {BrewingStand, 0, 1, 2, 6}, {Torch, 5, 3, 2, 6},
        {Carpet, 10, 2, 1, 4}, {Carpet, 10, 2, 1, 5},
        {StainedGlass, 10, 0, 2, 2}, {StainedGlass, 10, 0, 3, 2},
        {StainedGlass, 10, 4, 2, 2}, {StainedGlass, 10, 4, 3, 2},
    };
    place_layout(site, furniture, sizeof furniture / sizeof furniture[0]);
}

static void farm(BuildSite site)
{
    legacy_block(site, HayBale, 0, 0, 1, 0);
    legacy_block(site, HayBale, 0, 0, 1, 1);
    legacy_block(site, Fence, 0, 6, 1, 0);
    legacy_block(site, Torch, 5, 6, 2, 0);
}

static void double_farm(BuildSite site)
{
    farm(site);
    legacy_block(site, HayBale, 0, 12, 1, 8);
    legacy_block(site, HayBale, 0, 12, 1, 7);
}

static void lamp_post(BuildSite site)
{
    legacy_block(site, StoneBrick, 0, 1, 0, 0);
    // Keep a solid cap for the original wall-mounted torches.
    legacy_block(site, Planks, 1, 1, 3, 0);
}

typedef struct {
    uintptr_t vtable;
    uint32_t stock;
    void (*build)(BuildSite);
} VillagePieceHook;

static const VillagePieceHook hooks[] = {
    {VillageStartVtable, StockWellPostProcess, meeting_point},
    {WellVtable, StockWellPostProcess, meeting_point},
    {LibraryVtable, StockLibraryPostProcess, library},
    {0x8208F994, 0x82608668, cottage},
    {0x8208FBBC, 0x8260B988, hut},
    {0x8208FD2C, 0x8260D760, longhouse},
    {0x8208FC74, 0x8260C5E8, pen},
    {0x8208FDE4, 0x8260EDE8, forge},
    {0x8208FA4C, 0x82609560, chapel},
    {0x8208FE9C, 0x825D2228, farm},
    {0x8208FF54, 0x825D2B20, double_farm},
    {0x8209000C, 0x825D3468, lamp_post},
};

static bool generate_piece(void *piece, void *level, void *random, const void *chunk_bounds)
{
    const uintptr_t vtable = *(const uintptr_t *)piece;
    for (size_t i = 0; i < sizeof hooks / sizeof hooks[0]; ++i) {
        if (hooks[i].vtable != vtable) continue;
        const bool generated = ((PostProcess)(uintptr_t)hooks[i].stock)(piece, level, random, chunk_bounds);
        if (generated && can_furnish(piece, level)) hooks[i].build((BuildSite){piece, level, chunk_bounds});
        return generated;
    }
    return false;
}

bool tu75_install_village_generation(HANDLE title)
{
    static const uint32_t well[] = {0x7D8802A6, 0x485BD241, 0x9421FF20, 0x8163001C};
    static const uint32_t library_code[] = {0x7D8802A6, 0x4858406D, 0x9421FE90, 0x8163001C};
    static const uint32_t place_block[] = {0x7D8802A6, 0x485E86ED, 0x9421FF50, 0x81630008};
    static const uint32_t default_block_state[] = {0x80630074, 0x4E800020};
    static const uint32_t biome_palette[] = {0x7D8802A6, 0x485B370D, 0x9421FF80, 0x81630024};
    static const uint32_t legacy[] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0};
    static const uint32_t world_x[] = {0x7D8802A6, 0x485E8849, 0x9421FF90, 0x7C7F1B78};
    static const uint32_t world_z[] = {0x7D8802A6, 0x485E8791, 0x9421FF90, 0x7C7F1B78};
    if (!tu75_matches(StockWellPostProcess, well, 4) || !tu75_matches(StockLibraryPostProcess, library_code, 4) ||
        !tu75_matches(PlaceBlock, place_block, 4) || !tu75_matches(DefaultBlockState, default_block_state, 2) ||
        !tu75_matches(BiomePalette, biome_palette, 4) || !tu75_matches(LegacyBlockState, legacy, 4) ||
        !tu75_matches(WorldX, world_x, 4) || !tu75_matches(WorldZ, world_z, 4)) return false;

    const size_t hook_count = sizeof hooks / sizeof hooks[0];
    const uint32_t replacement = (uintptr_t)generate_piece;
    const uint32_t expected_place = PlaceBlock;
    const uint32_t expected_palette = BiomePalette;
    for (size_t i = 0; i < hook_count; ++i) {
        if (*XexExecutableModuleHandle != title ||
            !tu75_matches(hooks[i].vtable + PostProcessSlot, &hooks[i].stock, 1) ||
            !tu75_matches(hooks[i].vtable + PlaceBlockSlot, &expected_place, 1) ||
            !tu75_matches(hooks[i].vtable + BiomePaletteSlot, &expected_palette, 1)) return false;
    }
    for (size_t i = 0; i < hook_count; ++i) {
        if (*XexExecutableModuleHandle != title) return false;
        const uintptr_t slot = hooks[i].vtable + PostProcessSlot;
        tu75_write_instruction(slot, replacement);
        if (tu75_matches(slot, &replacement, 1)) continue;
        for (size_t done = i + 1; done && *XexExecutableModuleHandle == title; --done) {
            const size_t n = done - 1;
            const uintptr_t applied = hooks[n].vtable + PostProcessSlot;
            if (tu75_matches(applied, &replacement, 1)) {
                tu75_write_instruction(applied, hooks[n].stock);
            }
        }
        return false;
    }
    return true;
}
