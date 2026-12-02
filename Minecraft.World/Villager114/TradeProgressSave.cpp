#include "stdafx.h"

#ifdef ENABLE_VILLAGE_PILLAGE
#include "CompoundTag.h"
#include "TradeProgress.h"

TradeProgress::SavedProgress TradeProgress::readSaveData(CompoundTag &routine, bool hasOffers)
{
	SavedProgress result = { 0, 0 };
	if (IntTag *experience = dynamic_cast<IntTag *>(routine.get(L"TradeExperience")))
	{
		result.experience = clampExperience(experience->data);
	}
	if (hasOffers)
	{
		if (IntTag *unlocked = dynamic_cast<IntTag *>(routine.get(L"TradeRankOffers")))
		{
			const int available = describe(result.experience).rank + 1;
			result.unlockedRanks = (std::max)(0, (std::min)(available, unlocked->data));
		}
	}
	return result;
}

void TradeProgress::writeSaveData(CompoundTag &routine, const SavedProgress &progress)
{
	routine.putInt(L"TradeExperience", progress.experience);
	routine.putInt(L"TradeRankOffers", progress.unlockedRanks);
}
#endif
