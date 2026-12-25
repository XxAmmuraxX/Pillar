#include <gtest/gtest.h>

#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneSerializer.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Physics/VelocityComponent.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/ECS/Systems/VelocityIntegrationSystem.h"
#include "Pillar/ECS/Systems/WorldTransformSystem.h"

#include <glm/gtc/constants.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <random>
#include <set>

using namespace Pillar;

namespace
{
	void ExpectNear(const glm::vec3& actual, const glm::vec3& expected, float tolerance = 1e-4f)
	{
		EXPECT_NEAR(actual.x, expected.x, tolerance);
		EXPECT_NEAR(actual.y, expected.y, tolerance);
		EXPECT_NEAR(actual.z, expected.z, tolerance);
	}

	void ExpectNear(const glm::mat4& actual, const glm::mat4& expected, float tolerance = 1e-4f)
	{
		for (int column = 0; column < 4; ++column)
			for (int row = 0; row < 4; ++row)
				EXPECT_NEAR(actual[column][row], expected[column][row], tolerance) << "column " << column << " row " << row;
	}

	class HierarchyTests : public ::testing::Test
	{
	protected:
		Entity Make(const char* name, const glm::vec2& position = { 0.0f, 0.0f }, float degrees = 0.0f, const glm::vec2& scale = { 1.0f, 1.0f })
		{
			Entity entity = m_Scene.CreateEntity(name);
			entity.GetComponent<TransformComponent>().SetTRS(position, glm::radians(degrees), scale);
			return entity;
		}

		uint32_t LevelOf(Entity entity)
		{
			const auto* hierarchy = entity.TryGetComponent<HierarchyComponent>();
			return hierarchy ? hierarchy->Level : 0;
		}

		glm::mat4 PassResult(Entity entity)
		{
			WorldTransformSystem::Update(*entity.GetScene());
			return entity.GetComponent<WorldTransformComponent>().GetMatrix();
		}

		Scene m_Scene{ "Hierarchy" };
	};
}

TEST_F(HierarchyTests, ChildMovesTurnsAndScalesWithItsParent)
{
	Entity parent = Make("Parent", { 10.0f, 0.0f });
	Entity child = Make("Child", { 2.0f, 0.0f });
	ASSERT_TRUE(child.SetParent(parent, false));

	ExpectNear(m_Scene.GetWorldPosition(child), { 12.0f, 0.0f, 0.0f });

	parent.GetComponent<TransformComponent>().SetRotationZDegrees(90.0f);
	ExpectNear(m_Scene.GetWorldPosition(child), { 10.0f, 2.0f, 0.0f });
	EXPECT_NEAR(m_Scene.GetWorldRotationZ(child), glm::half_pi<float>(), 1e-5f);

	parent.GetComponent<TransformComponent>().SetScale(3.0f);
	ExpectNear(m_Scene.GetWorldPosition(child), { 10.0f, 6.0f, 0.0f });
	ExpectNear(PassResult(child), m_Scene.ComputeWorldTransform(child));

	// The child's own numbers never changed.
	EXPECT_EQ(child.GetComponent<TransformComponent>().Position, glm::vec3(2.0f, 0.0f, 0.0f));
}

TEST_F(HierarchyTests, ObjectWithoutParentGivesExactlyItsOwnTransform)
{
	Entity entity = Make("Root", { 1.1f, -2.3f }, 33.0f, { 1.7f, 0.3f });
	entity.GetComponent<TransformComponent>().Position.z = 4.2f;
	const TransformComponent transform = entity.GetComponent<TransformComponent>();

	EXPECT_EQ(m_Scene.GetWorldPosition(entity), transform.Position);
	EXPECT_EQ(m_Scene.GetWorldRotationZ(entity), transform.GetRotationZ());
	EXPECT_EQ(m_Scene.ComputeWorldTransform(entity), transform.GetTransform());
	EXPECT_EQ(PassResult(entity), transform.GetTransform());
	EXPECT_FALSE(entity.HasComponent<HierarchyComponent>());
	EXPECT_FALSE(entity.GetParent());
	EXPECT_TRUE(entity.GetChildren().empty());
}

TEST_F(HierarchyTests, ReparentingKeepsTheObjectInPlace)
{
	Entity left = Make("Left", { -5.0f, 1.0f }, 30.0f, { 2.0f, 2.0f });
	Entity right = Make("Right", { 7.0f, -3.0f }, -100.0f, { 0.5f, 0.5f });
	Entity child = Make("Child", { 1.0f, 2.0f }, 20.0f, { -1.5f, 3.0f }); // Flipped sideways.
	child.GetComponent<TransformComponent>().Position.z = 5.0f;
	const TransformComponent original = child.GetComponent<TransformComponent>();
	const glm::mat4 world = m_Scene.ComputeWorldTransform(child);

	ASSERT_TRUE(child.SetParent(left));
	ExpectNear(m_Scene.ComputeWorldTransform(child), world);
	EXPECT_EQ(child.GetParent(), left);

	ASSERT_TRUE(child.SetParent(right));
	ExpectNear(m_Scene.ComputeWorldTransform(child), world);
	EXPECT_TRUE(left.GetChildren().empty());
	EXPECT_EQ(right.GetChildren(), std::vector<Entity>{ child });

	ASSERT_TRUE(child.SetParent({}));
	EXPECT_FALSE(child.HasComponent<HierarchyComponent>());
	ExpectNear(m_Scene.ComputeWorldTransform(child), world);
	// Back to the numbers it started with, flip included.
	ExpectNear(child.GetComponent<TransformComponent>().Scale, original.Scale);
	EXPECT_NEAR(child.GetComponent<TransformComponent>().GetRotationZ(), original.GetRotationZ(), 1e-4f);
}

TEST_F(HierarchyTests, ReparentingUnderAnUnmovedParentChangesNoNumbers)
{
	Entity folder = Make("Folder");
	Entity child = Make("Child", { 0.1f, 0.2f }, 12.3f, { 1.1f, 0.7f });
	const TransformComponent before = child.GetComponent<TransformComponent>();

	child.SetParent(folder);
	EXPECT_EQ(child.GetComponent<TransformComponent>(), before);
	child.SetParent({});
	EXPECT_EQ(child.GetComponent<TransformComponent>(), before);
}

TEST_F(HierarchyTests, ReparentingUnderAMirroredParentKeepsTheObjectInPlace)
{
	Entity mirror = Make("Mirror", { 3.0f, 0.0f }, 40.0f, { -2.0f, 2.0f });
	Entity child = Make("Child", { 1.0f, 1.0f }, 25.0f);
	const glm::mat4 world = m_Scene.ComputeWorldTransform(child);

	child.SetParent(mirror);
	ExpectNear(m_Scene.ComputeWorldTransform(child), world);
}

TEST_F(HierarchyTests, TurnedChildOfAStretchedParentSlants)
{
	Entity parent = Make("Parent", { 0.0f, 0.0f }, 0.0f, { 4.0f, 1.0f });
	Entity child = Make("Child", { 0.0f, 0.0f }, 45.0f);
	child.SetParent(parent, false);

	// A corner at (1, 0) turns to (.707, .707), and only then stretches to (2.83, .707).
	const float half = glm::root_two<float>() * 0.5f;
	ExpectNear(glm::vec3(m_Scene.ComputeWorldTransform(child) * glm::vec4(1.0f, 0.0f, 0.0f, 1.0f)), { 4.0f * half, half, 0.0f });
	ExpectNear(PassResult(child), m_Scene.ComputeWorldTransform(child));
}

TEST_F(HierarchyTests, RefusesToPutAnObjectInsideItself)
{
	Entity a = Make("A");
	Entity b = Make("B");
	Entity c = Make("C");
	ASSERT_TRUE(b.SetParent(a));
	ASSERT_TRUE(c.SetParent(b));

	EXPECT_FALSE(a.SetParent(a));
	EXPECT_FALSE(a.SetParent(b));
	EXPECT_FALSE(a.SetParent(c));
	EXPECT_FALSE(a.GetParent());
	EXPECT_EQ(c.GetParent(), b);
	EXPECT_EQ(b.GetParent(), a);
}

TEST_F(HierarchyTests, RefusesParentsFromAnotherScene)
{
	Scene other("Other");
	Entity stranger = other.CreateEntity("Stranger");
	Entity child = Make("Child");
	EXPECT_FALSE(child.SetParent(stranger));
	EXPECT_FALSE(child.GetParent());
}

TEST_F(HierarchyTests, LevelsFollowReparenting)
{
	Entity a = Make("A"), b = Make("B"), c = Make("C"), d = Make("D");
	d.SetParent(c);
	c.SetParent(b);
	EXPECT_EQ(LevelOf(c), 1u);
	EXPECT_EQ(LevelOf(d), 2u);

	b.SetParent(a);
	EXPECT_EQ(LevelOf(b), 1u);
	EXPECT_EQ(LevelOf(d), 3u);

	c.SetParent({});
	m_Scene.SortParentsFirst();
	EXPECT_EQ(LevelOf(d), 1u);
}

TEST_F(HierarchyTests, DestroyingAParentDestroysEverythingBelowIt)
{
	Entity root = Make("Root"), middle = Make("Middle"), leaf = Make("Leaf"), bystander = Make("Bystander");
	middle.SetParent(root);
	leaf.SetParent(middle);
	bystander.SetParent(root);
	bystander.SetParent({});

	m_Scene.DestroyEntity(middle);
	EXPECT_TRUE(root.IsValid());
	EXPECT_FALSE(middle.IsValid());
	EXPECT_FALSE(leaf.IsValid());
	EXPECT_TRUE(root.GetChildren().empty());

	m_Scene.DestroyEntity(root);
	EXPECT_EQ(m_Scene.GetEntityCount(), 1u);
	EXPECT_TRUE(bystander.IsValid());
}

TEST_F(HierarchyTests, ChildrenSurviveAParentDestroyedBehindTheScenesBack)
{
	Entity parent = Make("Parent", { 5.0f, 0.0f });
	Entity child = Make("Child", { 1.0f, 0.0f });
	child.SetParent(parent, false);

	m_Scene.GetRegistry().destroy(static_cast<entt::entity>(parent));
	ASSERT_TRUE(child.IsValid());
	EXPECT_FALSE(child.GetParent());
	ExpectNear(m_Scene.GetWorldPosition(child), { 1.0f, 0.0f, 0.0f });
	ExpectNear(PassResult(child), m_Scene.ComputeWorldTransform(child));
}

TEST_F(HierarchyTests, DuplicatingAParentCopiesItsChildren)
{
	Entity outside = Make("Outside", { 100.0f, 0.0f });
	Entity parent = Make("Parent", { 10.0f, 0.0f }), child = Make("Child", { 1.0f, 0.0f }), grandchild = Make("Grandchild", { 0.5f, 0.0f });
	parent.SetParent(outside, false);
	child.SetParent(parent, false);
	grandchild.SetParent(child, false);

	Entity copy = m_Scene.DuplicateEntity(parent);
	EXPECT_EQ(copy.Name(), "Parent (Copy)");
	EXPECT_EQ(copy.GetParent(), outside);
	ASSERT_EQ(copy.GetChildren().size(), 1u);

	Entity childCopy = copy.GetChildren()[0];
	EXPECT_NE(childCopy, child);
	EXPECT_EQ(childCopy.Name(), "Child");
	ASSERT_EQ(childCopy.GetChildren().size(), 1u);
	ExpectNear(m_Scene.GetWorldPosition(childCopy.GetChildren()[0]), { 111.5f, 0.0f, 0.0f });
	EXPECT_EQ(parent.GetChildren(), std::vector<Entity>{ child });
}

TEST_F(HierarchyTests, FindByIDKeepsUpWithCreatingAndDestroying)
{
	Entity a = Make("A"), b = Make("B");
	const uint64_t idA = a.GetUUID(), idB = b.GetUUID();
	EXPECT_EQ(m_Scene.FindEntityByUUID(idA), a);
	EXPECT_EQ(m_Scene.FindEntityByUUID(idB), b);

	m_Scene.DestroyEntity(a);
	EXPECT_FALSE(m_Scene.FindEntityByUUID(idA));
	EXPECT_EQ(m_Scene.FindEntityByUUID(idB), b);

	m_Scene.GetRegistry().clear();
	EXPECT_FALSE(m_Scene.FindEntityByUUID(idB));
}

TEST_F(HierarchyTests, SaveAndLoadKeepsParentsAndOrder)
{
	Entity parent = Make("Parent", { 10.0f, 2.0f }, 30.0f, { 2.0f, 2.0f });
	Entity child = Make("Child", { 1.0f, 0.0f }, 15.0f);
	Entity grandchild = Make("Grandchild", { 0.0f, 1.0f });
	child.SetParent(parent, false);
	grandchild.SetParent(child, false);
	const glm::mat4 world = m_Scene.ComputeWorldTransform(grandchild);

	const std::string saved = SceneSerializer(&m_Scene).SerializeToString();
	Scene loaded("Loaded");
	ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(saved));

	Entity again = loaded.FindEntityByUUID(grandchild.GetUUID());
	ASSERT_TRUE(again);
	EXPECT_EQ(again.GetParent().Name(), "Child");
	EXPECT_EQ(again.GetParent().GetParent().Name(), "Parent");
	EXPECT_EQ(loaded.ComputeWorldTransform(again), world);

	// Saving what was loaded gives the same entities in the same order.
	EXPECT_EQ(nlohmann::json::parse(SceneSerializer(&loaded).SerializeToString())["entities"], nlohmann::json::parse(saved)["entities"]);

	// The loaded scene keeps listening for changes, and the old scene is left alone.
	loaded.DestroyEntity(loaded.FindEntityByUUID(parent.GetUUID()));
	EXPECT_EQ(loaded.GetEntityCount(), 0u);
	EXPECT_FALSE(loaded.FindEntityByUUID(child.GetUUID()));
	EXPECT_EQ(m_Scene.GetEntityCount(), 3u);
}

TEST_F(HierarchyTests, CopyingASceneKeepsParentsAndOrder)
{
	auto scene = std::make_shared<Scene>("Edit");
	Entity parent = scene->CreateEntity("Parent");
	parent.GetComponent<TransformComponent>().SetPosition(3.0f, 4.0f);
	Entity child = scene->CreateEntity("Child");
	child.SetParent(parent, false);

	auto copy = Scene::Copy(scene);
	Entity childCopy = copy->FindEntityByUUID(child.GetUUID());
	ASSERT_TRUE(childCopy);
	EXPECT_EQ(childCopy.GetScene(), copy.get());
	EXPECT_EQ(childCopy.GetParent().GetScene(), copy.get());
	ExpectNear(copy->GetWorldPosition(childCopy), { 3.0f, 4.0f, 0.0f });

	const std::vector<Entity> before = scene->GetAllEntities(), after = copy->GetAllEntities();
	ASSERT_EQ(before.size(), after.size());
	for (size_t i = 0; i < before.size(); ++i)
		EXPECT_EQ(before[i].GetUUID(), after[i].GetUUID());
}

TEST_F(HierarchyTests, OldFilesKeepChildrenWhereTheyWere)
{
	// Before 2.0.0 a parent moved nothing, so every transform was a place in the world.
	const char* old = R"({
		"scene": { "name": "Old", "version": "1.0.0" },
		"entities": [
			{ "uuid": 3, "tag": "Grandchild", "transform": { "position": [6, 7], "rotation": 0.5, "scale": [1, 1] }, "hierarchy": { "parentUUID": 2 } },
			{ "uuid": 1, "tag": "Parent", "transform": { "position": [10, 20], "rotation": 0.7, "scale": [2, 2] } },
			{ "uuid": 2, "tag": "Child", "transform": { "position": [-3, 4], "rotation": -0.2, "scale": [3, 3] }, "hierarchy": { "parentUUID": 1 } }
		]
	})";

	ASSERT_TRUE(SceneSerializer(&m_Scene).DeserializeFromString(old));
	ExpectNear(m_Scene.GetWorldPosition(m_Scene.FindEntityByUUID(1)), { 10.0f, 20.0f, 0.0f });
	ExpectNear(m_Scene.GetWorldPosition(m_Scene.FindEntityByUUID(2)), { -3.0f, 4.0f, 0.0f });
	ExpectNear(m_Scene.GetWorldPosition(m_Scene.FindEntityByUUID(3)), { 6.0f, 7.0f, 0.0f });
	EXPECT_NEAR(m_Scene.GetWorldRotationZ(m_Scene.FindEntityByUUID(3)), 0.5f, 1e-4f);

	// Saved again it is a new file, and loading that must not convert a second time.
	const std::string saved = SceneSerializer(&m_Scene).SerializeToString();
	Scene again("Again");
	ASSERT_TRUE(SceneSerializer(&again).DeserializeFromString(saved));
	ExpectNear(again.GetWorldPosition(again.FindEntityByUUID(3)), { 6.0f, 7.0f, 0.0f });
}

TEST_F(HierarchyTests, OldPrefabsKeepTheirShape)
{
	const char* old = R"({
		"prefab": { "name": "Old", "version": "1.0.0", "root": 1 },
		"entities": [
			{ "uuid": 1, "tag": "Root", "transform": { "position": [10, 20], "rotation": 0, "scale": [2, 2] } },
			{ "uuid": 2, "tag": "Child", "transform": { "position": [14, 20], "rotation": 0, "scale": [1, 1] }, "hierarchy": { "parentUUID": 1 } }
		]
	})";

	Entity root = PrefabSerializer(&m_Scene).DeserializeFromString(old);
	ASSERT_TRUE(root);
	ASSERT_EQ(root.GetChildren().size(), 1u);
	ExpectNear(m_Scene.GetWorldPosition(root.GetChildren()[0]), { 14.0f, 20.0f, 0.0f });
	ExpectNear(root.GetChildren()[0].GetComponent<TransformComponent>().Position, { 2.0f, 0.0f, 0.0f });
}

TEST_F(HierarchyTests, CirclesInADamagedFileAreCut)
{
	const char* damaged = R"({
		"scene": { "name": "Damaged", "version": "2.0.0" },
		"entities": [
			{ "uuid": 1, "tag": "A", "hierarchy": { "parentUUID": 2 } },
			{ "uuid": 2, "tag": "B", "hierarchy": { "parentUUID": 3 } },
			{ "uuid": 3, "tag": "C", "hierarchy": { "parentUUID": 1 } },
			{ "uuid": 4, "tag": "Self", "hierarchy": { "parentUUID": 4 } },
			{ "uuid": 5, "tag": "Lost", "hierarchy": { "parentUUID": 999 } }
		]
	})";

	ASSERT_TRUE(SceneSerializer(&m_Scene).DeserializeFromString(damaged));
	WorldTransformSystem::Update(m_Scene);

	int roots = 0;
	for (uint64_t id = 1; id <= 3; ++id)
		roots += !m_Scene.FindEntityByUUID(id).GetParent();
	EXPECT_EQ(roots, 1);
	EXPECT_FALSE(m_Scene.FindEntityByUUID(4).GetParent());
	EXPECT_FALSE(m_Scene.FindEntityByUUID(5).GetParent());

	// A parent that turns up later is picked up.
	Entity late = m_Scene.CreateEntityWithUUID(999, "Late");
	EXPECT_EQ(m_Scene.FindEntityByUUID(5).GetParent(), late);
}

TEST_F(HierarchyTests, PassAgreesWithExactAnswerAfterRandomChanges)
{
	std::mt19937 random(12345);
	auto number = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };

	std::vector<Entity> entities;
	for (int step = 0; step < 3000; ++step)
	{
		const int action = entities.size() < 20 ? 0 : std::uniform_int_distribution<int>(0, 9)(random);
		auto any = [&]() { return entities[std::uniform_int_distribution<size_t>(0, entities.size() - 1)(random)]; };
		if (action <= 2)
			entities.push_back(Make("E", { number(-2, 2), number(-2, 2) }, number(-180, 180), { number(0.8f, 1.2f), number(0.8f, 1.2f) }));
		else if (action <= 7)
			any().SetParent(any(), action <= 5);
		else if (action == 8)
			any().SetParent({});
		else if (step % 4 == 0)
			m_Scene.DestroyEntity(any());
		entities.erase(std::remove_if(entities.begin(), entities.end(), [](const Entity& e) { return !e.IsValid(); }), entities.end());

		if (step % 100 != 0)
			continue;

		WorldTransformSystem::Update(m_Scene);
		uint32_t previousLevel = 0;
		for (auto [entity, hierarchy] : m_Scene.GetRegistry().view<HierarchyComponent>().each())
		{
			ASSERT_GE(hierarchy.Level, previousLevel) << "A child came before its parent";
			previousLevel = hierarchy.Level;
		}
		for (Entity entity : entities)
		{
			const glm::mat4 exact = m_Scene.ComputeWorldTransform(entity);
			const glm::mat4 pass = entity.GetComponent<WorldTransformComponent>().GetMatrix();
			for (int column = 0; column < 4; ++column)
				for (int row = 0; row < 4; ++row)
					ASSERT_NEAR(pass[column][row], exact[column][row], 1e-3f * (1.0f + std::abs(exact[column][row])));
		}
	}
	EXPECT_EQ(m_Scene.GetEntityCount(), entities.size());
}

TEST_F(HierarchyTests, LinkingOnlyWhatIsNewGivesTheSameAsLinkingAll)
{
	std::mt19937 random(777);
	const auto pick = [&](size_t count) { return std::uniform_int_distribution<size_t>(0, count - 1)(random); };
	std::vector<Entity> entities;
	for (int step = 0; step < 2000; ++step)
	{
		const size_t action = entities.size() < 10 ? 0 : pick(10);
		if (action <= 2)
			entities.push_back(Make("E", { 1.0f, 0.0f }));
		else if (action <= 4)
			entities[pick(entities.size())].SetParent(entities[pick(entities.size())], false);
		else if (action <= 6 && entities.size() < 400)
			m_Scene.DuplicateEntity(entities[pick(entities.size())]);
		else if (action == 7)
			m_Scene.DestroyEntity(entities[pick(entities.size())]);
		else
		{
			// By hand, like files do it. A parent can be missing at first, or have come before.
			Entity child = Make("Child", { 1.0f, 0.0f });
			Entity grandchild = Make("Grandchild", { 1.0f, 0.0f });
			grandchild.AddComponent<HierarchyComponent>(child.GetUUID());
			if (action == 8)
				m_Scene.GetParent(grandchild);
			child.AddComponent<HierarchyComponent>(pick(4) ? entities[pick(entities.size())].GetUUID() : 1000000 + pick(1000));
		}
		entities.clear();
		for (const entt::entity entity : m_Scene.GetRegistry().view<TransformComponent>())
			entities.emplace_back(entity, &m_Scene);

		if (step % 10 != 0)
			continue;
		// A copy has nothing but the IDs, and looks all of them up.
		const auto copy = Scene::Copy(std::shared_ptr<Scene>(&m_Scene, [](Scene*) {}));
		for (Entity entity : entities)
		{
			Entity other = copy->FindEntityByUUID(entity.GetUUID());
			const auto namesOf = [](std::vector<Entity> list) {
				std::set<uint64_t> ids;
				for (Entity& one : list)
					ids.insert(one.GetUUID());
				return ids;
			};
			Entity parent = m_Scene.GetParent(entity), otherParent = copy->GetParent(other);
			ASSERT_EQ(bool(parent), bool(otherParent));
			if (parent)
				ASSERT_EQ(parent.GetUUID(), otherParent.GetUUID());
			ASSERT_EQ(namesOf(m_Scene.GetChildren(entity)), namesOf(copy->GetChildren(other)));
			if (const auto* link = entity.TryGetComponent<HierarchyComponent>())
				ASSERT_EQ(link->Level, other.GetComponent<HierarchyComponent>().Level);
		}
	}
}

TEST_F(HierarchyTests, VelocityIsInWorldUnits)
{
	Entity parent = Make("Parent", { 5.0f, 5.0f }, 90.0f, { 2.0f, 2.0f });
	Entity child = Make("Child", { 1.0f, 0.0f });
	child.SetParent(parent, false);
	child.AddComponent<VelocityComponent>().Velocity = { 3.0f, 0.0f };
	const glm::vec3 start = m_Scene.GetWorldPosition(child);

	VelocityIntegrationSystem system;
	system.OnAttach(&m_Scene);
	system.OnUpdate(0.5f);
	ExpectNear(m_Scene.GetWorldPosition(child), start + glm::vec3(1.5f, 0.0f, 0.0f));
}

TEST_F(HierarchyTests, PhysicsBodiesOfChildrenLiveInTheWorld)
{
	// Both fall freely, side by side, under a parent that is turned, bigger and also falling.
	Entity parent = Make("Parent", { 5.0f, 5.0f }, 90.0f, { 2.0f, 2.0f });
	Entity child = Make("Child", { 1.0f, 1.0f }, 30.0f);
	Entity alone = Make("Alone", { 20.0f, 5.0f });
	child.SetParent(parent, false);
	for (Entity entity : { parent, child, alone })
	{
		entity.AddComponent<RigidbodyComponent>(BodyType::Dynamic);
		entity.AddComponent<ColliderComponent>(ColliderComponent::Circle(0.1f));
	}
	const glm::vec3 start = m_Scene.GetWorldPosition(child);
	const float angle = m_Scene.GetWorldRotationZ(child);
	child.GetComponent<TransformComponent>().Position.z = 1.0f;

	PhysicsSystem physics(glm::vec2(0.0f, -10.0f));
	physics.OnAttach(&m_Scene);
	for (int i = 0; i < 30; ++i)
		physics.OnUpdate(1.0f / 60.0f);

	const float fallen = m_Scene.GetWorldPosition(alone).y - 5.0f;
	ASSERT_LT(fallen, -0.5f);
	ExpectNear(m_Scene.GetWorldPosition(child), { start.x, start.y + fallen, 1.0f }, 1e-3f);
	EXPECT_NEAR(m_Scene.GetWorldRotationZ(child), angle, 1e-3f);
	ExpectNear(m_Scene.GetWorldPosition(parent), { 5.0f, 5.0f + fallen, 0.0f }, 1e-3f);
	physics.OnDetach();
}

TEST_F(HierarchyTests, KinematicChildFollowsItsMovingParent)
{
	Entity parent = Make("Parent");
	Entity child = Make("Child", { 2.0f, 0.0f });
	child.SetParent(parent, false);
	child.AddComponent<RigidbodyComponent>(BodyType::Kinematic);
	child.AddComponent<ColliderComponent>(ColliderComponent::Circle(0.1f));

	PhysicsSystem physics(glm::vec2(0.0f));
	physics.OnAttach(&m_Scene);
	physics.OnUpdate(1.0f / 60.0f);
	parent.GetComponent<TransformComponent>().SetPosition(0.0f, 1.0f);
	physics.OnUpdate(1.0f / 60.0f);
	EXPECT_NEAR(physics.GetCenterOfMass(child).x, 2.0f, 1e-4f);
	EXPECT_NEAR(physics.GetCenterOfMass(child).y, 1.0f, 1e-4f);
	EXPECT_NEAR(physics.GetLinearVelocity(child).y, 60.0f, 0.01f) << "It travels there, so it pushes what is in its way.";
	physics.OnDetach();
}
