#pragma once

#include "SavedData.h"
#include "TilePos.h"
#ifdef ENABLE_VILLAGE_PILLAGE
#include <map>
#endif

class Villager;

class Villages : public SavedData
{
public:
	static const wstring VILLAGE_FILE_ID;
	static wstring fileIdForDimension(int dimensionId);

	static const int MaxDoorDist = 32;

private:
	Level *level;
	deque<Pos *> queries;
	vector<shared_ptr<DoorInfo> > unclustered;
	vector<shared_ptr<Village> > villages;
	unordered_map<TilePos, weak_ptr<Villager>, TilePosKeyHash, TilePosKeyEq> workstationOwners;
#ifdef ENABLE_VILLAGE_PILLAGE
	struct PositionLess
	{
		bool operator()(const TilePos &left, const TilePos &right) const
		{
			if (left.x != right.x) return left.x < right.x;
			if (left.y != right.y) return left.y < right.y;
			return left.z < right.z;
		}
	};
	map<TilePos, wstring, PositionLess> workstationPois;
	bool poiSaveWritable;
	void scanPois(Pos *pos);
	void updateWorkstationPois();
	void rememberBed(const TilePos &head);
	bool rememberWorkstation(const TilePos &site, int tile);
#endif
	void markChanged();
	int _tick;

public:
	Villages(const wstring &id);
	Villages(Level *level, const wstring &id);
	~Villages();

	void setLevel(Level *level);
	void queryUpdateAround(int x, int y, int z);
	void tick();

private:
	void removeVillages();

public:
	vector<shared_ptr<Village> > *getVillages();
	shared_ptr<Village> getClosestVillage(int x, int y, int z, int maxDist);
#ifdef ENABLE_VILLAGE_PILLAGE
	shared_ptr<Village> getVillageForBed(const TilePos &head);
	bool ownsWorkstation(const TilePos &pos, const Villager *villager);
#endif
	bool canClaimWorkstation(const TilePos &pos, const Villager *villager);
	bool claimWorkstation(const TilePos &pos, const shared_ptr<Villager> &villager);
	void releaseWorkstation(const TilePos &pos, const Villager *villager);

private:
	void processNextQuery();
	void cluster();
	void addDoorInfos(Pos *pos);
	shared_ptr<DoorInfo>getDoorInfo(int x, int y, int z);
	void createDoorInfo(int x, int y, int z);
	bool hasQuery(int x, int y, int z);
	bool isDoor(int x, int y, int z);

public:
	void load(CompoundTag *tag);
	void save(CompoundTag *tag);
};
