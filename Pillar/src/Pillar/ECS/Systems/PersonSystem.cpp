#include "PersonSystem.h"
#include "MotionSystem.h"
#include "PhysicsSystem.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/CreatureLegs.h"
#include "Pillar/Creatures/PersonMuscles.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

namespace Pillar {

	namespace {

		using Clock = std::chrono::steady_clock;
		float MillisecondsSince(Clock::time_point start) { return std::chrono::duration<float, std::milli>(Clock::now() - start).count(); }

		constexpr float Foresight = 0.12f;     // How early somebody feels that something is about to hit them, in seconds
		constexpr float FirmAfter = 0.7f;      // How long they have to stand firmly before the motions take over again
		constexpr float LetGoTime = 0.35f;     // How long that takes
		constexpr float SoftBody = 0.10f, LimpBody = 0.02f; // How firmly somebody holds together who lies there, or who is knocked out

		// On the object with the PersonComponent. Says which entry is its own.
		struct PersonLink
		{
			uint32_t Slot = 0;
		};

		// Something fast or heavy that is on its way: a box, or a ball if it has no size
		struct Danger
		{
			entt::entity Object;
			BodyBox Box;
			float Radius = 0.0f;
			glm::vec3 Speed{ 0.0f };
			float Mass = 0.0f;
			float SlowestHit = 0.0f; // Slower than this it is no hit at all, in metres per second
			float LowestHit = 0.0f;  // Only what touches somebody this high above the ground counts. One can step over the rest.
		};

	}

	struct PersonSystem::World
	{
		struct Blow
		{
			glm::vec3 Impulse, Point;
			
		};

		struct Person
		{
			entt::entity Entity = entt::null; // Null: this entry is free.
			std::string Problem;
			PersonBody Body;
			PersonBody::Objects Objects{};
			PersonReader Reader;
			PersonMuscles Muscles;
			std::vector<float> Seen, Moves;
			std::shared_ptr<const Brain> Mind, GivenMind;
			AssetID GivenBrain;
			bool HasChosen = false;

			PersonState State = PersonState::Acting;
			bool WantsReal = false; // From the next update on, because then it is known how fast the bones move.
			float SinceWanted = 0.0f;
			PersonPose Pose; // As the motion wants it
			bool HasNewPose = false;
			std::vector<Blow> Blows;

			glm::vec3 LastPlace{ 0.0f }, Speed{ 0.0f }; // While the motions move them
			bool HasPlace = false;
			glm::quat WrittenTurn{ 1.0f, 0.0f, 0.0f, 0.0f }; // To notice when the game turns them
			float WantedLook = 0.0f;
			bool HasWantedLook = false;

			uint32_t HalfTurn = 0; // The brain is asked in every second step.
			float FirmFor = 0.0f, DownFor = 0.0f, StillFor = 0.0f, RealFor = 0.0f;
			bool WaitsForMotion = false; // To get up: its first pose says where the person has to lie.
			float KeptFade = 0.25f;
			float Firmness = 1.0f;
			glm::vec3 Move{ 0.0f };
			float Turn = 0.0f;

			bool IsReal() const { return State == PersonState::Balancing || State == PersonState::Fallen; }
		};

		Scene& Level;
		PhysicsSystem* Physics;
		std::vector<Person> People;
		std::vector<uint32_t> Free;
		std::vector<Danger> Dangers;

		World(Scene& scene, PhysicsSystem* physics) : Level(scene), Physics(physics) {}

		glm::vec3 GetUp() const { return NormalOr(-Physics->GetGravity(), { 0.0f, 1.0f, 0.0f }); }
		TransformComponent& TransformOf(entt::entity entity) { return Level.GetRegistry().get<TransformComponent>(entity); }
		glm::vec3 SpeedOf(const Person& person) const
		{
			if (person.IsReal())
				return person.Muscles.GetSpeed();
			const auto* character = Level.GetRegistry().try_get<CharacterComponent>(person.Entity);
			return character && character->IsEnabled ? character->Velocity : person.Speed;
		}
		Person* Find(entt::entity entity)
		{
			const entt::registry& registry = Level.GetRegistry();
			const auto* link = registry.valid(entity) ? registry.try_get<PersonLink>(entity) : nullptr;
			return link && link->Slot < People.size() && People[link->Slot].Entity == entity ? &People[link->Slot] : nullptr;
		}

		bool IsWhole(const Person& person) const
		{
			const entt::registry& registry = Level.GetRegistry();
			return std::all_of(person.Objects.begin(), person.Objects.end(), [&](entt::entity bone) { return registry.valid(bone) && registry.all_of<TransformComponent>(bone); });
		}

		void Synchronise()
		{
			entt::registry& registry = Level.GetRegistry();
			const auto& links = registry.storage<PersonLink>();
			for (uint32_t slot = 0; slot < People.size(); ++slot)
			{
				Person& person = People[slot];
				if (person.Entity == entt::null)
					continue;
				const bool isKnown = registry.valid(person.Entity) && links.contains(person.Entity) && links.get(person.Entity).Slot == slot;
				if (isKnown && registry.all_of<PersonComponent, AnimatorComponent, TransformComponent>(person.Entity) && (!person.Problem.empty() || IsWhole(person)))
					continue;
				if (person.IsReal())
				{
					RemovePersonBodies(Level, person.Objects);
					if (isKnown)
						SetCharacter(person, true);
				}
				if (isKnown)
					registry.remove<PersonLink>(person.Entity);
				person = Person();
				Free.push_back(slot);
			}

			std::vector<entt::entity> added;
			for (const entt::entity entity : registry.view<PersonComponent, AnimatorComponent, TransformComponent>(entt::exclude<PersonLink>))
				added.push_back(entity);
			std::sort(added.begin(), added.end());
			for (const entt::entity entity : added)
			{
				if (Free.empty())
				{
					Free.push_back(static_cast<uint32_t>(People.size()));
					People.emplace_back();
				}
				const uint32_t slot = Free.back();
				Free.pop_back();
				registry.emplace<PersonLink>(entity, PersonLink{ slot });
				Person& person = People[slot] = Person();
				person.Entity = entity;
				Measure(person, slot);
			}
		}

		void Measure(Person& person, uint32_t slot)
		{
			entt::registry& registry = Level.GetRegistry();
			const auto lay = registry.get<AnimatorComponent>(person.Entity).Rest; // How the bones lay before anything moved them
			const auto rest = [&](entt::entity bone) -> TransformComponent
			{
				if (lay)
					for (const auto& [name, transform] : *lay)
						if (name == registry.get<TagComponent>(bone).Tag)
							return transform;
				return registry.get<TransformComponent>(bone);
			};
			PersonComponent& settings = registry.get<PersonComponent>(person.Entity);
			settings.State = PersonState::Acting;
			person.Problem = person.Body.Measure(Level, person.Entity, rest, settings.Mass, person.Objects);
			if (!person.Problem.empty())
			{
				PIL_CORE_WARN("{}: {}", registry.get<TagComponent>(person.Entity).Tag, person.Problem);
				return;
			}
			// A copy of somebody who has a real body right now, or a scene saved in such a moment, brings the parts along.
			// Nobody would move them, so this one begins without.
			if (std::all_of(person.Objects.begin(), person.Objects.end(), [&](entt::entity part) { return registry.all_of<Rigidbody3DComponent, Collider3DComponent>(part) && (part == person.Objects[PersonBody::Hips] || registry.all_of<JointComponent>(part)); }))
			{
				RemovePersonBodies(Level, person.Objects);
				SetCharacter(person, true);
			}
			person.Reader.Start(Level, person.Entity, person.Objects);
			person.HalfTurn = slot % 2; // Not everyone thinks in the same step.
		}

		// Whether the brain fits. Without one, somebody can only fall.
		void ChooseBrain(Person& person, const PersonComponent& settings)
		{
			if (person.HasChosen && person.GivenMind == settings.Mind && person.GivenBrain == settings.BrainID)
				return;
			person.HasChosen = true;
			person.GivenMind = settings.Mind;
			person.GivenBrain = settings.BrainID;
			person.Mind = settings.Mind ? settings.Mind : AssetRegistry::Get().GetBrain(settings.BrainID);
			if (person.Mind && (person.Mind->Purpose != PersonMuscles::GetPurpose() || person.Mind->GetInputCount() != PersonMuscles::InputCount || person.Mind->GetOutputCount() != PersonMuscles::OutputCount))
			{
				PIL_CORE_WARN("This brain was made for something else ({}), and not for a person.", person.Mind->Purpose);
				person.Mind = nullptr;
			}
			person.Seen.assign(PersonMuscles::InputCount, 0.0f);
			person.Moves.assign(PersonMuscles::OutputCount, 0.0f);
		}

		void SetCharacter(Person& person, bool isEnabled)
		{
			if (auto* character = Level.GetRegistry().try_get<CharacterComponent>(person.Entity))
				character->IsEnabled = isEnabled;
		}

		// ---- Noticing hits

		void FindDangers()
		{
			Dangers.clear();
			entt::registry& registry = Level.GetRegistry();
			float least = 0.0f; // The weakest one that anybody minds
			for (const Person& person : People)
				if (person.Entity != entt::null && person.Problem.empty() && !person.IsReal())
					if (const float at = registry.get<PersonComponent>(person.Entity).HitAt; at > 0.0f)
						least = least > 0.0f ? std::min(least, at * person.Body.Mass) : at * person.Body.Mass;
			if (least <= 0.0f)
				return;
			for (const auto [entity, body] : registry.view<Rigidbody3DComponent>().each())
			{
				if (body.Type == BodyType::Static || !Physics->IsAwake(entity))
					continue;
				const glm::vec3 speed = Physics->GetLinearVelocity(entity);
				const bool isPushed = body.Type == BodyType::Dynamic;
				const float mass = isPushed ? Physics->GetMass(entity) : 1000.0f; // Lifts and cars don't give way.
				if (glm::dot(speed, speed) < 0.25f || glm::length(speed) * mass < least * 0.5f)
					continue;
				Danger danger{ entity, Physics->GetBox(entity) };
				if (const auto* collider = registry.try_get<Collider3DComponent>(entity); collider && collider->Type == Collider3DType::Sphere)
				{
					danger.Radius = danger.Box.HalfExtents.x;
					danger.Box.HalfExtents = glm::vec3(0.0f);
				}
				danger.Speed = speed;
				danger.Mass = mass;
				danger.SlowestHit = isPushed ? 0.0f : 1.5f;
				danger.LowestHit = isPushed ? 0.2f : 0.5f;
				Dangers.push_back(danger);
			}
			for (const auto [entity, character, transform] : registry.view<CharacterComponent, TransformComponent>().each())
				if (character.IsEnabled && glm::length(character.Velocity) > 3.0f) // People bump into each other all the time. Only running counts.
					Dangers.push_back({ entity, { { transform.Position + GetUp() }, { 0.0f, 0.5f, 0.0f } }, 0.3f, character.Velocity, character.Mass * 0.35f, 3.0f });
		}

		bool IsAboutToBeHit(const Person& person, const PersonComponent& settings)
		{
			if (settings.HitAt <= 0.0f || Dangers.empty())
				return false;
			const glm::vec3 up = GetUp(), foot = TransformOf(person.Entity).Position, speed = SpeedOf(person);
			const float wide = 0.17f * person.Body.Height, tall = person.Body.Height;
			const auto* character = Level.GetRegistry().try_get<CharacterComponent>(person.Entity);
			for (const Danger& danger : Dangers)
			{
				const glm::vec3 comes = danger.Speed - speed;
				const float quick = glm::length(comes);
				// Whoever walks into something isn't being hit by it. So only its own speed counts for how hard it hits.
				const float least = std::max(danger.SlowestHit, settings.HitAt * (danger.Mass + 0.5f * person.Body.Mass) / std::max(danger.Mass, 1e-3f));
				if (danger.Object == person.Entity || (character && danger.Object == character->Ground) || glm::length(danger.Speed) < least)
					continue;
				if (glm::distance(danger.Box.Pose.Position, foot) > glm::length(danger.Box.HalfExtents) + danger.Radius + wide + tall + quick * Foresight)
					continue;
				bool hits = false;
				for (int i = 0; i <= 6 && !hits; ++i)
				{
					// How close it is to the line from the feet to the head then. The two closest points are found in turns.
					const glm::vec3 then = foot - comes * (Foresight * i / 6.0f);
					float high = glm::clamp(glm::dot(danger.Box.Pose.Position - then, up), 0.0f, tall);
					glm::vec3 closest = danger.Box.Pose.Position;
					for (int turn = 0; turn < 3; ++turn)
					{
						closest = danger.Box.GetClosest(then + up * high);
						high = glm::clamp(glm::dot(closest - then, up), 0.0f, tall);
					}
					const glm::vec3 away = closest - then - up * high;
					const glm::vec3 way = NormalOr(danger.Box.Pose.Position - then - up * high, up);
					hits = glm::length(away) < wide + danger.Radius && high + danger.Radius * 0.5f > danger.LowestHit * tall / 1.78f && glm::dot(danger.Speed, way) < -least * 0.7f;
				}
				if (!hits)
					continue;
				bool isOwn = false; // Such as a sword in the hand
				for (Entity above = Entity(danger.Object, &Level).GetParent(); above && !isOwn; above = above.GetParent())
					isOwn = static_cast<entt::entity>(above) == person.Entity;
				if (!isOwn)
					return true;
			}
			return false;
		}

		// ---- From the motions to the real body and back

		void BecomeReal(Person& person, const PersonComponent& settings, uint32_t slot)
		{
			const TransformComponent& top = TransformOf(person.Entity);
			const glm::vec3 speed = SpeedOf(person);
			PersonMuscles::Settings needs;
			needs.GroundMask = settings.MaskBits;
			needs.Strength = settings.Strength;
			// All parts of one person belong together and don't touch each other, or the thighs would trip up the hands.
			AddPersonBodies(Level, person.Body, person.Objects, settings.CategoryBits, settings.MaskBits, static_cast<int16_t>(-1 - static_cast<int32_t>(slot % 32000)));
			person.Muscles.SetSettings(needs);
			person.Muscles.Relax(Level, 1.0f);
			person.Muscles.Launch(*Physics, glm::normalize(top.Rotation), speed);
			person.Muscles.Forget(*Physics, speed);
			person.Firmness = 1.0f;
			person.State = PersonState::Balancing;
			person.WantsReal = person.WaitsForMotion = person.HasWantedLook = false;
			person.WrittenTurn = top.Rotation;
			person.FirmFor = person.DownFor = person.StillFor = person.RealFor = 0.0f;
			SetCharacter(person, false);
		}

		// Puts the object somewhere else and leaves the bones where they are, and takes the bodies away.
		void BecomeLight(Person& person, const glm::vec3& place, const glm::quat& turn)
		{
			const entt::entity hips = person.Objects[PersonBody::Hips];
			const BodyPose lies = Physics->GetPose(hips);
			TransformComponent& top = TransformOf(person.Entity);
			top.Position = place;
			top.Rotation = turn;
			RemovePersonBodies(Level, person.Objects);
			const glm::mat4 parent = Level.ComputeParentTransform(hips);
			TransformComponent parentParts;
			parentParts.SetFromMatrix(parent);
			TransformComponent& local = TransformOf(hips);
			local.Position = glm::vec3(glm::inverse(parent) * glm::vec4(lies.Position, 1.0f));
			local.Rotation = glm::normalize(glm::conjugate(parentParts.Rotation) * lies.Rotation);
			SetCharacter(person, true);
			person.LastPlace = place;
			person.HasPlace = false;
		}

		void StandAgain(Person& person)
		{
			const glm::vec3 speed = person.Muscles.GetSpeed();
			BecomeLight(person, person.Muscles.GetPlace(), person.Muscles.GetHeading());
			person.State = PersonState::Acting;
			auto& registry = Level.GetRegistry();
			if (auto* character = registry.try_get<CharacterComponent>(person.Entity))
				character->Velocity = speed;
			Fade(person);
		}

		// The bones go back to the motion slowly, whatever the animator usually does.
		void Fade(Person& person)
		{
			auto& animator = Level.GetRegistry().get<AnimatorComponent>(person.Entity);
			person.KeptFade = animator.FadeTime;
			animator.FadeTime = std::max(animator.FadeTime, LetGoTime);
			HasKeptFade.push_back(person.Entity);
		}
		std::vector<entt::entity> HasKeptFade; // Until MotionSystem has seen it

		void Fall(Person& person)
		{
			person.State = PersonState::Fallen;
			person.DownFor = person.StillFor = 0.0f;
			person.WaitsForMotion = false;
		}

		void LieDown(Person& person, const PersonComponent& settings, float seconds)
		{
			const float firmness = settings.IsLimp ? LimpBody : SoftBody;
			if (person.Firmness != firmness)
			{
				// Not all at once: somebody who trips still tenses up on the way down.
				person.Firmness = std::max(person.Firmness - seconds * 2.5f, firmness);
				person.Muscles.Relax(Level, person.Firmness);
			}
			float fastest = 0.0f;
			for (const uint32_t part : { uint32_t(PersonBody::Hips), uint32_t(PersonBody::Chest), uint32_t(PersonBody::LowerLegL), uint32_t(PersonBody::LowerLegR) })
				fastest = std::max(fastest, glm::length(Physics->GetLinearVelocity(person.Objects[part])));
			person.DownFor += seconds;
			person.StillFor = fastest < 0.4f ? person.StillFor + seconds : 0.0f;
			if (!settings.GetsUp || settings.IsLimp)
				return;

			auto& animator = Level.GetRegistry().get<AnimatorComponent>(person.Entity);
			const BodyPose hips = Physics->GetPose(person.Objects[PersonBody::Hips]);
			const glm::vec3 up = GetUp();
			const glm::quat lies = hips.Rotation * glm::conjugate(person.Body.Parts[PersonBody::Hips].Turn);
			if (!person.WaitsForMotion)
			{
				// Something that never comes to rest, such as a moving belt, doesn't keep them down for ever.
				if (person.DownFor < settings.DownTime || (person.StillFor < 0.25f && person.DownFor < settings.DownTime + 4.0f))
					return;
				const bool isOnBack = glm::dot(lies * glm::vec3(0.0f, 0.0f, -1.0f), up) > 0.0f;
				const AssetID motion = isOnBack ? settings.GetUpFromBackID : settings.GetUpFromFrontID;
				person.KeptFade = animator.FadeTime;
				if (motion && AssetRegistry::Get().GetMotion(motion))
				{
					animator.Play(motion, false);
					animator.StaysAtEnd = false;
					animator.FadeTime = 0.0f; // The whole pose counts from its first moment.
					person.WaitsForMotion = true;
					return;
				}
			}
			const RaycastHit below = Physics->Raycast(hips.Position + up * 0.3f, hips.Position - up * 2.0f, settings.MaskBits, std::vector<entt::entity>(person.Objects.begin(), person.Objects.end()));
			const glm::vec3 ground = below ? below.Point : hips.Position - up * 0.1f;
			const auto level = [&](const glm::vec3& way) { return NormalOr(way - up * glm::dot(way, up), { 0.0f, 0.0f, 1.0f }); };
			const glm::vec3 head = level(lies * glm::vec3(0.0f, 1.0f, 0.0f));
			glm::quat turn = TurnBetween(glm::vec3(0.0f, 0.0f, -1.0f), head); // Without a motion, they stand up over their feet.
			glm::vec3 place = ground;
			if (person.WaitsForMotion)
			{
				animator.FadeTime = person.KeptFade;
				const glm::vec3 wants = level(person.Pose.Turns[PersonBody::Hips] * glm::conjugate(person.Body.Parts[PersonBody::Hips].Turn) * glm::vec3(0.0f, 1.0f, 0.0f));
				const float angle = std::atan2(glm::dot(glm::cross(wants, head), up), glm::dot(wants, head));
				turn = glm::angleAxis(angle, up);
				place = ground - turn * glm::vec3(person.Pose.HipsAside.x, 0.0f, person.Pose.HipsAside.y);
			}
			BecomeLight(person, place, turn);
			person.State = person.WaitsForMotion ? PersonState::GettingUp : PersonState::Acting;
			person.WaitsForMotion = false;
			Fade(person);
		}

		// ---- Every frame, before the physics

		void Update(float seconds)
		{
			entt::registry& registry = Level.GetRegistry();
			for (const entt::entity entity : HasKeptFade)
				if (Person* person = Find(entity))
					registry.get<AnimatorComponent>(entity).FadeTime = person->KeptFade;
			HasKeptFade.clear();
			Synchronise();
			if (!Physics)
				return;
			FindDangers();
			const glm::vec3 up = GetUp();
			for (uint32_t slot = 0; slot < People.size(); ++slot)
			{
				Person& person = People[slot];
				if (person.Entity == entt::null || !person.Problem.empty())
					continue;
				PersonComponent& settings = registry.get<PersonComponent>(person.Entity);
				auto* character = registry.try_get<CharacterComponent>(person.Entity);
				ChooseBrain(person, settings);

				if (!person.IsReal())
				{
					const glm::vec3 place = TransformOf(person.Entity).Position;
					if (person.HasPlace && seconds > 1e-5f)
						person.Speed = (place - person.LastPlace) / seconds;
					person.Speed = person.HasPlace && glm::length(person.Speed) < 30.0f ? person.Speed : glm::vec3(0.0f); // More than that is somebody being put elsewhere.
					person.LastPlace = place;
					person.HasPlace = true;
					if (person.State == PersonState::GettingUp)
					{
						if (character)
						{
							character->Move = glm::vec3(0.0f);
							character->Jump = false;
						}
						const auto& animator = registry.get<AnimatorComponent>(person.Entity);
						if (MotionSystem::HasEnded(Level, person.Entity) || (animator.MotionID != settings.GetUpFromBackID && animator.MotionID != settings.GetUpFromFrontID))
						{
							person.State = PersonState::Acting;
							if (animator.MotionID == settings.GetUpFromBackID || animator.MotionID == settings.GetUpFromFrontID)
								registry.get<AnimatorComponent>(person.Entity).Stop();
						}
					}

					const bool fallsHard = settings.HardLanding > 0.0f && character && character->IsEnabled && !character->IsOnGround && glm::dot(character->Velocity, up) < -settings.HardLanding;
					const bool wants = settings.IsAlwaysReal && person.State == PersonState::Acting;
					if (person.WantsReal || !person.Blows.empty() || settings.IsLimp || fallsHard || wants || IsAboutToBeHit(person, settings))
					{
						if (!person.WantsReal) // One pose doesn't say how fast it changes, so it takes two.
						{
							person.WantsReal = true;
							person.SinceWanted = 0.0f;
							person.Muscles.Start(Level, person.Body, person.Objects, {});
							person.Muscles.Want(person.Reader.Read(Level), 0.0f);
						}
						else if (seconds > 1e-5f)
						{
							person.Muscles.Want(person.Reader.Read(Level), seconds);
							BecomeReal(person, settings, slot);
						}
					}
				}

				if (person.IsReal())
				{
					for (const Blow& blow : person.Blows)
						person.Muscles.Hit(*Physics, FindPart(person, blow.Point), blow.Impulse, blow.Point);
					person.Blows.clear();
					person.RealFor += seconds;
					person.Pose = person.Reader.Read(Level);
					person.SinceWanted += seconds;
					person.HasNewPose = seconds > 1e-5f;
					Steer(person, settings, character);
					if (settings.IsLimp || (!person.Mind && person.State == PersonState::Balancing))
						if (person.State == PersonState::Balancing)
							Fall(person);
					if (person.State == PersonState::Balancing && person.DownFor > 0.15f)
						Fall(person);
					if (person.State == PersonState::Fallen)
						LieDown(person, settings, seconds);
					else if (!settings.IsAlwaysReal && person.FirmFor > FirmAfter)
						StandAgain(person);
				}
				settings.State = person.State;
			}
		}

		// The object follows the body, and the wishes of the game reach the muscles.
		void Steer(Person& person, const PersonComponent& settings, CharacterComponent* character)
		{
			const glm::vec3 up = GetUp();
			TransformComponent& top = TransformOf(person.Entity);
			glm::vec3 move = character ? character->Move : settings.Move;
			move -= up * glm::dot(move, up);
			person.Move = std::isfinite(glm::length(move)) ? move : glm::vec3(0.0f);

			// Where to look: where the game has turned them, or where they go.
			const auto angleOf = [&](const glm::quat& turn) { const glm::vec3 looks = turn * glm::vec3(0.0f, 0.0f, -1.0f); return std::atan2(-looks.x, -looks.z); };
			const glm::quat heading = person.Muscles.GetHeading();
			if (glm::abs(glm::dot(top.Rotation, person.WrittenTurn)) < 0.99999f)
			{
				person.WantedLook = angleOf(top.Rotation);
				person.HasWantedLook = true;
			}
			if (character && character->TurnSpeed > 0.0f && glm::length(person.Move) > 0.2f)
			{
				person.WantedLook = std::atan2(-person.Move.x, -person.Move.z);
				person.HasWantedLook = true;
			}
			person.Turn = person.HasWantedLook ? glm::clamp(std::remainder(person.WantedLook - angleOf(heading), glm::two_pi<float>()) * 4.0f, -2.5f, 2.5f) : 0.0f;

			// It is drawn between two steps, so the object follows what is drawn.
			const glm::vec3 hips = Level.GetWorldPosition(person.Objects[PersonBody::Hips]);
			if (person.State == PersonState::Balancing)
			{
				top.Position = hips + up * (person.Muscles.GetLevel() - glm::dot(hips, up));
				top.Rotation = heading;
			}
			else
				top.Position = hips - up * std::min(person.Body.HipsHeight * 0.15f, 0.15f);
			person.WrittenTurn = top.Rotation;
			if (character)
			{
				character->Velocity = person.Muscles.GetSpeed();
				character->IsOnGround = person.State == PersonState::Balancing && (person.Muscles.Touches(0) || person.Muscles.Touches(1));
				character->Jump = false;
			}
			Level.GetRegistry().get<AnimatorComponent>(person.Entity).MoveSpeed = person.State == PersonState::Balancing ? person.Muscles.GetMotionSpeed() : 0.0f;
		}

		// ---- Before every step of the physics

		void TakeStep(float seconds)
		{
			std::vector<uint32_t> real;
			for (uint32_t slot = 0; slot < People.size(); ++slot)
				if (People[slot].Entity != entt::null && People[slot].IsReal() && IsWhole(People[slot]))
					real.push_back(slot);
			ParallelForRanges(real.size(), 2, [&](size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; ++i)
				{
					Person& person = People[real[i]];
					if (person.HalfTurn == 0)
						Think(person);
					person.Muscles.Pull(Level, person.HalfTurn * seconds);
					person.HalfTurn = 1 - person.HalfTurn;
				}
			});
		}

		void Think(Person& person)
		{
			if (person.State == PersonState::Fallen)
				person.Muscles.Want(person.Body.GetCurled(), 0.0f, false); // Whatever the motions want. Nobody falls down like a plank.
			else if (person.HasNewPose)
			{
				person.Muscles.Want(person.Pose, person.SinceWanted);
				person.SinceWanted = 0.0f;
				person.HasNewPose = false;
			}
			person.Muscles.See(*Physics, person.Move, person.Turn, person.Seen.data());
			if (person.Mind && person.State == PersonState::Balancing)
				person.Mind->Think(person.Seen.data(), person.Moves.data());
			else
				std::fill(person.Moves.begin(), person.Moves.end(), 0.0f);
			person.Muscles.Decide(person.Moves.data());

			const PersonMuscles::Judgement& judgement = person.Muscles.Judge();
			if (person.State != PersonState::Balancing)
				return;
			person.DownFor = judgement.IsDown ? person.DownFor + PersonMuscles::TurnSeconds : 0.0f;
			const float pace = std::sqrt(9.81f * person.Body.LegLength);
			const bool isFirm = !person.Muscles.Yields() && judgement.HipsOff < 0.4f && std::abs(judgement.HeightOff) < 0.1f && judgement.SpeedOff * pace < 0.5f && judgement.PoseOff < 0.15f
				&& (person.Muscles.Touches(0) || person.Muscles.Touches(1));
			person.FirmFor = isFirm ? person.FirmFor + PersonMuscles::TurnSeconds : 0.0f;
		}

		uint32_t FindPart(const Person& person, const glm::vec3& point) const
		{
			uint32_t best = PersonBody::Chest;
			float closest = 1e30f;
			for (uint32_t i = 0; i < PersonBody::PartCount; ++i)
			{
				const BodyPose pose = Physics->GetPose(person.Objects[i]);
				// Most parts are long, so look at the line through them.
				const glm::vec3 half = pose.Rotation * person.Body.Parts[i].Middle, away = point - pose.Position;
				const float along = glm::clamp(glm::dot(away, half) / std::max(glm::dot(half, half), 1e-6f), 0.0f, 2.0f);
				const float distance = glm::length(away - half * along);
				if (distance < closest)
				{
					closest = distance;
					best = i;
				}
			}
			return best;
		}
	};

	PersonSystem::PersonSystem(PhysicsSystem* physics)
		: m_Physics(physics)
	{
	}

	PersonSystem::~PersonSystem() { OnDetach(); }

	void PersonSystem::OnAttach(Scene* scene)
	{
		OnDetach();
		System::OnAttach(scene);
		m_World = std::make_unique<World>(*scene, m_Physics);
		if (m_Physics)
			m_StepWork = m_Physics->AddStepWork([this](float seconds)
			{
				const Clock::time_point start = Clock::now();
				m_World->TakeStep(seconds);
				m_Stats.Milliseconds += MillisecondsSince(start);
			});
	}

	void PersonSystem::OnDetach()
	{
		if (m_Physics && m_StepWork != 0)
			m_Physics->RemoveStepWork(m_StepWork);
		m_StepWork = 0;
		if (m_Scene)
			m_Scene->GetRegistry().clear<PersonLink>();
		m_World.reset();
		m_Stats = {};
		System::OnDetach();
	}

	void PersonSystem::OnUpdate(float deltaTime)
	{
		if (!m_World)
			return;
		const Clock::time_point start = Clock::now();
		m_World->Update(std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f);
		m_Stats = {};
		for (const World::Person& person : m_World->People)
		{
			m_Stats.People += person.Entity != entt::null && person.Problem.empty();
			m_Stats.Real += person.IsReal();
		}
		m_Stats.Milliseconds = MillisecondsSince(start);
	}

	void PersonSystem::Hit(entt::entity person, const glm::vec3& impulse, const glm::vec3& point)
	{
		if (!m_World)
			return;
		m_World->Synchronise(); // Somebody who was made just now can be hit as well.
		World::Person* who = m_World->Find(person);
		if (who && who->Problem.empty() && std::isfinite(glm::dot(impulse, impulse)) && std::isfinite(glm::dot(point, point)))
			who->Blows.push_back({ impulse, point });
	}

	void PersonSystem::MakeReal(entt::entity person)
	{
		Hit(person, glm::vec3(0.0f), glm::vec3(0.0f));
	}

	entt::entity PersonSystem::FindClosestPart(entt::entity person, const glm::vec3& point) const
	{
		const World::Person* who = m_World ? m_World->Find(person) : nullptr;
		return who && who->Problem.empty() && m_Physics ? who->Objects[m_World->FindPart(*who, point)] : entt::entity(entt::null);
	}

	glm::vec3 PersonSystem::GetVelocity(entt::entity person) const
	{
		const World::Person* who = m_World ? m_World->Find(person) : nullptr;
		return who ? m_World->SpeedOf(*who) : glm::vec3(0.0f);
	}

	bool PersonSystem::HasBrain(entt::entity person) const
	{
		const World::Person* who = m_World ? m_World->Find(person) : nullptr;
		return who && who->Mind != nullptr;
	}

} // namespace Pillar
