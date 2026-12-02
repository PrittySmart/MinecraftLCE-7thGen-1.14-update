#include "stdafx.h"

#ifdef ENABLE_VILLAGE_PILLAGE

#include "TradeProgress.h"

namespace
{
	const int RankStart[TradeProgress::RankCount] = { 0, 8, 20, 38, 60 };
	const int StockByRank[TradeProgress::RankCount] = { 8, 8, 6, 5, 4 };
	const char *const Emerald = "lce:item/emerald";

	// Two offers per rank, with item keys shared by all title updates.
	const TradeProgress::Offer Catalog[TradeProgress::ProfessionCount][TradeProgress::RankCount][TradeProgress::OffersPerRank] =
	{
		{ // Farmer
			{ { "lce:item/wheat", 17, Emerald, 1 }, { Emerald, 2, "lce:item/bread", 6 } },
			{ { "lce:item/potato", 18, Emerald, 1 }, { Emerald, 2, "lce:item/baked_potato", 7 } },
			{ { "lce:tile/pumpkin", 8, Emerald, 1 }, { Emerald, 3, "lce:item/pumpkin_pie", 4 } },
			{ { "lce:item/carrot", 21, Emerald, 2 }, { Emerald, 4, "lce:item/golden_carrot", 4 } },
			{ { "lce:item/wheat_seeds", 33, Emerald, 2 }, { Emerald, 7, "lce:item/golden_apple", 1 } }
		},
		{ // Librarian
			{ { "lce:item/paper", 19, Emerald, 1 }, { Emerald, 2, "lce:tile/glass", 6 } },
			{ { "lce:item/feather", 16, Emerald, 1 }, { Emerald, 4, "lce:tile/bookshelf", 2 } },
			{ { "lce:item/book", 9, Emerald, 1 }, { Emerald, 6, "lce:item/compass", 1 } },
			{ { "lce:item/string", 16, Emerald, 2 }, { Emerald, 6, "lce:item/clock", 1 } },
			{ { "lce:item/leather", 17, Emerald, 2 }, { Emerald, 16, "lce:item/enchanted_book", 1 } }
		},
		{ // Priest
			{ { "lce:item/rotten_flesh", 27, Emerald, 1 }, { Emerald, 2, "lce:item/redstone_dust", 6 } },
			{ { "lce:item/nether_wart", 15, Emerald, 1 }, { Emerald, 3, "lce:tile/glowstone", 3 } },
			{ { "lce:item/gold_nugget", 16, Emerald, 2 }, { Emerald, 4, "lce:item/blaze_powder", 2 } },
			{ { "lce:item/ghast_tear", 2, Emerald, 3 }, { Emerald, 7, "lce:item/ender_pearl", 2 } },
			{ { "lce:item/gold_ingot", 7, Emerald, 3 }, { Emerald, 9, "lce:item/experience_bottle", 5 } }
		},
		{ // Smith
			{ { "lce:item/coal", 19, Emerald, 1 }, { Emerald, 2, "lce:item/flint_and_steel", 1 } },
			{ { "lce:item/iron_ingot", 7, Emerald, 2 }, { Emerald, 5, "lce:item/iron_helmet", 1 } },
			{ { "lce:item/flint", 16, Emerald, 2 }, { Emerald, 7, "lce:item/iron_pickaxe", 1 } },
			{ { "lce:item/gold_ingot", 6, Emerald, 3 }, { Emerald, 12, "lce:item/diamond_axe", 1 } },
			{ { "lce:item/diamond", 3, Emerald, 6 }, { Emerald, 17, "lce:item/diamond_sword", 1 } }
		},
		{ // Butcher
			{ { "lce:item/raw_chicken", 13, Emerald, 1 }, { Emerald, 2, "lce:item/cooked_chicken", 8 } },
			{ { "lce:item/raw_porkchop", 12, Emerald, 1 }, { Emerald, 3, "lce:item/cooked_porkchop", 10 } },
			{ { "lce:item/raw_beef", 11, Emerald, 1 }, { Emerald, 4, "lce:item/cooked_beef", 12 } },
			{ { "lce:item/leather", 10, Emerald, 2 }, { Emerald, 5, "lce:item/leather_chestplate", 1 } },
			{ { "lce:item/raw_fish", 15, Emerald, 2 }, { Emerald, 10, "lce:item/saddle", 1 } }
		}
	};
}

int TradeProgress::clampExperience(int xp)
{
	if (xp < 0) return 0;
	const int limit = RankStart[RankCount - 1];
	return xp > limit ? limit : xp;
}

TradeProgress::Progress TradeProgress::describe(int xp)
{
	xp = clampExperience(xp);
	int rank = RankCount - 1;
	while (RankStart[rank] > xp) --rank;

	Progress progress = { rank, xp - RankStart[rank], 0 };
	if (rank + 1 < RankCount) progress.required = RankStart[rank + 1] - RankStart[rank];
	return progress;
}

int TradeProgress::experienceAfterTrade(int xp, bool hasSecondaryPayment, bool sellsEmeralds)
{
	const int award = hasSecondaryPayment ? 3 : (sellsEmeralds ? 2 : 1);
	return clampExperience(clampExperience(xp) + award);
}

const TradeProgress::Offer *TradeProgress::getOffer(int profession, int rank, int index)
{
	if (profession < 0 || profession >= ProfessionCount || rank < 0 || rank >= RankCount ||
		index < 0 || index >= OffersPerRank)
	{
		return NULL;
	}
	return &Catalog[profession][rank][index];
}

int TradeProgress::stockForRank(int rank)
{
	return rank >= 0 && rank < RankCount ? StockByRank[rank] : 0;
}

#endif
