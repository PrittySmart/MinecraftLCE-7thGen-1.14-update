#pragma once

#ifdef ENABLE_VILLAGE_PILLAGE
#include "TilePos.h"
class Villager;
#endif

class Village
{
private:
	Level *level;
	vector<shared_ptr<DoorInfo> > doorInfos;
#ifdef ENABLE_VILLAGE_PILLAGE
	struct Bed
	{
		TilePos head;
		weak_ptr<Villager> owner;

		Bed(const TilePos &head) : head(head) {}
	};
	vector<Bed> beds;
	int usableBeds;
	bool hasUnclaimedBed;
	bool isBedFree(const Bed &bed);
	void updateBeds();
	void calcBedInfo();
#endif

	Pos *accCenter;
	Pos *center;
	int radius;
	int stableSince;
	int _tick;
	int populationSize;
	int noBreedTimer;

	unordered_map<wstring, int> playerStanding;

	class Aggressor
	{
	public:
		shared_ptr<Mob> mob;
		int timeStamp;

		Aggressor(shared_ptr<Mob> mob, int timeStamp);
	};

	vector<Aggressor *> aggressors;
	int golemCount;

public:
	Village();
	Village(Level *level);
	~Village();

	void setLevel(Level *level);

	void tick(int tick);

private:
	Vec3 *findRandomSpawnPos(int x, int y, int z, int sx, int sy, int sz);
	bool canSpawnAt(int x, int y, int z, int sx, int sy, int sz);
	void countGolem();
	void countPopulation();

public:
	Pos *getCenter();
	int getRadius();
	int getDoorCount();
	int getSiteCount();
#ifdef ENABLE_VILLAGE_PILLAGE
	bool hasBed(const TilePos &head);
	void addBed(const TilePos &head, int tick);
	bool hasBreedingCapacity();
	bool claimBirthBed(const shared_ptr<Villager> &child);
	bool claimBed(const TilePos &head, const shared_ptr<Villager> &villager);
	bool ownsBed(const TilePos &head, const Villager *villager);
	bool claimNearestBed(const shared_ptr<Villager> &villager, TilePos &head);
	void releaseBed(const TilePos &head, const Villager *villager);
#endif
	int getStableAge();
	int getPopulationSize();
	bool isInside(int xx, int yy, int zz);
	vector<shared_ptr<DoorInfo> > *getDoorInfos();
	shared_ptr<DoorInfo> getClosestDoorInfo(int x, int y, int z);
	shared_ptr<DoorInfo> getBestDoorInfo(int x, int y, int z);
	bool hasDoorInfo(int x, int y, int z);
	shared_ptr<DoorInfo> getDoorInfo(int x, int y, int z);
	void addDoorInfo(shared_ptr<DoorInfo> di);
	bool canRemove();
	void addAggressor(shared_ptr<Mob> mob);
	shared_ptr<Mob> getClosestAggressor(shared_ptr<Mob> from);
	shared_ptr<Player> getClosestBadStandingPlayer(shared_ptr<Mob> from); // 4J Stu - Should be LivingEntity when we add that

private:
	void updateAggressors();
	void updateDoors();
	bool isDoor(int x, int y, int z);
	void calcInfo();

public:
	int getStanding(const wstring &playerName);
	int modifyStanding(const wstring &playerName, int delta);
	bool isGoodStanding(const wstring &playerName);
	bool isBadStanding(const wstring &playerName);
	bool isVeryBadStanding(const wstring playerName);
	void readAdditionalSaveData(CompoundTag *tag);
	void addAdditonalSaveData(CompoundTag *tag);
	void resetNoBreedTimer();
	bool isBreedTimerOk();
	void rewardAllPlayers(int amount);
};
