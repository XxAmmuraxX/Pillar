#include "MotionSystem.h"
#include "PhysicsSystem.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/Creatures/LegSolver.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Components/Motion/FeetComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/Motions/Motion.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <unordered_map>

namespace Pillar {

	namespace {

		constexpr uint16_t Nowhere = Motion::Nowhere;
		constexpr size_t PerThread = 16; // Characters that one thread takes at a time
		const glm::vec3 Up(0.0f, 1.0f, 0.0f);

		// Which place in a character each bone of a motion has, as Motion::Sample wants it
		using Places = std::vector<uint16_t>;

		// The names of everything below an animator. Characters of the same kind share one.
		struct Skeleton
		{
			std::vector<std::string> Names;
			std::vector<uint16_t> Parents; // Always earlier in the list. Nowhere: hangs from the animator itself

			uint16_t Find(const std::string& name) const
			{
				const auto place = std::find(Names.begin(), Names.end(), name);
				return place == Names.end() ? Nowhere : static_cast<uint16_t>(place - Names.begin());
			}

			// Of the whole body, or only of one bone and everything below it. Made once and then kept.
			// Only for the main thread.
			const Places* GetPlaces(const std::shared_ptr<const Motion>& motion, const std::string& from = {})
			{
				auto& [owner, places] = m_Places[{ motion.get(), from }];
				if (owner.lock() == motion)
					return &places;
				owner = motion;
				places.clear();
				const uint16_t top = from.empty() ? Nowhere : Find(from);
				for (const Motion::Bone& bone : motion->GetBones())
				{
					const uint16_t place = Find(bone.Name);
					uint16_t above = place;
					while (above != Nowhere && above != top)
						above = Parents[above];
					const bool counts = from.empty() || (top != Nowhere && above == top);
					places.push_back(counts ? place : Nowhere);
				}
				return &places;
			}

		private:
			std::map<std::pair<const Motion*, std::string>, std::pair<std::weak_ptr<const Motion>, Places>> m_Places;
		};

		std::shared_ptr<Skeleton> ShareSkeleton(Skeleton&& skeleton)
		{
			static std::vector<std::weak_ptr<Skeleton>> all;
			all.erase(std::remove_if(all.begin(), all.end(), [](const auto& one) { return one.expired(); }), all.end());
			for (const auto& one : all)
				if (auto existing = one.lock(); existing->Names == skeleton.Names && existing->Parents == skeleton.Parents)
					return existing;
			auto added = std::make_shared<Skeleton>(std::move(skeleton));
			all.push_back(added);
			return added;
		}

		// ---- Going over from one motion to another. Only the new motion plays. What is left of the old one
		// is how far each bone was away from the new one and how fast it moved, and that fades out. This
		// needs no second motion, can begin again at any moment, and never jumps or stops short.
		// After D. Bollo, "Inertialization" (GDC 2018).

		// What is left of a distance after some time. The speed is that at the start.
		float FadeOut(float distance, float speed, float length, float time)
		{
			speed = std::min(speed, 0.0f); // A bone that moves away turns back at once, or knees could bend the wrong way.
			if (speed < 0.0f)
				length = std::min(length, -5.0f * distance / speed);
			if (time >= length || length <= 0.0f)
				return 0.0f;
			const float l2 = length * length, l3 = l2 * length;
			const float push = std::max((-8.0f * speed * length - 20.0f * distance) / l2, 0.0f);
			const float a = -(push * l2 + 6.0f * speed * length + 12.0f * distance) / (2.0f * l3 * l2);
			const float b = (3.0f * push * l2 + 16.0f * speed * length + 30.0f * distance) / (2.0f * l2 * l2);
			const float c = -(3.0f * push * l2 + 12.0f * speed * length + 20.0f * distance) / (2.0f * l3);
			return ((((a * time + b) * time + c) * time + 0.5f * push) * time + speed) * time + distance;
		}

		struct Fade
		{
			glm::vec3 Way{ 0.0f }, Axis{ 0.0f }, Growth{ 0.0f }; // The first two have length 1.
			float Distance = 0.0f, Speed = 0.0f;
			float Angle = 0.0f, TurnSpeed = 0.0f;
			float Age = 0.0f, Length = 0.0f; // Seconds. Nothing is left when they are equal.
		};

		// The shortest way from one turn to another, as an axis whose length is the angle
		glm::vec3 WayBetween(const glm::quat& from, const glm::quat& to)
		{
			glm::quat turn = to * glm::conjugate(from);
			if (turn.w < 0.0f)
				turn = -turn;
			const glm::vec3 axis(turn.x, turn.y, turn.z);
			const float sine = glm::length(axis);
			return sine > 1e-6f ? axis * (2.0f * std::atan2(sine, turn.w) / sine) : axis * 2.0f;
		}

		// older and old are how the bone lay in the last two updates, that many seconds apart.
		Fade StartFade(const TransformComponent& older, const TransformComponent& old, float apart, const TransformComponent& now, float length)
		{
			Fade fade;
			fade.Length = length;
			const glm::vec3 way = old.Position - now.Position, turn = WayBetween(now.Rotation, old.Rotation);
			fade.Distance = glm::length(way);
			fade.Angle = glm::length(turn);
			fade.Way = fade.Distance > 1e-7f ? way / fade.Distance : Up;
			fade.Axis = fade.Angle > 1e-6f ? turn / fade.Angle : Up;
			fade.Growth = old.Scale - now.Scale;
			if (apart > 1e-5f)
			{
				fade.Speed = glm::dot(old.Position - older.Position, fade.Way) / apart;
				fade.TurnSpeed = glm::dot(WayBetween(older.Rotation, old.Rotation), fade.Axis) / apart;
			}
			return fade;
		}

		void Apply(const Fade& fade, TransformComponent& bone)
		{
			bone.Position += fade.Way * FadeOut(fade.Distance, fade.Speed, fade.Length, fade.Age);
			const float angle = FadeOut(fade.Angle, fade.TurnSpeed, fade.Length, fade.Age);
			if (angle != 0.0f)
				bone.Rotation = glm::normalize(glm::angleAxis(angle, fade.Axis) * bone.Rotation);
			bone.Scale += fade.Growth * FadeOut(1.0f, 0.0f, fade.Length, fade.Age);
		}

		void Mix(TransformComponent& bone, const TransformComponent& other, float share)
		{
			bone.Position = glm::mix(bone.Position, other.Position, share);
			bone.Scale = glm::mix(bone.Scale, other.Scale, share);
			const float side = glm::dot(bone.Rotation, other.Rotation) < 0.0f ? -share : share;
			bone.Rotation = glm::normalize(bone.Rotation * (1.0f - share) + other.Rotation * side);
		}

		// ---- What each animator is doing

		struct Player
		{
			AssetID ID;
			std::shared_ptr<const Motion> Data; // Null if there is none.
			const Places* Bones = nullptr;
		};
		struct Gait : Player
		{
			float MoveSpeed = 0.0f;
		};
		struct LayerState : Player
		{
			std::string Bone;
			uint32_t Starts = 0;
			bool Loops = true, IsLeaving = false, IsCovered = false, HasEnded = false;
			float Speed = 1.0f, Share = 1.0f, Time = 0.0f;
			float Weight = 0.0f; // Goes to 1 while it comes and to 0 while it leaves
		};
		struct Leg
		{
			uint16_t Foot = Nowhere, Lower = Nowhere, Upper = Nowhere, Toes = Nowhere;
			float RestHeight = 0.0f; // Of the ankle, when the character just stands there
			float Ground = 0.0f;     // Height in the world, following what is there
			glm::vec3 Normal{ 0.0f, 1.0f, 0.0f };
			glm::vec3 LastPoint{ 0.0f };
		};

		// Where every bone is, relative to the character, from where each is relative to its parent
		void LayOut(const Skeleton& body, const std::vector<TransformComponent>& pose, std::vector<TransformComponent>& bones)
		{
			bones.resize(pose.size());
			for (size_t i = 0; i < pose.size(); ++i)
			{
				if (body.Parents[i] == Nowhere)
				{
					bones[i] = pose[i];
					continue;
				}
				const TransformComponent& parent = bones[body.Parents[i]];
				bones[i].Rotation = parent.Rotation * pose[i].Rotation;
				bones[i].Position = parent.Position + parent.Rotation * (parent.Scale * pose[i].Position);
				bones[i].Scale = parent.Scale * pose[i].Scale;
			}
		}

		// Bends a leg until its ankle is at a point, and turns the foot. bones is how the pose lies now. The
		// hips have moved since by some way.
		void BendLeg(const Skeleton& body, const Leg& leg, std::vector<TransformComponent>& pose, const std::vector<TransformComponent>& bones,
			const glm::vec3& moved, const glm::vec3& ankle, const glm::quat& foot)
		{
			const glm::vec3 points[3] = { bones[leg.Upper].Position + moved, bones[leg.Lower].Position + moved, bones[leg.Foot].Position + moved };
			LegSolver::Pose bent;
			LegSolver(points, 3, Up, false).Solve(ankle, bent);
			const glm::quat upper = bent.Turns[0] * bones[leg.Upper].Rotation, lower = bent.Turns[1] * bones[leg.Lower].Rotation;
			pose[leg.Upper].Rotation = glm::normalize(glm::conjugate(bones[body.Parents[leg.Upper]].Rotation) * upper);
			pose[leg.Lower].Rotation = glm::normalize(glm::conjugate(upper) * lower);
			pose[leg.Foot].Rotation = glm::normalize(glm::conjugate(lower) * foot);
		}

		// Goes on the object with the animator. Never saved
		struct AnimatorState
		{
			std::shared_ptr<Skeleton> Body;
			std::vector<entt::entity> Objects; // As in Body
			std::vector<uint32_t> ChildCounts; // Of each of them, then of the animator itself. For noticing changes
			std::vector<bool> IsOther;         // Another animator, whose bones are its own business
			uint32_t NextCheck = 0;
			bool IsLinked = false, IsWhole = true;

			std::vector<uint8_t> Moves; // Whether any motion has moved this bone
			std::vector<uint8_t> Taken; // Whether it belongs to the physics
			bool AnyTaken = false;
			std::vector<TransformComponent> Rest;
			std::vector<TransformComponent> Older, Old, Base; // Without layers: the last three poses
			std::vector<TransformComponent> Wanted;           // With layers and feet
			std::vector<Fade> Fades;
			bool IsFading = false, HasPose = false;
			float LastSeconds = 0.0f;

			Player Main;
			std::vector<Gait> Gaits;
			bool GaitsChanged = false, PlaysMain = false;
			AssetID PlayingID;
			uint32_t Starts = 0;
			float Time = 0.0f;      // Of Main
			float Round = 0.0f;     // How much of a round of steps the gaits have done, from 0 to 1
			float StandTime = 0.0f; // Of gaits that stand still
			bool HasEnded = false;
			std::vector<LayerState> Layers;
			glm::vec3 Travel{ 0.0f };

			std::vector<std::string> FeetNames;
			std::vector<Leg> Legs;
			uint16_t Hips = Nowhere;
			float HipsOffset = 0.0f;
			bool HasGround = false;
			glm::vec3 LastPlace{ 0.0f };
		};

		// Goes on every bone.
		struct BoneLink
		{
			entt::entity Animator = entt::null;
			uint32_t Place = 0;
		};

		struct Work
		{
			entt::entity Entity;
			AnimatorComponent* Settings;
			AnimatorState* State;
			const FeetComponent* Feet;
		};

		float WrapTime(float time, float duration)
		{
			if (duration <= 0.0f)
				return 0.0f;
			time = std::fmod(time, duration);
			return time < 0.0f ? time + duration : time;
		}

		// Working memory of one thread
		struct Scratch
		{
			std::vector<TransformComponent> Pose, Bones;
			std::vector<TransformComponent> Feet; // Where one motion has them and where the other one does, in turns
			std::vector<entt::entity> Own;
		};

		class Animating
		{
		public:
			explicit Animating(Scene& scene) : m_Scene(scene), m_Registry(scene.GetRegistry()) {}

			void Run(float seconds, entt::entity only, MotionStats* stats, bool isPreview);

		private:
			bool IsLinked(const Work& work) const;
			void Link(const Work& work, bool isPreview);
			void FindMotions(const Work& work);
			Player FindMotion(AssetID id, AnimatorState& state, const std::string& from = {});
			void FindLegs(const Work& work);

			void Animate(const Work& work, float seconds, Scratch& scratch);
			void PlayMain(const Work& work, float seconds);
			void PlayGaits(const Work& work, float seconds, Scratch& scratch);
			void SampleTravelling(const Player& player, float time, float moved, bool staysOnSpot, AnimatorState& state, std::vector<TransformComponent>& pose, glm::vec3& travel) const;
			void PlayLayers(const Work& work, float seconds, Scratch& scratch);
			void PlaceFeet(const Work& work, float seconds, Scratch& scratch);

			Scene& m_Scene;
			entt::registry& m_Registry;
			const PhysicsSystem* m_Physics = nullptr;
			std::vector<std::pair<AssetID, std::shared_ptr<const Motion>>> m_Motions; // Those looked up in this update
		};

		bool IsTaken(const entt::registry& registry, entt::entity bone)
		{
			const auto* body = registry.try_get<Rigidbody3DComponent>(bone);
			return body && body->Type == BodyType::Dynamic && body->IsEnabled;
		}

		// ---- Finding things. On the main thread, except for IsLinked

		// Whether everything still hangs where it did
		bool Animating::IsLinked(const Work& work) const
		{
			const AnimatorState& state = *work.State;
			if (!state.IsLinked || state.ChildCounts.back() != m_Scene.GetChildCount(work.Entity))
				return false;
			for (size_t i = 0; i < state.Objects.size(); ++i)
			{
				const entt::entity object = state.Objects[i];
				if (!m_Registry.valid(object) || !m_Registry.all_of<HierarchyComponent, TransformComponent>(object))
					return false;
				const uint16_t parent = state.Body->Parents[i];
				if (m_Registry.get<HierarchyComponent>(object).Parent != (parent == Nowhere ? work.Entity : state.Objects[parent]) ||
					state.IsOther[i] != m_Registry.all_of<AnimatorComponent>(object) ||
					(!state.IsOther[i] && state.ChildCounts[i] != m_Scene.GetChildCount(object)))
					return false;
			}
			return true;
		}

		void Animating::Link(const Work& work, bool isPreview)
		{
			AnimatorState& state = *work.State;
			// Something was added or taken away. What stays goes on as it was.
			std::unordered_map<entt::entity, size_t> before;
			for (size_t i = 0; i < state.Objects.size(); ++i)
				before.emplace(state.Objects[i], i);
			const AnimatorState last = std::move(state);
			state = {};

			Skeleton body;
			std::vector<std::pair<entt::entity, uint16_t>> open{ { work.Entity, Nowhere } };
			std::vector<uint32_t> counts;
			for (size_t next = 0; next < open.size(); ++next)
			{
				const auto [parent, place] = open[next];
				if (place != Nowhere && state.IsOther[place])
					continue;
				for (Entity child : m_Scene.GetChildren(Entity(parent, &m_Scene)))
				{
					if (body.Names.size() >= Nowhere || !child.HasComponent<TransformComponent>())
						continue;
					const auto* tag = child.TryGetComponent<TagComponent>();
					open.emplace_back(child, static_cast<uint16_t>(body.Names.size()));
					body.Names.push_back(tag ? tag->Tag : std::string());
					body.Parents.push_back(place);
					state.Objects.push_back(child);
					state.IsOther.push_back(child.HasComponent<AnimatorComponent>());
					state.ChildCounts.push_back(static_cast<uint32_t>(m_Scene.GetChildCount(child)));
				}
			}
			state.ChildCounts.push_back(static_cast<uint32_t>(m_Scene.GetChildCount(work.Entity)));
			state.Body = ShareSkeleton(std::move(body));
			state.IsLinked = true;

			const size_t count = state.Objects.size();
			state.Moves.resize(count);
			state.Taken.resize(count);
			state.Fades.resize(count);
			state.Rest.resize(count);
			for (size_t i = 0; i < count; ++i)
			{
				m_Registry.emplace_or_replace<BoneLink>(state.Objects[i], work.Entity, static_cast<uint32_t>(i));
				state.Rest[i] = m_Registry.get<TransformComponent>(state.Objects[i]);
				if (work.Settings->Rest && !isPreview)
					for (const auto& [name, transform] : *work.Settings->Rest)
						if (name == state.Body->Names[i])
							state.Rest[i] = transform;
			}
			state.Base = state.Old = state.Older = state.Wanted = state.Rest;
			for (size_t i = 0; i < count; ++i)
			{
				const auto old = before.find(state.Objects[i]);
				if (old == before.end())
					continue;
				state.Moves[i] = last.Moves[old->second];
				state.Taken[i] = last.Taken[old->second];
				state.Fades[i] = last.Fades[old->second];
				if (last.Moves[old->second])
					state.Rest[i] = last.Rest[old->second];
				state.Base[i] = last.Base[old->second];
				state.Old[i] = last.Old[old->second];
				state.Older[i] = last.Older[old->second];
				state.Wanted[i] = last.Wanted[old->second];
			}
			state.AnyTaken = last.AnyTaken;
			state.IsFading = last.IsFading;
			state.HasPose = last.HasPose;
			state.LastSeconds = last.LastSeconds;
			state.PlaysMain = last.PlaysMain;
			state.PlayingID = last.PlayingID;
			state.Starts = last.Starts;
			state.Time = last.Time;
			state.Round = last.Round;
			state.StandTime = last.StandTime;
			state.HasEnded = last.HasEnded;
			state.Gaits = last.Gaits;
			state.Layers = last.Layers;
			state.HipsOffset = last.HipsOffset;
			for (LayerState& layer : state.Layers)
				layer.Bones = layer.Data ? state.Body->GetPlaces(layer.Data, layer.Bone) : nullptr;
			if (!isPreview && !work.Settings->Rest)
			{
				auto rest = std::make_shared<std::vector<std::pair<std::string, TransformComponent>>>();
				for (size_t i = 0; i < count; ++i)
					rest->emplace_back(state.Body->Names[i], state.Rest[i]);
				work.Settings->Rest = std::move(rest);
			}
		}

		Player Animating::FindMotion(AssetID id, AnimatorState& state, const std::string& from)
		{
			if (!id)
				return {};
			auto known = std::find_if(m_Motions.begin(), m_Motions.end(), [id](const auto& one) { return one.first == id; });
			if (known == m_Motions.end())
				known = m_Motions.insert(m_Motions.end(), { id, AssetRegistry::Get().GetMotion(id) });
			if (!known->second)
				return {};
			return { id, known->second, state.Body->GetPlaces(known->second, from) };
		}

		void Animating::FindMotions(const Work& work)
		{
			AnimatorState& state = *work.State;
			const AnimatorComponent& settings = *work.Settings;
			const auto marks = [&state](const Player& player) {
				for (size_t i = 0; player.Bones && i < player.Bones->size(); ++i)
					if ((*player.Bones)[i] != Nowhere)
						state.Moves[(*player.Bones)[i]] = true;
			};
			// Looking up where the bones are takes much longer than seeing that nothing has changed.
			const auto isSame = [this](const Player& player, AssetID id) {
				if (player.ID != id || !player.Bones)
					return false;
				const auto known = std::find_if(m_Motions.begin(), m_Motions.end(), [id](const auto& one) { return one.first == id; });
				return known != m_Motions.end() && known->second == player.Data;
			};

			if (!settings.MotionID)
				state.Main = {};
			else if (!isSame(state.Main, settings.MotionID))
				marks(state.Main = FindMotion(settings.MotionID, state));

			size_t used = 0;
			for (const auto& one : settings.BySpeed)
			{
				if (used < state.Gaits.size() && isSame(state.Gaits[used], one.MotionID))
				{
					state.Gaits[used++].MoveSpeed = std::isfinite(one.MoveSpeed) ? one.MoveSpeed : 0.0f;
					continue;
				}
				const Player player = FindMotion(one.MotionID, state);
				if (!player.Data)
					continue;
				if (used == state.Gaits.size())
					state.Gaits.emplace_back();
				state.GaitsChanged |= state.Gaits[used].ID != player.ID;
				static_cast<Player&>(state.Gaits[used]) = player;
				marks(player);
				state.Gaits[used++].MoveSpeed = std::isfinite(one.MoveSpeed) ? one.MoveSpeed : 0.0f;
			}
			state.GaitsChanged |= used != state.Gaits.size();
			state.Gaits.resize(used);

			// Those that nobody wants any more leave, and new ones come after the one that they replace.
			for (LayerState& layer : state.Layers)
				layer.IsLeaving |= !layer.IsCovered && std::none_of(settings.Layers.begin(), settings.Layers.end(),
					[&](const AnimatorComponent::Layer& one) { return one.Bone == layer.Bone; });
			for (const AnimatorComponent::Layer& one : settings.Layers)
			{
				auto place = std::find_if(state.Layers.begin(), state.Layers.end(),
					[&](const LayerState& layer) { return layer.Bone == one.Bone && !layer.IsLeaving && !layer.IsCovered; });
				if (place == state.Layers.end() || place->ID != one.MotionID || place->Starts != one.Starts)
				{
					LayerState added;
					static_cast<Player&>(added) = FindMotion(one.MotionID, state, one.Bone);
					added.ID = one.MotionID;
					added.Bone = one.Bone;
					added.Starts = one.Starts;
					if (place != state.Layers.end())
					{
						place->IsCovered = added.Data != nullptr;
						place->IsLeaving = !added.Data;
						++place;
					}
					added.Time = one.Speed < 0.0f && added.Data ? added.Data->GetDuration() : 0.0f;
					marks(added);
					place = state.Layers.insert(place, std::move(added));
				}
				else if (!isSame(*place, one.MotionID)) // The file was read again.
				{
					static_cast<Player&>(*place) = FindMotion(one.MotionID, state, one.Bone);
					place->ID = one.MotionID;
					marks(*place);
				}
				place->Loops = one.Loops;
				place->Speed = one.Speed;
				place->Share = one.Share;
			}
		}

		void Animating::FindLegs(const Work& work)
		{
			AnimatorState& state = *work.State;
			if (!work.Feet || (state.FeetNames == work.Feet->Feet && !state.Legs.empty()))
				return;
			state.FeetNames = work.Feet->Feet;
			state.Legs.clear();
			state.HasGround = false;
			const Skeleton& body = *state.Body;
			for (const std::string& name : work.Feet->Feet)
			{
				Leg leg;
				leg.Foot = body.Find(name);
				leg.Lower = leg.Foot == Nowhere ? Nowhere : body.Parents[leg.Foot];
				leg.Upper = leg.Lower == Nowhere ? Nowhere : body.Parents[leg.Lower];
				const uint16_t hips = leg.Upper == Nowhere ? Nowhere : body.Parents[leg.Upper];
				if (hips == Nowhere)
					continue;
				state.Hips = hips;
				const auto toes = std::find(body.Parents.begin(), body.Parents.end(), leg.Foot);
				leg.Toes = toes == body.Parents.end() ? Nowhere : static_cast<uint16_t>(toes - body.Parents.begin());
				glm::mat4 rest = state.Rest[leg.Foot].GetTransform();
				for (uint16_t above = leg.Lower; above != Nowhere; above = body.Parents[above])
					rest = state.Rest[above].GetTransform() * rest;
				leg.RestHeight = rest[3].y;
				state.Legs.push_back(leg);
			}
		}

		// ---- Working out one character. On any thread

		// A motion can carry the hips along. The object gets the even part of that on level ground, and the hips
		// keep the rest, so both together are exactly where the motion wants them.
		void Animating::SampleTravelling(const Player& player, float time, float moved, bool staysOnSpot, AnimatorState& state,
			std::vector<TransformComponent>& pose, glm::vec3& travel) const
		{
			player.Data->Sample(time, pose.data(), player.Bones->data());
			travel = glm::vec3(0.0f);
			const int bone = player.Data->GetTravellingBone();
			const uint16_t place = bone < 0 ? Nowhere : (*player.Bones)[bone];
			const float duration = player.Data->GetDuration();
			if (place == Nowhere || duration <= 0.0f)
				return;
			glm::mat3 toObject(1.0f);
			for (uint16_t above = state.Body->Parents[place]; above != Nowhere; above = state.Body->Parents[above])
				toObject = glm::mat3(pose[above].GetTransform()) * toObject;
			glm::vec3 way = toObject * player.Data->GetTravel();
			way.y = 0.0f;
			const float determinant = glm::determinant(toObject);
			if (glm::dot(way, way) < 1e-8f || std::abs(determinant) < 1e-12f)
				return;
			travel = way * (moved / duration);
			if (staysOnSpot)
				pose[place].Position -= glm::inverse(toObject) * way * (time / duration);
		}

		void Animating::PlayMain(const Work& work, float seconds)
		{
			AnimatorState& state = *work.State;
			const AnimatorComponent& settings = *work.Settings;
			const float duration = state.Main.Data->GetDuration();
			const float before = state.Time;
			float moved = seconds * settings.Speed;
			state.Time += moved;
			if (settings.Loops)
				state.Time = WrapTime(state.Time, duration);
			else
			{
				state.HasEnded = settings.Speed < 0.0f ? state.Time <= 0.0f : state.Time >= duration;
				state.Time = std::clamp(state.Time, 0.0f, duration);
				moved = state.Time - before;
			}
			glm::vec3 travel;
			SampleTravelling(state.Main, state.Time, moved, settings.Loops || settings.MovesObject, state, state.Base, travel);
			state.Travel = travel;
		}

		// Two motions with steps have to put the same foot down at the same time, or mixing them gives nonsense.
		// So they share one clock, which counts rounds and not seconds. It runs just as fast as the feet need to
		// carry the character at its speed.
		void Animating::PlayGaits(const Work& work, float seconds, Scratch& scratch)
		{
			AnimatorState& state = *work.State;
			const AnimatorComponent& settings = *work.Settings;
			const auto& gaits = state.Gaits;
			const bool hasBackward = std::any_of(gaits.begin(), gaits.end(), [](const Gait& gait) { return gait.MoveSpeed < 0.0f; });
			const float size = std::abs(m_Registry.get<TransformComponent>(work.Entity).Scale.y);
			const float wanted = std::isfinite(settings.MoveSpeed) ? settings.MoveSpeed / std::max(size, 1e-3f) : 0.0f;
			const float speed = hasBackward ? wanted : std::abs(wanted);
			const Gait *slower = nullptr, *faster = nullptr;
			for (const Gait& gait : gaits)
			{
				if (gait.MoveSpeed <= speed && (!slower || gait.MoveSpeed > slower->MoveSpeed))
					slower = &gait;
				if (gait.MoveSpeed > speed && (!faster || gait.MoveSpeed < faster->MoveSpeed))
					faster = &gait;
			}
			float share = 0.0f; // Of the faster one
			if (!slower)
				std::swap(slower, faster);
			else if (faster)
				share = (speed - slower->MoveSpeed) / (faster->MoveSpeed - slower->MoveSpeed);
			// Who walks half as fast doesn't take steps half as long, but 0.7 times as long and 0.7 times as often.
			if (faster && std::abs(slower->MoveSpeed) < 1e-4f)
				share = std::sqrt(share);
			else if (faster && std::abs(faster->MoveSpeed) < 1e-4f)
				share = 1.0f - std::sqrt(1.0f - share);
			if (share < 0.001f)
				faster = nullptr;
			else if (share > 0.999f)
				slower = std::exchange(faster, nullptr);

			const auto stride = [](const Gait& gait) { return std::abs(gait.MoveSpeed) * gait.Data->GetDuration(); };
			const float length = faster ? glm::mix(stride(*slower), stride(*faster), share) : stride(*slower);
			float rounds = 0.0f; // Per second
			if (length > 1e-4f)
			{
				// Far from any of its motions, the steps change as well. Twice as fast as they were made is enough.
				const float duration = faster ? glm::mix(slower->Data->GetDuration(), faster->Data->GetDuration(), share) : slower->Data->GetDuration();
				rounds = std::min(std::abs(speed) / length, 2.0f / std::max(duration, 1e-3f));
			}
			const float direction = !hasBackward && wanted < 0.0f ? -1.0f : 1.0f;
			const float turned = rounds * seconds * settings.Speed * direction;
			state.Round = WrapTime(state.Round + turned, 1.0f);
			state.StandTime += seconds * settings.Speed;
			if (std::abs(state.StandTime) > 36000.0f)
				state.StandTime = 0.0f;

			const auto play = [&](const Gait& gait, std::vector<TransformComponent>& pose) {
				const float duration = gait.Data->GetDuration();
				const bool stands = std::abs(gait.MoveSpeed) < 1e-4f;
				glm::vec3 travel;
				SampleTravelling(gait, stands ? WrapTime(state.StandTime, duration) : state.Round * duration, stands ? 0.0f : turned * duration, true, state, pose, travel);
				return travel;
			};
			state.Travel = play(*slower, state.Base);
			if (!faster)
				return;
			scratch.Pose = state.Rest;
			state.Travel = glm::mix(state.Travel, play(*faster, scratch.Pose), share);
			const auto noteFeet = [&](const std::vector<TransformComponent>& pose) {
				LayOut(*state.Body, pose, scratch.Bones);
				for (const Leg& leg : state.Legs)
					scratch.Feet.push_back(scratch.Bones[leg.Foot]);
			};
			scratch.Feet.clear();
			if (!state.Legs.empty())
			{
				noteFeet(state.Base);
				noteFeet(scratch.Pose);
			}
			for (size_t i = 0; i < state.Base.size(); ++i)
				if (state.Moves[i])
					Mix(state.Base[i], scratch.Pose[i], share);
			if (state.Legs.empty())
				return;

			// Halfway between two bent legs, a foot is not halfway between two feet. It would drag through the
			// ground. So mix the feet themselves, and bend the legs to fit.
			LayOut(*state.Body, state.Base, scratch.Bones);
			for (size_t i = 0; i < state.Legs.size(); ++i)
			{
				TransformComponent foot = scratch.Feet[i];
				Mix(foot, scratch.Feet[state.Legs.size() + i], share);
				BendLeg(*state.Body, state.Legs[i], state.Base, scratch.Bones, glm::vec3(0.0f), foot.Position, foot.Rotation);
			}
		}

		void Animating::PlayLayers(const Work& work, float seconds, Scratch& scratch)
		{
			AnimatorState& state = *work.State;
			const float fadeTime = std::max(work.Settings->FadeTime, 1e-4f);
			for (LayerState& layer : state.Layers)
			{
				if (!layer.Data)
					continue;
				const float duration = layer.Data->GetDuration();
				layer.Time += seconds * layer.Speed;
				if (layer.Loops)
					layer.Time = WrapTime(layer.Time, duration);
				else
				{
					// Let go early enough to be back when it is over.
					const float left = (layer.Speed < 0.0f ? layer.Time : duration - layer.Time) / std::max(std::abs(layer.Speed), 1e-3f);
					layer.HasEnded |= left <= std::min(fadeTime, 0.5f * duration);
					layer.Time = std::clamp(layer.Time, 0.0f, duration);
				}
				const bool leaves = layer.IsLeaving || layer.HasEnded;
				layer.Weight = std::clamp(layer.Weight + (leaves ? -seconds : seconds) / fadeTime, 0.0f, 1.0f);
				const float weight = layer.Weight * layer.Weight * (3.0f - 2.0f * layer.Weight) * std::clamp(layer.Share, 0.0f, 1.0f);
				if (weight <= 0.0f)
					continue;
				scratch.Pose = state.Wanted; // What the motion says nothing about stays.
				layer.Data->Sample(layer.Time, scratch.Pose.data(), layer.Bones->data());
				for (const uint16_t place : *layer.Bones)
					if (place != Nowhere)
						Mix(state.Wanted[place], scratch.Pose[place], weight);
			}

			// Those that left, and those that others have covered completely
			auto& settings = work.Settings->Layers;
			for (size_t i = 0; i < state.Layers.size();)
			{
				const LayerState& layer = state.Layers[i];
				const bool isGone = (layer.IsLeaving || layer.HasEnded) && layer.Weight <= 0.0f;
				const bool isHidden = layer.IsCovered && std::any_of(state.Layers.begin() + i + 1, state.Layers.end(),
					[&](const LayerState& other) { return other.Bone == layer.Bone && other.Weight >= 1.0f; });
				const bool isOrphan = layer.IsCovered && std::none_of(state.Layers.begin() + i + 1, state.Layers.end(),
					[&](const LayerState& other) { return other.Bone == layer.Bone; });
				if (!isGone && !isHidden)
				{
					state.Layers[i].IsLeaving |= isOrphan;
					++i;
					continue;
				}
				if (layer.HasEnded && !layer.IsLeaving && !layer.IsCovered)
					settings.erase(std::remove_if(settings.begin(), settings.end(), [&](const AnimatorComponent::Layer& one) {
						return one.Bone == layer.Bone && one.Starts == layer.Starts; }), settings.end());
				state.Layers.erase(state.Layers.begin() + i);
			}
		}

		void Animating::Animate(const Work& work, float seconds, Scratch& scratch)
		{
			AnimatorState& state = *work.State;
			AnimatorComponent& settings = *work.Settings;
			const float played = settings.IsPlaying ? seconds : 0.0f;
			state.Travel = glm::vec3(0.0f);

			// Something other than before?
			if (state.HasEnded && !settings.Loops && !settings.StaysAtEnd && !state.Gaits.empty() && settings.Starts == state.Starts && settings.MotionID == state.PlayingID)
			{
				settings.MotionID = {};
				state.Main = {};
			}
			const bool playsMain = state.Main.Data != nullptr;
			const bool changes = playsMain != state.PlaysMain || (playsMain && (settings.MotionID != state.PlayingID || settings.Starts != state.Starts)) ||
				(!playsMain && state.GaitsChanged);
			state.GaitsChanged = false;
			if (changes)
			{
				state.PlaysMain = playsMain;
				state.PlayingID = settings.MotionID;
				state.Starts = settings.Starts;
				state.HasEnded = false;
				if (playsMain)
					state.Time = settings.Speed < 0.0f ? state.Main.Data->GetDuration() : 0.0f;
			}
			if (!state.HasPose && std::isfinite(settings.StartsAt))
			{
				state.Round = WrapTime(settings.StartsAt, 1.0f);
				state.StandTime = 60.0f * state.Round;
				if (playsMain && settings.Loops)
					state.Time = state.Round * state.Main.Data->GetDuration();
			}

			std::swap(state.Older, state.Old);
			std::swap(state.Old, state.Base);
			for (size_t i = 0; i < state.Rest.size(); ++i)
				if (!state.Moves[i]) // The game may move what hangs from a bone.
					state.Rest[i] = m_Registry.get<TransformComponent>(state.Objects[i]);
			state.Base = state.Rest;
			if (playsMain)
				PlayMain(work, played);
			else if (!state.Gaits.empty())
				PlayGaits(work, played, scratch);

			const bool startsFade = changes && state.HasPose && settings.FadeTime > 0.0f;
			if (changes && !startsFade)
				state.IsFading = false;
			const bool hasBodies = state.AnyTaken || !m_Registry.storage<Rigidbody3DComponent>().empty();
			state.AnyTaken = false;
			if (startsFade || state.IsFading || hasBodies)
			{
				bool isFading = false;
				for (size_t i = 0; i < state.Base.size(); ++i)
				{
					if (!state.Moves[i])
						continue;
					Fade& fade = state.Fades[i];
					const bool wasTaken = state.Taken[i];
					state.Taken[i] = hasBodies && IsTaken(m_Registry, state.Objects[i]);
					state.AnyTaken |= state.Taken[i] != 0;
					if (wasTaken && !state.Taken[i]) // The physics lets go of it. Go on from there.
					{
						const TransformComponent& lies = m_Registry.get<TransformComponent>(state.Objects[i]);
						fade = StartFade(lies, lies, 0.0f, state.Base[i], std::max(settings.FadeTime, 0.0f));
						state.Old[i] = lies;
					}
					else if (startsFade)
						fade = StartFade(state.Older[i], state.Old[i], state.LastSeconds, state.Base[i], settings.FadeTime);
					else if (changes)
						fade = {};
					if (fade.Age >= fade.Length)
						continue;
					fade.Age += seconds;
					Apply(fade, state.Base[i]);
					isFading |= fade.Age < fade.Length;
				}
				state.IsFading = isFading;
			}
			state.LastSeconds = state.HasPose ? seconds : 0.0f;
			if (!state.HasPose)
				state.Old = state.Base;
			state.HasPose = true;

			state.Wanted = state.Base;
			if (!state.Layers.empty())
				PlayLayers(work, played, scratch);
			if (work.Feet && !state.Legs.empty())
				PlaceFeet(work, seconds, scratch);

			for (size_t i = 0; i < state.Wanted.size(); ++i)
				if (state.Moves[i] && !state.Taken[i])
					m_Registry.get<TransformComponent>(state.Objects[i]) = state.Wanted[i];

			auto& object = m_Registry.get<TransformComponent>(work.Entity);
			state.Travel = object.Rotation * (object.Scale * state.Travel);
			if (settings.MovesObject)
				object.Position += state.Travel;
		}

		// ---- Feet

		void Animating::PlaceFeet(const Work& work, float seconds, Scratch& scratch)
		{
			AnimatorState& state = *work.State;
			const FeetComponent& settings = *work.Feet;
			const Skeleton& body = *state.Body;
			auto& pose = state.Wanted;
			const float share = std::clamp(settings.Share, 0.0f, 1.0f);

			const glm::mat4 toWorld = m_Scene.ComputeWorldTransform(work.Entity);
			const glm::vec3 place = toWorld[3];
			const float scale = glm::length(glm::vec3(toWorld[1]));
			if (scale < 1e-6f || seconds <= 0.0f)
				return;
			// After a jump to somewhere else, nothing of before counts.
			const bool isNew = !state.HasGround || glm::distance(place, state.LastPlace) > 0.5f + 20.0f * seconds;
			state.LastPlace = place;
			state.HasGround = true;

			auto& bones = scratch.Bones;
			LayOut(body, pose, bones);

			// Its own colliders are not ground.
			auto& own = scratch.Own;
			own.assign(1, work.Entity);
			if (!m_Registry.storage<Rigidbody3DComponent>().empty() || !m_Registry.storage<Collider3DComponent>().empty())
				for (const entt::entity object : state.Objects)
					if (m_Registry.any_of<Rigidbody3DComponent, Collider3DComponent>(object))
						own.push_back(object);

			struct Goal { glm::vec3 Point; float Offset, Planted; glm::quat Tilt; };
			std::vector<Goal> goals;
			const auto look = [&](const glm::vec3& above) -> RaycastHit {
				if (!m_Physics) // Then all is level.
					return {};
				const glm::vec3 from(above.x, place.y + settings.Reach, above.z), to(above.x, place.y - settings.Reach, above.z);
				return m_Physics->Raycast(from, to, settings.GroundMask, own);
			};
			const float follow = settings.SmoothTime > 0.0f ? 1.0f - std::exp(-2.0f * seconds / settings.SmoothTime) : 1.0f;
			float highest = -INFINITY;
			for (Leg& leg : state.Legs)
			{
				const glm::vec3 ankle = bones[leg.Foot].Position;
				const glm::vec3 point = toWorld * glm::vec4(ankle, 1.0f);
				glm::vec3 toes = leg.Toes != Nowhere ? glm::vec3(toWorld * glm::vec4(bones[leg.Toes].Position, 1.0f)) : point;

				// A foot that swings looks where it is about to be, so that it lifts before it hits a step.
				glm::vec3 moves = isNew ? glm::vec3(0.0f) : (point - leg.LastPoint) / seconds;
				moves.y = 0.0f;
				leg.LastPoint = point;
				const float height = (ankle.y - leg.RestHeight) * scale;
				const float planted = 1.0f - glm::smoothstep(0.02f, 0.08f, height);
				toes += moves * std::min((1.0f - planted) * settings.SmoothTime, 0.3f / std::max(glm::length(moves), 1e-3f));

				float ground = place.y;
				glm::vec3 normal = Up;
				const RaycastHit heel = look(point), tip = look(toes);
				if (heel && tip)
				{
					// On a slope, both are on one plane, and the foot lies on it. Where they are not, there is an edge
					// between them, and the foot stands level on the higher side.
					const glm::vec3 across = tip.Point - heel.Point;
					const bool isPlane = heel.Normal.y > 0.3f && std::abs(glm::dot(across, heel.Normal)) < 0.03f;
					ground = isPlane ? heel.Point.y : std::max(heel.Point.y, tip.Point.y);
					normal = isPlane ? heel.Normal : heel.Point.y > tip.Point.y ? heel.Normal : tip.Normal;
				}
				else if (heel || tip)
				{
					ground = (heel ? heel : tip).Point.y;
					normal = (heel ? heel : tip).Normal;
				}
				if (normal.y < 0.3f)
					normal = Up;
				leg.Ground = isNew ? ground : glm::mix(leg.Ground, ground, follow);
				leg.Normal = isNew ? normal : glm::normalize(glm::mix(leg.Normal, normal, follow));

				Goal goal;
				goal.Point = ankle;
				goal.Point.y = std::max(ankle.y, leg.RestHeight); // Two motions mixed can push a foot into the ground.
				goal.Planted = planted;
				// An ankle above a slope is a little farther above the point right below it.
				goal.Offset = (leg.Ground - place.y + leg.RestHeight * scale * (1.0f / leg.Normal.y - 1.0f)) * share / scale;
				const glm::vec3 lean = glm::transpose(glm::mat3(toWorld)) * leg.Normal / scale;
				const glm::vec3 axis = glm::cross(Up, lean);
				const float sine = glm::length(axis);
				const float angle = std::min(std::atan2(sine, lean.y), settings.Tilt) * share * glm::mix(0.3f, 1.0f, planted);
				goal.Tilt = sine > 1e-4f ? glm::angleAxis(angle, axis / sine) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
				highest = std::max(highest, goal.Offset);
				goals.push_back(goal);
			}

			// The hips follow the lowest foot that carries weight.
			float hips = INFINITY;
			for (const Goal& goal : goals)
				hips = std::min(hips, glm::mix(highest, goal.Offset, goal.Planted));
			state.HipsOffset = isNew ? hips : glm::mix(state.HipsOffset, hips, 1.0f - std::exp(-2.0f * seconds / std::max(1.5f * settings.SmoothTime, 1e-3f)));
			const uint16_t above = body.Parents[state.Hips];
			const glm::vec3 move(0.0f, state.HipsOffset, 0.0f);
			pose[state.Hips].Position += above == Nowhere ? move : glm::conjugate(bones[above].Rotation) * move / bones[above].Scale;

			for (size_t i = 0; i < state.Legs.size(); ++i)
			{
				const uint16_t foot = state.Legs[i].Foot;
				BendLeg(body, state.Legs[i], pose, bones, move, goals[i].Point + glm::vec3(0.0f, goals[i].Offset, 0.0f), goals[i].Tilt * bones[foot].Rotation);
			}
		}

		// ---- All of them

		void Animating::Run(float seconds, entt::entity only, MotionStats* stats, bool isPreview)
		{
			seconds = std::isfinite(seconds) ? std::max(seconds, 0.0f) : 0.0f;
			std::vector<Work> work;
			const auto add = [&](entt::entity entity) {
				if (!m_Registry.all_of<AnimatorState>(entity))
					m_Registry.emplace<AnimatorState>(entity);
				work.push_back({ entity, nullptr, nullptr, nullptr });
			};
			if (only != entt::null)
				add(only);
			else
				for (const entt::entity entity : m_Registry.view<AnimatorComponent, TransformComponent>())
					add(entity);
			if (work.empty())
				return;
			bool hasFeet = false;
			for (Work& one : work) // Now that nothing is added any more, they stay where they are.
			{
				one.Settings = &m_Registry.get<AnimatorComponent>(one.Entity);
				one.State = &m_Registry.get<AnimatorState>(one.Entity);
				one.Feet = m_Registry.try_get<FeetComponent>(one.Entity);
				hasFeet |= one.Feet != nullptr;
			}

			// Nearly always, everything is still where it was. Seeing that can be done on all threads.
			struct Checked { uint64_t Hierarchy = 0; size_t Animators = 0; };
			auto& checked = m_Registry.ctx().contains<Checked>() ? m_Registry.ctx().get<Checked>() : m_Registry.ctx().emplace<Checked>();
			const Checked now{ m_Scene.GetHierarchyVersion(), m_Registry.storage<AnimatorComponent>().size() };
			const bool checksAll = isPreview || checked.Hierarchy != now.Hierarchy || checked.Animators != now.Animators;
			if (!isPreview)
				checked = now;
			ParallelForRanges(work.size(), PerThread, [&](size_t begin, size_t end) {
				for (size_t i = begin; i < end; ++i)
				{
					AnimatorState& state = *work[i].State;
					state.IsWhole = state.IsLinked && (!checksAll || IsLinked(work[i]));
					// Nobody tells when an object gets another name. So look at one bone each time.
					if (state.IsWhole && !state.Objects.empty())
					{
						const uint32_t bone = state.NextCheck++ % static_cast<uint32_t>(state.Objects.size());
						const auto* tag = m_Registry.try_get<TagComponent>(state.Objects[bone]);
						state.IsWhole = m_Registry.all_of<TransformComponent>(state.Objects[bone]) && (tag ? tag->Tag : std::string()) == state.Body->Names[bone];
					}
				}
			});
			for (const Work& one : work)
			{
				if (!one.State->IsWhole)
					Link(one, isPreview);
				FindMotions(one);
				FindLegs(one);
			}

			m_Physics = hasFeet ? m_Scene.GetPhysicsSystem() : nullptr;
			if (m_Physics)
				m_Physics->Raycast(glm::vec3(0.0f), glm::vec3(0.0f, -0.001f, 0.0f)); // Waits for a step that isn't done, which only this thread may.
			m_Registry.storage<Rigidbody3DComponent>(); // Made here if there is none yet. The others only look.
			m_Registry.storage<Collider3DComponent>();
			ParallelForRanges(work.size(), PerThread, [&](size_t begin, size_t end) {
				thread_local Scratch scratch;
				for (size_t i = begin; i < end; ++i)
					Animate(work[i], seconds, scratch);
			});

			if (stats)
			{
				stats->Animators = static_cast<uint32_t>(work.size());
				for (const Work& one : work)
					stats->Bones += static_cast<uint32_t>(std::count(one.State->Moves.begin(), one.State->Moves.end(), uint8_t(1)));
			}
		}

		const AnimatorState* FindState(const Scene& scene, entt::entity animator)
		{
			const auto& registry = scene.GetRegistry();
			return registry.valid(animator) ? registry.try_get<AnimatorState>(animator) : nullptr;
		}

	}

	void MotionSystem::OnUpdate(float deltaTime)
	{
		if (m_Scene)
			Update(*m_Scene, deltaTime, &m_Stats);
	}

	void MotionSystem::Update(Scene& scene, float deltaTime, MotionStats* stats)
	{
		const auto start = std::chrono::steady_clock::now();
		if (stats)
			*stats = {};
		Animating(scene).Run(deltaTime, entt::null, stats, false);
		if (stats)
			stats->Milliseconds = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
	}

	const TransformComponent* MotionSystem::GetWantedPose(const Scene& scene, entt::entity bone)
	{
		const auto& registry = scene.GetRegistry();
		const auto* link = registry.valid(bone) ? registry.try_get<BoneLink>(bone) : nullptr;
		const AnimatorState* state = link ? FindState(scene, link->Animator) : nullptr;
		if (!state || !state->HasPose || link->Place >= state->Objects.size() || state->Objects[link->Place] != bone || !state->Moves[link->Place])
			return nullptr;
		return &state->Wanted[link->Place];
	}

	float MotionSystem::GetTime(const Scene& scene, entt::entity animator)
	{
		const AnimatorState* state = FindState(scene, animator);
		return state && state->PlaysMain ? state->Time : 0.0f;
	}

	bool MotionSystem::HasEnded(const Scene& scene, entt::entity animator)
	{
		const AnimatorState* state = FindState(scene, animator);
		return state && state->HasEnded;
	}

	glm::vec3 MotionSystem::GetTravel(const Scene& scene, entt::entity animator)
	{
		const AnimatorState* state = FindState(scene, animator);
		return state ? state->Travel : glm::vec3(0.0f);
	}

	std::vector<entt::entity> MotionSystem::GetBones(Scene& scene, entt::entity animator)
	{
		std::vector<entt::entity> bones;
		const AnimatorState* state = FindState(scene, animator);
		for (size_t i = 0; state && i < state->Objects.size(); ++i)
			if (state->Moves[i])
				bones.push_back(state->Objects[i]);
		return bones;
	}

	void MotionSystem::Preview(Scene& scene, entt::entity animator, float deltaTime, Transforms& before)
	{
		before.clear();
		auto& registry = scene.GetRegistry();
		if (!registry.valid(animator) || !registry.all_of<AnimatorComponent, TransformComponent>(animator))
			return;
		const auto add = [&](entt::entity entity) { before.emplace_back(entity, registry.get<TransformComponent>(entity)); };
		for (Entity entity : scene.GetEntityAndDescendants(Entity(animator, &scene)))
			if (entity.HasComponent<TransformComponent>())
				add(entity);
		// Between two calls the scene is as its author left it, who may have moved some bones since.
		if (auto* state = registry.try_get<AnimatorState>(animator))
			for (size_t i = 0; i < state->Objects.size(); ++i)
				if (registry.valid(state->Objects[i]) && registry.all_of<TransformComponent>(state->Objects[i]))
					state->Rest[i] = registry.get<TransformComponent>(state->Objects[i]);
		const AnimatorComponent settings = registry.get<AnimatorComponent>(animator);
		Animating(scene).Run(deltaTime, animator, nullptr, true);
		registry.get<AnimatorComponent>(animator) = settings; // Motions that come to their end change it.
	}

} // namespace Pillar
