#include <gtest/gtest.h>
// Transform3DTests: the 3D transform, its 2D helpers, the world transform, and loading
// scenes and prefabs saved before transforms were 3D (format 1.x).
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/SceneSerializer.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/ECS/Systems/PhysicsSyncSystem.h"
#include "Pillar/ECS/Systems/WorldTransformSystem.h"

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include <cmath>
#include <process.h> // _getpid, so that several test runs can go on at the same time
#include <filesystem>
#include <fstream>
#include <vector>

using namespace Pillar;
using json = nlohmann::json;

namespace {

	glm::quat TiltAroundX(float radians) { return glm::angleAxis(radians, glm::vec3(1.0f, 0.0f, 0.0f)); }

	float AngleBetween(float a, float b) { return std::abs(std::remainder(a - b, glm::two_pi<float>())); }

	void ExpectNear(const glm::vec3& actual, const glm::vec3& expected, float tolerance = 1e-5f)
	{
		EXPECT_NEAR(actual.x, expected.x, tolerance);
		EXPECT_NEAR(actual.y, expected.y, tolerance);
		EXPECT_NEAR(actual.z, expected.z, tolerance);
	}

	struct FlatObject
	{
		const char* Name;
		glm::vec2 Position;
		float Rotation;
		glm::vec2 Scale;
	};

	// Includes a flipped object, a stretched one and angles beyond half a turn.
	const std::vector<FlatObject> kFlatObjects = {
		{ "Plain", { 0.0f, 0.0f }, 0.0f, { 1.0f, 1.0f } },
		{ "Turned", { 123.456f, -78.9f }, 1.2345f, { 2.0f, 0.25f } },
		{ "Flipped", { -5.5f, 1000.25f }, -3.0f, { -1.5f, 1.0f } },
		{ "Wound up", { 0.001f, 7.0f }, 45.0f, { 3.0f, 3.0f } },
		{ "Half turn", { 1.0f, 2.0f }, glm::pi<float>(), { 1.0f, -1.0f } },
	};

	// Exactly what the engine wrote before format 2.0.0.
	json FlatTransform(const FlatObject& object)
	{
		return {
			{ "position", { object.Position.x, object.Position.y } },
			{ "rotation", object.Rotation },
			{ "scale", { object.Scale.x, object.Scale.y } }
		};
	}

	json OldScene()
	{
		json root;
		root["scene"] = { { "name", "Old" }, { "version", "1.1.0" } };
		root["entities"] = json::array();
		uint64_t uuid = 100;
		for (const auto& object : kFlatObjects)
			root["entities"].push_back({ { "uuid", uuid++ }, { "tag", object.Name }, { "transform", FlatTransform(object) } });
		return root;
	}

	void ExpectFlatObjects(Scene& scene)
	{
		ASSERT_EQ(scene.GetEntityCount(), kFlatObjects.size());
		for (const auto& object : kFlatObjects)
		{
			SCOPED_TRACE(object.Name);
			Entity entity = scene.FindEntityByName(object.Name);
			ASSERT_TRUE(entity);
			const auto& transform = entity.GetComponent<TransformComponent>();
			EXPECT_EQ(transform.Position, glm::vec3(object.Position, 0.0f));
			EXPECT_EQ(transform.Scale, glm::vec3(object.Scale, 1.0f));
			EXPECT_LT(AngleBetween(transform.GetRotationZ(), object.Rotation), 1e-5f);
			EXPECT_EQ(transform.Rotation.x, 0.0f);
			EXPECT_EQ(transform.Rotation.y, 0.0f);
		}
	}

	TransformComponent TiltedTransform()
	{
		TransformComponent transform(glm::vec3(1.5f, -2.25f, 30.125f));
		transform.Rotation = glm::normalize(glm::quat(0.3f, -0.5f, 0.7f, 0.2f));
		transform.Scale = { 2.0f, -3.0f, 0.5f };
		return transform;
	}

} // namespace

TEST(Transform3DTests, MatrixMatchesTranslateRotateScale)
{
	const TransformComponent transform = TiltedTransform();
	const glm::mat4 expected = glm::translate(glm::mat4(1.0f), transform.Position)
		* glm::mat4_cast(transform.Rotation) * glm::scale(glm::mat4(1.0f), transform.Scale);

	const glm::mat4 actual = transform.GetTransform();
	for (int column = 0; column < 4; ++column)
		for (int row = 0; row < 4; ++row)
			EXPECT_NEAR(actual[column][row], expected[column][row], 1e-5f);
}

TEST(Transform3DTests, FlatHelpersLeaveDepthAlone)
{
	TransformComponent transform(glm::vec3(1.0f, 2.0f, 9.0f));
	transform.Scale.z = 4.0f;

	transform.SetPosition(3.0f, 4.0f);
	transform.SetPosition({ 5.0f, 6.0f });
	transform.Translate(1.0f, 1.0f);
	transform.Translate({ 1.0f, 1.0f });
	transform.SetScale({ 2.0f, 2.0f });
	transform.ScaleBy(glm::vec2(0.5f, 2.0f));
	transform.SetTRS(transform.GetPosition2D(), 0.5f, transform.GetScale2D());

	EXPECT_EQ(transform.Position, glm::vec3(7.0f, 8.0f, 9.0f));
	EXPECT_EQ(transform.Scale, glm::vec3(1.0f, 4.0f, 4.0f));
}

TEST(Transform3DTests, RotationZReadsBackEveryAngle)
{
	TransformComponent transform;
	for (float angle = -20.0f; angle <= 20.0f; angle += 0.37f)
	{
		transform.SetRotationZ(angle);
		EXPECT_LT(AngleBetween(transform.GetRotationZ(), angle), 1e-5f) << angle;
		EXPECT_LE(std::abs(transform.GetRotationZ()), glm::pi<float>() + 1e-6f) << angle;
	}
}

TEST(Transform3DTests, TurningAroundZKeepsTheTilt)
{
	TransformComponent transform;
	transform.Rotation = TiltAroundX(0.6f);
	EXPECT_NEAR(transform.GetRotationZ(), 0.0f, 1e-6f);

	for (float angle = -7.0f; angle <= 7.0f; angle += 0.5f)
	{
		transform.SetRotationZ(angle);
		EXPECT_LT(AngleBetween(transform.GetRotationZ(), angle), 1e-5f) << angle;
		// How far the object's own Z axis leans away from straight up is its tilt.
		EXPECT_NEAR((transform.Rotation * glm::vec3(0.0f, 0.0f, 1.0f)).z, std::cos(0.6f), 1e-5f) << angle;
		EXPECT_NEAR(glm::length(transform.Rotation), 1.0f, 1e-6f);
	}

	transform.SetRotationZ(0.0f);
	const glm::quat tilt = TiltAroundX(0.6f);
	EXPECT_NEAR(std::abs(glm::dot(transform.Rotation, tilt)), 1.0f, 1e-6f);
}

TEST(Transform3DTests, TurningAnUpsideDownObjectStaysValid)
{
	// Half a turn around X leaves no turn around Z to read.
	TransformComponent transform;
	transform.Rotation = glm::quat(0.0f, 1.0f, 0.0f, 0.0f);
	EXPECT_EQ(transform.GetRotationZ(), 0.0f);

	transform.SetRotationZ(0.5f);
	EXPECT_NEAR(glm::length(transform.Rotation), 1.0f, 1e-6f);
	EXPECT_NEAR((transform.Rotation * glm::vec3(0.0f, 0.0f, 1.0f)).z, -1.0f, 1e-6f);
}

TEST(Transform3DTests, WorldTransformMatchesTransform)
{
	Scene scene;
	Entity entity = scene.CreateEntity("Object");
	entity.GetComponent<TransformComponent>() = TiltedTransform();
	ASSERT_FALSE(entity.HasComponent<WorldTransformComponent>());

	WorldTransformSystem system;
	system.OnAttach(&scene);
	system.OnUpdate(0.0f);

	ASSERT_TRUE(entity.HasComponent<WorldTransformComponent>());
	EXPECT_EQ(entity.GetComponent<WorldTransformComponent>().GetMatrix(), TiltedTransform().GetTransform());
	EXPECT_EQ(entity.GetComponent<WorldTransformComponent>().GetPosition(), TiltedTransform().Position);

	entity.GetComponent<TransformComponent>().Position = { 4.0f, 5.0f, 6.0f };
	Entity second = scene.CreateEntity("Added later");
	system.OnUpdate(0.0f);
	EXPECT_EQ(entity.GetComponent<WorldTransformComponent>().GetPosition(), glm::vec3(4.0f, 5.0f, 6.0f));
	EXPECT_EQ(second.GetComponent<WorldTransformComponent>().GetMatrix(), glm::mat4(1.0f));
}

TEST(Transform3DTests, ThousandsOfWorldTransformsAreAllRight)
{
	// Enough to be shared between threads
	Scene scene;
	std::vector<Entity> entities;
	for (int i = 0; i < 10000; ++i)
	{
		entities.push_back(scene.CreateEntity("Object"));
		entities.back().GetComponent<TransformComponent>().Position.x = static_cast<float>(i);
	}
	entities[7000].SetParent(entities[3]);
	WorldTransformSystem::Update(scene);

	// An object without a transform leaves its old world transform behind.
	entities[5].RemoveComponent<TransformComponent>();
	entities.push_back(scene.CreateEntity("Added later"));
	entities.back().GetComponent<TransformComponent>().Position.x = 10000.0f;
	entities[3].GetComponent<TransformComponent>().Position.y = 2.0f;
	WorldTransformSystem::Update(scene);

	for (int i = 0; i <= 10000; ++i)
		if (i != 5)
			EXPECT_EQ(entities[i].GetComponent<WorldTransformComponent>().GetPosition(), glm::vec3(i, i == 3 || i == 7000 ? 2 : 0, 0)) << i;
}

TEST(Transform3DTests, WorldTransformIsNeverSaved)
{
	Scene scene;
	scene.CreateEntity("Object");
	SceneSerializer serializer(&scene);
	const std::string before = serializer.SerializeToString();
	WorldTransformSystem::Update(scene);
	EXPECT_EQ(serializer.SerializeToString(), before);
}

TEST(Transform3DTests, SavingAndLoadingKeepsEveryBit)
{
	Scene scene;
	scene.CreateEntity("Tilted").GetComponent<TransformComponent>() = TiltedTransform();
	const std::string saved = SceneSerializer(&scene).SerializeToString();
	EXPECT_EQ(json::parse(saved)["scene"]["version"], "2.0.0");

	Scene loaded;
	ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(saved));
	EXPECT_EQ(loaded.FindEntityByName("Tilted").GetComponent<TransformComponent>(), TiltedTransform());
	EXPECT_EQ(SceneSerializer(&loaded).SerializeToString(), saved);
}

TEST(Transform3DTests, OldSceneLoadsSavesAndReloadsUnchanged)
{
	Scene scene;
	ASSERT_TRUE(SceneSerializer(&scene).DeserializeFromString(OldScene().dump()));
	ExpectFlatObjects(scene);

	const std::string saved = SceneSerializer(&scene).SerializeToString();
	const json savedJson = json::parse(saved);
	EXPECT_EQ(savedJson["scene"]["version"], "2.0.0");
	EXPECT_EQ(savedJson["entities"][0]["transform"]["position"].size(), 3u);

	Scene reloaded;
	ASSERT_TRUE(SceneSerializer(&reloaded).DeserializeFromString(saved));
	ExpectFlatObjects(reloaded);
	for (const auto& object : kFlatObjects)
		EXPECT_EQ(reloaded.FindEntityByName(object.Name).GetComponent<TransformComponent>(),
			scene.FindEntityByName(object.Name).GetComponent<TransformComponent>());
}

TEST(Transform3DTests, OldBinarySceneLoadsSavesAndReloadsUnchanged)
{
	const auto path = std::filesystem::temp_directory_path() / (std::to_string(_getpid()) + "_pillar_transform3d_old_scene.bin");
	{
		const std::vector<uint8_t> bytes = json::to_msgpack(OldScene());
		std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
	}

	Scene scene;
	EXPECT_TRUE(SceneSerializer(&scene).DeserializeBinary(path.string()));
	ExpectFlatObjects(scene);
	EXPECT_TRUE(SceneSerializer(&scene).SerializeBinary(path.string()));

	Scene reloaded;
	EXPECT_TRUE(SceneSerializer(&reloaded).DeserializeBinary(path.string()));
	ExpectFlatObjects(reloaded);
	std::filesystem::remove(path);
}

TEST(Transform3DTests, OldPrefabLoads)
{
	json prefab;
	prefab["prefab"] = { { "name", "Old" }, { "root", 100 }, { "version", "1.1.0" }, { "schema", "prefab" } };
	prefab["entities"] = OldScene()["entities"];

	Scene scene;
	ASSERT_TRUE(PrefabSerializer(&scene).DeserializeFromString(prefab.dump()));
	ExpectFlatObjects(scene);
}

TEST(Transform3DTests, UnusableRotationsAreRepaired)
{
	json root = OldScene();
	root["scene"]["version"] = "2.0.0";
	root["entities"][0]["transform"]["rotation"] = { 0.0f, 0.0f, 0.0f, 0.0f };
	root["entities"][1]["transform"]["rotation"] = { 0.0f, 0.0f, 0.0f, 5.0f };

	Scene scene;
	ASSERT_TRUE(SceneSerializer(&scene).DeserializeFromString(root.dump()));
	for (int i : { 0, 1 })
		EXPECT_EQ(scene.FindEntityByName(kFlatObjects[i].Name).GetComponent<TransformComponent>().Rotation, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
}

TEST(Transform3DTests, CopiesAreExact)
{
	auto scene = std::make_shared<Scene>("Original");
	Entity entity = scene->CreateEntity("Tilted");
	entity.GetComponent<TransformComponent>() = TiltedTransform();

	EXPECT_EQ(scene->DuplicateEntity(entity).GetComponent<TransformComponent>(), TiltedTransform());
	EXPECT_EQ(Scene::Copy(scene)->FindEntityByName("Tilted").GetComponent<TransformComponent>(), TiltedTransform());
}

TEST(Transform3DTests, LookAtFacesThePoint)
{
	TransformComponent transform;
	ExpectNear(transform.GetForward(), { 0, 0, -1 });
	transform.Position = { 1, 2, 3 };
	for (const glm::vec3 way : { glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(3, -4, 2), glm::vec3(0, 5, 0), glm::vec3(0, -5, 0) })
	{
		for (const glm::vec3 up : { glm::vec3(0, 1, 0), glm::vec3(0, 0, 1), glm::vec3(1, 0, 0) })
		{
			transform.LookAt(transform.Position + way, up);
			ExpectNear(transform.GetForward(), glm::normalize(way));
			EXPECT_NEAR(glm::length(transform.Rotation), 1.0f, 1e-5f);
			// Not tilted to the side
			const glm::vec3 right = transform.Rotation * glm::vec3(1, 0, 0);
			EXPECT_NEAR(glm::dot(right, up) * glm::length(glm::cross(way, up)), 0.0f, 1e-5f);
			EXPECT_GE(glm::dot(transform.Rotation * glm::vec3(0, 1, 0), up), -1e-5f);
		}
	}
	const glm::quat before = transform.Rotation;
	transform.LookAt(transform.Position); // No direction
	EXPECT_EQ(transform.Rotation, before);
}

TEST(Transform3DTests, PhysicsChangesOnlyTheFlatPart)
{
	Scene scene;
	PhysicsSystem physics(glm::vec2(0.0f, -10.0f));
	physics.OnAttach(&scene);
	PhysicsSyncSystem sync;
	sync.OnAttach(&scene);

	Entity entity = scene.CreateEntity("Falling and spinning");
	auto& transform = entity.GetComponent<TransformComponent>();
	transform.Position = { 0.0f, 100.0f, 12.0f };
	transform.Rotation = TiltAroundX(0.4f);
	transform.Scale = { 1.0f, 1.0f, 6.0f };
	entity.AddComponent<RigidbodyComponent>(b2_dynamicBody);
	entity.AddComponent<ColliderComponent>(ColliderComponent::Box(glm::vec2(0.5f)));

	physics.OnUpdate(0.02f);
	auto* body = entity.GetComponent<RigidbodyComponent>().Body;
	ASSERT_NE(body, nullptr);
	body->SetAngularVelocity(2.0f);
	for (int i = 0; i < 60; ++i)
	{
		physics.OnUpdate(1.0f / 60.0f);
		sync.OnUpdate(1.0f / 60.0f);
	}

	EXPECT_LT(transform.Position.y, 99.0f);
	EXPECT_LT(AngleBetween(transform.GetRotationZ(), body->GetAngle()), 1e-4f);
	EXPECT_GT(std::abs(transform.GetRotationZ()), 0.5f);
	EXPECT_EQ(transform.Position.z, 12.0f);
	EXPECT_EQ(transform.Scale, glm::vec3(1.0f, 1.0f, 6.0f));
	EXPECT_NEAR((transform.Rotation * glm::vec3(0.0f, 0.0f, 1.0f)).z, std::cos(0.4f), 1e-4f);
	physics.OnDetach();
}
