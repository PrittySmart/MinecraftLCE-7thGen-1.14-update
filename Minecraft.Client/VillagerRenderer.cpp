#include "stdafx.h"
#include "..\Minecraft.World\net.minecraft.world.entity.npc.h"
#include "VillagerModel.h"
#include "VillagerRenderer.h"

VillagerRenderer::VillagerRenderer() : MobRenderer(new VillagerModel(0), 0.5f)
{
	villagerModel = (VillagerModel *) model;
}

int VillagerRenderer::prepareArmor(shared_ptr<Mob> villager, int layer, float a)
{
	return -1;
}

#ifdef ENABLE_VILLAGE_PILLAGE
void VillagerRenderer::setupRotations(shared_ptr<Mob> mob, float bob, float bodyRot, float a)
{
	const int direction = static_pointer_cast<Villager>(mob)->getSleepDirection();
	if (mob->isAlive() && direction < 4)
	{
		glRotatef(-90.0f * direction, 0, 1, 0);
		glTranslatef(0.0f, 0.10f, -0.80f);
		glRotatef(90.0f, 1, 0, 0);
		return;
	}
	MobRenderer::setupRotations(mob, bob, bodyRot, a);
}
#endif

void VillagerRenderer::render(shared_ptr<Entity> mob, double x, double y, double z, float rot, float a)
{
	MobRenderer::render(mob, x, y, z, rot, a);
}

void VillagerRenderer::renderName(shared_ptr<Mob> mob, double x, double y, double z)
{
}

void VillagerRenderer::additionalRendering(shared_ptr<Mob> mob, float a)
{
	MobRenderer::additionalRendering(mob, a);
}

void VillagerRenderer::scale(shared_ptr<Mob> _mob, float a)
{
	// 4J - original version used generics and thus had an input parameter of type Blaze rather than shared_ptr<Entity>  we have here - 
	// do some casting around instead
	shared_ptr<Villager> mob = dynamic_pointer_cast<Villager>(_mob);
	float s = 15 / 16.0f;
	if (mob->getAge() < 0)
	{
		s *= 0.5;
		shadowRadius = 0.25f;
	} else shadowRadius = 0.5f;
	glScalef(s, s, s);
}
