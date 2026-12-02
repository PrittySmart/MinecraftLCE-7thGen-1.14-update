#include "stdafx.h"

#ifdef ENABLE_VILLAGE_PILLAGE

#include "ItemRegistry.h"
#include "net.minecraft.world.item.h"
#include "net.minecraft.world.item.enchantment.h"
#include "net.minecraft.world.item.trading.h"
#include "Villager.h"
#include "TradeProgress.h"

static_assert(Villager::PROFESSION_FARMER == static_cast<int>(TradeProgress::Farmer) &&
	Villager::PROFESSION_LIBRARIAN == static_cast<int>(TradeProgress::Librarian) &&
	Villager::PROFESSION_PRIEST == static_cast<int>(TradeProgress::Priest) &&
	Villager::PROFESSION_SMITH == static_cast<int>(TradeProgress::Smith) &&
	Villager::PROFESSION_BUTCHER == static_cast<int>(TradeProgress::Butcher) &&
	Villager::PROFESSION_MAX == static_cast<int>(TradeProgress::ProfessionCount),
	"The trade catalog order must match the villager profession IDs");

int TradeProgress::experienceAfterTrade(int xp, MerchantRecipe *recipe)
{
	const bool hasSecondary = recipe->hasSecondaryBuyItem();
	return experienceAfterTrade(xp, hasSecondary,
		!hasSecondary && recipe->getSellItem()->id == Item::emerald_Id);
}

void TradeProgress::appendRankOffers(MerchantRecipeList &offers, int profession, int rank)
{
	const int stock = stockForRank(rank);
	if (stock == 0 || profession < 0 || profession >= ProfessionCount) return;
	for (int i = 0; i < OffersPerRank && offers.size() < 255; ++i)
	{
		const Offer &entry = *getOffer(profession, rank, i);
		Item *input = ItemRegistry::findByKey(entry.inputKey);
		Item *output = ItemRegistry::findByKey(entry.outputKey);
		if (input == NULL || output == NULL) continue;

		shared_ptr<ItemInstance> buy(new ItemInstance(input, entry.inputCount, 0));
		shared_ptr<ItemInstance> second;
		shared_ptr<ItemInstance> sell;
		if (output == Item::enchantedBook)
		{
			EnchantmentInstance enchantment(Enchantment::digDurability, 2);
			second = shared_ptr<ItemInstance>(new ItemInstance(Item::book));
			sell = Item::enchantedBook->createForEnchantment(&enchantment);
		}
		else
		{
			sell = shared_ptr<ItemInstance>(new ItemInstance(output, entry.outputCount, 0));
		}

		MerchantRecipe *recipe = new MerchantRecipe(buy, second, sell, 0, stock);
		bool alreadyOffered = false;
		for (AUTO_VAR(it, offers.begin()); it != offers.end(); ++it)
		{
			if ((*it)->isSame(recipe))
			{
				alreadyOffered = true;
				break;
			}
		}
		if (alreadyOffered) delete recipe;
		else offers.push_back(recipe);
	}
}

#endif
