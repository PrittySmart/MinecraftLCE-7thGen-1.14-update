#include "Trader.h"

#include "Villager114/TradeProgress.h"

#include <cstring>

namespace Play {
namespace {
bool emeralds(const char *key) { return std::strcmp(key, "lce:item/emerald") == 0; }

// The sample keeps the port's real catalog keys and starts with supplies for each rank.
const TradeProgress::Offer &farmerOffer(int rank, int slot)
{
    return *TradeProgress::getOffer(TradeProgress::Farmer, rank, slot);
}
}

Trader::Trader()
{
    static_assert(TradeProgress::RankCount == 5 && TradeProgress::OffersPerRank == 2, "Trader stock dimensions");
    for (int level = 0; level < TradeProgress::RankCount; ++level) {
        for (int slot = 0; slot < TradeProgress::OffersPerRank; ++slot) {
            inventory.emplace(farmerOffer(level, slot).inputKey, 256);
        }
    }
}

int Trader::rank() const { return TradeProgress::describe(xp).rank; }

int Trader::rankPercent() const
{
    const auto progress = TradeProgress::describe(xp);
    return progress.required == 0 ? 100 : progress.earned * 100 / progress.required;
}

Quote Trader::quote(int slot) const
{
    const int level = rank();
    const auto &offer = farmerOffer(level, slot);
    return {offer.inputKey, offer.outputKey, offer.inputCount, offer.outputCount, inventory.at(offer.inputKey),
        TradeProgress::stockForRank(level) - used[level][slot]};
}

Trader::Result Trader::trade(int slot)
{
    const int level = rank();
    const Quote offer = quote(slot);
    if (offer.stock == 0) return SoldOut;
    if (offer.owned < offer.required) return NeedItems;
    // Allocate a new inventory entry before changing either stack or stock.
    auto &output = inventory[offer.output];
    inventory.at(offer.input) -= offer.required;
    output += offer.supplied;
    ++used[level][slot];
    xp = TradeProgress::experienceAfterTrade(xp, false, emeralds(offer.output));
    return Traded;
}
}
