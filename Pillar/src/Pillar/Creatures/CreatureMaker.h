#pragma once

#include "Pillar/Core.h"
#include "Pillar/Assets/AssetID.h"
#include "Pillar/ECS/Entity.h"
#include <glm/glm.hpp>
#include <vector>

namespace Pillar {

	class Scene;

	// Bodies to start with. All of them look along -Z, stand up by themselves and are made of ordinary objects,
	// so everything about them can be changed. A brain that was trained for one of them fits all of its kind.
	enum class CreatureShape : uint8_t
	{
		Spider, // Six legs. Its knees are higher than its body.
		Crab,   // Eight legs
		Dog,    // Four legs straight below it
		Strider // Two long legs
	};

	struct CreatureLook
	{
		AssetID Body, Bones, Eyes; // Materials
	};

	// Everything to see, the physics, a CreatureComponent and a LegComponent on each foot. The position is on
	// the ground below it.
	PIL_API Entity MakeCreature(Scene& scene, CreatureShape shape, const glm::vec3& position, const CreatureLook& look = {});

	// For building your own. Gives a body a leg with joints at these places, seen from the body. The first is
	// the hip and the last one the foot, which is what it returns. In flat games, the depth moves what is
	// seen of it to the front or the back.
	PIL_API Entity AddCreatureLeg(Entity body, const std::vector<glm::vec3>& joints, float thickness, const CreatureLook& look = {}, float depth = 0.0f);

	// All objects with a LegComponent below this one, from front to back and from left to right
	PIL_API std::vector<Entity> FindFeet(Entity creature);

} // namespace Pillar
