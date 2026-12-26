#include "ComponentRegistry.h"
#include "Components/Core/TagComponent.h"
#include "Components/Core/TransformComponent.h"
#include "Components/Core/UUIDComponent.h"
#include "Components/Core/HierarchyComponent.h"
#include "Components/Physics/RigidbodyComponent.h"
#include "Components/Physics/ColliderComponent.h"
#include "Components/Physics/VelocityComponent.h"
#include "Components/Physics/Rigidbody3DComponent.h"
#include "Components/Physics/CharacterComponent.h"
#include "Components/Physics/Collider3DComponent.h"
#include "Components/Physics/JointComponent.h"
#include "Components/Creatures/BodyPartComponents.h"
#include "Components/Creatures/CreatureComponent.h"
#include "Components/Creatures/PersonComponent.h"
#include "Components/Motion/AnimatorComponent.h"
#include "Components/Motion/FeetComponent.h"
#include "Components/Gameplay/XPGemComponent.h"
#include "Components/Gameplay/BulletComponent.h"
#include "Components/Gameplay/ParticleComponent.h"
#include "Components/Gameplay/ParticleEmitterComponent.h"
#include "Components/Rendering/SpriteComponent.h"
#include "Components/Rendering/Light2DComponent.h"
#include "Components/Rendering/ShadowCaster2DComponent.h"
#include "Components/Rendering/CameraComponent.h"
#include "Components/Rendering/DirectionalLightComponent.h"
#include "Components/Rendering/FogComponent.h"
#include "Components/Rendering/WetnessComponent.h"
#include "Components/Rendering/LampComponent.h"
#include "Components/Rendering/SkyComponent.h"
#include "Components/Rendering/MeshRendererComponent.h"
#include "Components/Rendering/AnimationComponent.h"
#include "Components/Audio/AudioSourceComponent.h"
#include "Components/Audio/AudioListenerComponent.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Logger.h"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace Pillar {

	// Helper functions for GLM serialization
	namespace JsonHelpers {
		// Files written before assets had IDs only hold the path.
		inline AssetID DeserializeAsset(const json& j, const char* idKey, const char* pathKey)
		{
			const auto id = j.find(idKey);
			return AssetRegistry::Get().Resolve(id == j.end() ? AssetID() : id->get<AssetID>(), j.value(pathKey, std::string()));
		}

		constexpr std::string_view ColliderTypes[] = { "box", "sphere", "capsule", "cylinder", "mesh", "hull" };

		inline const char* SerializeBodyType(BodyType type)
		{
			return type == BodyType::Static ? "static" : type == BodyType::Kinematic ? "kinematic" : "dynamic";
		}

		inline BodyType DeserializeBodyType(const json& j)
		{
			const std::string type = j.value("bodyType", "dynamic");
			return type == "static" ? BodyType::Static : type == "kinematic" ? BodyType::Kinematic : BodyType::Dynamic;
		}

		inline json SerializeVec2(const glm::vec2& vec)
		{
			return json::array({ vec.x, vec.y });
		}

		inline glm::vec2 DeserializeVec2(const json& j)
		{
			return glm::vec2(j[0].get<float>(), j[1].get<float>());
		}

		inline json SerializeVec3(const glm::vec3& vec)
		{
			return json::array({ vec.x, vec.y, vec.z });
		}

		inline glm::vec3 DeserializeVec3(const json& j)
		{
			return glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
		}

		inline json SerializeVec4(const glm::vec4& vec)
		{
			return json::array({ vec.x, vec.y, vec.z, vec.w });
		}

		inline glm::vec4 DeserializeVec4(const json& j)
		{
			return glm::vec4(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>());
		}

		// Files older than 2.0.0 hold a flat transform: position [x, y], an angle in radians
		// and scale [x, y]. The missing third value comes from the caller.
		inline glm::vec3 DeserializeVec3OrVec2(const json& j, float missingZ)
		{
			return { j.at(0).get<float>(), j.at(1).get<float>(), j.size() > 2 ? j[2].get<float>() : missingZ };
		}

		// Quaternions are saved as [x, y, z, w].
		inline json SerializeRotation(const glm::quat& rotation)
		{
			return json::array({ rotation.x, rotation.y, rotation.z, rotation.w });
		}

		inline glm::quat DeserializeRotation(const json& j)
		{
			if (j.is_number())
			{
				TransformComponent flat;
				flat.SetRotationZ(j.get<float>());
				return flat.Rotation;
			}

			const glm::quat rotation(j.at(3).get<float>(), j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>());
			const float lengthSquared = glm::dot(rotation, rotation);
			if (std::abs(lengthSquared - 1.0f) < 1e-4f)
				return rotation; // Untouched, so saving and loading again changes nothing.
			if (lengthSquared > 1e-12f)
				return glm::normalize(rotation);
			PIL_CORE_WARN("Ignored a rotation of length 0");
			return { 1.0f, 0.0f, 0.0f, 0.0f };
		}
	}

	void RegisterBuiltinComponents()
	{
		auto& registry = ComponentRegistry::Get();

		// Skip if already registered
		if (registry.GetRegistrationCount() > 0)
			return;

		// ============================================================
		// Core Components
		// ============================================================

		// TransformComponent
		registry.Register<TransformComponent>("transform",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<TransformComponent>()) return nullptr;
				auto& t = e.GetComponent<TransformComponent>();
				return json{
					{ "position", JsonHelpers::SerializeVec3(t.Position) },
					{ "rotation", JsonHelpers::SerializeRotation(t.Rotation) },
					{ "scale", JsonHelpers::SerializeVec3(t.Scale) }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				// TransformComponent is always added by CreateEntity, so we get it
				auto& t = e.GetComponent<TransformComponent>();
				if (j.contains("position"))
					t.Position = JsonHelpers::DeserializeVec3OrVec2(j["position"], 0.0f);
				if (j.contains("rotation"))
					t.Rotation = JsonHelpers::DeserializeRotation(j["rotation"]);
				if (j.contains("scale"))
					t.Scale = JsonHelpers::DeserializeVec3OrVec2(j["scale"], 1.0f);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<TransformComponent>()) return;
				dst.GetComponent<TransformComponent>() = src.GetComponent<TransformComponent>();
			}
		);

		// HierarchyComponent
		registry.Register<HierarchyComponent>("hierarchy",
			[](Entity e) -> json {
				if (!e.HasComponent<HierarchyComponent>()) return nullptr;
				auto& h = e.GetComponent<HierarchyComponent>();
				return json{ { "parentUUID", h.ParentUUID } };
			},
			[](Entity e, const json& j) {
				auto& h = e.AddOrReplaceComponent<HierarchyComponent>();
				h.ParentUUID = j.value("parentUUID", 0ull);
			},
			[](Entity src, Entity dst) {
				if (!src.HasComponent<HierarchyComponent>()) return;
				auto& s = src.GetComponent<HierarchyComponent>();
				auto& d = dst.AddOrReplaceComponent<HierarchyComponent>();
				d.ParentUUID = s.ParentUUID;
			}
		);

		// ============================================================
		// Physics Components
		// ============================================================

		// RigidbodyComponent
		registry.Register<RigidbodyComponent>("rigidbody",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<RigidbodyComponent>()) return nullptr;
				auto& rb = e.GetComponent<RigidbodyComponent>();
				return json{
					{ "bodyType", JsonHelpers::SerializeBodyType(rb.BodyType) },
					{ "fixedRotation", rb.FixedRotation },
					{ "gravityScale", rb.GravityScale },
					{ "linearDamping", rb.LinearDamping },
					{ "angularDamping", rb.AngularDamping },
					{ "isEnabled", rb.IsEnabled }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& rb = e.AddComponent<RigidbodyComponent>(JsonHelpers::DeserializeBodyType(j));
				if (j.contains("fixedRotation"))
					rb.FixedRotation = j["fixedRotation"].get<bool>();
				if (j.contains("gravityScale"))
					rb.GravityScale = j["gravityScale"].get<float>();
				if (j.contains("linearDamping"))
					rb.LinearDamping = j["linearDamping"].get<float>();
				if (j.contains("angularDamping"))
					rb.AngularDamping = j["angularDamping"].get<float>();
				if (j.contains("isEnabled"))
					rb.IsEnabled = j["isEnabled"].get<bool>();
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<RigidbodyComponent>()) return;
				dst.AddComponent<RigidbodyComponent>(src.GetComponent<RigidbodyComponent>());
			}
		);

		// ColliderComponent
		registry.Register<ColliderComponent>("collider",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<ColliderComponent>()) return nullptr;
				auto& c = e.GetComponent<ColliderComponent>();
				json j;
				
				if (c.Type == ColliderType::Box)
				{
					j["type"] = "box";
					j["halfExtents"] = JsonHelpers::SerializeVec2(c.HalfExtents);
				}
				else if (c.Type == ColliderType::Circle)
				{
					j["type"] = "circle";
					j["radius"] = c.Radius;
				}
				else
				{
					j["type"] = "polygon";
					j["vertices"] = json::array();
					for (const glm::vec2& vertex : c.Vertices)
						j["vertices"].push_back(JsonHelpers::SerializeVec2(vertex));
				}
				
				j["offset"] = JsonHelpers::SerializeVec2(c.Offset);
				j["friction"] = c.Friction;
				j["restitution"] = c.Restitution;
				j["density"] = c.Density;
				j["categoryBits"] = c.CategoryBits;
				j["maskBits"] = c.MaskBits;
				j["groupIndex"] = c.GroupIndex;
				j["isSensor"] = c.IsSensor;
				
				return j;
			},
			// Deserialize
			[](Entity e, const json& j) {
				std::string type = j.value("type", "box");
				
				ColliderComponent collider;
				if (type == "circle")
				{
					collider = ColliderComponent::Circle(j.value("radius", 0.5f));
				}
				else if (type == "polygon")
				{
					std::vector<glm::vec2> vertices;
					for (const json& vertex : j.value("vertices", json::array()))
						vertices.push_back(JsonHelpers::DeserializeVec2(vertex));
					collider = ColliderComponent::Polygon(vertices);
				}
				else
				{
					glm::vec2 halfExtents = j.contains("halfExtents") ?
						JsonHelpers::DeserializeVec2(j["halfExtents"]) :
						glm::vec2(0.5f);
					collider = ColliderComponent::Box(halfExtents);
				}
				
				if (j.contains("offset"))
					collider.Offset = JsonHelpers::DeserializeVec2(j["offset"]);
				collider.Friction = j.value("friction", 0.3f);
				collider.Restitution = j.value("restitution", 0.0f);
				collider.Density = j.value("density", 1.0f);
				collider.CategoryBits = j.value("categoryBits", collider.CategoryBits);
				collider.MaskBits = j.value("maskBits", collider.MaskBits);
				collider.GroupIndex = j.value("groupIndex", collider.GroupIndex);
				collider.IsSensor = j.value("isSensor", false);
				
				e.AddComponent<ColliderComponent>(collider);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<ColliderComponent>()) return;
				auto& s = src.GetComponent<ColliderComponent>();
				dst.AddComponent<ColliderComponent>(s);
			}
		);

		// Rigidbody3DComponent
		registry.Register<Rigidbody3DComponent>("rigidbody3D",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<Rigidbody3DComponent>()) return nullptr;
				const auto& rb = e.GetComponent<Rigidbody3DComponent>();
				return json{
					{ "bodyType", JsonHelpers::SerializeBodyType(rb.Type) },
					{ "mass", rb.Mass },
					{ "bulk", rb.Bulk },
					{ "gravityScale", rb.GravityScale },
					{ "linearDamping", rb.LinearDamping },
					{ "angularDamping", rb.AngularDamping },
					{ "lockPosition", json::array({ rb.LockPosition.x, rb.LockPosition.y, rb.LockPosition.z }) },
					{ "lockRotation", json::array({ rb.LockRotation.x, rb.LockRotation.y, rb.LockRotation.z }) },
					{ "isEnabled", rb.IsEnabled }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				Rigidbody3DComponent rb;
				rb.Type = JsonHelpers::DeserializeBodyType(j);
				rb.Mass = j.value("mass", rb.Mass);
				rb.Bulk = j.value("bulk", rb.Bulk);
				rb.GravityScale = j.value("gravityScale", rb.GravityScale);
				rb.LinearDamping = j.value("linearDamping", rb.LinearDamping);
				rb.AngularDamping = j.value("angularDamping", rb.AngularDamping);
				for (int axis = 0; axis < 3; ++axis)
				{
					if (j.contains("lockPosition"))
						rb.LockPosition[axis] = j["lockPosition"].at(axis).get<bool>();
					if (j.contains("lockRotation"))
						rb.LockRotation[axis] = j["lockRotation"].at(axis).get<bool>();
				}
				rb.IsEnabled = j.value("isEnabled", rb.IsEnabled);
				e.AddComponent<Rigidbody3DComponent>(rb);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<Rigidbody3DComponent>()) return;
				dst.AddComponent<Rigidbody3DComponent>(src.GetComponent<Rigidbody3DComponent>());
			}
		);

		// CharacterComponent
		registry.Register<CharacterComponent>("character",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<CharacterComponent>()) return nullptr;
				const auto& c = e.GetComponent<CharacterComponent>();
				return json{
					{ "stepHeight", c.StepHeight },
					{ "maxSlope", c.MaxSlope },
					{ "acceleration", c.Acceleration },
					{ "turnSpeed", c.TurnSpeed },
					{ "jumpHeight", c.JumpHeight },
					{ "airControl", c.AirControl },
					{ "gravityScale", c.GravityScale },
					{ "jumpGrace", c.JumpGrace },
					{ "jumpMemory", c.JumpMemory },
					{ "mass", c.Mass },
					{ "strength", c.Strength },
					{ "isEnabled", c.IsEnabled }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				CharacterComponent c;
				c.StepHeight = j.value("stepHeight", c.StepHeight);
				c.MaxSlope = j.value("maxSlope", c.MaxSlope);
				c.Acceleration = j.value("acceleration", c.Acceleration);
				c.TurnSpeed = j.value("turnSpeed", c.TurnSpeed);
				c.JumpHeight = j.value("jumpHeight", c.JumpHeight);
				c.AirControl = j.value("airControl", c.AirControl);
				c.GravityScale = j.value("gravityScale", c.GravityScale);
				c.JumpGrace = j.value("jumpGrace", c.JumpGrace);
				c.JumpMemory = j.value("jumpMemory", c.JumpMemory);
				c.Mass = j.value("mass", c.Mass);
				c.Strength = j.value("strength", c.Strength);
				c.IsEnabled = j.value("isEnabled", c.IsEnabled);
				e.AddComponent<CharacterComponent>(c);
			},
			// Copy. What it is doing right now belongs to the old one.
			[](Entity src, Entity dst) {
				if (!src.HasComponent<CharacterComponent>()) return;
				auto& c = dst.AddComponent<CharacterComponent>(src.GetComponent<CharacterComponent>());
				const CharacterComponent fresh;
				c.IsOnGround = fresh.IsOnGround;
				c.Velocity = fresh.Velocity;
				c.GroundNormal = fresh.GroundNormal;
				c.Ground = fresh.Ground;
				c.AirTime = fresh.AirTime;
				c.HasRoom = fresh.HasRoom;
			}
		);

		// Collider3DComponent
		registry.Register<Collider3DComponent>("collider3D",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<Collider3DComponent>()) return nullptr;
				const auto& c = e.GetComponent<Collider3DComponent>();
				json result{
					{ "type", JsonHelpers::ColliderTypes[static_cast<size_t>(c.Type)] },
					{ "halfExtents", JsonHelpers::SerializeVec3(c.HalfExtents) },
					{ "radius", c.Radius },
					{ "height", c.Height },
					{ "offset", JsonHelpers::SerializeVec3(c.Offset) },
					{ "rotation", JsonHelpers::SerializeRotation(c.Rotation) },
					{ "friction", c.Friction },
					{ "restitution", c.Restitution },
					{ "rollingResistance", c.RollingResistance },
					{ "density", c.Density },
					{ "categoryBits", c.CategoryBits },
					{ "maskBits", c.MaskBits },
					{ "groupIndex", c.GroupIndex },
					{ "isSensor", c.IsSensor }
				};
				if (c.UsesMesh())
				{
					result["mesh"] = c.MeshID;
					result["meshPath"] = AssetRegistry::Get().GetPath(c.MeshID);
				}
				return result;
			},
			// Deserialize
			[](Entity e, const json& j) {
				Collider3DComponent c;
				const auto& types = JsonHelpers::ColliderTypes;
				const auto type = std::find(std::begin(types), std::end(types), j.value("type", "box"));
				c.Type = type != std::end(types) ? static_cast<Collider3DType>(type - std::begin(types)) : Collider3DType::Box;
				if (c.UsesMesh())
					c.MeshID = JsonHelpers::DeserializeAsset(j, "mesh", "meshPath");
				if (j.contains("halfExtents"))
					c.HalfExtents = JsonHelpers::DeserializeVec3(j["halfExtents"]);
				c.Radius = j.value("radius", c.Radius);
				c.Height = j.value("height", c.Height);
				if (j.contains("offset"))
					c.Offset = JsonHelpers::DeserializeVec3(j["offset"]);
				if (j.contains("rotation"))
					c.Rotation = JsonHelpers::DeserializeRotation(j["rotation"]);
				c.Friction = j.value("friction", c.Friction);
				c.Restitution = j.value("restitution", c.Restitution);
				c.RollingResistance = j.value("rollingResistance", c.RollingResistance);
				c.GroupIndex = j.value("groupIndex", c.GroupIndex);
				c.Density = j.value("density", c.Density);
				c.CategoryBits = j.value("categoryBits", c.CategoryBits);
				c.MaskBits = j.value("maskBits", c.MaskBits);
				c.IsSensor = j.value("isSensor", c.IsSensor);
				e.AddComponent<Collider3DComponent>(c);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<Collider3DComponent>()) return;
				dst.AddComponent<Collider3DComponent>(src.GetComponent<Collider3DComponent>());
			}
		);

		// JointComponent
		registry.Register<JointComponent>("joint",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<JointComponent>()) return nullptr;
				const auto& c = e.GetComponent<JointComponent>();
				const char* types[] = { "hinge", "ball", "slider", "fixed", "rope" };
				const char* motors[] = { "off", "holds", "runs" };
				return json{
					{ "type", types[static_cast<int>(c.Type)] },
					{ "otherUUID", c.OtherUUID },
					{ "anchor", JsonHelpers::SerializeVec3(c.Anchor) },
					{ "axis", JsonHelpers::SerializeVec3(c.Axis) },
					{ "hasLimits", c.HasLimits },
					{ "lowerLimit", c.LowerLimit },
					{ "upperLimit", c.UpperLimit },
					{ "swingLimit", c.SwingLimit },
					{ "twistLimit", c.TwistLimit },
					{ "length", c.Length },
					{ "otherAnchor", JsonHelpers::SerializeVec3(c.OtherAnchor) },
					{ "motor", motors[static_cast<int>(c.Motor)] },
					{ "target", c.Target },
					{ "targetRotation", JsonHelpers::SerializeRotation(c.TargetRotation) },
					{ "hasRest", c.HasRest },
					{ "rest", JsonHelpers::SerializeRotation(c.Rest) },
					{ "strength", c.Strength },
					{ "firmness", c.Firmness },
					{ "damping", c.Damping },
					{ "stiffness", c.Stiffness },
					{ "brake", c.Brake },
					{ "friction", c.Friction },
					{ "collides", c.Collides },
					{ "isEnabled", c.IsEnabled }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				JointComponent c;
				const std::string type = j.value("type", "hinge"), motor = j.value("motor", "off");
				c.Type = type == "ball" ? JointType::Ball : type == "slider" ? JointType::Slider : type == "fixed" ? JointType::Fixed : type == "rope" ? JointType::Rope : JointType::Hinge;
				c.Motor = motor == "holds" ? JointMotor::Holds : motor == "runs" ? JointMotor::Runs : JointMotor::Off;
				c.OtherUUID = j.value("otherUUID", c.OtherUUID);
				if (j.contains("anchor"))
					c.Anchor = JsonHelpers::DeserializeVec3(j["anchor"]);
				if (j.contains("axis"))
					c.Axis = JsonHelpers::DeserializeVec3(j["axis"]);
				if (j.contains("otherAnchor"))
					c.OtherAnchor = JsonHelpers::DeserializeVec3(j["otherAnchor"]);
				if (j.contains("targetRotation"))
					c.TargetRotation = JsonHelpers::DeserializeRotation(j["targetRotation"]);
				c.HasRest = j.value("hasRest", c.HasRest);
				if (j.contains("rest"))
					c.Rest = JsonHelpers::DeserializeRotation(j["rest"]);
				c.HasLimits = j.value("hasLimits", c.HasLimits);
				c.LowerLimit = j.value("lowerLimit", c.LowerLimit);
				c.UpperLimit = j.value("upperLimit", c.UpperLimit);
				c.SwingLimit = j.value("swingLimit", c.SwingLimit);
				c.TwistLimit = j.value("twistLimit", c.TwistLimit);
				c.Length = j.value("length", c.Length);
				c.Target = j.value("target", c.Target);
				c.Strength = j.value("strength", c.Strength);
				c.Firmness = j.value("firmness", c.Firmness);
				c.Damping = j.value("damping", c.Damping);
				c.Stiffness = j.value("stiffness", c.Stiffness);
				c.Brake = j.value("brake", c.Brake);
				c.Friction = j.value("friction", c.Friction);
				c.Collides = j.value("collides", c.Collides);
				c.IsEnabled = j.value("isEnabled", c.IsEnabled);
				e.AddComponent<JointComponent>(c);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<JointComponent>()) return;
				dst.AddComponent<JointComponent>(src.GetComponent<JointComponent>());
			}
		);

		registry.Register<AnimatorComponent>("animator",
			[](Entity e) -> json
			{
				if (!e.HasComponent<AnimatorComponent>()) return nullptr;
				const auto& a = e.GetComponent<AnimatorComponent>();
				const auto asset = [](json& j, AssetID id) { j["motion"] = id; j["motionPath"] = AssetRegistry::Get().GetPath(id); };
				json j{ { "loops", a.Loops }, { "staysAtEnd", a.StaysAtEnd }, { "playing", a.IsPlaying }, { "speed", a.Speed }, { "fadeTime", a.FadeTime }, { "startsAt", a.StartsAt },
					{ "moveSpeed", a.MoveSpeed }, { "movesObject", a.MovesObject }, { "bySpeed", json::array() }, { "layers", json::array() } };
				asset(j, a.MotionID);
				for (const auto& one : a.BySpeed)
					asset(j["bySpeed"].emplace_back(json{ { "moveSpeed", one.MoveSpeed } }), one.MotionID);
				for (const auto& layer : a.Layers)
					asset(j["layers"].emplace_back(json{ { "bone", layer.Bone }, { "loops", layer.Loops }, { "speed", layer.Speed }, { "share", layer.Share } }), layer.MotionID);
				return j;
			},
			[](Entity e, const json& j)
			{
				AnimatorComponent a;
				a.MotionID = JsonHelpers::DeserializeAsset(j, "motion", "motionPath");
				a.Loops = j.value("loops", a.Loops);
				a.StaysAtEnd = j.value("staysAtEnd", a.StaysAtEnd);
				a.IsPlaying = j.value("playing", a.IsPlaying);
				a.Speed = j.value("speed", a.Speed);
				a.FadeTime = j.value("fadeTime", a.FadeTime);
				a.StartsAt = j.value("startsAt", a.StartsAt);
				a.MoveSpeed = j.value("moveSpeed", a.MoveSpeed);
				a.MovesObject = j.value("movesObject", a.MovesObject);
				for (const json& one : j.value("bySpeed", json::array()))
					a.BySpeed.push_back({ JsonHelpers::DeserializeAsset(one, "motion", "motionPath"), one.value("moveSpeed", 0.0f) });
				for (const json& one : j.value("layers", json::array()))
					a.Layers.push_back({ one.value("bone", std::string()), JsonHelpers::DeserializeAsset(one, "motion", "motionPath"), one.value("loops", true),
						one.value("speed", 1.0f), one.value("share", 1.0f) });
				e.AddComponent<AnimatorComponent>(std::move(a));
			},
			[](Entity src, Entity dst)
			{
				if (src.HasComponent<AnimatorComponent>())
					dst.AddComponent<AnimatorComponent>(src.GetComponent<AnimatorComponent>());
			});

		registry.Register<FeetComponent>("feet",
			[](Entity e) -> json
			{
				if (!e.HasComponent<FeetComponent>()) return nullptr;
				const auto& f = e.GetComponent<FeetComponent>();
				return json{ { "feet", f.Feet }, { "reach", f.Reach }, { "smoothTime", f.SmoothTime }, { "tilt", f.Tilt }, { "share", f.Share }, { "groundMask", f.GroundMask } };
			},
			[](Entity e, const json& j)
			{
				FeetComponent f;
				f.Feet = j.value("feet", f.Feet);
				f.Reach = j.value("reach", f.Reach);
				f.SmoothTime = j.value("smoothTime", f.SmoothTime);
				f.Tilt = j.value("tilt", f.Tilt);
				f.Share = j.value("share", f.Share);
				f.GroundMask = j.value("groundMask", f.GroundMask);
				e.AddComponent<FeetComponent>(std::move(f));
			},
			[](Entity src, Entity dst)
			{
				if (src.HasComponent<FeetComponent>())
					dst.AddComponent<FeetComponent>(src.GetComponent<FeetComponent>());
			});

		// CreatureComponent: how it walks, not what it is doing right now
		registry.Register<CreatureComponent>("creature",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<CreatureComponent>()) return nullptr;
				const auto& c = e.GetComponent<CreatureComponent>();
				return json{
					{ "move", JsonHelpers::SerializeVec3(c.Move) },
					{ "turn", c.Turn },
					{ "isLimp", c.IsLimp },
					{ "maxSpeed", c.MaxSpeed },
					{ "stepTime", c.StepTime },
					{ "stepHeight", c.StepHeight },
					{ "height", c.Height },
					{ "spread", c.Spread },
					{ "firmness", c.Firmness },
					{ "bounce", c.Bounce },
					{ "strength", c.Strength },
					{ "followsGround", c.FollowsGround },
					{ "heft", c.Heft },
					{ "clearance", c.Clearance },
					{ "seenFromAbove", c.SeenFromAbove },
					{ "climbs", c.Climbs },
					{ "groundMask", c.GroundMask },
					{ "limpAt", c.LimpAt },
					{ "limpTime", c.LimpTime }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				CreatureComponent c;
				if (j.contains("move"))
					c.Move = JsonHelpers::DeserializeVec3(j["move"]);
				c.Turn = j.value("turn", c.Turn);
				c.IsLimp = j.value("isLimp", c.IsLimp);
				c.MaxSpeed = j.value("maxSpeed", c.MaxSpeed);
				c.StepTime = j.value("stepTime", c.StepTime);
				c.StepHeight = j.value("stepHeight", c.StepHeight);
				c.Height = j.value("height", c.Height);
				c.Spread = j.value("spread", c.Spread);
				c.Firmness = j.value("firmness", c.Firmness);
				c.Bounce = j.value("bounce", c.Bounce);
				c.Strength = j.value("strength", c.Strength);
				c.FollowsGround = j.value("followsGround", c.FollowsGround);
				c.Heft = j.value("heft", c.Heft);
				c.Clearance = j.value("clearance", c.Clearance);
				c.SeenFromAbove = j.value("seenFromAbove", c.SeenFromAbove);
				c.Climbs = j.value("climbs", c.Climbs);
				c.GroundMask = j.value("groundMask", c.GroundMask);
				c.LimpAt = j.value("limpAt", c.LimpAt);
				c.LimpTime = j.value("limpTime", c.LimpTime);
				e.AddComponent<CreatureComponent>(c);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<CreatureComponent>()) return;
				dst.AddComponent<CreatureComponent>(src.GetComponent<CreatureComponent>());
			}
		);

		// LegComponent
		registry.Register<LegComponent>("leg",
			[](Entity e) -> json {
				if (!e.HasComponent<LegComponent>()) return nullptr;
				const auto& c = e.GetComponent<LegComponent>();
				return json{
					{ "rhythm", c.Rhythm }, { "liesFlat", c.LiesFlat }, { "thickness", c.Thickness },
					{ "parts", c.Parts }, { "footParts", c.FootParts },
					{ "stepTime", c.StepTime }, { "stepHeight", c.StepHeight }, { "share", c.Share },
					{ "leastSpread", c.LeastSpread }, { "isFree", c.IsFree },
					{ "holds", c.Holds }, { "holdPlace", JsonHelpers::SerializeVec3(c.HoldPlace) }, { "holdNormal", JsonHelpers::SerializeVec3(c.HoldNormal) }
				};
			},
			[](Entity e, const json& j) {
				LegComponent c;
				c.Rhythm = j.value("rhythm", c.Rhythm);
				c.LiesFlat = j.value("liesFlat", c.LiesFlat);
				c.Thickness = j.value("thickness", c.Thickness);
				c.Parts = j.value("parts", c.Parts);
				c.FootParts = j.value("footParts", c.FootParts);
				c.StepTime = j.value("stepTime", c.StepTime);
				c.StepHeight = j.value("stepHeight", c.StepHeight);
				c.Share = j.value("share", c.Share);
				c.LeastSpread = j.value("leastSpread", c.LeastSpread);
				c.IsFree = j.value("isFree", c.IsFree);
				c.Holds = j.value("holds", c.Holds);
				if (j.contains("holdPlace"))
					c.HoldPlace = JsonHelpers::DeserializeVec3(j["holdPlace"]);
				if (j.contains("holdNormal"))
					c.HoldNormal = JsonHelpers::DeserializeVec3(j["holdNormal"]);
				e.AddComponent<LegComponent>(c);
			},
			[](Entity src, Entity dst) {
				if (!src.HasComponent<LegComponent>()) return;
				dst.AddComponent<LegComponent>(src.GetComponent<LegComponent>());
			}
		);

		registry.Register<NeckComponent>("neck",
			[](Entity e) -> json {
				if (!e.HasComponent<NeckComponent>()) return nullptr;
				const auto& c = e.GetComponent<NeckComponent>();
				return json{
					{ "parts", c.Parts },
					{ "looks", c.Looks },
					{ "lookAt", JsonHelpers::SerializeVec3(c.LookAt) },
					{ "lookAtUUID", c.LookAtUUID },
					{ "lookFrom", JsonHelpers::SerializeVec3(c.LookFrom) },
					{ "reach", c.Reach },
					{ "distance", c.Distance },
					{ "roll", c.Roll },
					{ "stillness", c.Stillness },
					{ "slack", c.Slack },
					{ "glideTime", c.GlideTime },
					{ "face", JsonHelpers::SerializeVec3(c.Face) },
					{ "headSize", c.HeadSize },
					{ "groundMask", c.GroundMask }
				};
			},
			[](Entity e, const json& j) {
				NeckComponent c;
				c.Parts = j.value("parts", c.Parts);
				c.Looks = j.value("looks", c.Looks);
				if (j.contains("lookAt"))
					c.LookAt = JsonHelpers::DeserializeVec3(j["lookAt"]);
				c.LookAtUUID = j.value("lookAtUUID", c.LookAtUUID);
				if (j.contains("lookFrom"))
					c.LookFrom = JsonHelpers::DeserializeVec3(j["lookFrom"]);
				c.Reach = j.value("reach", c.Reach);
				c.Distance = j.value("distance", c.Distance);
				c.Roll = j.value("roll", c.Roll);
				c.Stillness = j.value("stillness", c.Stillness);
				c.Slack = j.value("slack", c.Slack);
				c.GlideTime = j.value("glideTime", c.GlideTime);
				if (j.contains("face"))
					c.Face = JsonHelpers::DeserializeVec3(j["face"]);
				c.HeadSize = j.value("headSize", c.HeadSize);
				c.GroundMask = j.value("groundMask", c.GroundMask);
				e.AddComponent<NeckComponent>(c);
			},
			[](Entity src, Entity dst) {
				if (!src.HasComponent<NeckComponent>()) return;
				dst.AddComponent<NeckComponent>(src.GetComponent<NeckComponent>());
			}
		);

		registry.Register<ArmComponent>("arm",
			[](Entity e) -> json {
				if (!e.HasComponent<ArmComponent>()) return nullptr;
				const auto& c = e.GetComponent<ArmComponent>();
				const char* modes[] = { "rests", "feels", "holds", "reaches", "off" };
				return json{
					{ "parts", c.Parts },
					{ "mode", modes[static_cast<int>(c.Mode)] },
					{ "target", JsonHelpers::SerializeVec3(c.Target) },
					{ "targetNormal", JsonHelpers::SerializeVec3(c.TargetNormal) },
					{ "targetUUID", c.TargetUUID },
					{ "grip", c.Grip },
					{ "restless", c.Restless },
					{ "moveTime", c.MoveTime },
					{ "palm", JsonHelpers::SerializeVec3(c.Palm) },
					{ "thickness", c.Thickness },
					{ "touchMask", c.TouchMask }
				};
			},
			[](Entity e, const json& j) {
				ArmComponent c;
				const std::string mode = j.value("mode", "rests");
				c.Mode = mode == "feels" ? ArmMode::Feels : mode == "holds" ? ArmMode::Holds : mode == "reaches" ? ArmMode::Reaches : mode == "off" ? ArmMode::Off : ArmMode::Rests;
				c.Parts = j.value("parts", c.Parts);
				if (j.contains("target"))
					c.Target = JsonHelpers::DeserializeVec3(j["target"]);
				if (j.contains("targetNormal"))
					c.TargetNormal = JsonHelpers::DeserializeVec3(j["targetNormal"]);
				c.TargetUUID = j.value("targetUUID", c.TargetUUID);
				c.Grip = j.value("grip", c.Grip);
				c.Restless = j.value("restless", c.Restless);
				c.MoveTime = j.value("moveTime", c.MoveTime);
				if (j.contains("palm"))
					c.Palm = JsonHelpers::DeserializeVec3(j["palm"]);
				c.Thickness = j.value("thickness", c.Thickness);
				c.TouchMask = j.value("touchMask", c.TouchMask);
				e.AddComponent<ArmComponent>(c);
			},
			[](Entity src, Entity dst) {
				if (!src.HasComponent<ArmComponent>()) return;
				dst.AddComponent<ArmComponent>(src.GetComponent<ArmComponent>());
			}
		);

		registry.Register<SoftComponent>("soft",
			[](Entity e) -> json {
				if (!e.HasComponent<SoftComponent>()) return nullptr;
				const auto& c = e.GetComponent<SoftComponent>();
				return json{ { "firmness", c.Firmness }, { "bounce", c.Bounce }, { "limit", c.Limit }, { "middle", JsonHelpers::SerializeVec3(c.Middle) } };
			},
			[](Entity e, const json& j) {
				SoftComponent c;
				c.Firmness = j.value("firmness", c.Firmness);
				c.Bounce = j.value("bounce", c.Bounce);
				c.Limit = j.value("limit", c.Limit);
				if (j.contains("middle"))
					c.Middle = JsonHelpers::DeserializeVec3(j["middle"]);
				e.AddComponent<SoftComponent>(c);
			},
			[](Entity src, Entity dst) {
				if (!src.HasComponent<SoftComponent>()) return;
				dst.AddComponent<SoftComponent>(src.GetComponent<SoftComponent>());
			}
		);

		registry.Register<MuscleComponent>("muscles",
			[](Entity e) -> json {
				if (!e.HasComponent<MuscleComponent>()) return nullptr;
				const auto& c = e.GetComponent<MuscleComponent>();
				return json{ { "brain", c.BrainID }, { "brainPath", AssetRegistry::Get().GetPath(c.BrainID) }, { "strength", c.Strength }, { "getsUp", c.GetsUp } };
			},
			[](Entity e, const json& j) {
				MuscleComponent c;
				c.BrainID = JsonHelpers::DeserializeAsset(j, "brain", "brainPath");
				c.Strength = j.value("strength", c.Strength);
				c.GetsUp = j.value("getsUp", c.GetsUp);
				e.AddComponent<MuscleComponent>(c);
			},
			[](Entity src, Entity dst) {
				if (!src.HasComponent<MuscleComponent>()) return;
				dst.AddComponent<MuscleComponent>(src.GetComponent<MuscleComponent>());
			}
		);

		registry.Register<PersonComponent>("person",
			[](Entity e) -> json {
				if (!e.HasComponent<PersonComponent>()) return nullptr;
				const auto& c = e.GetComponent<PersonComponent>();
				return json{
					{ "brain", c.BrainID }, { "brainPath", AssetRegistry::Get().GetPath(c.BrainID) },
					{ "isAlwaysReal", c.IsAlwaysReal },
					{ "hitAt", c.HitAt },
					{ "hardLanding", c.HardLanding },
					{ "mass", c.Mass },
					{ "strength", c.Strength },
					{ "isLimp", c.IsLimp },
					{ "getsUp", c.GetsUp },
					{ "downTime", c.DownTime },
					{ "getUpFromBack", c.GetUpFromBackID }, { "getUpFromBackPath", AssetRegistry::Get().GetPath(c.GetUpFromBackID) },
					{ "getUpFromFront", c.GetUpFromFrontID }, { "getUpFromFrontPath", AssetRegistry::Get().GetPath(c.GetUpFromFrontID) },
					{ "categoryBits", c.CategoryBits },
					{ "maskBits", c.MaskBits }
				};
			},
			[](Entity e, const json& j) {
				PersonComponent c;
				c.BrainID = JsonHelpers::DeserializeAsset(j, "brain", "brainPath");
				c.IsAlwaysReal = j.value("isAlwaysReal", c.IsAlwaysReal);
				c.HitAt = j.value("hitAt", c.HitAt);
				c.HardLanding = j.value("hardLanding", c.HardLanding);
				c.Mass = j.value("mass", c.Mass);
				c.Strength = j.value("strength", c.Strength);
				c.IsLimp = j.value("isLimp", c.IsLimp);
				c.GetsUp = j.value("getsUp", c.GetsUp);
				c.DownTime = j.value("downTime", c.DownTime);
				c.GetUpFromBackID = JsonHelpers::DeserializeAsset(j, "getUpFromBack", "getUpFromBackPath");
				c.GetUpFromFrontID = JsonHelpers::DeserializeAsset(j, "getUpFromFront", "getUpFromFrontPath");
				c.CategoryBits = j.value("categoryBits", c.CategoryBits);
				c.MaskBits = j.value("maskBits", c.MaskBits);
				e.AddComponent<PersonComponent>(c);
			},
			[](Entity src, Entity dst) {
				if (!src.HasComponent<PersonComponent>()) return;
				PersonComponent copy = src.GetComponent<PersonComponent>();
				copy.State = PersonState::Acting;
				dst.AddComponent<PersonComponent>(copy);
			}
		);

		// VelocityComponent
		registry.Register<VelocityComponent>("velocity",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<VelocityComponent>()) return nullptr;
				auto& v = e.GetComponent<VelocityComponent>();
				return json{
					{ "velocity", JsonHelpers::SerializeVec2(v.Velocity) },
					{ "acceleration", JsonHelpers::SerializeVec2(v.Acceleration) },
					{ "drag", v.Drag },
					{ "maxSpeed", v.MaxSpeed }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& v = e.AddComponent<VelocityComponent>();
				if (j.contains("velocity"))
					v.Velocity = JsonHelpers::DeserializeVec2(j["velocity"]);
				if (j.contains("acceleration"))
					v.Acceleration = JsonHelpers::DeserializeVec2(j["acceleration"]);
				if (j.contains("drag"))
					v.Drag = j["drag"].get<float>();
				if (j.contains("maxSpeed"))
					v.MaxSpeed = j["maxSpeed"].get<float>();
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<VelocityComponent>()) return;
				auto& s = src.GetComponent<VelocityComponent>();
				auto& d = dst.AddComponent<VelocityComponent>();
				d.Velocity = s.Velocity;
				d.Acceleration = s.Acceleration;
				d.Drag = s.Drag;
				d.MaxSpeed = s.MaxSpeed;
			}
		);

		// ============================================================
		// Gameplay Components
		// ============================================================

		// XPGemComponent
		registry.Register<XPGemComponent>("xpGem",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<XPGemComponent>()) return nullptr;
				auto& g = e.GetComponent<XPGemComponent>();
				return json{
					{ "xpValue", g.XPValue },
					{ "attractionRadius", g.AttractionRadius },
					{ "moveSpeed", g.MoveSpeed }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				int xpValue = j.value("xpValue", 1);
				auto& g = e.AddComponent<XPGemComponent>(xpValue);
				if (j.contains("attractionRadius"))
					g.AttractionRadius = j["attractionRadius"].get<float>();
				if (j.contains("moveSpeed"))
					g.MoveSpeed = j["moveSpeed"].get<float>();
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<XPGemComponent>()) return;
				auto& s = src.GetComponent<XPGemComponent>();
				auto& d = dst.AddComponent<XPGemComponent>(s.XPValue);
				d.AttractionRadius = s.AttractionRadius;
				d.MoveSpeed = s.MoveSpeed;
			}
		);

		// BulletComponent - typically not serialized (runtime-only), but for completeness
		registry.Register<BulletComponent>("bullet",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<BulletComponent>()) return nullptr;
				auto& b = e.GetComponent<BulletComponent>();
				return json{
					{ "damage", b.Damage },
					{ "lifetime", b.Lifetime },
					{ "timeAlive", b.TimeAlive },
					{ "pierce", b.Pierce },
					{ "maxHits", b.MaxHits },
					{ "hitsRemaining", b.HitsRemaining }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				Entity owner; // Owner reference is lost during serialization
				float damage = j.value("damage", 10.0f);
				auto& b = e.AddComponent<BulletComponent>(owner, damage);
				if (j.contains("lifetime"))
					b.Lifetime = j["lifetime"].get<float>();
				if (j.contains("timeAlive"))
					b.TimeAlive = j["timeAlive"].get<float>();
				if (j.contains("pierce"))
					b.Pierce = j["pierce"].get<bool>();
				if (j.contains("maxHits"))
					b.MaxHits = j["maxHits"].get<uint32_t>();
				if (j.contains("hitsRemaining"))
					b.HitsRemaining = j["hitsRemaining"].get<uint32_t>();
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<BulletComponent>()) return;
				auto& s = src.GetComponent<BulletComponent>();
				auto& d = dst.AddComponent<BulletComponent>(Entity(), s.Damage);
				d.Lifetime = s.Lifetime;
				d.TimeAlive = s.TimeAlive;
				d.Pierce = s.Pierce;
				d.MaxHits = s.MaxHits;
				d.HitsRemaining = s.HitsRemaining;
			}
		);

		// ============================================================
		// Rendering Components
		// ============================================================

		// SpriteComponent
		registry.Register<SpriteComponent>("sprite",
			// Serialize
			[](Entity e) -> json {
			if (!e.HasComponent<SpriteComponent>()) return nullptr;
			auto& s = e.GetComponent<SpriteComponent>();
			return json{
				{ "texture", s.TextureID },
				{ "texturePath", AssetRegistry::Get().GetPath(s.TextureID) },
				{ "color", JsonHelpers::SerializeVec4(s.Color) },
				{ "size", JsonHelpers::SerializeVec2(s.Size) },
				{ "texCoordMin", JsonHelpers::SerializeVec2(s.TexCoordMin) },
				{ "texCoordMax", JsonHelpers::SerializeVec2(s.TexCoordMax) },
				{ "lockUV", s.LockUV },
				{ "zIndex", s.ZIndex },
				{ "flipX", s.FlipX },
				{ "flipY", s.FlipY },
				{ "visible", s.Visible },
				{ "layer", s.Layer },
				{ "orderInLayer", s.OrderInLayer }
			};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& s = e.AddComponent<SpriteComponent>();
				s.TextureID = JsonHelpers::DeserializeAsset(j, "texture", "texturePath");
				if (j.contains("color"))
					s.Color = JsonHelpers::DeserializeVec4(j["color"]);
				if (j.contains("size"))
					s.Size = JsonHelpers::DeserializeVec2(j["size"]);
				if (j.contains("texCoordMin"))
					s.TexCoordMin = JsonHelpers::DeserializeVec2(j["texCoordMin"]);
				if (j.contains("texCoordMax"))
					s.TexCoordMax = JsonHelpers::DeserializeVec2(j["texCoordMax"]);
				if (j.contains("lockUV"))
					s.LockUV = j["lockUV"].get<bool>();
				if (j.contains("flipX"))
					s.FlipX = j["flipX"].get<bool>();
				if (j.contains("flipY"))
					s.FlipY = j["flipY"].get<bool>();
				if (j.contains("visible"))
					s.Visible = j["visible"].get<bool>();
				if (j.contains("layer"))
					s.Layer = j["layer"].get<std::string>();
				if (j.contains("orderInLayer"))
					s.OrderInLayer = j["orderInLayer"].get<int>();
				
				// Deserialize ZIndex first if present
				if (j.contains("zIndex"))
					s.ZIndex = j["zIndex"].get<float>();
				
				// Then override with layer-based ZIndex if layer is specified
				// (In editor context, layer manager will have set proper base ZIndex values)
				if (!s.Layer.empty())
				{
					// Note: This will only compute correctly if running in editor with layer manager
					// For engine-only usage, the serialized zIndex is used above
					float layerBasedZ = s.GetFinalZIndex();
					if (layerBasedZ != 0.0f) // Only override if layer system provided a value
						s.ZIndex = layerBasedZ;
				}
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<SpriteComponent>()) return;
				auto& s = src.GetComponent<SpriteComponent>();
				auto& d = dst.AddComponent<SpriteComponent>();
				d.TextureID = s.TextureID;
				d.Texture = s.Texture;  // Shared pointer, shallow copy is fine
				d.Color = s.Color;
				d.Size = s.Size;
				d.TexCoordMin = s.TexCoordMin;
				d.TexCoordMax = s.TexCoordMax;
				d.LockUV = s.LockUV;
				d.ZIndex = s.ZIndex;
				d.FlipX = s.FlipX;
				d.FlipY = s.FlipY;
				d.Visible = s.Visible;
				d.Layer = s.Layer;
				d.OrderInLayer = s.OrderInLayer;
			}
		);

		// Light2DComponent
		registry.Register<Light2DComponent>("light2d",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<Light2DComponent>()) return nullptr;
				auto& l = e.GetComponent<Light2DComponent>();
				return json{
					{ "type", (int)l.Type },
					{ "color", JsonHelpers::SerializeVec3(l.Color) },
					{ "intensity", l.Intensity },
					{ "radius", l.Radius },
					{ "innerAngleRadians", l.InnerAngleRadians },
					{ "outerAngleRadians", l.OuterAngleRadians },
					{ "castShadows", l.CastShadows },
					{ "shadowStrength", l.ShadowStrength },
					{ "layerMask", l.LayerMask }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& l = e.AddComponent<Light2DComponent>();
				l.Type = (Light2DType)j.value("type", (int)Light2DType::Point);
				if (j.contains("color")) l.Color = JsonHelpers::DeserializeVec3(j["color"]);
				l.Intensity = j.value("intensity", 1.0f);
				l.Radius = j.value("radius", 6.0f);
				l.InnerAngleRadians = j.value("innerAngleRadians", 0.25f);
				l.OuterAngleRadians = j.value("outerAngleRadians", 0.5f);
				l.CastShadows = j.value("castShadows", true);
				l.ShadowStrength = j.value("shadowStrength", 1.0f);
				l.LayerMask = j.value("layerMask", 0xFFFFFFFFu);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<Light2DComponent>()) return;
				auto& s = src.GetComponent<Light2DComponent>();
				auto& d = dst.AddComponent<Light2DComponent>();
				d = s;
			}
		);

		// ShadowCaster2DComponent
		registry.Register<ShadowCaster2DComponent>("shadowCaster2d",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<ShadowCaster2DComponent>()) return nullptr;
				auto& c = e.GetComponent<ShadowCaster2DComponent>();
				json points = json::array();
				for (const auto& p : c.Points)
					points.push_back(JsonHelpers::SerializeVec2(p));
				return json{
					{ "points", points },
					{ "closed", c.Closed },
					{ "twoSided", c.TwoSided },
					{ "layerMask", c.LayerMask }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& c = e.AddComponent<ShadowCaster2DComponent>();
				c.Closed = j.value("closed", true);
				c.TwoSided = j.value("twoSided", false);
				c.LayerMask = j.value("layerMask", 0xFFFFFFFFu);
				c.Points.clear();
				if (j.contains("points") && j["points"].is_array())
				{
					for (const auto& pj : j["points"])
					{
						if (pj.is_array() && pj.size() >= 2)
							c.Points.push_back(JsonHelpers::DeserializeVec2(pj));
					}
				}
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<ShadowCaster2DComponent>()) return;
				auto& s = src.GetComponent<ShadowCaster2DComponent>();
				auto& d = dst.AddComponent<ShadowCaster2DComponent>();
				d = s;
			}
		);

		// ============================================================
		// 3D Components
		// ============================================================

		registry.Register<MeshRendererComponent>("meshRenderer",
			[](Entity e) -> json {
				if (!e.HasComponent<MeshRendererComponent>()) return nullptr;
				const auto& m = e.GetComponent<MeshRendererComponent>();
				json materials = json::array();
				for (const AssetID id : m.MaterialIDs)
					materials.push_back({ { "material", id }, { "materialPath", AssetRegistry::Get().GetPath(id) } });
				return json{
					{ "mesh", m.MeshID },
					{ "meshPath", AssetRegistry::Get().GetPath(m.MeshID) },
					{ "materials", materials },
					{ "visible", m.Visible },
					{ "castsShadows", m.CastsShadows }
				};
			},
			[](Entity e, const json& j) {
				auto& m = e.AddComponent<MeshRendererComponent>();
				m.MeshID = JsonHelpers::DeserializeAsset(j, "mesh", "meshPath");
				if (const auto materials = j.find("materials"); materials != j.end())
					for (const auto& material : *materials)
						m.MaterialIDs.push_back(JsonHelpers::DeserializeAsset(material, "material", "materialPath"));
				m.Visible = j.value("visible", true);
				m.CastsShadows = j.value("castsShadows", true);
			},
			[](Entity src, Entity dst) {
				if (src.HasComponent<MeshRendererComponent>())
					dst.AddComponent<MeshRendererComponent>(src.GetComponent<MeshRendererComponent>());
			}
		);

		registry.Register<DirectionalLightComponent>("directionalLight",
			[](Entity e) -> json {
				if (!e.HasComponent<DirectionalLightComponent>()) return nullptr;
				const auto& l = e.GetComponent<DirectionalLightComponent>();
				return json{
					{ "color", JsonHelpers::SerializeVec3(l.Color) },
					{ "intensity", l.Intensity },
					{ "ambientColor", JsonHelpers::SerializeVec3(l.AmbientColor) },
					{ "ambientIntensity", l.AmbientIntensity },
					{ "castsShadows", l.CastsShadows },
					{ "shadowDistance", l.ShadowDistance }
				};
			},
			[](Entity e, const json& j) {
				auto& l = e.AddComponent<DirectionalLightComponent>();
				if (j.contains("color")) l.Color = JsonHelpers::DeserializeVec3(j["color"]);
				l.Intensity = j.value("intensity", l.Intensity);
				if (j.contains("ambientColor")) l.AmbientColor = JsonHelpers::DeserializeVec3(j["ambientColor"]);
				l.AmbientIntensity = j.value("ambientIntensity", l.AmbientIntensity);
				l.CastsShadows = j.value("castsShadows", l.CastsShadows);
				l.ShadowDistance = j.value("shadowDistance", l.ShadowDistance);
			},
			[](Entity src, Entity dst) {
				if (src.HasComponent<DirectionalLightComponent>())
					dst.AddComponent<DirectionalLightComponent>(src.GetComponent<DirectionalLightComponent>());
			}
		);

		registry.Register<SkyComponent>("sky",
			[](Entity e) -> json {
				if (!e.HasComponent<SkyComponent>()) return nullptr;
				const auto& s = e.GetComponent<SkyComponent>();
				return json{
					{ "zenithColor", JsonHelpers::SerializeVec3(s.ZenithColor) },
					{ "horizonColor", JsonHelpers::SerializeVec3(s.HorizonColor) },
					{ "groundColor", JsonHelpers::SerializeVec3(s.GroundColor) },
					{ "intensity", s.Intensity },
					{ "sunSize", s.SunSize },
					{ "sunBrightness", s.SunBrightness },
					{ "sunGlow", s.SunGlow },
					{ "clouds", s.Clouds },
					{ "time", s.Time }
				};
			},
			[](Entity e, const json& j) {
				auto& s = e.AddComponent<SkyComponent>();
				if (j.contains("zenithColor")) s.ZenithColor = JsonHelpers::DeserializeVec3(j["zenithColor"]);
				if (j.contains("horizonColor")) s.HorizonColor = JsonHelpers::DeserializeVec3(j["horizonColor"]);
				if (j.contains("groundColor")) s.GroundColor = JsonHelpers::DeserializeVec3(j["groundColor"]);
				s.Intensity = j.value("intensity", s.Intensity);
				s.SunSize = j.value("sunSize", s.SunSize);
				s.SunBrightness = j.value("sunBrightness", s.SunBrightness);
				s.SunGlow = j.value("sunGlow", s.SunGlow);
				s.Clouds = j.value("clouds", s.Clouds);
				s.Time = j.value("time", s.Time);
			},
			[](Entity src, Entity dst) {
				if (src.HasComponent<SkyComponent>())
					dst.AddComponent<SkyComponent>(src.GetComponent<SkyComponent>());
			}
		);

		registry.Register<FogComponent>("fog",
			[](Entity e) -> json {
				if (!e.HasComponent<FogComponent>()) return nullptr;
				const auto& f = e.GetComponent<FogComponent>();
				return json{
					{ "color", JsonHelpers::SerializeVec3(f.Color) },
					{ "intensity", f.Intensity },
					{ "density", f.Density },
					{ "falloff", f.Falloff },
					{ "start", f.Start },
					{ "most", f.Most },
					{ "sunGlow", f.SunGlow },
					{ "sunFocus", f.SunFocus }
				};
			},
			[](Entity e, const json& j) {
				auto& f = e.AddComponent<FogComponent>();
				if (j.contains("color")) f.Color = JsonHelpers::DeserializeVec3(j["color"]);
				f.Intensity = j.value("intensity", f.Intensity);
				f.Density = j.value("density", f.Density);
				f.Falloff = j.value("falloff", f.Falloff);
				f.Start = j.value("start", f.Start);
				f.Most = j.value("most", f.Most);
				f.SunGlow = j.value("sunGlow", f.SunGlow);
				f.SunFocus = j.value("sunFocus", f.SunFocus);
			},
			[](Entity src, Entity dst) {
				if (src.HasComponent<FogComponent>())
					dst.AddComponent<FogComponent>(src.GetComponent<FogComponent>());
			}
		);

		registry.Register<WetnessComponent>("wetness",
			[](Entity e) -> json {
				if (!e.HasComponent<WetnessComponent>()) return nullptr;
				const auto& w = e.GetComponent<WetnessComponent>();
				return json{ { "amount", w.Amount }, { "puddles", w.Puddles }, { "puddleSize", w.PuddleSize } };
			},
			[](Entity e, const json& j) {
				auto& w = e.AddComponent<WetnessComponent>();
				w.Amount = j.value("amount", w.Amount);
				w.Puddles = j.value("puddles", w.Puddles);
				w.PuddleSize = j.value("puddleSize", w.PuddleSize);
			},
			[](Entity src, Entity dst) {
				if (src.HasComponent<WetnessComponent>())
					dst.AddComponent<WetnessComponent>(src.GetComponent<WetnessComponent>());
			}
		);

		registry.Register<LampComponent>("lamp",
			[](Entity e) -> json {
				if (!e.HasComponent<LampComponent>()) return nullptr;
				const auto& l = e.GetComponent<LampComponent>();
				return json{
					{ "shape", l.Shape == LampShape::Spot ? "spot" : "point" },
					{ "color", JsonHelpers::SerializeVec3(l.Color) },
					{ "intensity", l.Intensity },
					{ "range", l.Range },
					{ "size", l.Size },
					{ "innerAngle", l.InnerAngle },
					{ "outerAngle", l.OuterAngle },
					{ "castsShadows", l.CastsShadows },
					{ "shadowStart", l.ShadowStart },
					{ "inAir", l.InAir }
				};
			},
			[](Entity e, const json& j) {
				auto& l = e.AddComponent<LampComponent>();
				l.Shape = j.value("shape", std::string("point")) == "spot" ? LampShape::Spot : LampShape::Point;
				if (j.contains("color")) l.Color = JsonHelpers::DeserializeVec3(j["color"]);
				l.Intensity = j.value("intensity", l.Intensity);
				l.Range = j.value("range", l.Range);
				l.Size = j.value("size", l.Size);
				l.InnerAngle = j.value("innerAngle", l.InnerAngle);
				l.OuterAngle = j.value("outerAngle", l.OuterAngle);
				l.CastsShadows = j.value("castsShadows", l.CastsShadows);
				l.ShadowStart = j.value("shadowStart", l.ShadowStart);
				l.InAir = j.value("inAir", l.InAir);
			},
			[](Entity src, Entity dst) {
				if (src.HasComponent<LampComponent>())
					dst.AddComponent<LampComponent>(src.GetComponent<LampComponent>());
			}
		);

		// ============================================================
		// Camera Component
		// ============================================================

		registry.Register<CameraComponent>("camera",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<CameraComponent>()) return nullptr;
				auto& c = e.GetComponent<CameraComponent>();
				const SceneFinish& finish = c.Finish;
				return json{
					{ "projection", c.Projection == CameraProjection::Perspective ? "perspective" : "orthographic" },
					{ "fieldOfView", c.FieldOfView },
					{ "perspectiveNear", c.PerspectiveNear },
					{ "exposure", c.Exposure },
					{ "finish", {
						{ "glow", finish.Glow },
						{ "glowWidth", finish.GlowWidth },
						{ "curve", finish.Curve == ToneCurve::Film ? "film" : "clear" },
						{ "filmContrast", finish.FilmContrast },
						{ "filmColor", finish.FilmColor },
						{ "hideSteps", finish.HideSteps } } },
					{ "corners", {
						{ "strength", c.Corners.Strength },
						{ "radius", c.Corners.Radius },
						{ "thickness", c.Corners.Thickness },
						{ "lamps", c.Corners.Lamps } } },
					{ "mirrors", {
						{ "strength", c.Mirrors.Strength },
						{ "roughest", c.Mirrors.Roughest },
						{ "reach", c.Mirrors.Reach },
						{ "spread", c.Mirrors.Spread } } },
					{ "beams", {
						{ "strength", c.Beams.Strength },
						{ "dust", c.Beams.Dust },
						{ "forward", c.Beams.Forward },
						{ "uneven", c.Beams.Uneven },
						{ "reach", c.Beams.Reach },
						{ "sun", c.Beams.Sun },
						{ "steps", c.Beams.Steps } } },
					{ "orthographicSize", c.OrthographicSize },
					{ "orthographicNear", c.NearClip },
					{ "orthographicFar", c.FarClip },
					{ "primary", c.Primary },
					{ "fixedAspectRatio", c.FixedAspectRatio }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& c = e.AddComponent<CameraComponent>();
				if (j.value("projection", "") == "perspective")
					c.Projection = CameraProjection::Perspective;
				c.FieldOfView = j.value("fieldOfView", c.FieldOfView);
				c.PerspectiveNear = j.value("perspectiveNear", c.PerspectiveNear);
				c.Exposure = j.value("exposure", c.Exposure);
				if (const auto finish = j.find("finish"); finish != j.end() && finish->is_object())
				{
					c.Finish.Glow = finish->value("glow", c.Finish.Glow);
					c.Finish.GlowWidth = finish->value("glowWidth", c.Finish.GlowWidth);
					c.Finish.Curve = finish->value("curve", "") == "film" ? ToneCurve::Film : ToneCurve::Clear;
					c.Finish.FilmContrast = finish->value("filmContrast", c.Finish.FilmContrast);
					c.Finish.FilmColor = finish->value("filmColor", c.Finish.FilmColor);
					c.Finish.HideSteps = finish->value("hideSteps", c.Finish.HideSteps);
				}
				if (const auto corners = j.find("corners"); corners != j.end() && corners->is_object())
				{
					c.Corners.Strength = corners->value("strength", c.Corners.Strength);
					c.Corners.Radius = corners->value("radius", c.Corners.Radius);
					c.Corners.Thickness = corners->value("thickness", c.Corners.Thickness);
					c.Corners.Lamps = corners->value("lamps", c.Corners.Lamps);
				}
				if (const auto mirrors = j.find("mirrors"); mirrors != j.end() && mirrors->is_object())
				{
					c.Mirrors.Strength = mirrors->value("strength", c.Mirrors.Strength);
					c.Mirrors.Roughest = mirrors->value("roughest", c.Mirrors.Roughest);
					c.Mirrors.Reach = mirrors->value("reach", c.Mirrors.Reach);
					c.Mirrors.Spread = mirrors->value("spread", c.Mirrors.Spread);
				}
				if (const auto beams = j.find("beams"); beams != j.end() && beams->is_object())
				{
					c.Beams.Strength = beams->value("strength", c.Beams.Strength);
					c.Beams.Dust = beams->value("dust", c.Beams.Dust);
					c.Beams.Forward = beams->value("forward", c.Beams.Forward);
					c.Beams.Uneven = beams->value("uneven", c.Beams.Uneven);
					c.Beams.Reach = beams->value("reach", c.Beams.Reach);
					c.Beams.Sun = beams->value("sun", c.Beams.Sun);
					c.Beams.Steps = beams->value("steps", c.Beams.Steps);
				}
				if (j.contains("orthographicSize"))
					c.OrthographicSize = j["orthographicSize"].get<float>();
				// Older files have "nearClip" and "farClip", which nothing used. Following them now
				// would make objects disappear.
				c.NearClip = j.value("orthographicNear", c.NearClip);
				c.FarClip = j.value("orthographicFar", c.FarClip);
				if (j.contains("primary"))
					c.Primary = j["primary"].get<bool>();
				if (j.contains("fixedAspectRatio"))
					c.FixedAspectRatio = j["fixedAspectRatio"].get<bool>();
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<CameraComponent>()) return;
				dst.AddComponent<CameraComponent>(src.GetComponent<CameraComponent>());
			}
		);

		// ============================================================
		// Particle Components
		// ============================================================

		// ParticleComponent
		registry.Register<ParticleComponent>(
			"ParticleComponent",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<ParticleComponent>()) return nullptr;
				auto& p = e.GetComponent<ParticleComponent>();
				json j;
				j["lifetime"] = p.Lifetime;
				j["age"] = p.Age;
				j["dead"] = p.Dead;
				j["startSize"] = JsonHelpers::SerializeVec2(p.StartSize);
				j["endSize"] = JsonHelpers::SerializeVec2(p.EndSize);
				j["startColor"] = JsonHelpers::SerializeVec4(p.StartColor);
				j["endColor"] = JsonHelpers::SerializeVec4(p.EndColor);
				j["startRotation"] = p.StartRotation;
				j["endRotation"] = p.EndRotation;
				j["fadeOut"] = p.FadeOut;
				j["scaleOverTime"] = p.ScaleOverTime;
				j["rotateOverTime"] = p.RotateOverTime;
				return j;
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& p = e.AddComponent<ParticleComponent>();
				if (j.contains("lifetime"))
					p.Lifetime = j["lifetime"].get<float>();
				if (j.contains("age"))
					p.Age = j["age"].get<float>();
				if (j.contains("dead"))
					p.Dead = j["dead"].get<bool>();
				if (j.contains("startSize"))
					p.StartSize = JsonHelpers::DeserializeVec2(j["startSize"]);
				if (j.contains("endSize"))
					p.EndSize = JsonHelpers::DeserializeVec2(j["endSize"]);
				if (j.contains("startColor"))
					p.StartColor = JsonHelpers::DeserializeVec4(j["startColor"]);
				if (j.contains("endColor"))
					p.EndColor = JsonHelpers::DeserializeVec4(j["endColor"]);
				if (j.contains("startRotation"))
					p.StartRotation = j["startRotation"].get<float>();
				if (j.contains("endRotation"))
					p.EndRotation = j["endRotation"].get<float>();
				if (j.contains("fadeOut"))
					p.FadeOut = j["fadeOut"].get<bool>();
				if (j.contains("scaleOverTime"))
					p.ScaleOverTime = j["scaleOverTime"].get<bool>();
				if (j.contains("rotateOverTime"))
					p.RotateOverTime = j["rotateOverTime"].get<bool>();
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<ParticleComponent>()) return;
				auto& s = src.GetComponent<ParticleComponent>();
				auto& d = dst.AddComponent<ParticleComponent>();
				d.Lifetime = s.Lifetime;
				d.Age = s.Age;
				d.Dead = s.Dead;
				d.StartSize = s.StartSize;
				d.EndSize = s.EndSize;
				d.StartColor = s.StartColor;
				d.EndColor = s.EndColor;
				d.StartRotation = s.StartRotation;
				d.EndRotation = s.EndRotation;
				d.FadeOut = s.FadeOut;
				d.ScaleOverTime = s.ScaleOverTime;
				d.RotateOverTime = s.RotateOverTime;
			}
		);

		// ParticleEmitterComponent
		registry.Register<ParticleEmitterComponent>("particleEmitter",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<ParticleEmitterComponent>()) return nullptr;
				auto& pe = e.GetComponent<ParticleEmitterComponent>();
				json j;
				j["enabled"] = pe.Enabled;
				j["emissionRate"] = pe.EmissionRate;
				j["burstMode"] = pe.BurstMode;
				j["burstCount"] = pe.BurstCount;
				
				// Emission shape
				std::string shapeStr = "point";
				switch (pe.Shape)
				{
					case EmissionShape::Point: shapeStr = "point"; break;
					case EmissionShape::Circle: shapeStr = "circle"; break;
					case EmissionShape::Box: shapeStr = "box"; break;
					case EmissionShape::Cone: shapeStr = "cone"; break;
				}
				j["shape"] = shapeStr;
				j["shapeSize"] = JsonHelpers::SerializeVec2(pe.ShapeSize);
				
				// Direction & speed
				j["direction"] = JsonHelpers::SerializeVec2(pe.Direction);
				j["directionSpread"] = pe.DirectionSpread;
				j["speed"] = pe.Speed;
				j["speedVariance"] = pe.SpeedVariance;
				
				// Particle properties
				j["lifetime"] = pe.Lifetime;
				j["lifetimeVariance"] = pe.LifetimeVariance;
				j["size"] = pe.Size;
				j["sizeVariance"] = pe.SizeVariance;
				j["startColor"] = JsonHelpers::SerializeVec4(pe.StartColor);
				j["colorVariance"] = JsonHelpers::SerializeVec4(pe.ColorVariance);
				
				// Visual effects
				j["fadeOut"] = pe.FadeOut;
				j["scaleOverTime"] = pe.ScaleOverTime;
				j["rotateOverTime"] = pe.RotateOverTime;
				j["endScale"] = pe.EndScale;
				j["rotationSpeed"] = pe.RotationSpeed;
				
				// Gravity
				j["gravity"] = JsonHelpers::SerializeVec2(pe.Gravity);
				
				return j;
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& pe = e.AddComponent<ParticleEmitterComponent>();
				
				if (j.contains("enabled"))
					pe.Enabled = j["enabled"].get<bool>();
				if (j.contains("emissionRate"))
					pe.EmissionRate = j["emissionRate"].get<float>();
				if (j.contains("burstMode"))
					pe.BurstMode = j["burstMode"].get<bool>();
				if (j.contains("burstCount"))
					pe.BurstCount = j["burstCount"].get<int>();
				
				// Emission shape
				if (j.contains("shape"))
				{
					std::string shapeStr = j["shape"].get<std::string>();
					if (shapeStr == "circle") pe.Shape = EmissionShape::Circle;
					else if (shapeStr == "box") pe.Shape = EmissionShape::Box;
					else if (shapeStr == "cone") pe.Shape = EmissionShape::Cone;
					else pe.Shape = EmissionShape::Point;
				}
				if (j.contains("shapeSize"))
					pe.ShapeSize = JsonHelpers::DeserializeVec2(j["shapeSize"]);
				
				// Direction & speed
				if (j.contains("direction"))
					pe.Direction = JsonHelpers::DeserializeVec2(j["direction"]);
				if (j.contains("directionSpread"))
					pe.DirectionSpread = j["directionSpread"].get<float>();
				if (j.contains("speed"))
					pe.Speed = j["speed"].get<float>();
				if (j.contains("speedVariance"))
					pe.SpeedVariance = j["speedVariance"].get<float>();
				
				// Particle properties
				if (j.contains("lifetime"))
					pe.Lifetime = j["lifetime"].get<float>();
				if (j.contains("lifetimeVariance"))
					pe.LifetimeVariance = j["lifetimeVariance"].get<float>();
				if (j.contains("size"))
					pe.Size = j["size"].get<float>();
				if (j.contains("sizeVariance"))
					pe.SizeVariance = j["sizeVariance"].get<float>();
				if (j.contains("startColor"))
					pe.StartColor = JsonHelpers::DeserializeVec4(j["startColor"]);
				if (j.contains("colorVariance"))
					pe.ColorVariance = JsonHelpers::DeserializeVec4(j["colorVariance"]);
				
				// Visual effects
				if (j.contains("fadeOut"))
					pe.FadeOut = j["fadeOut"].get<bool>();
				if (j.contains("scaleOverTime"))
					pe.ScaleOverTime = j["scaleOverTime"].get<bool>();
				if (j.contains("rotateOverTime"))
					pe.RotateOverTime = j["rotateOverTime"].get<bool>();
				if (j.contains("endScale"))
					pe.EndScale = j["endScale"].get<float>();
				if (j.contains("rotationSpeed"))
					pe.RotationSpeed = j["rotationSpeed"].get<float>();
				
				// Gravity
				if (j.contains("gravity"))
					pe.Gravity = JsonHelpers::DeserializeVec2(j["gravity"]);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<ParticleEmitterComponent>()) return;
				auto& s = src.GetComponent<ParticleEmitterComponent>();
				auto& d = dst.AddComponent<ParticleEmitterComponent>();
				
				d.Enabled = s.Enabled;
				d.EmissionRate = s.EmissionRate;
				d.BurstMode = s.BurstMode;
				d.BurstCount = s.BurstCount;
				d.BurstFired = false; // Reset burst state
				
				d.Shape = s.Shape;
				d.ShapeSize = s.ShapeSize;
				
				d.Direction = s.Direction;
				d.DirectionSpread = s.DirectionSpread;
				d.Speed = s.Speed;
				d.SpeedVariance = s.SpeedVariance;
				
				d.Lifetime = s.Lifetime;
				d.LifetimeVariance = s.LifetimeVariance;
				d.Size = s.Size;
				d.SizeVariance = s.SizeVariance;
				d.StartColor = s.StartColor;
				d.ColorVariance = s.ColorVariance;
				
				d.FadeOut = s.FadeOut;
				d.ScaleOverTime = s.ScaleOverTime;
				d.RotateOverTime = s.RotateOverTime;
				d.EndScale = s.EndScale;
				d.RotationSpeed = s.RotationSpeed;
				
				d.Gravity = s.Gravity;
			}
		);

		// ============================================================
		// Audio Components
		// ============================================================

		// AudioSourceComponent
		registry.Register<AudioSourceComponent>("audioSource",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<AudioSourceComponent>()) return nullptr;
				auto& a = e.GetComponent<AudioSourceComponent>();
				return json{
					{ "audio", a.AudioID },
					{ "audioFile", AssetRegistry::Get().GetPath(a.AudioID) },
					{ "volume", a.Volume },
					{ "pitch", a.Pitch },
					{ "loop", a.Loop },
					{ "playOnAwake", a.PlayOnAwake },
					{ "is3D", a.Is3D },
					{ "minDistance", a.MinDistance },
					{ "maxDistance", a.MaxDistance },
					{ "rolloffFactor", a.RolloffFactor }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& a = e.AddComponent<AudioSourceComponent>(JsonHelpers::DeserializeAsset(j, "audio", "audioFile"));
				if (j.contains("volume"))
					a.Volume = j["volume"].get<float>();
				if (j.contains("pitch"))
					a.Pitch = j["pitch"].get<float>();
				if (j.contains("loop"))
					a.Loop = j["loop"].get<bool>();
				if (j.contains("playOnAwake"))
					a.PlayOnAwake = j["playOnAwake"].get<bool>();
				if (j.contains("is3D"))
					a.Is3D = j["is3D"].get<bool>();
				if (j.contains("minDistance"))
					a.MinDistance = j["minDistance"].get<float>();
				if (j.contains("maxDistance"))
					a.MaxDistance = j["maxDistance"].get<float>();
				if (j.contains("rolloffFactor"))
					a.RolloffFactor = j["rolloffFactor"].get<float>();
				// Note: Source is not serialized, will be created by AudioSystem
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<AudioSourceComponent>()) return;
				auto& s = src.GetComponent<AudioSourceComponent>();
				auto& d = dst.AddComponent<AudioSourceComponent>(s.AudioID);
				d.Volume = s.Volume;
				d.Pitch = s.Pitch;
				d.Loop = s.Loop;
				d.PlayOnAwake = s.PlayOnAwake;
				d.Is3D = s.Is3D;
				d.MinDistance = s.MinDistance;
				d.MaxDistance = s.MaxDistance;
				d.RolloffFactor = s.RolloffFactor;
				// Note: Source is not copied, will be created by AudioSystem
			}
		);

		// AudioListenerComponent
		registry.Register<AudioListenerComponent>("audioListener",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<AudioListenerComponent>()) return nullptr;
				auto& l = e.GetComponent<AudioListenerComponent>();
				return json{
					{ "isActive", l.IsActive },
					{ "forward", JsonHelpers::SerializeVec3(l.Forward) },
					{ "up", JsonHelpers::SerializeVec3(l.Up) }
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& l = e.AddComponent<AudioListenerComponent>();
				if (j.contains("isActive"))
					l.IsActive = j["isActive"].get<bool>();
				if (j.contains("forward"))
					l.Forward = JsonHelpers::DeserializeVec3(j["forward"]);
				if (j.contains("up"))
					l.Up = JsonHelpers::DeserializeVec3(j["up"]);
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<AudioListenerComponent>()) return;
				auto& s = src.GetComponent<AudioListenerComponent>();
				auto& d = dst.AddComponent<AudioListenerComponent>();
				d.IsActive = s.IsActive;
				d.Forward = s.Forward;
				d.Up = s.Up;
			}
		);

		// ============================================================
		// Rendering Components
		// ============================================================

		// AnimationComponent
		registry.Register<AnimationComponent>("animation",
			// Serialize
			[](Entity e) -> json {
				if (!e.HasComponent<AnimationComponent>()) return nullptr;
				auto& a = e.GetComponent<AnimationComponent>();
				return json{
					{ "currentClipName", a.CurrentClipName },
					{ "frameIndex", a.FrameIndex },
					{ "playbackTime", a.PlaybackTime },
					{ "playbackSpeed", a.PlaybackSpeed },
					{ "playing", a.Playing }
					// Note: OnAnimationEvent callback is not serialized (runtime only)
				};
			},
			// Deserialize
			[](Entity e, const json& j) {
				auto& a = e.AddComponent<AnimationComponent>();
				if (j.contains("currentClipName"))
					a.CurrentClipName = j["currentClipName"].get<std::string>();
				if (j.contains("frameIndex"))
					a.FrameIndex = j["frameIndex"].get<int>();
				if (j.contains("playbackTime"))
					a.PlaybackTime = j["playbackTime"].get<float>();
				if (j.contains("playbackSpeed"))
					a.PlaybackSpeed = j["playbackSpeed"].get<float>();
				if (j.contains("playing"))
					a.Playing = j["playing"].get<bool>();
				// Note: OnAnimationEvent callback must be set up by gameplay code
			},
			// Copy
			[](Entity src, Entity dst) {
				if (!src.HasComponent<AnimationComponent>()) return;
				auto& s = src.GetComponent<AnimationComponent>();
				auto& d = dst.AddComponent<AnimationComponent>();
				d.CurrentClipName = s.CurrentClipName;
				d.FrameIndex = s.FrameIndex;
				d.PlaybackTime = s.PlaybackTime;
				d.PlaybackSpeed = s.PlaybackSpeed;
				d.Playing = s.Playing;
				// Note: OnAnimationEvent callback is not copied (must be set per entity)
			}
		);
	}

} // namespace Pillar
