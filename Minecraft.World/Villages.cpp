#include "stdafx.h"
#include "net.minecraft.world.entity.ai.village.h"
#include "net.minecraft.world.level.h"
#include "net.minecraft.world.level.tile.h"
#include "net.minecraft.world.phys.h"
#include "BasicTypeContainers.h"
#include "Villager.h"
#include "Villages.h"
#ifdef ENABLE_VILLAGE_PILLAGE
#include "LevelChunk.h"
#include "Player.h"
#include "Villager114/VillagePoi.h"
#include "Villager114/WorkstationRegistry.h"
#endif

const wstring Villages::VILLAGE_FILE_ID = L"villages";

wstring Villages::fileIdForDimension(int dimensionId)
{
#ifdef ENABLE_VILLAGE_PILLAGE
	wstringstream id;
	id << L"lce114_poi_" << dimensionId;
	return id.str();
#else
	return VILLAGE_FILE_ID;
#endif
}

Villages::Villages(const wstring &id) : SavedData(id)
{
	_tick = 0;
	level = NULL;
#ifdef ENABLE_VILLAGE_PILLAGE
	poiSaveWritable = true;
#endif
}

Villages::Villages(Level *level, const wstring &id) : SavedData(id)
{
	_tick = 0;
	this->level = level;
#ifdef ENABLE_VILLAGE_PILLAGE
	poiSaveWritable = true;
#endif
}

Villages::~Villages()
{
	for(AUTO_VAR(it,queries.begin()); it != queries.end(); ++it) delete *it;
}

void Villages::setLevel(Level *level)
{
	this->level = level;

	//for (Village village : villages)
	for(AUTO_VAR(it, villages.begin()); it != villages.end(); ++it)
	{
		shared_ptr<Village> village = *it;
		village->setLevel(level);
	}
}

void Villages::queryUpdateAround(int x, int y, int z)
{
	if (queries.size() > 64) return;
	if (!hasQuery(x, y, z)) queries.push_back(new Pos(x, y, z));
}

void Villages::tick()
{
	++_tick;
#ifdef ENABLE_VILLAGE_PILLAGE
	// Player-built villages can be found even before their first villager arrives.
	if ((_tick % 80) == 0)
	{
		for (AUTO_VAR(it, level->players.begin()); it != level->players.end(); ++it)
		{
			Player *player = it->get();
			queryUpdateAround(Mth::floor(player->x), Mth::floor(player->y), Mth::floor(player->z));
		}
		updateWorkstationPois();
	}
#endif
	//for (Village village : villages)
	for(AUTO_VAR(it, villages.begin()); it != villages.end(); ++it)
	{
		shared_ptr<Village> village = *it;
#ifdef ENABLE_VILLAGE_PILLAGE
		const int siteCount = village->getSiteCount();
#endif
		village->tick(_tick);
#ifdef ENABLE_VILLAGE_PILLAGE
		if (village->getSiteCount() != siteCount) markChanged();
#endif
	}
	removeVillages();
	processNextQuery();
#ifndef ENABLE_VILLAGE_PILLAGE
	cluster();
#endif

	if ((_tick % 400) == 0)
	{
		for (AUTO_VAR(it, workstationOwners.begin()); it != workstationOwners.end(); )
		{
			shared_ptr<Villager> owner = it->second.lock();
			if (owner == NULL || !owner->isAlive() || owner->level != level)
			{
				workstationOwners.erase(it++);
			}
			else
			{
				++it;
			}
		}
		markChanged();
	}
}

void Villages::markChanged()
{
#ifdef ENABLE_VILLAGE_PILLAGE
	if (!poiSaveWritable) return;
#endif
	setDirty();
}

bool Villages::canClaimWorkstation(const TilePos &pos, const Villager *villager)
{
	AUTO_VAR(it, workstationOwners.find(pos));
	if (it == workstationOwners.end()) return true;
	shared_ptr<Villager> owner = it->second.lock();
	return owner == NULL || owner.get() == villager || !owner->isAlive() || owner->level != level;
}

bool Villages::claimWorkstation(const TilePos &pos, const shared_ptr<Villager> &villager)
{
#ifdef ENABLE_VILLAGE_PILLAGE
	if (!VillagePoi::isValidPosition(pos) || !level->reallyHasChunk(pos.x >> 4, pos.z >> 4) ||
		!rememberWorkstation(pos, level->getTile(pos.x, pos.y, pos.z))) return false;
#endif
	if (!canClaimWorkstation(pos, villager.get())) return false;
	workstationOwners[pos] = villager;
	return true;
}

void Villages::releaseWorkstation(const TilePos &pos, const Villager *villager)
{
	AUTO_VAR(it, workstationOwners.find(pos));
	if (it != workstationOwners.end() && it->second.lock().get() == villager)
	{
		workstationOwners.erase(it);
	}
}

void Villages::removeVillages()
{
	//for (Iterator<Village> it = villages.iterator(); it.hasNext();)
	for(AUTO_VAR(it, villages.begin()); it != villages.end(); )
	{
		shared_ptr<Village> village = *it; //it.next();
		if (village->canRemove())
		{
			it = villages.erase(it);
			//it.remove();
			markChanged();
		}
		else
		{
			++it;
		}
	}
}

vector<shared_ptr<Village> > *Villages::getVillages()
{
	return &villages;
}

shared_ptr<Village> Villages::getClosestVillage(int x, int y, int z, int maxDist)
{
	shared_ptr<Village> closest = nullptr;
	float closestDistSqr = Float::MAX_VALUE;
	//for (Village village : villages)
	for(AUTO_VAR(it, villages.begin()); it != villages.end(); ++it)
	{
		shared_ptr<Village> village = *it;
		float distSqr = village->getCenter()->distSqr(x, y, z);
		if (distSqr >= closestDistSqr) continue;

		float requiredDist = maxDist + village->getRadius();
		if (distSqr > requiredDist * requiredDist) continue;

		closest = village;
		closestDistSqr = distSqr;
	}
	return closest;
}

void Villages::processNextQuery()
{
	if (queries.empty()) return;
	Pos *q = queries.front();
	queries.pop_front();
#ifdef ENABLE_VILLAGE_PILLAGE
	scanPois(q);
#else
	addDoorInfos(q);
#endif
	delete q;
}

#ifdef ENABLE_VILLAGE_PILLAGE

namespace
{
	wstring workstationKey(int tile)
	{
		const wchar_t *stockKey = VillagePoi::stockWorkstationKey(tile);
		if (stockKey != NULL) return stockKey;

		const char *key = WorkstationRegistry::keyForTile(tile);
		wstring result;
		for (; key != NULL && *key != '\0'; ++key)
		{
			result += static_cast<wchar_t>(*key);
		}
		return result;
	}
}

void Villages::scanPois(Pos *pos)
{
	const int xMin = max(pos->x - 16, -Level::MAX_LEVEL_SIZE);
	const int xMax = min(pos->x + 15, Level::MAX_LEVEL_SIZE - 1);
	const int zMin = max(pos->z - 16, -Level::MAX_LEVEL_SIZE);
	const int zMax = min(pos->z + 15, Level::MAX_LEVEL_SIZE - 1);
	const int yMin = max(pos->y - 4, static_cast<int>(Level::minBuildHeight));
	const int yMax = min(pos->y + 3, Level::maxBuildHeight - 1);
	if (xMin > xMax || zMin > zMax || yMin > yMax) return;

	for (int cx = xMin >> 4; cx <= (xMax >> 4); ++cx)
	{
		for (int cz = zMin >> 4; cz <= (zMax >> 4); ++cz)
		{
			if (!level->reallyHasChunk(cx, cz)) continue;
			LevelChunk *chunk = level->getChunk(cx, cz);
			const int chunkX = cx * 16;
			const int chunkZ = cz * 16;
			for (int x = max(xMin, chunkX); x <= min(xMax, chunkX + 15); ++x)
			{
				for (int z = max(zMin, chunkZ); z <= min(zMax, chunkZ + 15); ++z)
				{
					for (int y = yMin; y <= yMax; ++y)
					{
						const int tile = chunk->getTile(x & 15, y, z & 15);
						if (tile == Tile::bed_Id)
						{
							if (BedTile::isHeadPiece(chunk->getData(x & 15, y, z & 15)))
							{
								rememberBed(TilePos(x, y, z));
							}
							continue;
						}

						rememberWorkstation(TilePos(x, y, z), tile);
					}
				}
			}
		}
	}
}

bool Villages::rememberWorkstation(const TilePos &site, int tile)
{
	const wchar_t *stockKey = VillagePoi::stockWorkstationKey(tile);
	if (stockKey == NULL && WorkstationRegistry::keyForTile(tile) == NULL) return false;
	wstring &knownKey = workstationPois[site];
	const bool replacing = !knownKey.empty();
	if (stockKey != NULL)
	{
		if (knownKey == stockKey) return true;
		knownKey = stockKey;
	}
	else
	{
		const wstring key = workstationKey(tile);
		if (knownKey == key) return true;
		knownKey = key;
	}
	if (replacing) workstationOwners.erase(site);
	markChanged();
	return true;
}

void Villages::rememberBed(const TilePos &head)
{
	if (getVillageForBed(head) != NULL) return;
	const VillagePoi::BedState state = VillagePoi::bedState(level, head);
	if (state == VillagePoi::Missing || state == VillagePoi::Unloaded) return;

	shared_ptr<Village> village = getClosestVillage(head.x, head.y, head.z, 0);
	if (village == NULL)
	{
		village = shared_ptr<Village>(new Village(level));
		villages.push_back(village);
	}
	village->addBed(head, _tick);
	markChanged();
}

shared_ptr<Village> Villages::getVillageForBed(const TilePos &head)
{
	for (AUTO_VAR(it, villages.begin()); it != villages.end(); ++it)
	{
		if ((*it)->hasBed(head)) return *it;
	}
	return nullptr;
}

bool Villages::ownsWorkstation(const TilePos &pos, const Villager *villager)
{
	AUTO_VAR(it, workstationOwners.find(pos));
	return it != workstationOwners.end() && it->second.lock().get() == villager;
}

void Villages::updateWorkstationPois()
{
	for (AUTO_VAR(it, workstationPois.begin()); it != workstationPois.end(); )
	{
		const TilePos &site = it->first;
		if (level->reallyHasChunk(site.x >> 4, site.z >> 4) &&
			workstationKey(level->getTile(site.x, site.y, site.z)) != it->second)
		{
			workstationOwners.erase(site);
			workstationPois.erase(it++);
			markChanged();
		}
		else
		{
			++it;
		}
	}
}

#endif

void Villages::cluster()
{
	// note doesn't merge or split existing villages
	//for (int i = 0; i < unclustered.size(); ++i)
	for(AUTO_VAR(it, unclustered.begin()); it != unclustered.end(); ++it)
	{
		shared_ptr<DoorInfo> di = *it; //unclustered.get(i);

		bool found = false;
		//for (Village village : villages)
		for(AUTO_VAR(itV, villages.begin()); itV != villages.end(); ++itV)
		{
			shared_ptr<Village> village = *itV;
			int dist = (int) village->getCenter()->distSqr(di->x, di->y, di->z);
			int radius = MaxDoorDist + village->getRadius();
			if (dist > radius * radius) continue;
			village->addDoorInfo(di);
			found = true;
			break;
		}
		if (found) continue;

		// create new Village
		shared_ptr<Village> village = shared_ptr<Village>(new Village(level));
		village->addDoorInfo(di);
		villages.push_back(village);
		setDirty();
	}
	unclustered.clear();
}

void Villages::addDoorInfos(Pos *pos)
{
	int scanX = 16, scanY = 4, scanZ = 16;
	for (int xx = pos->x - scanX; xx < pos->x + scanX; xx++)
	{
		for (int yy = pos->y - scanY; yy < pos->y + scanY; yy++)
		{
			for (int zz = pos->z - scanZ; zz < pos->z + scanZ; zz++)
			{
				if (isDoor(xx, yy, zz))
				{
					shared_ptr<DoorInfo> currentDoor = getDoorInfo(xx, yy, zz);
					if (currentDoor == NULL) createDoorInfo(xx, yy, zz);
					else currentDoor->timeStamp = _tick;
				}
			}
		}
	}
}

shared_ptr<DoorInfo> Villages::getDoorInfo(int x, int y, int z)
{
	//for (DoorInfo di : unclustered)
	for(AUTO_VAR(it,unclustered.begin()); it != unclustered.end(); ++it)
	{
		shared_ptr<DoorInfo> di = *it;
		if (di->x == x && di->z == z && abs(di->y - y) <= 1) return di;
	}
	//for (Village v : villages)
	for(AUTO_VAR(it,villages.begin()); it != villages.end(); ++it)
	{
		shared_ptr<Village> v = *it;
		shared_ptr<DoorInfo> di = v->getDoorInfo(x, y, z);
		if (di != NULL) return di;
	}
	return nullptr;
}

void Villages::createDoorInfo(int x, int y, int z)
{
	int dir = ((DoorTile *) Tile::door_wood)->getDir(level, x, y, z);
	if (dir == 0 || dir == 2)
	{
		int canSeeX = 0;
		for (int i = -5; i < 0; ++i)
			if (level->canSeeSky(x + i, y, z)) canSeeX--;
		for (int i = 1; i <= 5; ++i)
			if (level->canSeeSky(x + i, y, z)) canSeeX++;
		if (canSeeX != 0) unclustered.push_back(shared_ptr<DoorInfo>(new DoorInfo(x, y, z, canSeeX > 0 ? -2 : 2, 0, _tick)));
	}
	else
	{
		int canSeeZ = 0;
		for (int i = -5; i < 0; ++i)
			if (level->canSeeSky(x, y, z + i)) canSeeZ--;
		for (int i = 1; i <= 5; ++i)
			if (level->canSeeSky(x, y, z + i)) canSeeZ++;
		if (canSeeZ != 0) unclustered.push_back(shared_ptr<DoorInfo>(new DoorInfo(x, y, z, 0, canSeeZ > 0 ? -2 : 2, _tick)));
	}
}

bool Villages::hasQuery(int x, int y, int z)
{
	//for (Pos pos : queries)
	for(AUTO_VAR(it, queries.begin()); it != queries.end(); ++it)
	{
		Pos *pos = *it;
		if (pos->x == x && pos->y == y && pos->z == z) return true;
	}
	return false;
}

bool Villages::isDoor(int x, int y, int z)
{
	int tileId = level->getTile(x, y, z);
	return tileId == Tile::door_wood_Id;
}

void Villages::load(CompoundTag *tag)
{
#ifdef ENABLE_VILLAGE_PILLAGE
	tag = dynamic_cast<CompoundTag *>(tag->get(L"LceVillager114"));
	if (tag == NULL || dynamic_cast<IntTag *>(tag->get(L"Version")) == NULL || tag->getInt(L"Version") != 1)
	{
		poiSaveWritable = false;
		return;
	}
	ListTag<Tag> *villageTags = dynamic_cast<ListTag<Tag> *>(tag->get(L"Villages"));
	ListTag<Tag> *workstationTags = dynamic_cast<ListTag<Tag> *>(tag->get(L"Workstations"));
	if (workstationTags != NULL)
	{
		for (int i = 0; i < workstationTags->size(); ++i)
		{
			CompoundTag *site = dynamic_cast<CompoundTag *>(workstationTags->get(i));
			TilePos pos(0, 0, 0);
			if (VillagePoi::loadPosition(site, pos) && dynamic_cast<StringTag *>(site->get(L"Key")) != NULL)
			{
				const wstring key = site->getString(L"Key");
				if (!key.empty()) workstationPois.insert(make_pair(pos, key));
			}
		}
	}
	if (villageTags == NULL) return;
	if (dynamic_cast<IntTag *>(tag->get(L"Tick")) != NULL) _tick = tag->getInt(L"Tick");
#else
	ListTag<CompoundTag> *villageTags = (ListTag<CompoundTag> *) tag->getList(L"Villages");
	_tick = tag->getInt(L"Tick");
#endif
	for (int i = 0; i < villageTags->size(); i++)
	{
		CompoundTag *compoundTag = dynamic_cast<CompoundTag *>(villageTags->get(i));
		if (compoundTag == NULL) continue;
		shared_ptr<Village> village = shared_ptr<Village>(new Village());
		village->readAdditionalSaveData(compoundTag);
		villages.push_back(village);
	}
}

void Villages::save(CompoundTag *tag)
{
#ifdef ENABLE_VILLAGE_PILLAGE
	CompoundTag *poi = new CompoundTag();
	tag->putCompound(L"LceVillager114", poi);
	tag = poi;
	tag->putInt(L"Version", 1);
	ListTag<Tag> *workstationTags = new ListTag<Tag>(L"Workstations");
	for (AUTO_VAR(it, workstationPois.begin()); it != workstationPois.end(); ++it)
	{
		CompoundTag *site = VillagePoi::savePosition(it->first);
		site->putString(L"Key", it->second);
		workstationTags->add(site);
	}
	tag->put(L"Workstations", workstationTags);
	ListTag<Tag> *villageTags = new ListTag<Tag>(L"Villages");
#else
	ListTag<CompoundTag> *villageTags = new ListTag<CompoundTag>(L"Villages");
#endif
	tag->putInt(L"Tick", _tick);
	//for (Village village : villages)
	for(AUTO_VAR(it, villages.begin()); it != villages.end(); ++it)
	{
		shared_ptr<Village> village = *it;
		CompoundTag *villageTag = new CompoundTag(L"Village");
		village->addAdditonalSaveData(villageTag);
		villageTags->add(villageTag);
	}
	tag->put(L"Villages", villageTags);
}
