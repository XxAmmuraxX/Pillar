#pragma once

#include "PhysicsStage.h"
#include "Pillar/Creatures/CreatureMaker.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"

// The creatures of the demos, in the colours of the demos
using DemoCreature = Pillar::CreatureShape;
using Pillar::FindFeet;

inline Pillar::Entity MakeDemoCreature(Pillar::Scene& scene, DemoCreature kind, const glm::vec3& position, const PhysicsDemoMaterials& materials, Pillar::AssetID color)
{
	return Pillar::MakeCreature(scene, kind, position, { color, materials.Metal, materials.On });
}
