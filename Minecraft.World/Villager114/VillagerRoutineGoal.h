#pragma once

#ifdef ENABLE_VILLAGE_PILLAGE

class Level;
class Villager;

#include "Goal.h"
#include "TilePos.h"

class VillagerRoutineGoal : public Goal
{
private:
	enum Activity { Idle, Work, Gather, Sleep };
	Villager *villager;
	Activity activity;
	TilePos target;
	TilePos approach;
	int retryAt;
	int nextCheck;
	bool failed;

	static Activity activityAt(int timeOfDay);
	Activity currentActivity();
	bool canFollowRoutine();
	bool selectTarget(Activity next, TilePos &site);
	bool atApproach();

public:
	explicit VillagerRoutineGoal(Villager *villager);
	bool canUse();
	bool canContinueToUse();
	void start();
	void stop();
	void tick();
	static bool isSleepTime(Level *level);
	static bool findStandingSpot(Level *level, const TilePos &around, int radius,
		double fromX, double fromY, double fromZ, TilePos &result);
};

#endif
