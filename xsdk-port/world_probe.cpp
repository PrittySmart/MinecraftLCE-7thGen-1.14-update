#include "world_probe.h"

#include "Direction.h"
#include "Facing.h"
#include "Pos.h"
#include "Villager114/TradeProgress.h"
#include <cstring>
#include <memory>

namespace {
const char *checkVillagerTrades()
{
    const int rankStart[TradeProgress::RankCount] = {0, 8, 20, 38, 60};
    const int rankStock[TradeProgress::RankCount] = {8, 8, 6, 5, 4};
    for (int rank = 0; rank < TradeProgress::RankCount; ++rank) {
        if (TradeProgress::describe(rankStart[rank]).rank != rank ||
            TradeProgress::stockForRank(rank) != rankStock[rank] ||
            (rank > 0 && TradeProgress::describe(rankStart[rank] - 1).rank != rank - 1)) {
            return "Villager trade rank or stock is incorrect";
        }

        for (int profession = TradeProgress::Farmer; profession < TradeProgress::ProfessionCount; ++profession) {
            for (int index = 0; index < TradeProgress::OffersPerRank; ++index) {
                const TradeProgress::Offer *offer = TradeProgress::getOffer(profession, rank, index);
                if (offer == nullptr || offer->inputCount <= 0 || offer->outputCount <= 0 ||
                    offer->inputKey == nullptr || offer->outputKey == nullptr ||
                    std::strncmp(offer->inputKey, "lce:", 4) != 0 ||
                    std::strncmp(offer->outputKey, "lce:", 4) != 0) {
                    return "Villager trade catalog entry is invalid";
                }
            }
        }
    }

    if (TradeProgress::experienceAfterTrade(7, false, false) != 8 ||
        TradeProgress::experienceAfterTrade(18, false, true) != 20 ||
        TradeProgress::experienceAfterTrade(35, true, false) != 38 ||
        TradeProgress::experienceAfterTrade(59, true, true) != 60) {
        return "Villager trade experience award or cap is incorrect";
    }

    return nullptr;
}
}

const char *checkWorldCode()
{
    for (int face = Facing::DOWN; face <= Facing::EAST; ++face) {
        const int opposite = Facing::OPPOSITE_FACING[face];
        if (opposite < Facing::DOWN || opposite > Facing::EAST || opposite == face ||
            Facing::OPPOSITE_FACING[opposite] != face ||
            Facing::STEP_X[face] + Facing::STEP_X[opposite] != 0 ||
            Facing::STEP_Y[face] + Facing::STEP_Y[opposite] != 0 ||
            Facing::STEP_Z[face] + Facing::STEP_Z[opposite] != 0) {
            return "Facing opposite and step tables disagree";
        }
    }
    if (Facing::STEP_X[Facing::EAST] != 1 || Facing::STEP_Y[Facing::UP] != 1 ||
        Facing::STEP_Z[Facing::NORTH] != -1) {
        return "Facing uses unexpected axes";
    }

    for (int direction = Direction::SOUTH; direction <= Direction::EAST; ++direction) {
        const int face = Direction::DIRECTION_FACING[direction];
        const int clockwise = Direction::DIRECTION_CLOCKWISE[direction];
        if (face < Facing::NORTH || face > Facing::EAST ||
            clockwise < Direction::SOUTH || clockwise > Direction::EAST ||
            Direction::FACING_DIRECTION[face] != direction ||
            Direction::DIRECTION_OPPOSITE[direction] != Direction::FACING_DIRECTION[Facing::OPPOSITE_FACING[face]] ||
            Direction::DIRECTION_COUNTER_CLOCKWISE[clockwise] != direction ||
            Direction::STEP_X[direction] != Facing::STEP_X[face] ||
            Direction::STEP_Z[direction] != Facing::STEP_Z[face]) {
            return "Direction and Facing tables disagree";
        }
    }
    if (Direction::DIRECTION_CLOCKWISE[Direction::NORTH] != Direction::EAST) {
        return "Direction uses unexpected rotation";
    }

    Pos start(-15, 64, -9);
    std::unique_ptr<Pos> west(start.west(3));
    Pos expected(-18, 64, -9);
    if (!west->equals(&expected) || start.dist(west.get()) != 3.0 ||
        west->hashCode() != -18 - 9 * 256 + 64 * 65536) {
        return "Pos west offset, distance, or hash is incorrect";
    }

    return checkVillagerTrades();
}
