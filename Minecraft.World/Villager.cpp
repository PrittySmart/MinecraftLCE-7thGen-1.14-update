#include "stdafx.h"
#include "com.mojang.nbt.h"
#include "net.minecraft.world.entity.ai.goal.h"
#include "net.minecraft.world.entity.ai.navigation.h"
#include "net.minecraft.world.entity.ai.village.h"
#include "net.minecraft.world.entity.monster.h"
#include "net.minecraft.world.entity.player.h"
#include "net.minecraft.world.effect.h"
#include "net.minecraft.world.entity.h"
#include "net.minecraft.world.damagesource.h"
#include "net.minecraft.world.item.h"
#include "net.minecraft.world.item.enchantment.h"
#include "net.minecraft.world.item.trading.h"
#include "net.minecraft.world.level.tile.h"
#include "net.minecraft.world.level.h"
#include "LevelChunk.h"
#include "..\Minecraft.Client\Textures.h"
#include "Villager.h"
#ifdef ENABLE_VILLAGE_PILLAGE
#include "Villager114/VillagePoi.h"
#include "Villager114/VillagerRoutineGoal.h"
#include "Villager114/WorkstationRegistry.h"
#include "Villager114/TradeProgress.h"
#endif

#ifndef ENABLE_VILLAGE_PILLAGE
unordered_map<int, pair<int,int> > Villager::MIN_MAX_VALUES;
unordered_map<int, pair<int,int> > Villager::MIN_MAX_PRICES;
#endif

namespace
{
	const int WORKSTATION_SEARCH_RADIUS = 6;
	const int WORKSTATION_SEARCH_HEIGHT = 2;
	const int WORKSTATION_KEEP_RADIUS = 16;
	const int WORKSTATION_CHUNK_SPAN = 2 * WORKSTATION_SEARCH_RADIUS / 16 + 2;
	const int WORKSTATION_SEARCH_WIDTH = 2 * WORKSTATION_SEARCH_RADIUS + 1;
	const int WORKSTATION_SEARCH_DEPTH = 2 * WORKSTATION_SEARCH_HEIGHT + 1;

	struct WorkstationOffset
	{
		signed char dx;
		signed char dy;
		signed char dz;
		unsigned char distanceSquared;
	};

	WorkstationOffset workstationOffsets[WORKSTATION_SEARCH_WIDTH * WORKSTATION_SEARCH_WIDTH * WORKSTATION_SEARCH_DEPTH];
	int workstationOffsetCount = 0;

	bool compareWorkstationOffsets(const WorkstationOffset &left, const WorkstationOffset &right)
	{
		if (left.distanceSquared != right.distanceSquared) return left.distanceSquared < right.distanceSquared;
		// Preserve the original X, Z, Y ordering of equally distant sites.
		if (left.dx != right.dx) return left.dx < right.dx;
		if (left.dz != right.dz) return left.dz < right.dz;
		return left.dy < right.dy;
	}

	void initWorkstationOffsets()
	{
		workstationOffsetCount = 0;
		for (int dx = -WORKSTATION_SEARCH_RADIUS; dx <= WORKSTATION_SEARCH_RADIUS; ++dx)
		{
			for (int dz = -WORKSTATION_SEARCH_RADIUS; dz <= WORKSTATION_SEARCH_RADIUS; ++dz)
			{
				for (int dy = -WORKSTATION_SEARCH_HEIGHT; dy <= WORKSTATION_SEARCH_HEIGHT; ++dy)
				{
					const int distance = dx * dx + dy * dy + dz * dz;
					if (distance > WORKSTATION_SEARCH_RADIUS * WORKSTATION_SEARCH_RADIUS) continue;

					WorkstationOffset &offset = workstationOffsets[workstationOffsetCount++];
					offset.dx = static_cast<signed char>(dx);
					offset.dy = static_cast<signed char>(dy);
					offset.dz = static_cast<signed char>(dz);
					offset.distanceSquared = static_cast<unsigned char>(distance);
				}
			}
		}
		std::sort(workstationOffsets, workstationOffsets + workstationOffsetCount, compareWorkstationOffsets);
	}

	int getWorkstationProfession(int tile)
	{
		switch (tile)
		{
		case Tile::farmland_Id:     return Villager::PROFESSION_FARMER;
		case Tile::bookshelf_Id:    return Villager::PROFESSION_LIBRARIAN;
		case Tile::brewingStand_Id: return Villager::PROFESSION_PRIEST;
		case Tile::furnace_Id:
		case Tile::furnace_lit_Id:  return Villager::PROFESSION_SMITH;
		case Tile::cauldron_Id:     return Villager::PROFESSION_BUTCHER;
#ifdef ENABLE_VILLAGE_PILLAGE
		default:                   return WorkstationRegistry::professionForTile(tile);
#else
		default:                   return Villager::PROFESSION_UNEMPLOYED;
#endif
		}
	}
}

Villager::Villager(Level *level) : AgableMob(level), workstation(0, 0, 0)
#ifdef ENABLE_VILLAGE_PILLAGE
	, homeBed(0, 0, 0), hasHomeBed(false), lastRestockDay(0), lastRestockShift(-1),
	tradeExperience(0), unlockedTradeRanks(0), unsupportedRoutineData(NULL)
#endif
{
	// 4J Stu - This function call had to be moved here from the Entity ctor to ensure that
	// the derived version of the function is called
	this->defineSynchedData();

	// 4J Stu - This function call had to be moved here from the Entity ctor to ensure that the derived version of the function is called
	health = getMaxHealth();

	setSize(.6f, 1.8f);

	runSpeed = 0.5f;

	villageUpdateInterval = 0;
	inLove = false;
	chasing = false;
	village = weak_ptr<Village>();

	hasWorkstation = false;
	professionLocked = false;
	tradingPlayer = weak_ptr<Player>();
	offers = NULL;
#ifndef ENABLE_VILLAGE_PILLAGE
	updateMerchantTimer = 0;
	addRecipeOnUpdate = false;
    lastPlayerTradeName = L"";
	baseRecipeChanceMod = 0.0f;
#endif
	riches = 0;
    rewardPlayersOnFirstVillage = false;

	getNavigation()->setCanOpenDoors(true);
	getNavigation()->setAvoidWater(true);

	goalSelector.addGoal(0, new FloatGoal(this));
	goalSelector.addGoal(1, new AvoidPlayerGoal(this, typeid(Zombie), 8, 0.3f, 0.35f));
	goalSelector.addGoal(1, new TradeWithPlayerGoal(this));
	goalSelector.addGoal(1, new LookAtTradingPlayerGoal(this));
#ifndef ENABLE_VILLAGE_PILLAGE
	goalSelector.addGoal(2, new MoveIndoorsGoal(this));
	goalSelector.addGoal(3, new RestrictOpenDoorGoal(this));
#else
	goalSelector.addGoal(3, new VillagerRoutineGoal(this));
#endif
	goalSelector.addGoal(4, new OpenDoorGoal(this, true));
	goalSelector.addGoal(5, new MoveTowardsRestrictionGoal(this, 0.3f));
	goalSelector.addGoal(6, new MakeLoveGoal(this));
	goalSelector.addGoal(7, new TakeFlowerGoal(this));
	goalSelector.addGoal(8, new PlayGoal(this, 0.32f));
	goalSelector.addGoal(9, new InteractGoal(this, typeid(Player), 3, 1.f));
	goalSelector.addGoal(9, new InteractGoal(this, typeid(Villager), 5, 0.02f));
	goalSelector.addGoal(9, new RandomStrollGoal(this, 0.3f));
	goalSelector.addGoal(10, new LookAtPlayerGoal(this, typeid(Mob), 8));
}

Villager::~Villager()
{
	delete offers;
#ifdef ENABLE_VILLAGE_PILLAGE
	delete unsupportedRoutineData;
#endif
}

bool Villager::useNewAi()
{
	return true;
}

void Villager::serverAiMobStep()
{
	if (--villageUpdateInterval <= 0)
	{
		level->villages->queryUpdateAround(Mth::floor(x), Mth::floor(y), Mth::floor(z));
		villageUpdateInterval = 70 + random->nextInt(50);

		shared_ptr<Village> _village = level->villages->getClosestVillage(Mth::floor(x), Mth::floor(y), Mth::floor(z), Villages::MaxDoorDist);
		village = _village;
		if (_village == NULL) clearRestriction();
		else
		{
			Pos *center = _village->getCenter();
			restrictTo(center->x, center->y, center->z, (int)((float)_village->getRadius() * 0.6f));
			if (rewardPlayersOnFirstVillage)
			{
				rewardPlayersOnFirstVillage = false;
				_village->rewardAllPlayers(5);
			}
		}
#ifdef ENABLE_VILLAGE_PILLAGE
		if (getSleepDirection() >= 4) refreshHomeBed();
		if (getSleepDirection() >= 4 && !isBaby() && !isTrading())
#else
		if (!isBaby() && !isTrading())
#endif
		{
			updateWorkstation();
		}
	}

#ifndef ENABLE_VILLAGE_PILLAGE
	if (!isTrading() && updateMerchantTimer > 0)
	{
		updateMerchantTimer--;
		if (updateMerchantTimer <= 0)
		{
			if (addRecipeOnUpdate)
			{
				// improve max uses for all obsolete recipes
				if (offers->size() > 0)
				{
					//for (MerchantRecipe recipe : offers)
					for(AUTO_VAR(it, offers->begin()); it != offers->end(); ++it)
					{
						MerchantRecipe *recipe = *it;
						if (recipe->isDeprecated())
						{
							recipe->increaseMaxUses(random->nextInt(6) + random->nextInt(6) + 2);
						}
					}
				}
				addOffers(1);
				addRecipeOnUpdate = false;

				if (village.lock() != NULL && !lastPlayerTradeName.empty())
				{
					level->broadcastEntityEvent(shared_from_this(), EntityEvent::VILLAGER_HAPPY);
					village.lock()->modifyStanding(lastPlayerTradeName, 1);
				}
			}
			addEffect(new MobEffectInstance(MobEffect::regeneration->id, SharedConstants::TICKS_PER_SECOND * 10, 0));
		}
	}
#endif

	AgableMob::serverAiMobStep();
}

void Villager::updateWorkstation()
{
	Villages *worksites = level->villages.get();
	const int currentProfession = getProfession();
	const int blockX = Mth::floor(x);
	const int blockY = Mth::floor(y);
	const int blockZ = Mth::floor(z);
	shared_ptr<Villager> self = dynamic_pointer_cast<Villager>(shared_from_this());

	if (hasWorkstation)
	{
		const double dx = static_cast<double>(workstation.x) - blockX;
		const double dy = static_cast<double>(workstation.y) - blockY;
		const double dz = static_cast<double>(workstation.z) - blockZ;
		if (dx * dx + dy * dy + dz * dz <= WORKSTATION_KEEP_RADIUS * WORKSTATION_KEEP_RADIUS)
		{
			// A neighboring chunk may unload. Revalidate its block when it loads.
			if (!level->reallyHasChunk(workstation.x >> 4, workstation.z >> 4)) return;
			int profession = getWorkstationProfession(level->getTile(workstation.x, workstation.y, workstation.z));
			if (profession != PROFESSION_UNEMPLOYED && profession == currentProfession &&
				worksites->claimWorkstation(workstation, self))
			{
				return;
			}
		}

		worksites->releaseWorkstation(workstation, this);
		hasWorkstation = false;
	}

	if (!professionLocked && currentProfession != PROFESSION_UNEMPLOYED)
	{
		setProfession(PROFESSION_UNEMPLOYED);
		delete offers;
		offers = NULL;
	}

	// Resolve each candidate's chunk on demand so a nearby match can end the search early.
	const int firstChunkX = (blockX - WORKSTATION_SEARCH_RADIUS) >> 4;
	const int firstChunkZ = (blockZ - WORKSTATION_SEARCH_RADIUS) >> 4;
	LevelChunk *chunks[WORKSTATION_CHUNK_SPAN][WORKSTATION_CHUNK_SPAN];
	bool checked[WORKSTATION_CHUNK_SPAN][WORKSTATION_CHUNK_SPAN] = { { false } };
	for (int i = 0; i < workstationOffsetCount; ++i)
	{
		const WorkstationOffset &offset = workstationOffsets[i];
		TilePos pos(blockX + offset.dx, blockY + offset.dy, blockZ + offset.dz);
		if (pos.x < -Level::MAX_LEVEL_SIZE || pos.x >= Level::MAX_LEVEL_SIZE ||
			pos.z < -Level::MAX_LEVEL_SIZE || pos.z >= Level::MAX_LEVEL_SIZE ||
			pos.y < Level::minBuildHeight || pos.y >= Level::maxBuildHeight)
		{
			continue;
		}

		const int cx = pos.x >> 4;
		const int cz = pos.z >> 4;
		const int ix = cx - firstChunkX;
		const int iz = cz - firstChunkZ;
		LevelChunk *&chunk = chunks[ix][iz];
		if (!checked[ix][iz])
		{
			chunk = level->reallyHasChunk(cx, cz) ? level->getChunk(cx, cz) : NULL;
			checked[ix][iz] = true;
		}
		if (chunk == NULL) continue;

		const int profession = getWorkstationProfession(chunk->getTile(pos.x & 15, pos.y, pos.z & 15));
		if (profession == PROFESSION_UNEMPLOYED || (professionLocked && profession != currentProfession)) continue;
		if (!worksites->claimWorkstation(pos, self)) continue;

		workstation = pos;
		hasWorkstation = true;
		setProfession(profession);
		return;
	}
}

#ifdef ENABLE_VILLAGE_PILLAGE

void Villager::rememberHomeBed(const TilePos &bed)
{
	homeBed = bed;
	hasHomeBed = true;
}

void Villager::refreshHomeBed()
{
	shared_ptr<Villager> self = dynamic_pointer_cast<Villager>(shared_from_this());
	if (hasHomeBed)
	{
		shared_ptr<Village> ownerVillage = homeVillage.lock();
		if (ownerVillage == NULL) ownerVillage = level->villages->getVillageForBed(homeBed);
		const double dx = x - homeBed.x;
		const double dy = y - homeBed.y;
		const double dz = z - homeBed.z;
		if (dx * dx + dy * dy + dz * dz < 32 * 32)
		{
			const VillagePoi::BedState state = VillagePoi::bedState(level, homeBed);
			if (state != VillagePoi::Missing)
			{
				// A saved home may need a scan before its village is available.
				if (ownerVillage == NULL) return;
				if (ownerVillage->claimBed(homeBed, self))
				{
					homeVillage = ownerVillage;
					return;
				}
			}
		}
		if (ownerVillage != NULL) ownerVillage->releaseBed(homeBed, this);
		hasHomeBed = false;
		homeVillage.reset();
	}

	shared_ptr<Village> nearby = village.lock();
	if (nearby != NULL && nearby->claimNearestBed(self, homeBed))
	{
		hasHomeBed = true;
		homeVillage = nearby;
	}
}

bool Villager::getUsableWorkstation(TilePos &pos)
{
	if (!hasWorkstation || !VillagePoi::isValidPosition(workstation) ||
		!level->reallyHasChunk(workstation.x >> 4, workstation.z >> 4) ||
		!level->villages->ownsWorkstation(workstation, this)) return false;

	const int profession = getWorkstationProfession(level->getTile(workstation.x, workstation.y, workstation.z));
	if (profession == PROFESSION_UNEMPLOYED || profession != getProfession()) return false;
	pos = workstation;
	return true;
}

int Villager::getSleepDirection()
{
	return entityData->getByte(DATA_SLEEP_DIRECTION_ID);
}

void Villager::updateSize(bool isBaby)
{
	if (getSleepDirection() < 4)
	{
		const float scale = isBaby ? 0.5f : 1.0f;
		PathfinderMob::setSize(.6f * scale, .3f * scale);
		return;
	}
	AgableMob::updateSize(isBaby);
}

bool Villager::canSleepInHomeBed()
{
	shared_ptr<Village> currentHome = homeVillage.lock();
	if (!hasHomeBed || currentHome == NULL || !currentHome->ownsBed(homeBed, this) ||
		homeBed.y >= Level::maxBuildHeight - 1 ||
		VillagePoi::bedState(level, homeBed) != VillagePoi::Free) return false;

	const int direction = BedTile::getDirection(level->getData(homeBed.x, homeBed.y, homeBed.z));
	if (getSleepDirection() < 4 && getSleepDirection() != direction) return false;
	const int footX = homeBed.x - BedTile::HEAD_DIRECTION_OFFSETS[direction][0];
	const int footZ = homeBed.z - BedTile::HEAD_DIRECTION_OFFSETS[direction][1];
	return level->isEmptyTile(homeBed.x, homeBed.y + 1, homeBed.z) &&
		level->isEmptyTile(footX, homeBed.y + 1, footZ);
}

bool Villager::sleepInHomeBed()
{
	if (!canSleepInHomeBed()) return false;
	const int direction = BedTile::getDirection(level->getData(homeBed.x, homeBed.y, homeBed.z));
	getNavigation()->stop();
	entityData->set(DATA_SLEEP_DIRECTION_ID, static_cast<byte>(direction));
	updateSize(isBaby());
	holdBedPose();
	return true;
}

void Villager::holdBedPose()
{
	const int direction = getSleepDirection();
	xd = yd = zd = 0;
	setSpeed(0.0f);
	setPos(homeBed.x + 0.5 - BedTile::HEAD_DIRECTION_OFFSETS[direction][0] * 0.5,
		homeBed.y + 0.5625, homeBed.z + 0.5 - BedTile::HEAD_DIRECTION_OFFSETS[direction][1] * 0.5);
}

void Villager::wakeFromBed()
{
	entityData->set(DATA_SLEEP_DIRECTION_ID, static_cast<byte>(4));
	updateSize(isBaby());
	TilePos stand(0, 0, 0);
	if (VillagerRoutineGoal::findStandingSpot(level, homeBed, 2, x, y, z, stand))
	{
		setPos(stand.x + 0.5, stand.y, stand.z + 0.5);
	}
}

void Villager::restockAtWorksite(__int64 day, int shift)
{
	if (isTrading() || offers == NULL || (lastRestockDay == day && lastRestockShift >= shift)) return;

	bool restocked = false;
	for (AUTO_VAR(it, offers->begin()); it != offers->end(); ++it)
	{
		if ((*it)->getUses() == 0) continue;
		(*it)->restock();
		restocked = true;
	}
	if (restocked)
	{
		lastRestockDay = day;
		lastRestockShift = shift;
		level->broadcastEntityEvent(shared_from_this(), EntityEvent::VILLAGER_HAPPY);
	}
}

int Villager::getTradeExperience()
{
	return tradeExperience;
}

void Villager::refreshRankOffers()
{
	if (offers == NULL)
	{
		offers = new MerchantRecipeList();
		unlockedTradeRanks = 0;
	}
	const int availableRanks = TradeProgress::describe(tradeExperience).rank + 1;
	while (unlockedTradeRanks < availableRanks)
	{
		TradeProgress::appendRankOffers(*offers, getProfession(), unlockedTradeRanks);
		++unlockedTradeRanks;
	}
}

#endif

bool Villager::interact(shared_ptr<Player> player)
{
	// [EB]: Truly dislike this code but I don't see another easy way
	shared_ptr<ItemInstance> item = player->inventory->getSelected();
	bool holdingSpawnEgg = item != NULL && item->id == Item::monsterPlacer_Id;

#ifdef ENABLE_VILLAGE_PILLAGE
	if (getSleepDirection() < 4) return AgableMob::interact(player);
#endif
	if (!holdingSpawnEgg && isAlive() && !isTrading() && !isBaby() && player->containerMenu == player->inventoryMenu)
	{
		if (!level->isClientSide)
		{
			updateWorkstation();
			if (getProfession() == PROFESSION_UNEMPLOYED)
			{
				playSound(eSoundType_MOB_VILLAGER_NO, getSoundVolume(), getVoicePitch());
				return true;
			}
#ifdef ENABLE_VILLAGE_PILLAGE
			// Keep offer indices stable until this trade session closes.
			refreshRankOffers();
#endif
			// note: stop() logic is controlled by trading ai goal
			setTradingPlayer(player);
			player->openTrading(dynamic_pointer_cast<Merchant>(shared_from_this()));
		}
		return true;
	}
	return AgableMob::interact(player);
}

void Villager::defineSynchedData()
{
	AgableMob::defineSynchedData();
	entityData->define(DATA_PROFESSION_ID, static_cast<int>(PROFESSION_UNEMPLOYED));
#ifdef ENABLE_VILLAGE_PILLAGE
	entityData->define(DATA_SLEEP_DIRECTION_ID, static_cast<byte>(4));
#endif
}

int Villager::getMaxHealth()
{
	return 20;
}

void Villager::addAdditonalSaveData(CompoundTag *tag)
{
	AgableMob::addAdditonalSaveData(tag);
	tag->putInt(L"Profession", getProfession());
#ifdef ENABLE_VILLAGE_PILLAGE
	if (unsupportedRoutineData != NULL)
	{
		tag->put(L"LceVillager114", unsupportedRoutineData->copy());
	}
	else
	{
		CompoundTag *routine = new CompoundTag();
		routine->putInt(L"Version", 1);
		routine->putBoolean(L"ProfessionLocked", professionLocked);
		if (hasWorkstation) routine->putCompound(L"Workstation", VillagePoi::savePosition(workstation));
		if (hasHomeBed) routine->putCompound(L"Home", VillagePoi::savePosition(homeBed));
		routine->putLong(L"RestockDay", lastRestockDay);
		routine->putInt(L"RestockShift", lastRestockShift);
		const TradeProgress::SavedProgress progress = { tradeExperience, unlockedTradeRanks };
		TradeProgress::writeSaveData(*routine, progress);
		tag->putCompound(L"LceVillager114", routine);
	}
#else
	tag->putBoolean(L"ProfessionLocked", professionLocked);
	if (hasWorkstation)
	{
		CompoundTag *site = new CompoundTag(L"Workstation");
		site->putInt(L"X", workstation.x);
		site->putInt(L"Y", workstation.y);
		site->putInt(L"Z", workstation.z);
		tag->putCompound(L"Workstation", site);
	}
#endif
	tag->putInt(L"Riches", riches);
	if (offers != NULL)
	{
		tag->putCompound(L"Offers", offers->createTag());
	}
}

void Villager::readAdditionalSaveData(CompoundTag *tag)
{
#ifdef ENABLE_VILLAGE_PILLAGE
	entityData->set(DATA_SLEEP_DIRECTION_ID, static_cast<byte>(4));
#endif
	AgableMob::readAdditionalSaveData(tag);
	riches = tag->getInt(L"Riches");
	delete offers;
	offers = NULL;
	if (tag->contains(L"Offers"))
	{
		offers = new MerchantRecipeList(tag->getCompound(L"Offers"));
	}
	// Older saves cannot distinguish viewing offers from a completed trade.
#ifdef ENABLE_VILLAGE_PILLAGE
	delete unsupportedRoutineData;
	unsupportedRoutineData = NULL;
	hasHomeBed = false;
	homeVillage.reset();
	lastRestockDay = 0;
	lastRestockShift = -1;
	tradeExperience = 0;
	unlockedTradeRanks = 0;

	CompoundTag *routine = dynamic_cast<CompoundTag *>(tag->get(L"LceVillager114"));
	CompoundTag *source = tag;
	if (routine != NULL)
	{
		if (dynamic_cast<IntTag *>(routine->get(L"Version")) != NULL && routine->getInt(L"Version") == 1)
		{
			source = routine;
			hasHomeBed = VillagePoi::loadPosition(dynamic_cast<CompoundTag *>(routine->get(L"Home")), homeBed);
			if (dynamic_cast<LongTag *>(routine->get(L"RestockDay")) != NULL &&
				dynamic_cast<IntTag *>(routine->get(L"RestockShift")) != NULL)
			{
				const int shift = routine->getInt(L"RestockShift");
				if (shift == 0 || shift == 1)
				{
					lastRestockDay = routine->getLong(L"RestockDay");
					lastRestockShift = shift;
				}
			}
			const TradeProgress::SavedProgress progress = TradeProgress::readSaveData(*routine, offers != NULL && !offers->empty());
			tradeExperience = progress.experience;
			unlockedTradeRanks = progress.unlockedRanks;
		}
		else
		{
			unsupportedRoutineData = static_cast<CompoundTag *>(routine->copy());
		}
	}

	professionLocked = dynamic_cast<ByteTag *>(source->get(L"ProfessionLocked")) != NULL
		? source->getBoolean(L"ProfessionLocked") : (offers != NULL && !offers->empty());
	if (tradeExperience > 0) professionLocked = true;
	const int profession = dynamic_cast<IntTag *>(tag->get(L"Profession")) != NULL ? tag->getInt(L"Profession") : PROFESSION_UNEMPLOYED;
	hasWorkstation = profession >= PROFESSION_FARMER && profession < PROFESSION_MAX &&
		VillagePoi::loadPosition(dynamic_cast<CompoundTag *>(source->get(L"Workstation")), workstation);
#else
	professionLocked = tag->contains(L"ProfessionLocked") ? tag->getBoolean(L"ProfessionLocked") : (offers != NULL && !offers->empty());
	int profession = tag->contains(L"Profession") ? tag->getInt(L"Profession") : PROFESSION_UNEMPLOYED;
	hasWorkstation = profession >= PROFESSION_FARMER && profession < PROFESSION_MAX && tag->contains(L"Workstation");
	if (hasWorkstation)
	{
		CompoundTag *site = tag->getCompound(L"Workstation");
		workstation = TilePos(site->getInt(L"X"), site->getInt(L"Y"), site->getInt(L"Z"));
	}
#endif
	setProfession(professionLocked || hasWorkstation ? profession : PROFESSION_UNEMPLOYED);
}

int Villager::getTexture()
{
	// 4J Made switch
	switch(getProfession())
	{
	case PROFESSION_FARMER:
		return TN_MOB_VILLAGER_FARMER; // 4J was "/mob/villager/farmer.png";
		break;
	case PROFESSION_LIBRARIAN:
		return TN_MOB_VILLAGER_LIBRARIAN; // 4J was "/mob/villager/librarian.png";
		break;
	case PROFESSION_PRIEST:
		return TN_MOB_VILLAGER_PRIEST; // 4J was "/mob/villager/priest.png";
		break;
	case PROFESSION_SMITH:
		return TN_MOB_VILLAGER_SMITH; // 4J was "/mob/villager/smith.png";
		break;
	case PROFESSION_BUTCHER:
		return TN_MOB_VILLAGER_BUTCHER; // 4J was "/mob/villager/butcher.png";
		break;
	case PROFESSION_UNEMPLOYED:
		return TN_MOB_VILLAGER_VILLAGER;
	}

	return AgableMob::getTexture();
}

bool Villager::removeWhenFarAway()
{
	return false;
}

int Villager::getAmbientSound()
{
	 if(isTrading())
	{
		return eSoundType_MOB_VILLAGER_HAGGLE;
	}
	return eSoundType_MOB_VILLAGER_IDLE;
}

int Villager::getHurtSound()
{
	return eSoundType_MOB_VILLAGER_HIT;
}

int Villager::getDeathSound()
{
	return eSoundType_MOB_VILLAGER_DEATH;
}

void Villager::setProfession(int profession)
{
	if (profession < PROFESSION_UNEMPLOYED || profession >= PROFESSION_MAX) profession = PROFESSION_UNEMPLOYED;
	entityData->set(DATA_PROFESSION_ID, profession);
}

int Villager::getProfession()
{
	return entityData->getInteger(DATA_PROFESSION_ID);
}

bool Villager::isInLove()
{
	return inLove;
}

void Villager::setInLove(bool inLove)
{
	this->inLove = inLove;
}

void Villager::setChasing(bool chasing)
{
	this->chasing = chasing;
}

bool Villager::isChasing()
{
	return chasing;
}

void Villager::setLastHurtByMob(shared_ptr<Mob> mob)
{
	AgableMob::setLastHurtByMob(mob);
	shared_ptr<Village> _village = village.lock();
	if (_village != NULL && mob != NULL)
	{
		_village->addAggressor(mob);

		shared_ptr<Player> player = dynamic_pointer_cast<Player>(mob);
		if (player)
		{
			int amount = -1;
			if (isBaby())
			{
				amount = -3;
			}
			_village->modifyStanding(player->getName(), amount);
			if (isAlive())
			{
				level->broadcastEntityEvent(shared_from_this(), EntityEvent::VILLAGER_ANGRY);
			}
		}
	}
}

void Villager::die(DamageSource *source)
{
	shared_ptr<Village> _village = village.lock();
	if (_village != NULL)
	{
		shared_ptr<Entity> sourceEntity = source->getEntity();
		if (sourceEntity != NULL)
		{
			if ((sourceEntity->GetType() & eTYPE_PLAYER) == eTYPE_PLAYER)
			{
				shared_ptr<Player> player = dynamic_pointer_cast<Player>(sourceEntity);
				_village->modifyStanding(player->getName(), -2);
			}
			else if ((sourceEntity->GetType() & eTYPE_ENEMY) == eTYPE_ENEMY)
			{
				_village->resetNoBreedTimer();
			}
		}
		else if (sourceEntity == NULL)
		{
			// if the villager was killed by the world (such as lava or falling), blame
			// the nearest player by not reproducing for a while
			shared_ptr<Player> nearestPlayer = level->getNearestPlayer(shared_from_this(), 16.0f);
			if (nearestPlayer != NULL)
			{
				_village->resetNoBreedTimer();
			}
		}
	}

	AgableMob::die(source);
}

void Villager::setTradingPlayer(shared_ptr<Player> player)
{
	tradingPlayer = weak_ptr<Player>(player);
}

shared_ptr<Player> Villager::getTradingPlayer()
{
	return tradingPlayer.lock();
}

bool Villager::isTrading()
{
	return tradingPlayer.lock() != NULL;
}

void Villager::notifyTrade(MerchantRecipe *activeRecipe)
{
	activeRecipe->increaseUses();
	professionLocked = true;
	ambientSoundTime = -getAmbientSoundInterval();
	playSound(eSoundType_MOB_VILLAGER_YES, getSoundVolume(), getVoicePitch());

#ifdef ENABLE_VILLAGE_PILLAGE
	if (!level->isClientSide)
	{
		const int previousRank = TradeProgress::describe(tradeExperience).rank;
		tradeExperience = TradeProgress::experienceAfterTrade(tradeExperience, activeRecipe);
		if (TradeProgress::describe(tradeExperience).rank > previousRank)
		{
			level->broadcastEntityEvent(shared_from_this(), EntityEvent::VILLAGER_HAPPY);
			shared_ptr<Village> currentVillage = village.lock();
			shared_ptr<Player> customer = getTradingPlayer();
			if (currentVillage != NULL && customer != NULL)
			{
				currentVillage->modifyStanding(customer->getName(), 1);
			}
		}
	}
#else
	// Trading the newest offer queues another offer.
	if (activeRecipe->isSame(offers->at(offers->size() - 1)))
	{
		updateMerchantTimer = SharedConstants::TICKS_PER_SECOND * 2;
		addRecipeOnUpdate = true;
		if (tradingPlayer.lock() != NULL)
		{
			lastPlayerTradeName = tradingPlayer.lock()->getName();
		}
		else
		{
			lastPlayerTradeName = L"";
		}
	}
#endif

	if (activeRecipe->getBuyAItem()->id == Item::emerald_Id)
	{
		riches += activeRecipe->getBuyAItem()->count;
	}
}

void Villager::notifyTradeUpdated(shared_ptr<ItemInstance> item)
{
	if (!level->isClientSide && (ambientSoundTime > (-getAmbientSoundInterval() + SharedConstants::TICKS_PER_SECOND)))
	{
		ambientSoundTime = -getAmbientSoundInterval();
		if (item != NULL)
		{
			playSound(eSoundType_MOB_VILLAGER_YES, getSoundVolume(), getVoicePitch());
		}
		else
		{
			playSound(eSoundType_MOB_VILLAGER_NO, getSoundVolume(), getVoicePitch());
		}
	}
}

MerchantRecipeList *Villager::getOffers(shared_ptr<Player> forPlayer)
{
	if (getProfession() == PROFESSION_UNEMPLOYED) return NULL;
	if (offers == NULL)
	{
#ifdef ENABLE_VILLAGE_PILLAGE
		refreshRankOffers();
#else
		addOffers(1);
#endif
	}
	return offers;
}

#ifndef ENABLE_VILLAGE_PILLAGE

float Villager::getRecipeChance(float baseChance)
{
	float newChance = baseChance + baseRecipeChanceMod;
	if (newChance > .9f)
	{
		return .9f - (newChance - .9f);
	}
	return newChance;
}

void Villager::addOffers(int addCount)
{
	MerchantRecipeList *newOffers = new MerchantRecipeList();
	switch (getProfession())
	{
	case PROFESSION_FARMER:
		addItemForTradeIn(newOffers, Item::wheat_Id, random, getRecipeChance(.9f));
		addItemForTradeIn(newOffers, Tile::cloth_Id, random, getRecipeChance(.5f));
		addItemForTradeIn(newOffers, Item::chicken_raw_Id, random, getRecipeChance(.5f));
		addItemForTradeIn(newOffers, Item::fish_cooked_Id, random, getRecipeChance(.4f));
		addItemForPurchase(newOffers, Item::bread_Id, random, getRecipeChance(.9f));
		addItemForPurchase(newOffers, Item::melon_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::apple_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::cookie_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::shears_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::flintAndSteel_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::chicken_cooked_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::arrow_Id, random, getRecipeChance(.5f));
		if (random->nextFloat() < .5f)
		{
			newOffers->push_back(new MerchantRecipe(shared_ptr<ItemInstance>( new ItemInstance(Tile::gravel, 10) ), shared_ptr<ItemInstance>( new ItemInstance(Item::emerald) ), shared_ptr<ItemInstance>( new ItemInstance(Item::flint_Id, 2 + random->nextInt(2), 0))));
		}
		break;
	case PROFESSION_BUTCHER:
		addItemForTradeIn(newOffers, Item::coal_Id, random, getRecipeChance(.7f));
		addItemForTradeIn(newOffers, Item::porkChop_raw_Id, random, getRecipeChance(.5f));
		addItemForTradeIn(newOffers, Item::beef_raw_Id, random, getRecipeChance(.5f));
		addItemForPurchase(newOffers, Item::saddle_Id, random, getRecipeChance(.1f));
		addItemForPurchase(newOffers, Item::chestplate_cloth_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::boots_cloth_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::helmet_cloth_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::leggings_cloth_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::porkChop_cooked_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::beef_cooked_Id, random, getRecipeChance(.3f));
		break;
	case PROFESSION_SMITH:
		addItemForTradeIn(newOffers, Item::coal_Id, random, getRecipeChance(.7f));
		addItemForTradeIn(newOffers, Item::ironIngot_Id, random, getRecipeChance(.5f));
		addItemForTradeIn(newOffers, Item::goldIngot_Id, random, getRecipeChance(.5f));
		addItemForTradeIn(newOffers, Item::diamond_Id, random, getRecipeChance(.5f));

		addItemForPurchase(newOffers, Item::sword_iron_Id, random, getRecipeChance(.5f));
		addItemForPurchase(newOffers, Item::sword_diamond_Id, random, getRecipeChance(.5f));
		addItemForPurchase(newOffers, Item::hatchet_iron_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::hatchet_diamond_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::pickAxe_iron_Id, random, getRecipeChance(.5f));
		addItemForPurchase(newOffers, Item::pickAxe_diamond_Id, random, getRecipeChance(.5f));
		addItemForPurchase(newOffers, Item::shovel_iron_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::shovel_diamond_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::hoe_iron_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::hoe_diamond_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::boots_iron_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::boots_diamond_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::helmet_iron_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::helmet_diamond_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::chestplate_iron_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::chestplate_diamond_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::leggings_iron_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::leggings_diamond_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::boots_chain_Id, random, getRecipeChance(.1f));
		addItemForPurchase(newOffers, Item::helmet_chain_Id, random, getRecipeChance(.1f));
		addItemForPurchase(newOffers, Item::chestplate_chain_Id, random, getRecipeChance(.1f));
		addItemForPurchase(newOffers, Item::leggings_chain_Id, random, getRecipeChance(.1f));
		break;
	case PROFESSION_LIBRARIAN:
		addItemForTradeIn(newOffers, Item::paper_Id, random, getRecipeChance(.8f));
		addItemForTradeIn(newOffers, Item::book_Id, random, getRecipeChance(.8f));
		//addItemForTradeIn(newOffers, Item::writtenBook_Id, random, getRecipeChance(0.3f));
		addItemForPurchase(newOffers, Tile::bookshelf_Id, random, getRecipeChance(.8f));
		addItemForPurchase(newOffers, Tile::glass_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::compass_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::clock_Id, random, getRecipeChance(.2f));

		if (random->nextFloat() < getRecipeChance(0.07f))
		{
			Enchantment *enchantment = Enchantment::validEnchantments[random->nextInt(Enchantment::validEnchantments.size())];
			int level = Mth::nextInt(random, enchantment->getMinLevel(), enchantment->getMaxLevel());
			shared_ptr<ItemInstance> book = Item::enchantedBook->createForEnchantment(new EnchantmentInstance(enchantment, level));
			int cost = 2 + random->nextInt(5 + (level * 10)) + 3 * level;

			newOffers->push_back(new MerchantRecipe(shared_ptr<ItemInstance>(new ItemInstance(Item::book)), shared_ptr<ItemInstance>(new ItemInstance(Item::emerald, cost)), book));
		}
		break;
	case PROFESSION_PRIEST:
		addItemForPurchase(newOffers, Item::eyeOfEnder_Id, random, getRecipeChance(.3f));
		addItemForPurchase(newOffers, Item::expBottle_Id, random, getRecipeChance(.2f));
		addItemForPurchase(newOffers, Item::redStone_Id, random, getRecipeChance(.4f));
		addItemForPurchase(newOffers, Tile::lightGem_Id, random, getRecipeChance(.3f));
		{
			int enchantItems[] = {
				Item::sword_iron_Id, Item::sword_diamond_Id, Item::chestplate_iron_Id, Item::chestplate_diamond_Id, Item::hatchet_iron_Id, Item::hatchet_diamond_Id, Item::pickAxe_iron_Id,
				Item::pickAxe_diamond_Id
			};
			for (unsigned int i = 0; i < 8; ++i)
			{
				int id = enchantItems[i];
				if (random->nextFloat() < getRecipeChance(.05f))
				{
					newOffers->push_back(new MerchantRecipe(shared_ptr<ItemInstance>(new ItemInstance(id, 1, 0)),
						shared_ptr<ItemInstance>(new ItemInstance(Item::emerald, 2 + random->nextInt(3), 0)),
						EnchantmentHelper::enchantItem(random, shared_ptr<ItemInstance>(new ItemInstance(id, 1, 0)), 5 + random->nextInt(15))));
				}
			}
		}
		break;
	}

	if (newOffers->empty())
	{
		addItemForTradeIn(newOffers, Item::goldIngot_Id, random, 1.0f);
	}

	// shuffle the list to make it more interesting
	std::random_shuffle(newOffers->begin(), newOffers->end());

	if (offers == NULL)
	{
		offers = new MerchantRecipeList();
	}
	for (int i = 0; i < addCount && i < newOffers->size(); i++)
	{
		if( offers->addIfNewOrBetter(newOffers->at(i)))
		{
			// 4J Added so we can delete newOffers
			newOffers->erase(newOffers->begin() + i);
		}
	}
	delete newOffers;
}

#endif

void Villager::overrideOffers(MerchantRecipeList *recipeList)
{
}


void Villager::staticCtor()
{
	initWorkstationOffsets();

#ifndef ENABLE_VILLAGE_PILLAGE
	MIN_MAX_VALUES[Item::coal_Id] = pair<int,int>(16, 24);
	MIN_MAX_VALUES[Item::ironIngot_Id] = pair<int,int>(8, 10);
	MIN_MAX_VALUES[Item::goldIngot_Id] = pair<int,int>(8, 10);
	MIN_MAX_VALUES[Item::diamond_Id] = pair<int,int>(4, 6);
	MIN_MAX_VALUES[Item::paper_Id] = pair<int,int>(24, 36);
	MIN_MAX_VALUES[Item::book_Id] = pair<int,int>(11, 13);
	//MIN_MAX_VALUES.insert(Item::writtenBook_Id, pair<int,int>(1, 1));
	MIN_MAX_VALUES[Item::enderPearl_Id] = pair<int,int>(3, 4);
	MIN_MAX_VALUES[Item::eyeOfEnder_Id] = pair<int,int>(2, 3);
	MIN_MAX_VALUES[Item::porkChop_raw_Id] = pair<int,int>(14, 18);
	MIN_MAX_VALUES[Item::beef_raw_Id] = pair<int,int>(14, 18);
	MIN_MAX_VALUES[Item::chicken_raw_Id] = pair<int,int>(14, 18);
	MIN_MAX_VALUES[Item::fish_cooked_Id] = pair<int,int>(9, 13);
	MIN_MAX_VALUES[Item::seeds_wheat_Id] = pair<int,int>(34, 48);
	MIN_MAX_VALUES[Item::seeds_melon_Id] = pair<int,int>(30, 38);
	MIN_MAX_VALUES[Item::seeds_pumpkin_Id] = pair<int,int>(30, 38);
	MIN_MAX_VALUES[Item::wheat_Id] = pair<int,int>(18, 22);
	MIN_MAX_VALUES[Tile::cloth_Id] = pair<int,int>(14, 22);
	MIN_MAX_VALUES[Item::rotten_flesh_Id] = pair<int,int>(36, 64);

	MIN_MAX_PRICES[Item::flintAndSteel_Id] = pair<int,int>(3, 4);
	MIN_MAX_PRICES[Item::shears_Id] = pair<int,int>(3, 4);
	MIN_MAX_PRICES[Item::sword_iron_Id] = pair<int,int>(7, 11);
	MIN_MAX_PRICES[Item::sword_diamond_Id] = pair<int,int>(12, 14);
	MIN_MAX_PRICES[Item::hatchet_iron_Id] = pair<int,int>(6, 8);
	MIN_MAX_PRICES[Item::hatchet_diamond_Id] = pair<int,int>(9, 12);
	MIN_MAX_PRICES[Item::pickAxe_iron_Id] = pair<int,int>(7, 9);
	MIN_MAX_PRICES[Item::pickAxe_diamond_Id] = pair<int,int>(10, 12);
	MIN_MAX_PRICES[Item::shovel_iron_Id] = pair<int,int>(4, 6);
	MIN_MAX_PRICES[Item::shovel_diamond_Id] = pair<int,int>(7, 8);
	MIN_MAX_PRICES[Item::hoe_iron_Id] = pair<int,int>(4, 6);
	MIN_MAX_PRICES[Item::hoe_diamond_Id] = pair<int,int>(7, 8);
	MIN_MAX_PRICES[Item::boots_iron_Id] = pair<int,int>(4, 6);
	MIN_MAX_PRICES[Item::boots_diamond_Id] = pair<int,int>(7, 8);
	MIN_MAX_PRICES[Item::helmet_iron_Id] = pair<int,int>(4, 6);
	MIN_MAX_PRICES[Item::helmet_diamond_Id] = pair<int,int>(7, 8);
	MIN_MAX_PRICES[Item::chestplate_iron_Id] = pair<int,int>(10, 14);
	MIN_MAX_PRICES[Item::chestplate_diamond_Id] = pair<int,int>(16, 19);
	MIN_MAX_PRICES[Item::leggings_iron_Id] = pair<int,int>(8, 10);
	MIN_MAX_PRICES[Item::leggings_diamond_Id] = pair<int,int>(11, 14);
	MIN_MAX_PRICES[Item::boots_chain_Id] = pair<int,int>(5, 7);
	MIN_MAX_PRICES[Item::helmet_chain_Id] = pair<int,int>(5, 7);
	MIN_MAX_PRICES[Item::chestplate_chain_Id] = pair<int,int>(11, 15);
	MIN_MAX_PRICES[Item::leggings_chain_Id] = pair<int,int>(9, 11);
	MIN_MAX_PRICES[Item::bread_Id] = pair<int,int>(-4, -2);
	MIN_MAX_PRICES[Item::melon_Id] = pair<int,int>(-8, -4);
	MIN_MAX_PRICES[Item::apple_Id] = pair<int,int>(-8, -4);
	MIN_MAX_PRICES[Item::cookie_Id] = pair<int,int>(-10, -7);
	MIN_MAX_PRICES[Tile::glass_Id] = pair<int,int>(-5, -3);
	MIN_MAX_PRICES[Tile::bookshelf_Id] = pair<int,int>(3, 4);
	MIN_MAX_PRICES[Item::chestplate_cloth_Id] = pair<int,int>(4, 5);
	MIN_MAX_PRICES[Item::boots_cloth_Id] = pair<int,int>(2, 4);
	MIN_MAX_PRICES[Item::helmet_cloth_Id] = pair<int,int>(2, 4);
	MIN_MAX_PRICES[Item::leggings_cloth_Id] = pair<int,int>(2, 4);
	MIN_MAX_PRICES[Item::saddle_Id] = pair<int,int>(6, 8);
	MIN_MAX_PRICES[Item::expBottle_Id] = pair<int,int>(-4, -1);
	MIN_MAX_PRICES[Item::redStone_Id] = pair<int,int>(-4, -1);
	MIN_MAX_PRICES[Item::compass_Id] = pair<int,int>(10, 12);
	MIN_MAX_PRICES[Item::clock_Id] = pair<int,int>(10, 12);
	MIN_MAX_PRICES[Tile::lightGem_Id] = pair<int,int>(-3, -1);
	MIN_MAX_PRICES[Item::porkChop_cooked_Id] = pair<int,int>(-7, -5);
	MIN_MAX_PRICES[Item::beef_cooked_Id] = pair<int,int>(-7, -5);
	MIN_MAX_PRICES[Item::chicken_cooked_Id] = pair<int,int>(-8, -6);
	MIN_MAX_PRICES[Item::eyeOfEnder_Id] = pair<int,int>(7, 11);
	MIN_MAX_PRICES[Item::arrow_Id] = pair<int,int>(-12, -8);
#endif
}

#ifndef ENABLE_VILLAGE_PILLAGE

/**
* Adds a merchant recipe that trades items for a single ruby.
*
* @param list
* @param itemId
* @param random
* @param likelyHood
*/
void Villager::addItemForTradeIn(MerchantRecipeList *list, int itemId, Random *random, float likelyHood)
{
	if (random->nextFloat() < likelyHood)
	{
		list->push_back(new MerchantRecipe(getItemTradeInValue(itemId, random), Item::emerald));
	}
}

shared_ptr<ItemInstance> Villager::getItemTradeInValue(int itemId, Random *random)
{
	return shared_ptr<ItemInstance>(new ItemInstance(itemId, getTradeInValue(itemId, random), 0));
}

int Villager::getTradeInValue(int itemId, Random *random)
{
	AUTO_VAR(it,MIN_MAX_VALUES.find(itemId));
	if (it == MIN_MAX_VALUES.end())
	{
		return 1;
	}
	pair<int, int> minMax = it->second;
	if (minMax.first >= minMax.second)
	{
		return minMax.first;
	}
	return minMax.first + random->nextInt(minMax.second - minMax.first);
}

/**
* Adds a merchant recipe that trades rubies for an item. If the cost is
* negative, one ruby will give several of that item.
*
* @param list
* @param itemId
* @param random
* @param likelyHood
*/
void Villager::addItemForPurchase(MerchantRecipeList *list, int itemId, Random *random, float likelyHood)
{
	if (random->nextFloat() < likelyHood)
	{
		int purchaseCost = getPurchaseCost(itemId, random);
		shared_ptr<ItemInstance> rubyItem;
		shared_ptr<ItemInstance> resultItem;
		if (purchaseCost < 0)
		{
			rubyItem = shared_ptr<ItemInstance>( new ItemInstance(Item::emerald_Id, 1, 0) );
			resultItem = shared_ptr<ItemInstance>( new ItemInstance(itemId, -purchaseCost, 0) );
		}
		else
		{
			rubyItem = shared_ptr<ItemInstance>( new ItemInstance(Item::emerald_Id, purchaseCost, 0) );
			resultItem = shared_ptr<ItemInstance>( new ItemInstance(itemId, 1, 0) );
		}
		list->push_back(new MerchantRecipe(rubyItem, resultItem));
	}
}

int Villager::getPurchaseCost(int itemId, Random *random)
{
	AUTO_VAR(it,MIN_MAX_PRICES.find(itemId));
	if (it == MIN_MAX_PRICES.end())
	{
		return 1;
	}
	pair<int, int> minMax = it->second;
	if (minMax.first >= minMax.second)
	{
		return minMax.first;
	}
	return minMax.first + random->nextInt(minMax.second - minMax.first);
}

#endif

void Villager::handleEntityEvent(byte id)
{
	if (id == EntityEvent::LOVE_HEARTS)
	{
		addParticlesAroundSelf(eParticleType_heart);	
	}
	else if (id == EntityEvent::VILLAGER_ANGRY)
	{
		addParticlesAroundSelf(eParticleType_angryVillager);
	}
	else if (id == EntityEvent::VILLAGER_HAPPY)
	{
		addParticlesAroundSelf(eParticleType_happyVillager);
	}
	else
	{
		AgableMob::handleEntityEvent(id);
	}
}

void Villager::addParticlesAroundSelf(ePARTICLE_TYPE particle)
{
	for (int i = 0; i < 5; i++)
	{
		double xa = random->nextGaussian() * 0.02;
		double ya = random->nextGaussian() * 0.02;
		double za = random->nextGaussian() * 0.02;
		level->addParticle(particle, x + random->nextFloat() * bbWidth * 2 - bbWidth, y + 1.0f + random->nextFloat() * bbHeight, z + random->nextFloat() * bbWidth * 2 - bbWidth, xa, ya, za);
	}
}

void Villager::setRewardPlayersInVillage()
{
	rewardPlayersOnFirstVillage = true;
}

shared_ptr<AgableMob> Villager::getBreedOffspring(shared_ptr<AgableMob> target)
{
	// 4J - added limit to villagers that can be bred
	if(level->canCreateMore(GetType(), Level::eSpawnType_Breed) )
	{
		return shared_ptr<Villager>(new Villager(level));
	}
	else
	{
		return nullptr;
	}
}

int Villager::getDisplayName()
{
	int name = IDS_VILLAGER;
	switch(getProfession())
	{
	case PROFESSION_FARMER:
		name = IDS_VILLAGER_FARMER;
		break;
	case PROFESSION_LIBRARIAN:
		name = IDS_VILLAGER_LIBRARIAN;
		break;
	case PROFESSION_PRIEST:
		name = IDS_VILLAGER_PRIEST;
		break;
	case PROFESSION_SMITH:
		name = IDS_VILLAGER_SMITH;
		break;
	case PROFESSION_BUTCHER:
		name = IDS_VILLAGER_BUTCHER;
		break;
	};
	return name;
}
