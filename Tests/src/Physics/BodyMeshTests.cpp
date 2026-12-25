// A model with a skeleton that walks, looks around and feels for things: what the screen, the sun and the mouse see
// of it, on every backend
#include "../Renderer/Renderer3DFixture.h"
#include "BodyFixture.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/PixelReadback.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using namespace Pillar;
using namespace BackendTests;

namespace {

	class BodyMeshTest : public Renderer3DTest
	{
	protected:
		static constexpr uint32_t Size = 256;
		using Picture = std::shared_ptr<const PixelReadback>;

		// A giant that is there twice: as one mesh that its bones bend, and as a stiff piece on each bone. As every
		// corner of the mesh follows one bone only, both have to look the same.
		struct Giant
		{
			BigBody Big;
			Entity Skin;
			std::vector<Entity> Pieces;

			void Show(bool skin)
			{
				Skin.GetComponent<MeshRendererComponent>().Visible = skin;
				for (Entity piece : Pieces)
					piece.GetComponent<MeshRendererComponent>().Visible = !skin;
			}
		};

		std::shared_ptr<Framebuffer> Numbers;

		void SetUp() override
		{
			Renderer3DTest::SetUp();
			Target = Framebuffer::Create({ Size, Size });
			Numbers = Framebuffer::Create({ Size, Size, AttachmentFormats{ RenderFormat::R32UInt, RenderFormat::Depth } });
		}
		void TearDown() override
		{
			Numbers.reset();
			Renderer3DTest::TearDown();
		}

		static Giant MakeGiant(BodyWorld& world, const glm::vec3& ground)
		{
			Scene& scene = *world.Level;
			auto& assets = AssetRegistry::Get();
			const AssetID chalk = assets.Add(Material::Create());
			struct Piece { Entity Bone; MeshData Shape; float Length; };
			std::vector<Piece> pieces;
			Giant giant;
			giant.Big = BigBody::Make(scene, ground, [&](Entity bone, float length, float thickness, BigBody::Kind) {
				if (thickness > 0.0f)
					pieces.push_back({ bone, MeshData::CreateCapsule(thickness, length + thickness * 2.0f, 12, 6), length });
			});
			world.Drawn();
			const glm::mat4 toMesh = glm::inverse(world.Matrix(giant.Big.Body));
			std::vector<MeshVertex> corners;
			std::vector<uint32_t> indices;
			MeshSkin skin;
			for (const Piece& piece : pieces)
			{
				const glm::vec3 middle(0.0f, piece.Length * 0.5f, 0.0f);
				const glm::mat4 toBody = toMesh * world.Matrix(piece.Bone);
				const auto first = static_cast<uint32_t>(corners.size());
				for (uint32_t i = 0; i < piece.Shape.PositionStream.size(); ++i)
				{
					MeshVertex corner = piece.Shape.Unpack(i);
					corner.Position = toBody * glm::vec4(corner.Position + middle, 1.0f);
					corner.Normal = glm::mat3(toBody) * corner.Normal;
					corners.push_back(corner);
					skin.Vertices.push_back(BoneWeights::Pick({ { static_cast<uint32_t>(skin.Bones.size()), 1.0f } }));
				}
				for (const uint32_t index : piece.Shape.Indices)
					indices.push_back(first + index);
				skin.Bones.push_back(Entity(piece.Bone).GetComponent<TagComponent>().Tag);
				skin.FromMesh.push_back(glm::inverse(toBody));

				Entity shape = scene.CreateEntity("Shape");
				scene.SetParent(shape, piece.Bone, false);
				shape.GetComponent<TransformComponent>().Position = middle;
				shape.AddComponent<MeshRendererComponent>(assets.Add(Mesh::Create(piece.Shape)), chalk);
				giant.Pieces.push_back(shape);
			}
			EXPECT_LE(skin.Bones.size(), MeshSkin::MaxBones);
			MeshData mesh = MeshData::Pack(corners, indices);
			EXPECT_TRUE(mesh.SetSkin(skin));
			giant.Skin = scene.CreateEntity("Skin");
			scene.SetParent(giant.Skin, giant.Big.Body, false);
			giant.Skin.AddComponent<MeshRendererComponent>(assets.Add(Mesh::Create(mesh)), chalk);

			giant.Big.Head.AddComponent<NeckComponent>().Parts = 12;
			for (size_t hand = 0; hand < giant.Big.Hands.size(); ++hand)
			{
				auto& arm = giant.Big.Hands[hand].AddComponent<ArmComponent>();
				arm.Parts = giant.Big.ArmParts[hand];
				arm.Mode = ArmMode::Feels;
			}
			for (Entity bone : giant.Big.Belly)
				bone.AddComponent<SoftComponent>(SoftComponent{ 0.7f, 0.7f, 0.5f });
			for (Entity bone : giant.Big.Folds)
				bone.AddComponent<SoftComponent>(SoftComponent{ 1.5f, 0.7f, 0.3f, { 0.0f, 0.6f, 0.0f } });
			return giant;
		}

		// Returns the way the sun shines.
		static glm::vec3 MakeGround(BodyWorld& world, float height = 48.0f)
		{
			world.MakeFloor();
			Entity ground = world.Level->CreateEntity("Ground");
			ground.GetComponent<TransformComponent>().Scale = { 200.0f, 1.0f, 200.0f };
			ground.AddComponent<MeshRendererComponent>(BuiltinAssets::Plane, AssetRegistry::Get().Add(Material::Create()));
			Entity sun = world.Level->CreateEntity("Sun");
			const glm::quat turned = glm::quat(glm::radians(glm::vec3(-height, -65.0f, 0.0f)));
			sun.GetComponent<TransformComponent>().Rotation = turned;
			sun.AddComponent<DirectionalLightComponent>().ShadowDistance = 90.0f;
			return turned * glm::vec3(0.0f, 0.0f, -1.0f);
		}

		static SceneView From(const glm::vec3& eye, const glm::vec3& target, float angle = 60.0f)
		{
			return { glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f)), PerspectiveProjection(glm::radians(angle), 1.0f, 0.1f) };
		}

		Picture Draw(Scene& scene, const SceneView& view, bool numbers = false)
		{
			Picture picture;
			Frame([&] {
				if (numbers)
				{
					Renderer3D::BeginScene(view);
					SceneRenderer::CollectMeshes(scene);
				}
				else
					SceneRenderer::PrepareMeshes(scene, view, *Commands, { Size, Size });
				RenderPassInfo pass;
				pass.Target = numbers ? Numbers.get() : Target.get();
				pass.ClearColor = pass.ClearDepth = true;
				pass.ClearColorValue = { 0.0f, 0.0f, 1.0f, 1.0f };
				pass.ClearIntegerValue = Renderer3D::NoObject;
				Commands->BeginRenderPass(pass);
				if (numbers)
					Renderer3D::DrawObjectNumbers(*Commands, { Size, Size });
				else
					Renderer3D::Composite(*Commands);
				Commands->EndRenderPass();
				picture = Commands->ReadPixels(*pass.Target, 0, 0, Size, Size);
			});
			Renderer::GetDevice()->WaitIdle();
			for (int i = 0; i < 4 && picture && !picture->IsReady(); ++i)
				Frame([] {});
			return picture;
		}

		// How many pixels look different, and how many show anything but the sky
		static std::pair<int, int> Compare(const PixelReadback& a, const PixelReadback& b)
		{
			int differ = 0, seen = 0;
			for (uint32_t y = 0; y < Size; ++y)
				for (uint32_t x = 0; x < Size; ++x)
				{
					const Color one = a.At<Color>(x, y), other = b.At<Color>(x, y);
					int most = 0;
					for (int channel = 0; channel < 3; ++channel)
						most = std::max(most, std::abs(one[channel] - other[channel]));
					differ += most > 24;
					seen += one[0] > 8;
				}
			return { differ, seen };
		}
	};

	TEST_P(BodyMeshTest, AModelLooksLikeItsBonesWhileItWalks)
	{
		BodyWorld world;
		MakeGround(world);
		Giant giant = MakeGiant(world, glm::vec3(0.0f));
		Bending back(giant.Big);
		giant.Big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		int worst = 0;
		for (int moment = 0; moment < 4; ++moment)
		{
			for (int i = 0; i < 110; ++i)
			{
				back.Bend((moment * 110 + i) / 60.0f, 0.06f);
				world.Advance();
			}
			if (moment == 2) // The head goes far out, away from everything else of it.
			{
				auto& neck = giant.Big.Head.GetComponent<NeckComponent>();
				neck.Looks = true;
				neck.LookAt = world.Place(giant.Big.Body) + glm::vec3(3.0f, 1.0f, -16.0f);
				neck.Reach = 1.0f;
				neck.Roll = 3.0f;
			}
			world.Drawn();
			const glm::vec3 body = world.Place(giant.Big.Body), head = world.Seen(giant.Big.Head), foot = world.Seen(giant.Big.Feet[7]);
			const SceneView views[] = {
				From(body + glm::vec3(24.0f, 2.0f, -14.0f), body - glm::vec3(0.0f, 4.0f, 0.0f)), // All of it
				From(head + glm::vec3(3.0f, 1.0f, -3.0f), head, 40.0f),                          // Only the head
				From(foot + glm::vec3(3.0f, 1.0f, 3.0f), foot, 40.0f),                           // Only the foot of a stilt
				From(body + glm::vec3(8.0f, 30.0f, 0.0f), body + glm::vec3(8.1f, -12.0f, 0.0f)), // From above
			};
			for (size_t view = 0; view < std::size(views); ++view)
			{
				giant.Show(false);
				const Picture stiff = Draw(*world.Level, views[view]);
				giant.Show(true);
				const Picture bent = Draw(*world.Level, views[view]);
				ASSERT_TRUE(stiff && bent && stiff->IsReady() && bent->IsReady());
				const auto [differ, seen] = Compare(*stiff, *bent);
				EXPECT_GT(seen, 5000) << moment << " " << view;
				EXPECT_LT(differ, 150) << moment << " " << view; // Of 65536: here and there an edge
				worst = std::max(worst, differ);
			}
		}
		std::printf("a walking model and its bones differ in at most %d of %u pixels\n", worst, Size * Size);
	}

	// It is evening. The giant itself is far out of the picture, and what is left is its long shadow on the ground.
	TEST_P(BodyMeshTest, ItsShadowIsThereWhenItIsOutOfSight)
	{
		BodyWorld world;
		const glm::vec3 way = MakeGround(world, 18.0f);
		Giant giant = MakeGiant(world, glm::vec3(0.0f));
		giant.Big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		world.Play(3.0f);
		world.Drawn();
		const glm::vec3 body = world.Place(giant.Big.Body);
		const glm::vec3 shade = body - way * (body.y / way.y);
		const SceneView view = From(shade + glm::vec3(0.1f, 5.0f, 0.0f), shade, 50.0f);
		giant.Skin.GetComponent<MeshRendererComponent>().Visible = false;
		for (Entity piece : giant.Pieces)
			piece.GetComponent<MeshRendererComponent>().Visible = false;
		const Picture without = Draw(*world.Level, view);
		giant.Show(false);
		const Picture stiff = Draw(*world.Level, view);
		giant.Show(true);
		const Picture bent = Draw(*world.Level, view);
		EXPECT_EQ(Renderer3D::GetStats().Culled, 1u); // Not in the picture, but in the shadows
		ASSERT_TRUE(without && stiff && bent);
		EXPECT_GT(Compare(*without, *bent).first, 10000);
		EXPECT_LT(Compare(*stiff, *bent).first, 150);
	}

	TEST_P(BodyMeshTest, TheMouseFindsItWhereItIsNow)
	{
		BodyWorld world;
		MakeGround(world);
		Giant giant = MakeGiant(world, glm::vec3(0.0f)), other = MakeGiant(world, { 0.0f, 0.0f, 40.0f }); // Bones with the same names
		for (Giant* one : { &giant, &other })
			one->Big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		world.Play(5.0f);
		world.Drawn();
		for (Giant* one : { &giant, &other })
		{
			const glm::vec3 body = world.Place(one->Big.Body);
			const SceneView view = From(body + glm::vec3(22.0f, 0.0f, -4.0f), body - glm::vec3(0.0f, 3.0f, 0.0f));
			for (Giant* each : { &giant, &other })
				each->Show(false);
			const Picture pieces = Draw(*world.Level, view, true);
			for (Giant* each : { &giant, &other })
				each->Show(true);
			const Picture bent = Draw(*world.Level, view, true);
			ASSERT_TRUE(pieces && bent && pieces->IsReady() && bent->IsReady());
			std::vector<uint32_t> own;
			for (Entity piece : one->Pieces)
				own.push_back(static_cast<uint32_t>(static_cast<entt::entity>(piece)));
			int found = 0, wrong = 0;
			for (uint32_t y = 0; y < Size; ++y)
				for (uint32_t x = 0; x < Size; ++x)
				{
					const bool is = std::find(own.begin(), own.end(), pieces->At<uint32_t>(x, y)) != own.end();
					const bool finds = bent->At<uint32_t>(x, y) == static_cast<uint32_t>(static_cast<entt::entity>(one->Skin));
					found += finds;
					wrong += is != finds;
				}
			EXPECT_GT(found, 5000);
			EXPECT_LT(wrong, 100);
		}
	}

	// Switched off, because it only measures: PillarTests --gtest_also_run_disabled_tests --gtest_filter=*BodyMeshTest*
	TEST_P(BodyMeshTest, DISABLED_WhatItCosts)
	{
		BodyWorld world;
		MakeGround(world);
		Giant giant = MakeGiant(world, glm::vec3(0.0f));
		giant.Big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		world.Play(1.0f);
		const SceneView view = From({ 24.0f, 14.0f, -14.0f }, { 0.0f, 8.0f, 0.0f });
		for (const int kind : { 0, 1, 2 })
		{
			giant.Show(kind == 2);
			if (kind == 0)
				for (Entity piece : giant.Pieces)
					piece.GetComponent<MeshRendererComponent>().Visible = false;
			std::vector<float> times, places;
			for (int i = 0; i < 200; ++i)
			{
				world.Advance();
				Frame([&] {
					auto start = std::chrono::steady_clock::now();
					WorldTransformSystem::Update(*world.Level);
					auto now = std::chrono::steady_clock::now();
					places.push_back(std::chrono::duration<float, std::milli>(now - start).count());
					SceneRenderer::PrepareMeshes(*world.Level, view, *Commands, { Size, Size });
					times.push_back(std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - now).count());
				});
			}
			const auto middle = [](std::vector<float>& all) { std::nth_element(all.begin(), all.begin() + all.size() / 2, all.end()); return all[all.size() / 2]; };
			std::printf("%-28s places %.3f ms, preparing the picture %.3f ms, %u draw calls\n", kind == 0 ? "only the ground:" : kind == 1 ? "a piece on each of 251 bones:" : "one mesh with 251 bones:", middle(places), middle(times), Renderer3D::GetStats().DrawCalls);
		}
	}

	INSTANTIATE_TEST_SUITE_P(Backends, BodyMeshTest, ::testing::ValuesIn(Backends()), BackendName);

}
