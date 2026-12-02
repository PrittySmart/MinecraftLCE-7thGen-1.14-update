#pragma once

#ifdef ENABLE_VILLAGE_PILLAGE

class MerchantRecipe;
class MerchantRecipeList;
class CompoundTag;

namespace TradeProgress
{
	enum Profession { Farmer, Librarian, Priest, Smith, Butcher, ProfessionCount };
	enum { RankCount = 5, OffersPerRank = 2 };

	struct Progress
	{
		int rank;
		int earned;
		int required;
	};

	struct Offer
	{
		const char *inputKey;
		int inputCount;
		const char *outputKey;
		int outputCount;
	};

	struct SavedProgress
	{
		int experience;
		int unlockedRanks;
	};

	int clampExperience(int xp);
	Progress describe(int xp);
	int experienceAfterTrade(int xp, bool hasSecondaryPayment, bool sellsEmeralds);
	const Offer *getOffer(int profession, int rank, int index);
	int stockForRank(int rank);
	int experienceAfterTrade(int xp, MerchantRecipe *recipe);
	void appendRankOffers(MerchantRecipeList &offers, int profession, int rank);
	SavedProgress readSaveData(CompoundTag &routine, bool hasOffers);
	void writeSaveData(CompoundTag &routine, const SavedProgress &progress);
}

#endif
