#include "stdafx.h"

#ifdef ENABLE_VILLAGE_PILLAGE

#include "BasicTypeContainers.h"
#include "Control.h"
#include "Level.h"
#include "PathNavigation.h"
#include "Pos.h"
#include "Village.h"
#include "Villager.h"
#include "VillagePoi.h"
#include "VillagerRoutineGoal.h"
#include <cmath>

namespace
{
	const int FirstWorkTick = 1600;
	const int SecondWorkTick = 4800;
	const int GatherTick = 8000;
	const int EndGatherTick = 11200;
	const int SleepTick = 13200;
	const int RetryDelay = 60;
	const int CheckInterval = 20;

	int timeOfDay(__int64 time)
	{
		const int tick = static_cast<int>(time % Level::TICKS_PER_DAY);
		return tick < 0 ? tick + Level::TICKS_PER_DAY : tick;
	}
}

VillagerRoutineGoal::VillagerRoutineGoal(Villager *villager)
	: villager(villager), activity(Idle), target(0, 0, 0), approach(0, 0, 0),
	retryAt(0), nextCheck(0), failed(false)
{
	setRequiredControlFlags(Control::MoveControlFlag | Control::JumpControlFlag);
}

VillagerRoutineGoal::Activity VillagerRoutineGoal::activityAt(int tick)
{
	if (tick >= SleepTick) return Sleep;
	if (tick >= GatherTick && tick < EndGatherTick) return Gather;
	if (tick >= FirstWorkTick && tick < GatherTick) return Work;
	return Idle;
}

VillagerRoutineGoal::Activity VillagerRoutineGoal::currentActivity()
{
	return activityAt(timeOfDay(villager->level->getTime()));
}

bool VillagerRoutineGoal::isSleepTime(Level *level)
{
	return activityAt(timeOfDay(level->getTime())) == Sleep;
}

bool VillagerRoutineGoal::canFollowRoutine()
{
	return villager->isAlive() && !villager->isTrading() && !villager->isRiding() &&
		!villager->isInLove() && !villager->isInWater() && villager->hurtTime == 0;
}

bool VillagerRoutineGoal::selectTarget(Activity next, TilePos &site)
{
	if (next == Work) return !villager->isBaby() && villager->getUsableWorkstation(site);
	if (next == Sleep)
	{
		if (!villager->canSleepInHomeBed()) return false;
		site = villager->homeBed;
		return true;
	}
	if (next == Gather)
	{
		shared_ptr<Village> village = villager->village.lock();
		if (village == NULL || village->canRemove()) return false;
		const Pos *center = village->getCenter();
		site = TilePos(center->x, center->y, center->z);
		const double dx = villager->x - (site.x + 0.5);
		const double dz = villager->z - (site.z + 0.5);
		return dx * dx + dz * dz > 3 * 3 || std::fabs(villager->y - site.y) > 2.0;
	}
	return false;
}

bool VillagerRoutineGoal::canUse()
{
	if (villager->tickCount < retryAt || !canFollowRoutine()) return false;
	const Activity next = currentActivity();
	if (!selectTarget(next, target)) return false;
	activity = next;
	return true;
}

bool VillagerRoutineGoal::canContinueToUse()
{
	return !failed && canFollowRoutine() && currentActivity() == activity;
}

void VillagerRoutineGoal::start()
{
	failed = false;
	nextCheck = villager->tickCount;
	if (!findStandingSpot(villager->level, target, activity == Gather ? 3 : 1,
		villager->x, villager->y, villager->z, approach))
	{
		failed = true;
		return;
	}
	if (!atApproach() && !villager->getNavigation()->moveTo(approach.x + 0.5, approach.y, approach.z + 0.5, 0.32f))
	{
		failed = true;
	}
}

void VillagerRoutineGoal::stop()
{
	if (villager->getSleepDirection() < 4) villager->wakeFromBed();
	villager->getNavigation()->stop();
	retryAt = failed ? villager->tickCount + RetryDelay : villager->tickCount;
	activity = Idle;
}

bool VillagerRoutineGoal::atApproach()
{
	const double dx = villager->x - (approach.x + 0.5);
	const double dz = villager->z - (approach.z + 0.5);
	return dx * dx + dz * dz < 0.64 && std::fabs(villager->y - approach.y) < 1.0;
}

void VillagerRoutineGoal::tick()
{
	if (failed) return;
	if (villager->tickCount < nextCheck)
	{
		if (villager->getSleepDirection() < 4) villager->holdBedPose();
		return;
	}
	nextCheck = villager->tickCount + CheckInterval;

	TilePos current(0, 0, 0);
	if (!selectTarget(activity, current) || !TilePos::eq_test(current, target))
	{
		failed = true;
		return;
	}
	if (villager->getSleepDirection() < 4)
	{
		villager->holdBedPose();
		return;
	}
	if (!atApproach())
	{
		failed = villager->getNavigation()->isDone();
		return;
	}

	if (activity == Sleep)
	{
		failed = !villager->sleepInHomeBed();
	}
	else if (activity == Work)
	{
		const __int64 time = villager->level->getTime();
		const int localTime = timeOfDay(time);
		const __int64 day = (time - localTime) / Level::TICKS_PER_DAY;
		villager->restockAtWorksite(day, localTime < SecondWorkTick ? 0 : 1);
	}
	else
	{
		// Give other goals time to run after reaching the gathering area.
		failed = true;
	}
}

bool VillagerRoutineGoal::findStandingSpot(Level *level, const TilePos &around, int radius,
	double fromX, double fromY, double fromZ, TilePos &result)
{
	double best = Double::MAX_VALUE;
	for (int dx = -radius; dx <= radius; ++dx)
	{
		for (int dz = -radius; dz <= radius; ++dz)
		{
			if (dx * dx + dz * dz > radius * radius) continue;
			const int x = around.x + dx;
			const int z = around.z + dz;
			if (!level->reallyHasChunk(x >> 4, z >> 4)) continue;
			for (int dy = -1; dy <= 1; ++dy)
			{
				const int y = around.y + dy;
				const TilePos pos(x, y, z);
				if (y <= Level::minBuildHeight || y >= Level::maxBuildHeight - 1 || !VillagePoi::isValidPosition(pos)) continue;
				const double distance = (x + 0.5 - fromX) * (x + 0.5 - fromX) +
					(y - fromY) * (y - fromY) + (z + 0.5 - fromZ) * (z + 0.5 - fromZ);
				if (distance >= best || !level->isTopSolidBlocking(x, y - 1, z) ||
					!level->isEmptyTile(x, y, z) || !level->isEmptyTile(x, y + 1, z)) continue;
				best = distance;
				result = pos;
			}
		}
	}
	return best < Double::MAX_VALUE;
}

#endif
