#pragma once

#include "Pillar/Assets/AssetID.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <memory>

namespace Pillar {

	class Brain;

	// A foot has touched the ground.
	struct Footstep
	{
		entt::entity Foot = entt::null;
		entt::entity Ground = entt::null; // What it stepped on
		glm::vec3 Point{ 0.0f }, Normal{ 0.0f, 1.0f, 0.0f };
	};

	// Makes an object walk on the legs below it, and find out by itself where each foot goes. Put this on
	// the body and a LegComponent on every foot. CreatureSystem does the rest: it measures the legs, and
	// picks a rhythm that fits their number and length.
	//
	//   spider.GetComponent<CreatureComponent>().Move = { 2.0f, 0.0f, 0.0f }; // Metres per second
	//
	// If the body has a dynamic Rigidbody3DComponent or RigidbodyComponent, its feet hold it up like
	// springs: it dips, leans, gets pushed around, and catches itself. Any other body is moved by the
	// game, and the feet follow.
	//
	// It works with 3D objects, with flat ones seen from the side, and with flat ones seen from above.
	struct CreatureComponent
	{
		// What the game asks for. Change these at any time.
		glm::vec3 Move{ 0.0f }; // Where to, in the world, in metres per second
		float Turn = 0.0f;      // Radians per second, counterclockwise as seen from above
		bool IsLimp = false;    // Lets go of everything and falls. It gets up again when this is false.

		// How it walks. 0 leaves the choice to Pillar, which goes by the length of the legs.
		float MaxSpeed = 0.0f;   // Metres per second
		float StepTime = 0.0f;   // How long a foot is in the air, in seconds
		float StepHeight = 0.2f; // How high it lifts its feet. 1 is the length of the leg.
		float Height = 1.0f;     // How high it stands. 1 is as it was built, less is crouching.
		// How far from the middle of its body the feet stand. 1 is as it was built, 0.5 pulls them in, 1.3 stands wide, as far as
		// its legs reach. If this changes, the feet walk to their new places one after the other, also while it stands. Together
		// with a low Height it folds its legs around itself.
		float Spread = 1.0f;

		// How its body moves
		float Firmness = 3.0f;     // How quickly the legs bring it back to where it belongs. In swings per second
		float Bounce = 0.35f;      // 0 settles at once, 1 goes on swinging for ever.
		float Strength = 2.5f;     // How many times its own weight the legs can push
		float FollowsGround = 0.7f; // 1 leans the way the ground does, 0 stays level.
		// How much of its weight you see. 0: it glides along evenly, whatever its feet do. 1: it moves over the feet that stay
		// before another one lifts, every step pushes it on, and it sinks where a foot is missing. More exaggerates. It gets where
		// it wants to go just as quickly. The larger the creature, the more it does. For bodies with dynamic physics
		float Heft = 0.0f;
		// How far something hangs down below the middle of the body, such as a belly, in metres. The body then never comes
		// closer to the ground than this. It feels what is below it and ahead of it, rises calmly and in good time, and sinks
		// again when it is past. How high it stands no longer depends on which feet are down, so it glides over roofs
		// while its legs fold on them. 0: it goes by the average of its feet. For bodies with dynamic physics that don't climb
		float Clearance = 0.0f;

		// What it walks on
		bool SeenFromAbove = false; // For flat games: there is no ground to look for, every place is good.
		bool Climbs = false;        // Walks up walls and along ceilings, like a spider. 3D only
		uint16_t GroundMask = 0xFFFF; // The categories of things it can step on

		// What it does when it is hit. For 3D bodies and flat ones seen from the side
		float LimpAt = 0.0f;      // A hit that changes its speed by this much knocks it over. 0: nothing does.
		float LimpTime = 2.5f;    // How long it stays down, in seconds

		// For sounds, dust and footprints. For code, so it isn't saved. Called when the physics is done.
		std::function<void(const Footstep&)> OnStep;
	};

	// Goes on every foot of a creature: the last object of the leg. All objects between it and the body
	// are the leg, and each of them turns where it sits: hip, knee, ankle. What should be seen hangs
	// below them. Legs can have up to 8 parts and need no physics of their own.
	//
	// The leg of a model with bones may begin at any bone of its back: Parts says how many bones belong to the
	// leg. The game can bend that back as it likes, also while it walks, and the feet stay where they are.
	//
	//   Body > Spine1 > Spine2 > Thigh > Shin > Ankle > Sole     Parts = 3, FootParts = 1, on the Sole
	//                                         > Toe1 > Toe2      Toes are found by themselves.
	struct LegComponent
	{
		float Rhythm = -1.0f;       // When in the cycle it steps, from 0 to 1. Below 0, Pillar decides.
		bool LiesFlat = false;      // Turns the foot the way the ground leans, and keeps it from turning while it stands. For feet, not for tips
		float Thickness = 0.05f;    // Of the parts of the leg, from the middle. Only counts when it is limp or has muscles

		// For models with bones, and for legs that are very different from each other
		uint32_t Parts = 0;         // How many of the objects above the foot are the leg. 0: all up to the body
		uint32_t FootParts = 0;     // How many of those belong to a foot that lies flat. 1 for an ankle that is well above the sole
		float StepTime = 0.0f;      // How long this foot is in the air, in seconds. 0: as long as the others
		float StepHeight = 0.0f;    // How high it is lifted. 1 is the length of the leg. 0: as high as the others
		float Share = 0.0f;         // How much of the weight it carries. 2 is twice as much as the others. 0: as much as them
		float LeastSpread = 0.0f;   // Spread doesn't pull this foot in any further. For one that would end up inside of a low belly

		// What the game asks for. Change it at any time.
		// This limb has something else to do now, such as an arm that reaches for a wall. Its foot lets go at once, carries
		// nothing and isn't counted. Nobody bends its bones but whoever took it, such as an ArmComponent on the same limb.
		// When this is false again, the foot comes down in one step from wherever it is, and carries once it stands.
		bool IsFree = false;

		// Its foot takes one step to this place and holds on there: a wall, the edge of a roof, a tree. It carries like the others
		// and stays, whatever the body does, until this is false. Then it walks back. If the place is a little too far away, the foot
		// lets go and reaches for it, until it is close enough. As long as it is much too far away, the leg walks like the others.
		// CreatureSystem::IsHolding says whether it has got there.
		bool Holds = false;
		glm::vec3 HoldPlace{ 0.0f };  // In the world
		glm::vec3 HoldNormal{ 0.0f }; // Away from the surface, such as up for a roof. 0: Pillar looks which way it faces.
	};

	// Makes a creature walk with real muscles: each part of its legs becomes a body with a motor in the
	// joint, and nothing else holds it up. It stumbles, staggers when it is hit, and limps on when it has
	// lost a leg. Goes beside a CreatureComponent, on a body with dynamic physics.
	//
	// A brain keeps it in balance. WalkingSchool trains one for a body. Without a brain it only does what
	// Pillar works out, which is enough for calm walks on many legs. This takes about twenty times as long as
	// springy feet, so it is for a few big creatures and not for a crowd.
	struct MuscleComponent
	{
		AssetID BrainID;       // A .brain file. Can be changed while it walks
		float Strength = 1.0f; // Of the muscles, compared to those that the brain has practised with
		bool GetsUp = true;    // Picks itself up after a fall

		std::shared_ptr<const Brain> Mind; // For code: a brain that isn't an asset. Not saved
	};

} // namespace Pillar
