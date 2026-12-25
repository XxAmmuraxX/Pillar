// Heads that stay perfectly still while the body moves, and glide from one place to the next
#include "BodyFixture.h"
#include "Pillar/ECS/SceneSerializer.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

using namespace Pillar;

namespace {

	constexpr float Pi = 3.14159265f;

	class NeckTests : public ::testing::Test, public BodyWorld
	{
	protected:
		struct Giant
		{
			BigBody Bones;
			glm::quat BuiltHead{ 1.0f, 0.0f, 0.0f, 0.0f };
			float NeckLength = 0.0f;
			glm::vec3 Built{ 0.0f }; // The head, seen from the last bone of the neck
			NeckComponent& Settings() { return Bones.Head.GetComponent<NeckComponent>(); }
			CreatureComponent& Walk() { return Bones.Body.GetComponent<CreatureComponent>(); }
		};
		Giant MakeGiant(const glm::vec3& ground = glm::vec3(0.0f))
		{
			Giant giant{ BigBody::Make(*Level, ground) };
			giant.Bones.Head.AddComponent<NeckComponent>().Parts = 12;
			Drawn();
			giant.BuiltHead = Turn(giant.Bones.Head);
			giant.Built = Transform(giant.Bones.Head).Position;
			for (size_t i = 0; i < 12; ++i)
				giant.NeckLength += glm::distance(Seen(giant.Bones.Neck[i]), Seen(i < 11 ? giant.Bones.Neck[i + 1] : giant.Bones.Head));
			return giant;
		}
		glm::quat Turn(Entity entity) { return glm::normalize(glm::quat_cast(glm::mat3(Matrix(entity)))); }
		// Where the face looks, and where its top is
		glm::vec3 Face(const Giant& giant, const glm::vec3& way = { 0.0f, 0.0f, -1.0f }) { return Turn(giant.Bones.Head) * glm::conjugate(giant.BuiltHead) * way; }
		glm::vec3 Top(const Giant& giant) { return Face(giant, { 0.0f, 1.0f, 0.0f }); }

		// How sharply neighbours are bent compared to how they were built
		float SharpestBend(const Giant& giant, const std::vector<glm::quat>& built)
		{
			float most = 0.0f;
			for (size_t i = 0; i < built.size(); ++i)
			{
				const Entity bone = i < 12 ? giant.Bones.Neck[i] : giant.Bones.Head;
				const glm::quat now = bone.GetComponent<TransformComponent>().Rotation;
				most = std::max(most, 2.0f * std::acos(std::min(std::abs(glm::dot(now, built[i])), 1.0f)));
			}
			return most;
		}
		static std::vector<glm::quat> BuiltNeck(const Giant& giant)
		{
			std::vector<glm::quat> built;
			for (size_t i = 0; i < 13; ++i)
				built.push_back((i < 12 ? giant.Bones.Neck[i] : giant.Bones.Head).GetComponent<TransformComponent>().Rotation);
			return built;
		}
	};

	// What the user asked for most of all. The numbers are those that the renderer gets.
	class StillHeads : public NeckTests, public ::testing::WithParamInterface<float>
	{
	};

	TEST_P(StillHeads, DontMoveAtAllBetweenTwoGlides)
	{
		MakeFloor();
		Giant giant = MakeGiant();
		Bending back(giant.Bones);
		giant.Walk().Move = { 0.0f, 0.0f, -1.0f };
		const float frame = GetParam();
		glm::mat4 before(1.0f);
		bool was = false;
		int still = 0, moved = 0, glides = 0, pictures = 0;
		float turned = 0.0f, travelled = 0.0f, gap = 0.0f, fastest = 0.0f;
		glm::vec3 body = Place(giant.Bones.Body);
		for (float time = 0.0f; time < 24.0f; time += frame, ++pictures)
		{
			back.Bend(time, 0.03f); // It sways and breathes, besides walking.
			Advance(frame);
			Drawn();
			const glm::mat4 now = Matrix(giant.Bones.Head);
			const bool is = !Bodies.GetNeck(giant.Bones.Head).IsGliding;
			if (is && was)
			{
				++still;
				moved += now[3] != before[3]; // To the last digit
				turned = std::max(turned, Turned(now, before));
				travelled += glm::distance(Place(giant.Bones.Body), body);
			}
			else if (pictures > 0)
				fastest = std::max(fastest, glm::distance(glm::vec3(now[3]), glm::vec3(before[3])) / frame);
			glides += was && !is;
			was = is;
			before = now;
			body = Place(giant.Bones.Body);
			// The last bone of the neck ends where the head begins.
			gap = std::max(gap, glm::distance(glm::vec3(Matrix(giant.Bones.Neck.back()) * glm::vec4(giant.Built, 1.0f)), glm::vec3(now[3])));
		}
		EXPECT_EQ(moved, 0);
		EXPECT_LT(turned, 2e-6f);
		EXPECT_GT(still, pictures * 3 / 5);
		EXPECT_GT(travelled, 12.0f); // While the body walked on
		EXPECT_GE(glides, 4);
		EXPECT_LE(glides, 14);
		EXPECT_LT(gap, 0.005f);
		EXPECT_GT(fastest, 2.0f); // Quick, but it doesn't jump.
		EXPECT_LT(fastest, 14.0f);
		std::printf("still in %d of %d pictures, %d glides, turned by %.7f, fastest %.1f m/s, gap %.5f\n", still, pictures, glides, turned, fastest, gap);
	}
	INSTANTIATE_TEST_SUITE_P(FrameRates, StillHeads, ::testing::Values(1.0f / 30.0f, 1.0f / 60.0f, 1.0f / 144.0f));

	TEST_F(NeckTests, ABodyThatOnlySwaysNeverMovesTheHead)
	{
		MakeFloor();
		Giant giant = MakeGiant();
		Bending back(giant.Bones);
		Play(0.1f);
		Drawn();
		const glm::mat4 start = Matrix(giant.Bones.Head);
		float chest = 0.0f;
		const glm::vec3 from = Seen(giant.Bones.Chest);
		for (int i = 0; i < 900; ++i)
		{
			back.Bend(i / 60.0f, 0.03f);
			Advance();
			Drawn();
			ASSERT_EQ(Matrix(giant.Bones.Head)[3], start[3]) << i;
			ASSERT_LT(Turned(Matrix(giant.Bones.Head), start), 2e-6f) << i;
			chest = std::max(chest, glm::distance(Seen(giant.Bones.Chest), from));
		}
		EXPECT_GT(chest, 0.12f);
		EXPECT_FALSE(Bodies.GetNeck(giant.Bones.Head).IsGliding);
	}

	TEST_F(NeckTests, OnlyTurnsToWhatMoves)
	{
		MakeFloor();
		Giant giant = MakeGiant();
		Entity fly = Level->CreateEntity("Fly");
		const glm::vec3 middle(-1.0f, 9.0f, -16.0f);
		giant.Settings().Looks = true;
		giant.Settings().LookAtUUID = fly.GetUUID();
		giant.Settings().LookAt = { 0.0f, 0.5f, 0.0f };
		glm::vec3 place(0.0f);
		float off = 0.0f, turned = 0.0f, upright = 1.0f;
		glm::vec3 look(0.0f);
		for (int i = 0; i < 900; ++i)
		{
			const float time = i / 60.0f;
			Transform(fly).Position = middle + glm::vec3(5.0f * std::sin(time), 4.0f * std::sin(time * 0.7f), 0.0f);
			Advance();
			Drawn();
			if (i == 60)
				place = Seen(giant.Bones.Head);
			if (i <= 60)
				continue;
			ASSERT_EQ(Seen(giant.Bones.Head), place) << i;
			off = std::max(off, glm::distance(Face(giant), glm::normalize(Place(fly) + glm::vec3(0.0f, 0.5f, 0.0f) - place)));
			turned += i > 61 ? glm::distance(Face(giant), look) : 0.0f;
			look = Face(giant);
			upright = std::min(upright, glm::dot(Top(giant), glm::vec3(0.0f, 1.0f, 0.0f)));
		}
		EXPECT_LT(off, 2e-3f);
		EXPECT_GT(turned, 5.0f);
		EXPECT_GT(upright, 0.5f);
		EXPECT_TRUE(Bodies.GetNeck(giant.Bones.Head).HasArrived);

		Level->DestroyEntity(fly); // It looks ahead again.
		Play(2.0f);
		Drawn();
		EXPECT_LT(glm::distance(Face(giant), glm::vec3(0.0f, 0.0f, -1.0f)), 0.02f);
		EXPECT_FALSE(Bodies.GetNeck(giant.Bones.Head).HasArrived);
	}

	// She examines a window: from in front, close to it, and upside down.
	TEST_F(NeckTests, GoesToAWindowAndHangsUpsideDown)
	{
		MakeFloor();
		Giant giant = MakeGiant();
		const std::vector<glm::quat> built = BuiltNeck(giant);
		Make(Collider3DComponent::Box({ 6.0f, 3.5f, 3.0f }), { 0.0f, 9.0f, -12.5f }, BodyType::Static); // The upper floor of a house
		const glm::vec3 window(1.0f, 8.0f, -9.5f);
		Play(0.5f);
		auto& neck = giant.Settings();
		neck.Looks = true;
		neck.LookAt = window;
		neck.LookFrom = { 0.0f, 0.0f, 1.0f };
		neck.Distance = 2.0f;
		Play(2.0f);
		Drawn();
		EXPECT_LT(glm::distance(Face(giant), glm::normalize(window - Seen(giant.Bones.Head))), 2e-3f);
		EXPECT_GT(glm::distance(window, Seen(giant.Bones.Head)), 5.0f); // It has only turned.

		neck.Reach = 1.0f;
		Bending back(giant.Bones);
		glm::vec3 last = Seen(giant.Bones.Head);
		float fastest = 0.0f;
		for (int i = 0; i < 240; ++i)
		{
			back.Bend(i / 60.0f, 0.02f);
			Advance();
			Drawn();
			fastest = std::max(fastest, glm::distance(Seen(giant.Bones.Head), last) * 60.0f);
			last = Seen(giant.Bones.Head);
			EXPECT_TRUE(last.z > -9.5f + 0.4f || last.y > 12.5f + 0.4f) << i; // Never through the wall
		}
		EXPECT_LT(fastest, 25.0f);
		EXPECT_TRUE(Bodies.GetNeck(giant.Bones.Head).HasArrived);
		EXPECT_LT(glm::distance(last, window + glm::vec3(0.0f, 0.0f, 2.0f)), 0.6f);
		EXPECT_LT(glm::distance(Face(giant), glm::normalize(window - last)), 2e-3f);
		EXPECT_GT(Top(giant).y, 0.9f);

		neck.Roll = Pi;
		float sharpest = 0.0f, quickest = 0.0f;
		glm::vec3 top = Top(giant);
		for (int i = 0; i < 180; ++i)
		{
			back.Bend(4.0f + i / 60.0f, 0.02f);
			Advance();
			Drawn();
			quickest = std::max(quickest, glm::distance(Top(giant), top) * 60.0f);
			top = Top(giant);
			EXPECT_LT(glm::distance(Face(giant), glm::normalize(window - Seen(giant.Bones.Head))), 2e-3f);
			sharpest = std::max(sharpest, SharpestBend(giant, built));
		}
		EXPECT_LT(top.y, -0.95f);
		EXPECT_LT(quickest, 8.0f);
		EXPECT_LT(sharpest, 1.2f); // Half a turn and the bend to the window are shared by 13 joints.
		std::printf("window: fastest %.1f m/s, sharpest bend %.2f rad, quickest %.1f rad/s\n", fastest, sharpest, quickest);
	}

	TEST_F(NeckTests, TakesTheOtherWayRoundBeforeItIsWrungOut)
	{
		MakeFloor();
		Giant giant = MakeGiant();
		const std::vector<glm::quat> built = BuiltNeck(giant);
		auto& neck = giant.Settings();
		neck.Looks = true;
		const glm::vec3 middle = Seen(giant.Bones.Head);
		float sharpest = 0.0f, quickest = 0.0f, off = 0.0f;
		glm::quat last = Turn(giant.Bones.Head);
		int late = 0;
		for (int i = 0; i < 2400; ++i) // Two and a half times around the head
		{
			const float angle = i / 60.0f * 0.4f;
			neck.LookAt = middle + glm::vec3(-9.0f * std::sin(angle), 0.5f, -9.0f * std::cos(angle));
			Advance();
			Drawn();
			ASSERT_EQ(Seen(giant.Bones.Head), Seen(giant.Bones.Head));
			sharpest = std::max(sharpest, SharpestBend(giant, built));
			const glm::quat now = Turn(giant.Bones.Head);
			quickest = std::max(quickest, 120.0f * std::acos(std::min(std::abs(glm::dot(now, last)), 1.0f)));
			last = now;
			const float wrong = glm::distance(Face(giant), glm::normalize(neck.LookAt - Seen(giant.Bones.Head)));
			late += wrong > 0.01f;
			if (!Bodies.GetNeck(giant.Bones.Head).IsGliding)
				off = std::max(off, wrong);
		}
		EXPECT_LT(sharpest, 1.15f);
		EXPECT_LT(quickest, 9.0f);
		EXPECT_LT(off, 2e-3f);
		EXPECT_LT(late, 600);
		std::printf("around: sharpest %.2f rad, quickest %.1f rad/s, looked elsewhere in %d of 2400 pictures\n", sharpest, quickest, late);
	}

	// Ten bones on a block that stands three metres high. It is a little bent, as most necks are.
	struct Crane
	{
		Entity Body, Head;
		std::vector<Entity> Neck;
	};
	Crane MakeCrane(BodyWorld& world, const glm::vec3& place)
	{
		Crane crane;
		crane.Body = world.Make(Collider3DComponent::Box({ 0.5f, 0.5f, 0.5f }), place, BodyType::Kinematic);
		glm::vec3 joint(0.0f, 0.5f, -0.4f), before(0.0f);
		Entity above = crane.Body;
		for (int i = 0; i <= 10; ++i)
		{
			above = world.Hang(above, joint - before);
			crane.Neck.push_back(above);
			before = joint;
			const float angle = glm::mix(0.2f, 2.2f, i / 10.0f);
			joint += 0.5f * glm::vec3(0.0f, std::cos(angle), -std::sin(angle));
		}
		crane.Head = crane.Neck.back();
		crane.Neck.pop_back();
		crane.Head.AddComponent<NeckComponent>().HeadSize = 0.3f;
		return crane;
	}

	TEST_F(NeckTests, KeepsOutOfTheGround)
	{
		MakeFloor();
		Crane crane = MakeCrane(*this, { 0.0f, 2.0f, 0.0f });
		auto& neck = crane.Head.GetComponent<NeckComponent>();
		neck.Looks = true;
		neck.Reach = 1.0f;
		neck.Distance = 0.1f; // It wants to get closer than its head lets it.
		float lowest = 100.0f, head = 100.0f;
		for (int spot = 0; spot < 4; ++spot)
		{
			neck.LookAt = glm::vec3(spot % 2 ? 1.5f : -1.5f, 0.0f, spot < 2 ? -2.0f : -3.5f);
			for (int i = 0; i < 150; ++i)
			{
				Advance();
				Drawn();
				head = std::min(head, Seen(crane.Head).y);
				for (Entity bone : crane.Neck)
					lowest = std::min(lowest, Seen(bone).y);
			}
			EXPECT_LT(glm::distance(Seen(crane.Head), neck.LookAt), 0.65f) << spot;
		}
		EXPECT_GT(head, 0.28f);
		EXPECT_GT(lowest, 0.05f);
		std::printf("ground: head %.2f, lowest bone %.2f\n", head, lowest);
	}

	TEST_F(NeckTests, GoesOverABeamAndNotThroughIt)
	{
		MakeFloor();
		Crane crane = MakeCrane(*this, { 0.0f, 2.0f, 0.0f });
		const glm::vec3 middle(0.0f, 2.4f, -2.0f), half(4.0f, 0.25f, 0.25f);
		Make(Collider3DComponent::Box(half), middle, BodyType::Static);
		auto& neck = crane.Head.GetComponent<NeckComponent>();
		neck.Looks = true;
		float closest = 100.0f, jump = 0.0f, still = 100.0f;
		std::vector<glm::vec3> last(crane.Neck.size());
		for (int i = 0; i < 600; ++i)
		{
			neck.LookAt = { 0.0f, 0.3f, -4.0f }; // On the other side, below the beam
			neck.Reach = i > 60 ? 1.0f : 0.0f;
			Advance();
			Drawn();
			for (size_t bone = 0; bone < crane.Neck.size(); ++bone)
			{
				const glm::vec3 now = Seen(crane.Neck[bone]);
				const float distance = glm::length(glm::max(glm::abs(now - middle) - half, glm::vec3(0.0f)));
				closest = std::min(closest, distance);
				if (i > 400)
				{
					still = std::min(still, distance);
					jump = std::max(jump, glm::distance(now, last[bone]));
				}
				last[bone] = now;
			}
		}
		EXPECT_LT(glm::distance(Seen(crane.Head), neck.LookAt), 1.2f);
		EXPECT_GT(closest, 0.02f);
		EXPECT_GT(still, 0.12f);
		EXPECT_LT(jump, 0.002f); // It doesn't flicker against it.
		std::printf("beam: closest %.3f, in the end %.3f, moves by %.4f\n", closest, still, jump);
	}

	TEST_F(NeckTests, GoesAlongWithTheBodyIfItDoesntHaveToBeStill)
	{
		MakeFloor();
		Giant giant = MakeGiant();
		const std::vector<glm::quat> built = BuiltNeck(giant);
		giant.Settings().Stillness = 0.0f;
		giant.Walk().Move = { 0.0f, 0.0f, -1.0f };
		Bending back(giant.Bones);
		float sharpest = 0.0f;
		for (int i = 0; i < 300; ++i)
		{
			back.Bend(i / 60.0f, 0.03f);
			Advance();
			sharpest = std::max(sharpest, SharpestBend(giant, built));
		}
		EXPECT_LT(sharpest, 2e-3f); // Just as it was built
		// Half as still lies between the two.
		giant.Settings().Stillness = 0.5f;
		Drawn();
		glm::vec3 head = Seen(giant.Bones.Head), body = Place(giant.Bones.Body);
		float way = 0.0f, travelled = 0.0f, fastest = 0.0f;
		for (int i = 300; i < 900; ++i)
		{
			back.Bend(i / 60.0f, 0.03f);
			Advance();
			Drawn();
			fastest = std::max(fastest, glm::distance(Seen(giant.Bones.Head), head) * 60.0f);
			way = glm::distance(Seen(giant.Bones.Head), head) + way;
			travelled += glm::distance(Place(giant.Bones.Body), body);
			head = Seen(giant.Bones.Head);
			body = Place(giant.Bones.Body);
		}
		EXPECT_LT(fastest, 8.0f);
		EXPECT_GT(way, travelled * 0.8f);
	}

	// A bird: three bones, 30 centimetres of neck
	struct Bird
	{
		Entity Body, Head;
		std::vector<Entity> Neck;
	};
	Bird MakeBird(BodyWorld& world, const glm::vec3& place, float size = 1.0f)
	{
		Bird bird;
		bird.Body = world.Make(Collider3DComponent::Box({ 0.1f, 0.1f, 0.18f }), place, BodyType::Kinematic);
		world.Transform(bird.Body).Scale = glm::vec3(size);
		glm::vec3 before(0.0f);
		Entity above = bird.Body;
		for (const glm::vec3& joint : { glm::vec3(0.0f, 0.05f, -0.16f), glm::vec3(0.0f, 0.14f, -0.22f), glm::vec3(0.0f, 0.25f, -0.2f), glm::vec3(0.0f, 0.32f, -0.24f) })
		{
			above = world.Hang(above, joint - before);
			bird.Neck.push_back(above);
			before = joint;
		}
		bird.Head = bird.Neck.back();
		bird.Neck.pop_back();
		bird.Head.AddComponent<NeckComponent>();
		return bird;
	}

	TEST_F(NeckTests, BirdsBobTheirHeads)
	{
		for (const float size : { 1.0f, 4.0f }) // Four times as big, everything is four times as big, and takes twice as long.
		{
			const float speed = 0.4f * std::sqrt(size);
			Bird bird = MakeBird(*this, { 100.0f * size, 5.0f, 0.0f }, size);
			Play(0.5f);
			Drawn();
			glm::vec3 head = Seen(bird.Head);
			int still = 0, pictures = 0, glides = 0;
			bool was = false;
			float furthest = 0.0f;
			for (int i = 0; i < 480; ++i)
			{
				Transform(bird.Body).Position.z -= speed / 60.0f;
				Advance();
				Drawn();
				const glm::vec3 now = Seen(bird.Head);
				const bool is = now == head;
				if (i > 120)
				{
					++pictures;
					still += is;
					glides += was && !is;
					furthest = std::max(furthest, std::abs(now.z - Place(bird.Body).z + 0.24f * size) / size);
				}
				was = is;
				head = now;
			}
			EXPECT_GT(still, pictures * 2 / 5) << size;
			EXPECT_GE(glides, 8 / std::sqrt(size)) << size;
			EXPECT_LT(furthest, 0.12f) << size;
			std::printf("bird of size %.0f: still in %d of %d pictures, %d glides, at most %.3f from its place\n", size, still, pictures, glides, furthest);
		}
	}

	TEST_F(NeckTests, ARunnerCarriesItsHeadAlong)
	{
		Bird bird = MakeBird(*this, { 0.0f, 5.0f, 0.0f });
		Play(0.5f);
		Drawn();
		glm::vec3 head = Seen(bird.Head);
		float slowest = 100.0f, fastest = 0.0f, off = 0.0f;
		for (int i = 0; i < 360; ++i)
		{
			Transform(bird.Body).Position.z -= 5.0f / 60.0f; // Far too fast to be still
			Advance();
			Drawn();
			if (i > 120)
			{
				const float speed = glm::distance(Seen(bird.Head), head) * 60.0f;
				slowest = std::min(slowest, speed);
				fastest = std::max(fastest, speed);
				off = std::max(off, glm::distance(Seen(bird.Head) - Place(bird.Body), glm::vec3(0.0f, 0.32f, -0.24f)));
			}
			head = Seen(bird.Head);
		}
		EXPECT_NEAR(slowest, 5.0f, 0.1f);
		EXPECT_NEAR(fastest, 5.0f, 0.1f);
		EXPECT_LT(off, 0.02f);
		// It stops, and is still again.
		Play(1.0f);
		Drawn();
		head = Seen(bird.Head);
		EXPECT_FALSE(Bodies.GetNeck(bird.Head).IsGliding);
		Play(0.5f);
		Drawn();
		EXPECT_EQ(Seen(bird.Head), head);
		EXPECT_LT(glm::distance(head - Place(bird.Body), glm::vec3(0.0f, 0.32f, -0.24f)), 0.08f);
	}

	TEST_F(NeckTests, IsThereAtOnceWhenItIsPutSomewhereElse)
	{
		Bird bird = MakeBird(*this, { 0.0f, 5.0f, 0.0f });
		Play(0.3f);
		Transform(bird.Body).Position = { 50.0f, 8.0f, -20.0f };
		Play(0.05f);
		Drawn();
		EXPECT_LT(glm::distance(Seen(bird.Head) - Place(bird.Body), glm::vec3(0.0f, 0.32f, -0.24f)), 0.03f);
	}

	TEST_F(NeckTests, CanBeChangedAtAnyTime)
	{
		std::vector<Bird> birds;
		for (int i = 0; i < 6; ++i)
			birds.push_back(MakeBird(*this, { i * 2.0f, 5.0f, 0.0f }));
		Play(0.2f);
		EXPECT_EQ(Bodies.GetStats().Necks, 6u);
		birds[0].Head.RemoveComponent<NeckComponent>();
		Level->DestroyEntity(birds[1].Head);
		Level->DestroyEntity(birds[2].Neck[1]); // With all that hangs from it
		Level->DestroyEntity(birds[3].Body);
		Play(0.1f);
		EXPECT_EQ(Bodies.GetStats().Necks, 2u);
		EXPECT_EQ(Bodies.GetNeck(birds[0].Head).Position, glm::vec3(0.0f));
		// A head on another body: its neck is measured again.
		Level->SetParent(birds[4].Neck[0], birds[5].Body, false);
		Play(0.2f);
		EXPECT_EQ(Bodies.GetStats().Necks, 2u);
		Drawn();
		EXPECT_LT(glm::distance(Seen(birds[4].Head), Seen(birds[5].Head)), 0.05f);
		birds[0].Head.AddComponent<NeckComponent>();
		Play(0.1f);
		EXPECT_EQ(Bodies.GetStats().Necks, 3u);
		// Nothing above it, or too much: it is left alone.
		Entity alone = Level->CreateEntity("Alone");
		alone.AddComponent<NeckComponent>();
		Entity row = Level->CreateEntity("Row");
		Entity last = row;
		for (int i = 0; i < 20; ++i)
			last = Hang(last, { 0.0f, 0.1f, 0.0f });
		last.AddComponent<NeckComponent>();
		Play(0.1f);
		EXPECT_EQ(Bodies.GetStats().Necks, 3u);
		last.GetComponent<NeckComponent>().Parts = 5;
		last.RemoveComponent<NeckComponent>();
		Play(0.05f);
		last.AddComponent<NeckComponent>().Parts = 5;
		Play(0.1f);
		EXPECT_EQ(Bodies.GetStats().Necks, 4u);
		// Animations may move its bones. It puts them back.
		Drawn();
		const glm::vec3 head = Seen(birds[5].Head);
		Transform(birds[5].Neck[1]).Rotation = glm::angleAxis(1.0f, glm::vec3(1.0f, 0.0f, 0.0f));
		Advance();
		Drawn();
		EXPECT_EQ(Seen(birds[5].Head), head);
		Bodies.OnDetach();
		Bodies.OnAttach(Level.get());
		Play(0.1f);
		EXPECT_EQ(Bodies.GetStats().Necks, 4u);
	}

	TEST_F(NeckTests, WorksWithoutPhysics)
	{
		BodySystem alone(nullptr);
		alone.OnAttach(Level.get());
		Bodies.OnDetach();
		Bird bird = MakeBird(*this, { 0.0f, 5.0f, 0.0f });
		alone.OnUpdate(Frame);
		Drawn();
		const glm::vec3 head = Seen(bird.Head);
		for (int i = 0; i < 10; ++i)
		{
			Transform(bird.Body).Position.x += 0.004f;
			alone.OnUpdate(Frame);
			Drawn();
			EXPECT_EQ(Seen(bird.Head), head);
		}
		for (int i = 0; i < 60; ++i)
		{
			Transform(bird.Body).Position.x += 0.004f;
			alone.OnUpdate(Frame);
		}
		Drawn();
		EXPECT_GT(Seen(bird.Head).x, head.x + 0.05f);
		alone.OnDetach();
		Bodies.OnAttach(Level.get());
	}

	TEST_F(NeckTests, AreTheSameInFiles)
	{
		Bird bird = MakeBird(*this, { 0.0f, 5.0f, 0.0f });
		auto& neck = bird.Head.GetComponent<NeckComponent>();
		neck.Parts = 3;
		neck.Looks = true;
		neck.LookAt = { 1.0f, 2.0f, 3.0f };
		neck.LookAtUUID = bird.Body.GetUUID();
		neck.LookFrom = { 0.0f, 0.0f, 1.0f };
		neck.Reach = 0.5f;
		neck.Distance = 0.7f;
		neck.Roll = 1.5f;
		neck.Stillness = 0.9f;
		neck.Slack = 0.3f;
		neck.GlideTime = 0.4f;
		neck.Face = { 0.0f, 0.0f, -1.0f };
		neck.HeadSize = 0.05f;
		neck.GroundMask = 3;
		SceneSerializer serializer(Level.get());
		Scene other("Other");
		SceneSerializer reader(&other);
		ASSERT_TRUE(reader.DeserializeFromString(serializer.SerializeToString()));
		const Entity copy = other.FindEntityByUUID(bird.Head.GetUUID());
		ASSERT_TRUE(copy && copy.HasComponent<NeckComponent>());
		const auto& read = copy.GetComponent<NeckComponent>();
		EXPECT_EQ(read.Parts, 3u);
		EXPECT_TRUE(read.Looks);
		EXPECT_EQ(read.LookAt, neck.LookAt);
		EXPECT_EQ(read.LookAtUUID, neck.LookAtUUID);
		EXPECT_EQ(read.LookFrom, neck.LookFrom);
		EXPECT_FLOAT_EQ(read.Reach, 0.5f);
		EXPECT_FLOAT_EQ(read.Distance, 0.7f);
		EXPECT_FLOAT_EQ(read.Roll, 1.5f);
		EXPECT_FLOAT_EQ(read.Stillness, 0.9f);
		EXPECT_FLOAT_EQ(read.Slack, 0.3f);
		EXPECT_FLOAT_EQ(read.GlideTime, 0.4f);
		EXPECT_EQ(read.Face, neck.Face);
		EXPECT_FLOAT_EQ(read.HeadSize, 0.05f);
		EXPECT_EQ(read.GroundMask, 3);
		// A copy looks at the copy.
		const Entity twin = Level->DuplicateEntity(bird.Body);
		Entity head = twin;
		while (!head.HasComponent<NeckComponent>())
			head = Level->GetChildren(head).front();
		EXPECT_EQ(head.GetComponent<NeckComponent>().LookAtUUID, static_cast<uint64_t>(Entity(twin).GetUUID()));
	}

}
