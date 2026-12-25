#include "PhysicsFixture.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/ECS/SceneSerializer.h"
#include "Pillar/Renderer/Mesh.h"

#include <gtest/gtest.h>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <atomic>
#include <chrono>
#include <thread>

using namespace Pillar;

namespace {

	// Shapes made of boxes, as a modeller would build them
	struct Maker
	{
		std::vector<MeshVertex> Vertices;
		std::vector<uint32_t> Indices;

		Maker& Box(const glm::vec3& middle, const glm::vec3& size)
		{
			const MeshData cube = MeshData::CreateCube();
			return Add(cube, glm::translate(glm::mat4(1.0f), middle) * glm::scale(glm::mat4(1.0f), size));
		}
		Maker& Add(const MeshData& mesh, const glm::mat4& place)
		{
			const auto first = static_cast<uint32_t>(Vertices.size());
			for (uint32_t i = 0; i < mesh.PositionStream.size(); ++i)
			{
				MeshVertex vertex = mesh.Unpack(i);
				vertex.Position = place * glm::vec4(vertex.Position, 1.0f);
				Vertices.push_back(vertex);
			}
			for (const uint32_t index : mesh.Indices)
				Indices.push_back(first + index);
			return *this;
		}
		MeshData Pack() const { return MeshData::Pack(Vertices, Indices); }
		AssetID Register() const { return AssetRegistry::Get().Add(Pack()); }
	};

	// A gate: two posts and a beam, 4 m wide and 3 m high, with an opening of 2 x 2 m. It stands on 0.
	Maker Gate() { return Maker().Box({ -1.5f, 1.5f, 0.0f }, { 1.0f, 3.0f, 0.5f }).Box({ 1.5f, 1.5f, 0.0f }, { 1.0f, 3.0f, 0.5f }).Box({ 0.0f, 2.5f, 0.0f }, { 2.0f, 1.0f, 0.5f }); }
	// 2 m long, 1 m wide and 1 m high, with four legs. It stands on 0.
	Maker Table()
	{
		Maker table;
		table.Box({ 0.0f, 0.95f, 0.0f }, { 2.0f, 0.1f, 1.0f });
		for (const float x : { -0.9f, 0.9f })
			for (const float z : { -0.4f, 0.4f })
				table.Box({ x, 0.45f, z }, { 0.1f, 0.9f, 0.1f });
		return table;
	}

	struct Shapes : PhysicsWorld
	{
		Entity MakeMesh(AssetID mesh, const glm::vec3& place, BodyType type = BodyType::Static, Collider3DType kind = Collider3DType::Mesh)
		{
			Collider3DComponent collider = Collider3DComponent::Mesh();
			collider.Type = kind;
			Entity entity = Make(collider, place, type);
			entity.AddComponent<MeshRendererComponent>(mesh);
			return entity;
		}
		Entity MakePart(Entity parent, const Collider3DComponent& collider, const glm::vec3& place)
		{
			Entity part = Level->CreateEntity("Part");
			part.GetComponent<TransformComponent>().Position = place;
			part.AddComponent<Collider3DComponent>(collider);
			part.SetParent(parent, false);
			return part;
		}
		Entity MakeBody(const glm::vec3& place, BodyType type = BodyType::Dynamic)
		{
			Entity body = Level->CreateEntity("Body");
			body.GetComponent<TransformComponent>().Position = place;
			body.AddComponent<Rigidbody3DComponent>(type);
			return body;
		}
	};

}

TEST(SolidShapeTests, ExactMeshesKeepTheirOpenings)
{
	Shapes world;
	Entity gate = world.MakeMesh(Gate().Register(), glm::vec3(0.0f));

	EXPECT_FALSE(world.Physics.Raycast({ 0.0f, 1.0f, 5.0f }, { 0.0f, 1.0f, -5.0f })) << "through the opening";
	const RaycastHit post = world.Physics.Raycast({ 1.5f, 1.0f, 5.0f }, { 1.5f, 1.0f, -5.0f });
	ASSERT_TRUE(post);
	EXPECT_EQ(post.Entity, static_cast<entt::entity>(gate));
	EXPECT_NEAR(post.Point.z, 0.25f, 0.001f);
	EXPECT_NEAR(post.Normal.z, 1.0f, 0.001f);

	// A ball flies through, and another one lands on top.
	Entity through = world.Make(Collider3DComponent::Sphere(0.3f), { 0.0f, 1.5f, 4.0f }), top = world.Make(Collider3DComponent::Sphere(0.3f), { 0.0f, 4.0f, 0.0f });
	world.Physics.SetLinearVelocity(through, { 0.0f, 0.0f, -20.0f });
	world.Play(0.5f);
	EXPECT_LT(world.Place(through).z, -4.0f);
	world.Play(1.0f);
	EXPECT_NEAR(world.Place(top).y, 3.3f, 0.02f);
}

TEST(SolidShapeTests, ShrinkWrapClosesOpenings)
{
	Shapes world;
	world.MakeMesh(Gate().Register(), glm::vec3(0.0f), BodyType::Static, Collider3DType::Hull);
	const RaycastHit hit = world.Physics.Raycast({ 0.0f, 1.0f, 5.0f }, { 0.0f, 1.0f, -5.0f });
	ASSERT_TRUE(hit);
	EXPECT_NEAR(hit.Point.z, 0.25f, 0.005f);
}

TEST(SolidShapeTests, WhatFallsGetsAShrinkWrap)
{
	Shapes world;
	world.MakeFloor();
	Entity table = world.MakeMesh(Table().Register(), { 0.0f, 0.5f, 0.0f }, BodyType::Dynamic);
	world.Play(2.0f);
	EXPECT_NEAR(world.Place(table).y, 0.0f, 0.02f) << "stands on its legs";
	EXPECT_NEAR(world.Physics.GetMass(table), 1868.0f, 10.0f) << "as if it was filled";
	EXPECT_FALSE(world.Physics.IsAwake(table));
	EXPECT_TRUE(world.Physics.Raycast({ -5.0f, 0.4f, 0.0f }, { 5.0f, 0.4f, 0.0f })) << "nothing gets under it";
}

TEST(SolidShapeTests, MeshesGrowAndMirrorWithTheirObject)
{
	Shapes world;
	// A step: high on the right, low on the left
	const AssetID step = Maker().Box({ 0.5f, 1.0f, 0.0f }, { 1.0f, 2.0f, 1.0f }).Box({ -0.5f, 0.5f, 0.0f }, { 1.0f, 1.0f, 1.0f }).Register();
	Entity usual = world.MakeMesh(step, glm::vec3(0.0f)), mirrored = world.MakeMesh(step, { 10.0f, 0.0f, 0.0f }), large = world.MakeMesh(step, { 20.0f, 0.0f, 0.0f });
	mirrored.GetComponent<TransformComponent>().Scale = { -1.0f, 1.0f, 1.0f };
	large.GetComponent<TransformComponent>().Scale = { 2.0f, 3.0f, 1.0f };
	(void)usual;
	const auto height = [&](float x) { return world.Physics.Raycast({ x, 20.0f, 0.0f }, { x, -1.0f, 0.0f }).Point.y; };
	EXPECT_NEAR(height(0.5f), 2.0f, 0.001f);
	EXPECT_NEAR(height(-0.5f), 1.0f, 0.001f);
	EXPECT_NEAR(height(10.5f), 1.0f, 0.001f);
	EXPECT_NEAR(height(9.5f), 2.0f, 0.001f);
	EXPECT_NEAR(height(21.5f), 6.0f, 0.001f);
	EXPECT_NEAR(height(18.5f), 3.0f, 0.001f);
}

// A lift that is a mesh with a wall around it. It carries what is inside.
TEST(SolidShapeTests, MovingMeshesStayExact)
{
	Shapes world;
	const AssetID tray = Maker().Box({ 0.0f, 0.1f, 0.0f }, { 4.0f, 0.2f, 4.0f }).Box({ -1.9f, 0.6f, 0.0f }, { 0.2f, 0.8f, 4.0f }).Box({ 1.9f, 0.6f, 0.0f }, { 0.2f, 0.8f, 4.0f }).Register();
	Entity lift = world.MakeMesh(tray, glm::vec3(0.0f), BodyType::Kinematic), crate = world.MakeCrate({ 0.0f, 0.71f, 0.0f }, 10.0f);
	for (int i = 1; i <= 120; ++i)
	{
		world.Transform(lift).Position.y = i / 60.0f;
		world.Physics.OnUpdate(PhysicsWorld::Frame);
	}
	world.Play(0.5f);
	EXPECT_NEAR(world.Place(crate).y, 2.7f, 0.03f);
}

TEST(SolidShapeTests, ThinSheetsHold)
{
	Shapes world;
	Entity floor = world.MakeMesh(BuiltinAssets::Plane, glm::vec3(0.0f));
	floor.GetComponent<TransformComponent>().Scale = { 20.0f, 1.0f, 20.0f };
	Entity crate = world.MakeCrate({ 0.0f, 3.0f, 0.0f }), sheet = world.MakeMesh(BuiltinAssets::Plane, { 4.0f, 2.0f, 0.0f }, BodyType::Dynamic);
	world.Play(3.0f);
	EXPECT_NEAR(world.Place(crate).y, 0.5f, 0.021f);
	EXPECT_NEAR(world.Place(sheet).y, 0.005f, 0.01f) << "a falling sheet is a centimetre thick";
	EXPECT_GT(world.Physics.GetMass(sheet), 5.0f);
}

// Nothing may stumble over the seams between flat triangles.
TEST(SolidShapeTests, SlidesOverSeamsBetweenTriangles)
{
	Shapes world;
	std::vector<MeshVertex> vertices;
	std::vector<uint32_t> indices;
	constexpr uint32_t across = 81;
	for (uint32_t z = 0; z < across; ++z)
		for (uint32_t x = 0; x < across; ++x)
			vertices.push_back({ { x * 0.25f - 10.0f, 0.0f, z * 0.25f - 10.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f } });
	for (uint32_t z = 0; z + 1 < across; ++z)
		for (uint32_t x = 0; x + 1 < across; ++x)
		{
			const uint32_t corner = z * across + x;
			for (const uint32_t offset : { 0u, across, 1u, 1u, across, across + 1u })
				indices.push_back(corner + offset);
		}
	world.MakeMesh(AssetRegistry::Get().Add(MeshData::Pack(vertices, indices)), glm::vec3(0.0f));
	Collider3DComponent ice = Collider3DComponent::Box(glm::vec3(0.3f));
	ice.Friction = 0.0f;
	Entity box = world.Make(ice, { -8.0f, 0.3f, 0.13f });
	box.GetComponent<Rigidbody3DComponent>().LinearDamping = 0.0f;
	world.Physics.SetLinearVelocity(box, { 5.0f, 0.0f, 0.0f });
	float highest = 0.0f;
	for (int i = 0; i < 180; ++i)
	{
		world.Physics.OnUpdate(PhysicsWorld::Frame);
		highest = std::max(highest, world.Place(box).y);
	}
	EXPECT_NEAR(world.Physics.GetLinearVelocity(box).x, 5.0f, 0.05f);
	EXPECT_LT(highest, 0.31f);
}

TEST(SolidShapeTests, FollowsTheMeshThatIsShown)
{
	Shapes world;
	Entity thing = world.MakeMesh(BuiltinAssets::Cube, glm::vec3(0.0f));
	const auto height = [&] { return world.Physics.Raycast({ 0.0f, 20.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }).Point.y; };
	EXPECT_NEAR(height(), 0.5f, 0.001f);
	thing.GetComponent<MeshRendererComponent>().MeshID = Gate().Register();
	world.Play(0.1f);
	EXPECT_NEAR(height(), 3.0f, 0.001f);
	thing.GetComponent<Collider3DComponent>().MeshID = BuiltinAssets::Cube; // One of its own, whatever it shows
	world.Play(0.1f);
	EXPECT_NEAR(height(), 0.5f, 0.001f);
}

TEST(SolidShapeTests, AMissingMeshIsABox)
{
	Shapes world;
	Entity thing = world.MakeMesh({}, glm::vec3(0.0f));
	EXPECT_NEAR(world.Physics.Raycast({ 0.0f, 20.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }).Point.y, 0.5f, 0.001f);
	(void)thing;
}

// ----------------------------------------------------------------------
// Several colliders in one body

TEST(SolidShapeTests, PartsBelowABodyFallTogether)
{
	Shapes world;
	world.MakeFloor();
	Entity table = world.MakeBody({ 0.0f, 0.3f, 0.0f });
	Entity plate = world.MakePart(table, Collider3DComponent::Box({ 1.0f, 0.05f, 0.5f }), { 0.0f, 0.95f, 0.0f });
	Entity leg;
	for (const float x : { -0.9f, 0.9f })
		for (const float z : { -0.4f, 0.4f })
			leg = world.MakePart(table, Collider3DComponent::Box({ 0.05f, 0.45f, 0.05f }), { x, 0.45f, z });
	world.Play(2.0f);
	EXPECT_NEAR(world.Place(table).y, 0.0f, 0.02f);
	EXPECT_NEAR(world.Physics.GetMass(table), 200.0f + 4 * 9.0f, 1.0f) << "the sum of its parts";
	EXPECT_NEAR(world.Physics.GetCenterOfMass(table).y - world.Place(table).y, (200.0f * 0.95f + 36.0f * 0.45f) / 236.0f, 0.01f);
	EXPECT_EQ(world.Physics.GetStats().Bodies, 2u);

	// A ball rolls through below it, which a shrink-wrap would stop.
	Entity ball = world.Make(Collider3DComponent::Sphere(0.2f), { 0.0f, 0.2f, 3.0f });
	world.Physics.SetLinearVelocity(ball, { 0.0f, 0.0f, -6.0f });
	world.Play(1.2f);
	EXPECT_LT(world.Place(ball).z, -2.0f);

	const RaycastHit hit = world.Physics.Raycast({ 0.0f, 3.0f, 0.0f }, { 0.0f, 0.5f, 0.0f });
	EXPECT_EQ(hit.Entity, static_cast<entt::entity>(table));
	EXPECT_EQ(hit.Part, static_cast<entt::entity>(plate));
	EXPECT_EQ(world.Physics.Raycast({ 0.9f, 0.4f, 3.0f }, { 0.9f, 0.4f, 0.0f }).Part, static_cast<entt::entity>(leg));
}

TEST(SolidShapeTests, PartsCanChangeMoveComeAndGo)
{
	Shapes world;
	Entity body = world.MakeBody(glm::vec3(0.0f), BodyType::Static);
	Entity part = world.MakePart(body, Collider3DComponent::Box(glm::vec3(0.5f)), { 2.0f, 0.0f, 0.0f });
	const auto height = [&](float x) { const RaycastHit hit = world.Physics.Raycast({ x, 20.0f, 0.0f }, { x, -5.0f, 0.0f }); return hit ? hit.Point.y : -100.0f; };
	world.Play(0.1f);
	EXPECT_NEAR(height(2.0f), 0.5f, 0.001f);
	EXPECT_EQ(height(0.0f), -100.0f);

	part.GetComponent<TransformComponent>().Position.x = 0.0f;
	world.Play(0.1f);
	EXPECT_NEAR(height(0.0f), 0.5f, 0.001f);
	EXPECT_EQ(height(2.0f), -100.0f);

	part.GetComponent<Collider3DComponent>().HalfExtents.y = 1.5f;
	world.Play(0.1f);
	EXPECT_NEAR(height(0.0f), 1.5f, 0.001f);

	Entity second = world.MakePart(part, Collider3DComponent::Box(glm::vec3(0.5f)), { 4.0f, 1.0f, 0.0f }); // Below the first one
	world.Play(0.1f);
	EXPECT_NEAR(height(4.0f), 1.5f, 0.001f);
	EXPECT_EQ(world.Physics.GetStats().Bodies, 1u);

	world.Level->DestroyEntity(second);
	world.Play(0.1f);
	EXPECT_EQ(height(4.0f), -100.0f);

	// Without the body above it, it is scenery of its own.
	body.RemoveComponent<Rigidbody3DComponent>();
	world.Play(0.1f);
	EXPECT_NEAR(height(0.0f), 1.5f, 0.001f);
	EXPECT_EQ(world.Physics.Raycast({ 0.0f, 20.0f, 0.0f }, { 0.0f, -5.0f, 0.0f }).Entity, static_cast<entt::entity>(part));
	body.AddComponent<Rigidbody3DComponent>(BodyType::Static);
	world.Play(0.1f);
	EXPECT_EQ(world.Physics.Raycast({ 0.0f, 20.0f, 0.0f }, { 0.0f, -5.0f, 0.0f }).Entity, static_cast<entt::entity>(body));
	EXPECT_EQ(world.Physics.GetStats().Bodies, 1u);

	// Taken out, it stays behind.
	part.SetParent({}, true);
	world.Play(0.1f);
	EXPECT_EQ(world.Physics.Raycast({ 0.0f, 20.0f, 0.0f }, { 0.0f, -5.0f, 0.0f }).Entity, static_cast<entt::entity>(part));
}

TEST(SolidShapeTests, ABodyWithPartsKeepsMovingWhenOneIsLost)
{
	Shapes world;
	Entity body = world.MakeBody({ 0.0f, 50.0f, 0.0f });
	world.MakePart(body, Collider3DComponent::Box(glm::vec3(0.5f)), glm::vec3(0.0f));
	Entity second = world.MakePart(body, Collider3DComponent::Box(glm::vec3(0.5f)), { 1.0f, 0.0f, 0.0f });
	world.Physics.SetLinearVelocity(body, { 3.0f, 0.0f, 0.0f });
	world.Play(0.5f);
	const float speed = world.Physics.GetLinearVelocity(body).y;
	world.Level->DestroyEntity(second);
	world.Play(1.0f / 60.0f);
	EXPECT_NEAR(world.Physics.GetLinearVelocity(body).y, speed - 9.81f / 60.0f, 0.02f);
	EXPECT_NEAR(world.Physics.GetLinearVelocity(body).x, 3.0f, 0.1f);
	EXPECT_NEAR(world.Physics.GetMass(body), 1000.0f, 1.0f);
}

TEST(SolidShapeTests, EachPartHasASurfaceOfItsOwn)
{
	Shapes world;
	world.MakeFloor().GetComponent<Collider3DComponent>().Friction = 1.0f;
	const auto slide = [&](float below, float z)
	{
		Entity body = world.MakeBody({ 0.0f, 0.0f, z });
		Collider3DComponent foot = Collider3DComponent::Box({ 0.5f, 0.1f, 0.5f }), top = foot;
		foot.Friction = below;
		top.Friction = 1.0f - below;
		world.MakePart(body, top, { 0.0f, 0.3f, 0.0f });
		world.MakePart(body, foot, { 0.0f, 0.1f, 0.0f });
		world.Physics.SetLinearVelocity(body, { 4.0f, 0.0f, 0.0f });
		return body;
	};
	Entity slippery = slide(0.0f, 0.0f), rubber = slide(1.0f, 5.0f);
	world.Play(1.0f);
	EXPECT_GT(world.Place(slippery).x, 3.7f);
	EXPECT_LT(world.Place(rubber).x, 1.1f);
}

TEST(SolidShapeTests, PartsGrowWithTheBody)
{
	Shapes world;
	Entity body = world.MakeBody(glm::vec3(0.0f), BodyType::Static);
	body.GetComponent<TransformComponent>().Scale = { 2.0f, 3.0f, 1.0f };
	world.MakePart(body, Collider3DComponent::Box(glm::vec3(0.5f)), { 1.0f, 1.0f, 0.0f });
	const RaycastHit hit = world.Physics.Raycast({ 2.0f, 20.0f, 0.0f }, { 2.0f, -5.0f, 0.0f });
	ASSERT_TRUE(hit);
	EXPECT_NEAR(hit.Point.y, 4.5f, 0.001f);
	EXPECT_TRUE(world.Physics.Raycast({ 2.9f, 20.0f, 0.0f }, { 2.9f, -5.0f, 0.0f }));
	EXPECT_FALSE(world.Physics.Raycast({ 3.1f, 20.0f, 0.0f }, { 3.1f, -5.0f, 0.0f }));
}

// The nose of a robot: it sees what is in front of it, wherever the robot goes, and not the robot itself.
TEST(SolidShapeTests, SensorsGoAlongWithABody)
{
	Shapes world;
	Entity robot = world.MakeBody({ 0.0f, 0.5f, 0.0f });
	robot.GetComponent<Rigidbody3DComponent>().GravityScale = 0.0f;
	robot.AddComponent<Collider3DComponent>(Collider3DComponent::Box(glm::vec3(0.5f)));
	Collider3DComponent nose = Collider3DComponent::Box({ 1.0f, 0.3f, 0.3f });
	nose.IsSensor = true;
	Entity sensor = world.MakePart(robot, nose, { 1.0f, 0.0f, 0.0f });
	auto& touch = sensor.AddComponent<TouchComponent>();
	Entity wall = world.Make(Collider3DComponent::Box({ 0.5f, 5.0f, 5.0f }), { 6.0f, 0.0f, 0.0f }, BodyType::Static);
	world.Play(0.3f);
	EXPECT_TRUE(touch.Touching.empty());
	world.Physics.SetLinearVelocity(robot, { 4.0f, 0.0f, 0.0f });
	world.Play(1.0f);
	EXPECT_LT(world.Place(robot).x, 4.3f) << "only the sensor reaches the wall";
	EXPECT_TRUE(sensor.GetComponent<TouchComponent>().IsTouching(wall));
	EXPECT_EQ(sensor.GetComponent<TouchComponent>().Touching.size(), 1u);
	EXPECT_NEAR(world.Physics.GetMass(robot), 1000.0f, 0.1f) << "it adds no weight";
}

TEST(SolidShapeTests, TheSameWithStepsAlongside)
{
	const auto play = [](bool alongside)
	{
		Shapes world;
		world.Physics.SetRunsAlongside(alongside);
		world.MakeFloor();
		const AssetID mesh = Table().Register();
		Entity last;
		for (int i = 0; i < 5; ++i)
		{
			world.MakeMesh(mesh, { 0.1f * i, 1.5f * i + 0.5f, 0.0f }, BodyType::Dynamic);
			last = world.MakeBody({ 3.0f + 0.1f * i, i + 0.6f, 0.0f });
			world.MakePart(last, Collider3DComponent::Box(glm::vec3(0.4f)), glm::vec3(0.0f));
			world.MakePart(last, Collider3DComponent::Sphere(0.4f), { 0.5f, 0.0f, 0.0f });
			world.Play(0.1f);
		}
		world.Play(2.0f);
		return world.Physics.GetPose(last).Position;
	};
	const glm::vec3 usual = play(false), alongside = play(true);
	EXPECT_LT(glm::distance(usual, alongside), 0.6f);
	EXPECT_GT(alongside.y, 0.3f);
}

// ----------------------------------------------------------------------
// Choosing a shape

TEST(SolidShapeTests, SuggestsTheSimplestShapeThatFits)
{
	EXPECT_EQ(SuggestCollider(MeshData::CreateCube()).Type, Collider3DType::Box);
	EXPECT_EQ(SuggestCollider(MeshData::CreateSphere()).Type, Collider3DType::Sphere);
	EXPECT_EQ(SuggestCollider(MeshData::CreateCylinder()).Type, Collider3DType::Cylinder);
	EXPECT_EQ(SuggestCollider(MeshData::CreateCapsule()).Type, Collider3DType::Capsule);
	EXPECT_EQ(SuggestCollider(Gate().Pack()).Type, Collider3DType::Mesh);
	EXPECT_EQ(SuggestCollider(Table().Pack()).Type, Collider3DType::Mesh);

	const Collider3DComponent plane = SuggestCollider(MeshData::CreatePlane());
	EXPECT_EQ(plane.Type, Collider3DType::Box);
	EXPECT_NEAR(plane.Offset.y + plane.HalfExtents.y, 0.0f, 0.001f) << "its top is where the plane is";

	const Collider3DComponent plank = SuggestCollider(Maker().Box({ 5.0f, 1.0f, 0.0f }, { 4.0f, 0.1f, 0.4f }).Pack());
	EXPECT_EQ(plank.Type, Collider3DType::Box);
	EXPECT_NEAR(plank.HalfExtents.x, 2.0f, 0.001f);
	EXPECT_NEAR(plank.Offset.x, 5.0f, 0.001f);

	// A log that lies down, and a wedge
	const Collider3DComponent log = SuggestCollider(Maker().Add(MeshData::CreateCylinder(0.3f, 4.0f), glm::rotate(glm::mat4(1.0f), glm::half_pi<float>(), { 0.0f, 0.0f, 1.0f })).Pack());
	EXPECT_EQ(log.Type, Collider3DType::Cylinder);
	EXPECT_NEAR(log.Height, 4.0f, 0.01f);
	EXPECT_NEAR(std::abs((log.Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).x), 1.0f, 0.001f);
	const std::vector<MeshVertex> corners = { { { 0, 0, 0 } }, { { 1, 0, 0 } }, { { 1, 1, 0 } }, { { 0, 0, 1 } }, { { 1, 0, 1 } }, { { 1, 1, 1 } } };
	EXPECT_EQ(SuggestCollider(MeshData::Pack(corners, { 0, 2, 1, 3, 4, 5, 0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4, 0, 3, 5, 0, 5, 2 })).Type, Collider3DType::Hull);
}

// What the physics shares is made for the first one that needs it, and taken down after the last. With
// short uses and gaps in between, that happens all the time, and often two threads meet at it.
TEST(SolidShapeTests, SeveralThreadsCanStartAndStopThePhysics)
{
	const MeshData cube = MeshData::CreateCube();
	std::atomic<int> wrong{ 0 };
	std::vector<std::thread> threads;
	for (int number = 0; number < 3; ++number)
		threads.emplace_back([&, number]
		{
			for (int i = 0; i < 100; ++i)
			{
				if (SuggestCollider(cube).Type != Collider3DType::Box)
					++wrong;
				Scene scene;
				PhysicsSystem physics({ 0.0f, -9.81f, 0.0f }, 16);
				physics.OnAttach(&scene);
				Entity crate = scene.CreateEntity("Crate");
				crate.AddComponent<Rigidbody3DComponent>();
				crate.AddComponent<Collider3DComponent>();
				physics.OnUpdate(PhysicsWorld::Frame);
				if (!(physics.GetLinearVelocity(crate).y < 0.0f))
					++wrong;
				physics.OnDetach();
				std::this_thread::sleep_for(std::chrono::microseconds(100 * ((i + number) % 4)));
			}
		});
	for (std::thread& thread : threads)
		thread.join();
	EXPECT_EQ(wrong, 0);
}

TEST(SolidShapeTests, MakesAWholeModelSolid)
{
	Shapes world;
	world.MakeFloor();
	Entity model = world.Level->CreateEntity("Model");
	model.GetComponent<TransformComponent>().Position.y = 1.0f;
	const auto show = [&](const char* name, AssetID mesh, const glm::vec3& place)
	{
		Entity part = world.Level->CreateEntity(name);
		part.GetComponent<TransformComponent>().Position = place;
		part.AddComponent<MeshRendererComponent>(mesh);
		part.SetParent(model, false);
		return part;
	};
	Entity gate = show("Gate", Gate().Register(), glm::vec3(0.0f)), ball = show("Ball", BuiltinAssets::Sphere, { 0.0f, 3.5f, 0.0f }), leaves = show("Leaves", BuiltinAssets::Plane, { 0.0f, 9.0f, 0.0f });
	EXPECT_EQ(MakeSolid(model, [](Entity part) { return part.GetComponent<TagComponent>().Tag != "Leaves"; }), 2u);
	EXPECT_EQ(MakeSolid(model, [](Entity part) { return part.GetComponent<TagComponent>().Tag != "Leaves"; }), 0u) << "they keep theirs";
	EXPECT_EQ(gate.GetComponent<Collider3DComponent>().Type, Collider3DType::Mesh);
	EXPECT_EQ(ball.GetComponent<Collider3DComponent>().Type, Collider3DType::Sphere);
	EXPECT_FALSE(leaves.HasComponent<Collider3DComponent>());

	world.Play(0.5f);
	EXPECT_NEAR(world.Place(model).y, 1.0f, 0.001f) << "scenery stays";
	model.AddComponent<Rigidbody3DComponent>();
	world.Play(2.0f);
	EXPECT_NEAR(world.Place(model).y, 0.0f, 0.03f) << "now it is one thing that falls";
	EXPECT_NEAR(world.Physics.GetMass(model), 6000.0f + 1000.0f * glm::pi<float>() / 6.0f, 150.0f);
}

TEST(SolidShapeTests, TellsWhereMeshesStayExact)
{
	Scene scene;
	Entity body = scene.CreateEntity("Body"), part = scene.CreateEntity("Part");
	part.SetParent(body, false);
	EXPECT_FALSE(IsColliderExact(part)) << "no collider";
	auto& collider = part.AddComponent<Collider3DComponent>(Collider3DComponent::Mesh(BuiltinAssets::Cube));
	EXPECT_TRUE(IsColliderExact(part)) << "scenery";
	auto& settings = body.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
	EXPECT_TRUE(IsColliderExact(part)) << "a lift";
	settings.Type = BodyType::Dynamic;
	EXPECT_FALSE(IsColliderExact(part)) << "it falls";
	settings.Type = BodyType::Static;
	collider.IsSensor = true;
	EXPECT_FALSE(IsColliderExact(part)) << "it only senses";
	collider.IsSensor = false;
	collider.Type = Collider3DType::Hull;
	EXPECT_FALSE(IsColliderExact(part));
}

TEST(SolidShapeTests, OutlinesShowCornersOnly)
{
	EXPECT_EQ(GetColliderEdges(MeshData::CreateCube(), Collider3DType::Mesh).size(), 24u) << "no diagonals";
	EXPECT_EQ(GetColliderEdges(MeshData::CreateCube(), Collider3DType::Hull).size(), 24u);
	EXPECT_GT(GetColliderEdges(Gate().Pack(), Collider3DType::Mesh).size(), GetColliderEdges(Gate().Pack(), Collider3DType::Hull).size());
}

TEST(SolidShapeTests, SavedAndLoaded)
{
	Scene scene;
	Entity thing = scene.CreateEntity("Thing");
	thing.AddComponent<Collider3DComponent>(Collider3DComponent::Mesh(BuiltinAssets::Cylinder));
	Entity other = scene.CreateEntity("Other");
	other.AddComponent<Collider3DComponent>(Collider3DComponent::Hull());
	Scene loaded;
	ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(&scene).SerializeToString()));
	EXPECT_EQ(loaded.FindEntityByName("Thing").GetComponent<Collider3DComponent>(), thing.GetComponent<Collider3DComponent>());
	EXPECT_EQ(loaded.FindEntityByName("Other").GetComponent<Collider3DComponent>(), other.GetComponent<Collider3DComponent>());
}
