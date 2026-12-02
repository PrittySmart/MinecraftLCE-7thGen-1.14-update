#include "stdafx.h"
#include "ItemRegistry.h"
#include "Item.h"
#include "Tile.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace
{
	typedef std::map<std::string, int> IdsByKey;
	typedef std::map<int, const std::string *> KeysById;

	IdsByKey idsByKey;
	KeysById keysById;

	bool isNamespacedKey(const std::string &key)
	{
		const size_t separator = key.find(':');
		if (separator == std::string::npos || separator == 0 || separator == key.size() - 1)
		{
			return false;
		}

		for (size_t i = 0; i < key.size(); ++i)
		{
			const char c = key[i];
			if (i == separator || (i > separator && c == '/')) continue;
			if ((c < 'a' || c > 'z') && (c < '0' || c > '9') && c != '_' && c != '-' && c != '.')
			{
				return false;
			}
		}
		return true;
	}

	struct BuiltinItem
	{
		int legacyId;
		const char *key;
	};

	// Keep these names stable across title updates. The constants resolve to each TU's numeric IDs.
	// The tile path distinguishes block items from standalone items such as the bed and door.
	const BuiltinItem builtinItems[] =
	{
		{ Tile::rock_Id, "lce:tile/stone" },
		{ Tile::grass_Id, "lce:tile/grass" },
		{ Tile::dirt_Id, "lce:tile/dirt" },
		{ Tile::stoneBrick_Id, "lce:tile/cobblestone" },
		{ Tile::wood_Id, "lce:tile/planks" },
		{ Tile::sapling_Id, "lce:tile/sapling" },
		{ Tile::unbreakable_Id, "lce:tile/bedrock" },
		{ Tile::water_Id, "lce:tile/flowing_water" },
		{ Tile::calmWater_Id, "lce:tile/water" },
		{ Tile::lava_Id, "lce:tile/flowing_lava" },
		{ Tile::calmLava_Id, "lce:tile/lava" },
		{ Tile::sand_Id, "lce:tile/sand" },
		{ Tile::gravel_Id, "lce:tile/gravel" },
		{ Tile::goldOre_Id, "lce:tile/gold_ore" },
		{ Tile::ironOre_Id, "lce:tile/iron_ore" },
		{ Tile::coalOre_Id, "lce:tile/coal_ore" },
		{ Tile::treeTrunk_Id, "lce:tile/log" },
		{ Tile::leaves_Id, "lce:tile/leaves" },
		{ Tile::sponge_Id, "lce:tile/sponge" },
		{ Tile::glass_Id, "lce:tile/glass" },
		{ Tile::lapisOre_Id, "lce:tile/lapis_ore" },
		{ Tile::lapisBlock_Id, "lce:tile/lapis_block" },
		{ Tile::dispenser_Id, "lce:tile/dispenser" },
		{ Tile::sandStone_Id, "lce:tile/sandstone" },
		{ Tile::musicBlock_Id, "lce:tile/note_block" },
		{ Tile::bed_Id, "lce:tile/bed" },
		{ Tile::goldenRail_Id, "lce:tile/powered_rail" },
		{ Tile::detectorRail_Id, "lce:tile/detector_rail" },
		{ Tile::pistonStickyBase_Id, "lce:tile/sticky_piston" },
		{ Tile::web_Id, "lce:tile/cobweb" },
		{ Tile::tallgrass_Id, "lce:tile/tall_grass" },
		{ Tile::deadBush_Id, "lce:tile/dead_bush" },
		{ Tile::pistonBase_Id, "lce:tile/piston" },
		{ Tile::pistonExtensionPiece_Id, "lce:tile/piston_head" },
		{ Tile::cloth_Id, "lce:tile/wool" },
		{ Tile::pistonMovingPiece_Id, "lce:tile/moving_piston" },
		{ Tile::flower_Id, "lce:tile/yellow_flower" },
		{ Tile::rose_Id, "lce:tile/red_flower" },
		{ Tile::mushroom1_Id, "lce:tile/brown_mushroom" },
		{ Tile::mushroom2_Id, "lce:tile/red_mushroom" },
		{ Tile::goldBlock_Id, "lce:tile/gold_block" },
		{ Tile::ironBlock_Id, "lce:tile/iron_block" },
		{ Tile::stoneSlab_Id, "lce:tile/double_stone_slab" },
		{ Tile::stoneSlabHalf_Id, "lce:tile/stone_slab" },
		{ Tile::redBrick_Id, "lce:tile/bricks" },
		{ Tile::tnt_Id, "lce:tile/tnt" },
		{ Tile::bookshelf_Id, "lce:tile/bookshelf" },
		{ Tile::mossStone_Id, "lce:tile/mossy_cobblestone" },
		{ Tile::obsidian_Id, "lce:tile/obsidian" },
		{ Tile::torch_Id, "lce:tile/torch" },
		{ Tile::fire_Id, "lce:tile/fire" },
		{ Tile::mobSpawner_Id, "lce:tile/monster_spawner" },
		{ Tile::stairs_wood_Id, "lce:tile/oak_stairs" },
		{ Tile::chest_Id, "lce:tile/chest" },
		{ Tile::redStoneDust_Id, "lce:tile/redstone_wire" },
		{ Tile::diamondOre_Id, "lce:tile/diamond_ore" },
		{ Tile::diamondBlock_Id, "lce:tile/diamond_block" },
		{ Tile::workBench_Id, "lce:tile/crafting_table" },
		{ Tile::crops_Id, "lce:tile/wheat_crop" },
		{ Tile::farmland_Id, "lce:tile/farmland" },
		{ Tile::furnace_Id, "lce:tile/furnace" },
		{ Tile::furnace_lit_Id, "lce:tile/lit_furnace" },
		{ Tile::sign_Id, "lce:tile/standing_sign" },
		{ Tile::door_wood_Id, "lce:tile/wooden_door" },
		{ Tile::ladder_Id, "lce:tile/ladder" },
		{ Tile::rail_Id, "lce:tile/rail" },
		{ Tile::stairs_stone_Id, "lce:tile/cobblestone_stairs" },
		{ Tile::wallSign_Id, "lce:tile/wall_sign" },
		{ Tile::lever_Id, "lce:tile/lever" },
		{ Tile::pressurePlate_stone_Id, "lce:tile/stone_pressure_plate" },
		{ Tile::door_iron_Id, "lce:tile/iron_door" },
		{ Tile::pressurePlate_wood_Id, "lce:tile/wooden_pressure_plate" },
		{ Tile::redStoneOre_Id, "lce:tile/redstone_ore" },
		{ Tile::redStoneOre_lit_Id, "lce:tile/lit_redstone_ore" },
		{ Tile::notGate_off_Id, "lce:tile/unlit_redstone_torch" },
		{ Tile::notGate_on_Id, "lce:tile/lit_redstone_torch" },
		{ Tile::button_stone_Id, "lce:tile/stone_button" },
		{ Tile::topSnow_Id, "lce:tile/snow_layer" },
		{ Tile::ice_Id, "lce:tile/ice" },
		{ Tile::snow_Id, "lce:tile/snow_block" },
		{ Tile::cactus_Id, "lce:tile/cactus" },
		{ Tile::clay_Id, "lce:tile/clay" },
		{ Tile::reeds_Id, "lce:tile/sugar_cane" },
		{ Tile::recordPlayer_Id, "lce:tile/jukebox" },
		{ Tile::fence_Id, "lce:tile/fence" },
		{ Tile::pumpkin_Id, "lce:tile/pumpkin" },
		{ Tile::hellRock_Id, "lce:tile/netherrack" },
		{ Tile::hellSand_Id, "lce:tile/soul_sand" },
		{ Tile::lightGem_Id, "lce:tile/glowstone" },
		{ Tile::portalTile_Id, "lce:tile/nether_portal" },
		{ Tile::litPumpkin_Id, "lce:tile/jack_o_lantern" },
		{ Tile::cake_Id, "lce:tile/cake" },
		{ Tile::diode_off_Id, "lce:tile/unpowered_repeater" },
		{ Tile::diode_on_Id, "lce:tile/powered_repeater" },
		{ Tile::aprilFoolsJoke_Id, "lce:tile/locked_chest" },
		{ Tile::trapdoor_Id, "lce:tile/trapdoor" },
		{ Tile::monsterStoneEgg_Id, "lce:tile/infested_block" },
		{ Tile::stoneBrickSmooth_Id, "lce:tile/stone_bricks" },
		{ Tile::hugeMushroom1_Id, "lce:tile/brown_mushroom_block" },
		{ Tile::hugeMushroom2_Id, "lce:tile/red_mushroom_block" },
		{ Tile::ironFence_Id, "lce:tile/iron_bars" },
		{ Tile::thinGlass_Id, "lce:tile/glass_pane" },
		{ Tile::melon_Id, "lce:tile/melon" },
		{ Tile::pumpkinStem_Id, "lce:tile/pumpkin_stem" },
		{ Tile::melonStem_Id, "lce:tile/melon_stem" },
		{ Tile::vine_Id, "lce:tile/vine" },
		{ Tile::fenceGate_Id, "lce:tile/fence_gate" },
		{ Tile::stairs_bricks_Id, "lce:tile/brick_stairs" },
		{ Tile::stairs_stoneBrickSmooth_Id, "lce:tile/stone_brick_stairs" },
		{ Tile::mycel_Id, "lce:tile/mycelium" },
		{ Tile::waterLily_Id, "lce:tile/lily_pad" },
		{ Tile::netherBrick_Id, "lce:tile/nether_bricks" },
		{ Tile::netherFence_Id, "lce:tile/nether_brick_fence" },
		{ Tile::stairs_netherBricks_Id, "lce:tile/nether_brick_stairs" },
		{ Tile::netherStalk_Id, "lce:tile/nether_wart_crop" },
		{ Tile::enchantTable_Id, "lce:tile/enchanting_table" },
		{ Tile::brewingStand_Id, "lce:tile/brewing_stand" },
		{ Tile::cauldron_Id, "lce:tile/cauldron" },
		{ Tile::endPortalTile_Id, "lce:tile/end_portal" },
		{ Tile::endPortalFrameTile_Id, "lce:tile/end_portal_frame" },
		{ Tile::whiteStone_Id, "lce:tile/end_stone" },
		{ Tile::dragonEgg_Id, "lce:tile/dragon_egg" },
		{ Tile::redstoneLight_Id, "lce:tile/redstone_lamp" },
		{ Tile::redstoneLight_lit_Id, "lce:tile/lit_redstone_lamp" },
		{ Tile::woodSlab_Id, "lce:tile/double_wooden_slab" },
		{ Tile::woodSlabHalf_Id, "lce:tile/wooden_slab" },
		{ Tile::cocoa_Id, "lce:tile/cocoa" },
		{ Tile::stairs_sandstone_Id, "lce:tile/sandstone_stairs" },
		{ Tile::emeraldOre_Id, "lce:tile/emerald_ore" },
		{ Tile::enderChest_Id, "lce:tile/ender_chest" },
		{ Tile::tripWireSource_Id, "lce:tile/tripwire_hook" },
		{ Tile::tripWire_Id, "lce:tile/tripwire" },
		{ Tile::emeraldBlock_Id, "lce:tile/emerald_block" },
		{ Tile::stairs_sprucewood_Id, "lce:tile/spruce_stairs" },
		{ Tile::stairs_birchwood_Id, "lce:tile/birch_stairs" },
		{ Tile::stairs_junglewood_Id, "lce:tile/jungle_stairs" },
		{ Tile::cobbleWall_Id, "lce:tile/cobblestone_wall" },
		{ Tile::flowerPot_Id, "lce:tile/flower_pot" },
		{ Tile::carrots_Id, "lce:tile/carrot_crop" },
		{ Tile::potatoes_Id, "lce:tile/potato_crop" },
		{ Tile::button_wood_Id, "lce:tile/wooden_button" },
		{ Tile::skull_Id, "lce:tile/skull" },
		{ Tile::anvil_Id, "lce:tile/anvil" },
		{ Tile::netherQuartz_Id, "lce:tile/nether_quartz_ore" },
		{ Tile::quartzBlock_Id, "lce:tile/quartz_block" },
		{ Tile::stairs_quartz_Id, "lce:tile/quartz_stairs" },
		{ Tile::woolCarpet_Id, "lce:tile/carpet" },

		{ Item::shovel_iron_Id, "lce:item/iron_shovel" },
		{ Item::pickAxe_iron_Id, "lce:item/iron_pickaxe" },
		{ Item::hatchet_iron_Id, "lce:item/iron_axe" },
		{ Item::flintAndSteel_Id, "lce:item/flint_and_steel" },
		{ Item::apple_Id, "lce:item/apple" },
		{ Item::bow_Id, "lce:item/bow" },
		{ Item::arrow_Id, "lce:item/arrow" },
		{ Item::coal_Id, "lce:item/coal" },
		{ Item::diamond_Id, "lce:item/diamond" },
		{ Item::ironIngot_Id, "lce:item/iron_ingot" },
		{ Item::goldIngot_Id, "lce:item/gold_ingot" },
		{ Item::sword_iron_Id, "lce:item/iron_sword" },
		{ Item::sword_wood_Id, "lce:item/wooden_sword" },
		{ Item::shovel_wood_Id, "lce:item/wooden_shovel" },
		{ Item::pickAxe_wood_Id, "lce:item/wooden_pickaxe" },
		{ Item::hatchet_wood_Id, "lce:item/wooden_axe" },
		{ Item::sword_stone_Id, "lce:item/stone_sword" },
		{ Item::shovel_stone_Id, "lce:item/stone_shovel" },
		{ Item::pickAxe_stone_Id, "lce:item/stone_pickaxe" },
		{ Item::hatchet_stone_Id, "lce:item/stone_axe" },
		{ Item::sword_diamond_Id, "lce:item/diamond_sword" },
		{ Item::shovel_diamond_Id, "lce:item/diamond_shovel" },
		{ Item::pickAxe_diamond_Id, "lce:item/diamond_pickaxe" },
		{ Item::hatchet_diamond_Id, "lce:item/diamond_axe" },
		{ Item::stick_Id, "lce:item/stick" },
		{ Item::bowl_Id, "lce:item/bowl" },
		{ Item::mushroomStew_Id, "lce:item/mushroom_stew" },
		{ Item::sword_gold_Id, "lce:item/golden_sword" },
		{ Item::shovel_gold_Id, "lce:item/golden_shovel" },
		{ Item::pickAxe_gold_Id, "lce:item/golden_pickaxe" },
		{ Item::hatchet_gold_Id, "lce:item/golden_axe" },
		{ Item::string_Id, "lce:item/string" },
		{ Item::feather_Id, "lce:item/feather" },
		{ Item::sulphur_Id, "lce:item/gunpowder" },
		{ Item::hoe_wood_Id, "lce:item/wooden_hoe" },
		{ Item::hoe_stone_Id, "lce:item/stone_hoe" },
		{ Item::hoe_iron_Id, "lce:item/iron_hoe" },
		{ Item::hoe_diamond_Id, "lce:item/diamond_hoe" },
		{ Item::hoe_gold_Id, "lce:item/golden_hoe" },
		{ Item::seeds_wheat_Id, "lce:item/wheat_seeds" },
		{ Item::wheat_Id, "lce:item/wheat" },
		{ Item::bread_Id, "lce:item/bread" },
		{ Item::helmet_cloth_Id, "lce:item/leather_helmet" },
		{ Item::chestplate_cloth_Id, "lce:item/leather_chestplate" },
		{ Item::leggings_cloth_Id, "lce:item/leather_leggings" },
		{ Item::boots_cloth_Id, "lce:item/leather_boots" },
		{ Item::helmet_chain_Id, "lce:item/chainmail_helmet" },
		{ Item::chestplate_chain_Id, "lce:item/chainmail_chestplate" },
		{ Item::leggings_chain_Id, "lce:item/chainmail_leggings" },
		{ Item::boots_chain_Id, "lce:item/chainmail_boots" },
		{ Item::helmet_iron_Id, "lce:item/iron_helmet" },
		{ Item::chestplate_iron_Id, "lce:item/iron_chestplate" },
		{ Item::leggings_iron_Id, "lce:item/iron_leggings" },
		{ Item::boots_iron_Id, "lce:item/iron_boots" },
		{ Item::helmet_diamond_Id, "lce:item/diamond_helmet" },
		{ Item::chestplate_diamond_Id, "lce:item/diamond_chestplate" },
		{ Item::leggings_diamond_Id, "lce:item/diamond_leggings" },
		{ Item::boots_diamond_Id, "lce:item/diamond_boots" },
		{ Item::helmet_gold_Id, "lce:item/golden_helmet" },
		{ Item::chestplate_gold_Id, "lce:item/golden_chestplate" },
		{ Item::leggings_gold_Id, "lce:item/golden_leggings" },
		{ Item::boots_gold_Id, "lce:item/golden_boots" },
		{ Item::flint_Id, "lce:item/flint" },
		{ Item::porkChop_raw_Id, "lce:item/raw_porkchop" },
		{ Item::porkChop_cooked_Id, "lce:item/cooked_porkchop" },
		{ Item::painting_Id, "lce:item/painting" },
		{ Item::apple_gold_Id, "lce:item/golden_apple" },
		{ Item::sign_Id, "lce:item/sign" },
		{ Item::door_wood_Id, "lce:item/wooden_door" },
		{ Item::bucket_empty_Id, "lce:item/bucket" },
		{ Item::bucket_water_Id, "lce:item/water_bucket" },
		{ Item::bucket_lava_Id, "lce:item/lava_bucket" },
		{ Item::minecart_Id, "lce:item/minecart" },
		{ Item::saddle_Id, "lce:item/saddle" },
		{ Item::door_iron_Id, "lce:item/iron_door" },
		{ Item::redStone_Id, "lce:item/redstone_dust" },
		{ Item::snowBall_Id, "lce:item/snowball" },
		{ Item::boat_Id, "lce:item/boat" },
		{ Item::leather_Id, "lce:item/leather" },
		{ Item::milk_Id, "lce:item/milk_bucket" },
		{ Item::brick_Id, "lce:item/brick" },
		{ Item::clay_Id, "lce:item/clay" },
		{ Item::reeds_Id, "lce:item/sugar_cane" },
		{ Item::paper_Id, "lce:item/paper" },
		{ Item::book_Id, "lce:item/book" },
		{ Item::slimeBall_Id, "lce:item/slimeball" },
		{ Item::minecart_chest_Id, "lce:item/chest_minecart" },
		{ Item::minecart_furnace_Id, "lce:item/furnace_minecart" },
		{ Item::egg_Id, "lce:item/egg" },
		{ Item::compass_Id, "lce:item/compass" },
		{ Item::fishingRod_Id, "lce:item/fishing_rod" },
		{ Item::clock_Id, "lce:item/clock" },
		{ Item::yellowDust_Id, "lce:item/glowstone_dust" },
		{ Item::fish_raw_Id, "lce:item/raw_fish" },
		{ Item::fish_cooked_Id, "lce:item/cooked_fish" },
		{ Item::dye_powder_Id, "lce:item/dye" },
		{ Item::bone_Id, "lce:item/bone" },
		{ Item::sugar_Id, "lce:item/sugar" },
		{ Item::cake_Id, "lce:item/cake" },
		{ Item::bed_Id, "lce:item/bed" },
		{ Item::diode_Id, "lce:item/repeater" },
		{ Item::cookie_Id, "lce:item/cookie" },
		{ Item::map_Id, "lce:item/map" },
		{ Item::shears_Id, "lce:item/shears" },
		{ Item::melon_Id, "lce:item/melon_slice" },
		{ Item::seeds_pumpkin_Id, "lce:item/pumpkin_seeds" },
		{ Item::seeds_melon_Id, "lce:item/melon_seeds" },
		{ Item::beef_raw_Id, "lce:item/raw_beef" },
		{ Item::beef_cooked_Id, "lce:item/cooked_beef" },
		{ Item::chicken_raw_Id, "lce:item/raw_chicken" },
		{ Item::chicken_cooked_Id, "lce:item/cooked_chicken" },
		{ Item::rotten_flesh_Id, "lce:item/rotten_flesh" },
		{ Item::enderPearl_Id, "lce:item/ender_pearl" },
		{ Item::blazeRod_Id, "lce:item/blaze_rod" },
		{ Item::ghastTear_Id, "lce:item/ghast_tear" },
		{ Item::goldNugget_Id, "lce:item/gold_nugget" },
		{ Item::netherStalkSeeds_Id, "lce:item/nether_wart" },
		{ Item::potion_Id, "lce:item/potion" },
		{ Item::glassBottle_Id, "lce:item/glass_bottle" },
		{ Item::spiderEye_Id, "lce:item/spider_eye" },
		{ Item::fermentedSpiderEye_Id, "lce:item/fermented_spider_eye" },
		{ Item::blazePowder_Id, "lce:item/blaze_powder" },
		{ Item::magmaCream_Id, "lce:item/magma_cream" },
		{ Item::brewingStand_Id, "lce:item/brewing_stand" },
		{ Item::cauldron_Id, "lce:item/cauldron" },
		{ Item::eyeOfEnder_Id, "lce:item/eye_of_ender" },
		{ Item::speckledMelon_Id, "lce:item/glistering_melon_slice" },
		{ Item::monsterPlacer_Id, "lce:item/spawn_egg" },
		{ Item::expBottle_Id, "lce:item/experience_bottle" },
		{ Item::fireball_Id, "lce:item/fire_charge" },
		{ Item::emerald_Id, "lce:item/emerald" },
		{ Item::itemFrame_Id, "lce:item/item_frame" },
		{ Item::flowerPot_Id, "lce:item/flower_pot" },
		{ Item::carrots_Id, "lce:item/carrot" },
		{ Item::potato_Id, "lce:item/potato" },
		{ Item::potatoBaked_Id, "lce:item/baked_potato" },
		{ Item::potatoPoisonous_Id, "lce:item/poisonous_potato" },
		{ Item::carrotGolden_Id, "lce:item/golden_carrot" },
		{ Item::skull_Id, "lce:item/skull" },
		{ Item::carrotOnAStick_Id, "lce:item/carrot_on_a_stick" },
		{ Item::pumpkinPie_Id, "lce:item/pumpkin_pie" },
		{ Item::enchantedBook_Id, "lce:item/enchanted_book" },
		{ Item::netherbrick_Id, "lce:item/nether_brick" },
		{ Item::netherQuartz_Id, "lce:item/nether_quartz" },
		{ Item::record_01_Id, "lce:item/record_01" },
		{ Item::record_02_Id, "lce:item/record_02" },
		{ Item::record_03_Id, "lce:item/record_03" },
		{ Item::record_04_Id, "lce:item/record_04" },
		{ Item::record_05_Id, "lce:item/record_05" },
		{ Item::record_06_Id, "lce:item/record_06" },
		{ Item::record_07_Id, "lce:item/record_07" },
		{ Item::record_09_Id, "lce:item/record_09" },
		{ Item::record_10_Id, "lce:item/record_10" },
		{ Item::record_11_Id, "lce:item/record_11" },
		{ Item::record_12_Id, "lce:item/record_12" },
		{ Item::record_08_Id, "lce:item/record_08" },
	};

	const size_t builtinCount = sizeof(builtinItems) / sizeof(builtinItems[0]);
	const BuiltinItem *builtinsById[builtinCount];
	const BuiltinItem *builtinsByKey[builtinCount];
	bool builtinsReady = false;

	bool compareIds(const BuiltinItem *left, const BuiltinItem *right)
	{
		return left->legacyId < right->legacyId;
	}

	bool compareKeys(const BuiltinItem *left, const BuiltinItem *right)
	{
		return std::strcmp(left->key, right->key) < 0;
	}

	const BuiltinItem *findBuiltinById(int id)
	{
		if (!builtinsReady) return NULL;
		const BuiltinItem query = { id, NULL };
		const BuiltinItem **end = builtinsById + builtinCount;
		const BuiltinItem **found = std::lower_bound(builtinsById, end, &query, compareIds);
		return found != end && (*found)->legacyId == id ? *found : NULL;
	}

	const BuiltinItem *findBuiltinByKey(const char *key)
	{
		if (!builtinsReady) return NULL;
		const BuiltinItem query = { 0, key };
		const BuiltinItem **end = builtinsByKey + builtinCount;
		const BuiltinItem **found = std::lower_bound(builtinsByKey, end, &query, compareKeys);
		return found != end && std::strcmp((*found)->key, key) == 0 ? *found : NULL;
	}
}

void ItemRegistry::registerBuiltins()
{
	if (builtinsReady) return;
	for (size_t i = 0; i < builtinCount; ++i)
	{
		const BuiltinItem &entry = builtinItems[i];
		const Item *item = findByLegacyId(entry.legacyId);
		if (item == NULL || item->id != entry.legacyId)
		{
			app.DebugPrintf("Invalid built-in item registry binding %s (ID %d)\n", entry.key, entry.legacyId);
			assert(false);
			return;
		}
		builtinsById[i] = &entry;
		builtinsByKey[i] = &entry;
	}

	std::sort(builtinsById, builtinsById + builtinCount, compareIds);
	std::sort(builtinsByKey, builtinsByKey + builtinCount, compareKeys);
	for (size_t i = 1; i < builtinCount; ++i)
	{
		if (builtinsById[i - 1]->legacyId == builtinsById[i]->legacyId ||
			std::strcmp(builtinsByKey[i - 1]->key, builtinsByKey[i]->key) == 0)
		{
			app.DebugPrintf("Duplicate built-in item registry binding near ID %d or key %s\n",
				builtinsById[i]->legacyId, builtinsByKey[i]->key);
			assert(false);
			return;
		}
	}
	builtinsReady = true;
}

bool ItemRegistry::registerKey(const std::string &key, int legacyId)
{
	Item *item = findByLegacyId(legacyId);
	if (!builtinsReady || item == NULL || item->id != legacyId || !isNamespacedKey(key)) return false;

	const BuiltinItem *builtin = findBuiltinById(legacyId);
	if (builtin != NULL) return key == builtin->key;
	if (findBuiltinByKey(key.c_str()) != NULL) return false;

	IdsByKey::const_iterator existing = idsByKey.find(key);
	if (existing != idsByKey.end()) return existing->second == legacyId;
	if (keysById.find(legacyId) != keysById.end()) return false;

	IdsByKey::iterator entry = idsByKey.insert(IdsByKey::value_type(key, legacyId)).first;
	keysById.insert(KeysById::value_type(legacyId, &entry->first));
	return true;
}

Item *ItemRegistry::findByKey(const char *key)
{
	if (key == NULL) return NULL;
	const BuiltinItem *builtin = findBuiltinByKey(key);
	if (builtin != NULL) return findByLegacyId(builtin->legacyId);
	if (idsByKey.empty()) return NULL;

	IdsByKey::const_iterator found = idsByKey.find(key);
	return found == idsByKey.end() ? NULL : findByLegacyId(found->second);
}

Item *ItemRegistry::findByKey(const std::string &key)
{
	if (key.find('\0') != std::string::npos) return NULL;
	return findByKey(key.c_str());
}

Item *ItemRegistry::findByLegacyId(int legacyId)
{
	if (legacyId < 0 || static_cast<unsigned int>(legacyId) >= Item::items.length) return NULL;
	return Item::items[legacyId];
}

const char *ItemRegistry::keyForLegacyId(int legacyId)
{
	const BuiltinItem *builtin = findBuiltinById(legacyId);
	if (builtin != NULL) return builtin->key;

	KeysById::const_iterator found = keysById.find(legacyId);
	return found == keysById.end() ? NULL : found->second->c_str();
}
