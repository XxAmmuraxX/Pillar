#pragma once

// Measures how long scenes take to draw, with each speed-up of the renderer switched on and off.
//
//   SandboxApp.exe --benchmark [--scene cubes] [--rounds 5] [--frames 120] [--out results.csv]
//                  [--model ship.glb] [--list] [--loading]
//
// Every scene is drawn into an image of 1920 x 1080 and the camera follows the same path each time.
// The variants of a scene take turns, so a computer that slows down while it warms up treats them
// all alike. Measure a Release build, with nothing else running.
//
// --loading loads every asset in the asset folder once instead, and lists the slowest.

#include "Pillar.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/MeshOptimizer.h"
#include "Pillar/Assets/ModelImporter.h"
#include "Pillar/Assets/TextureCooker.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <memory>
#include <string>
#include <vector>

#define NOMINMAX
#include <windows.h>
#include <psapi.h>

class BenchmarkLayer : public Pillar::Layer
{
public:
	BenchmarkLayer() : Layer("Benchmark") {}

	static bool IsRequested() { return HasArgument("--benchmark"); }

	void OnAttach() override
	{
		using namespace Pillar;
		m_Rounds = std::max(1, std::atoi(GetArgument("--rounds", "5").c_str()));
		m_Frames = std::max(10, std::atoi(GetArgument("--frames", "120").c_str()));
		if (HasArgument("--loading"))
		{
			MeasureLoading();
			Renderer::GetDevice()->GetSwapchain().SetUncapped(true);
			return;
		}
		AddScenes();

		const std::string filter = GetArgument("--scene", "");
		for (size_t i = m_Scenes.size(); i-- > 0;)
			if (m_Scenes[i].Name.find(filter) == std::string::npos)
				m_Scenes.erase(m_Scenes.begin() + i);
		if (HasArgument("--list") || m_Scenes.empty())
		{
			for (const auto& scene : m_Scenes)
				PIL_INFO("{}", scene.Name);
			if (m_Scenes.empty())
				PIL_ERROR("No scene has '{}' in its name", filter);
			Application::Get().Close();
			m_Done = true;
			return;
		}

		const std::string out = GetArgument("--out", "benchmark.csv");
		m_File.open(std::filesystem::u8path(out));
		if (!m_File)
		{
			PIL_ERROR("Can't write '{}'", out);
			Application::Get().Close();
			m_Done = true;
			return;
		}
		m_File << "api,gpu,build,scene,variant,round,frames,frame_ms_median,frame_ms_p99,cpu_ms_median,cpu_ms_p99,"
		          "wait_ms_median,gpu_ms_median,gpu_ms_p99,draw_calls,triangles,pipeline_binds,descriptor_binds,uploaded_kb,"
		          "culled,video_memory_mb,peak_memory_mb,present\n";

		FramebufferSpecification spec;
		spec.Width = 1920;
		spec.Height = 1080;
		m_Target = Framebuffer::Create(spec);
		// No waiting for the screen: that would hide how long a frame really takes.
		Renderer::GetDevice()->GetSwapchain().SetUncapped(true);
	}

	void OnUpdate(float) override
	{
		using namespace Pillar;
		if (m_Done)
			return;
		if (!m_File.is_open())
		{
			MeasurePreloading();
			return;
		}

		// Times arrive a few frames late, so each result is matched to its frame.
		const FrameStats& stats = Renderer::GetStats();
		if (stats.Frame >= m_FirstFrame && stats.Frame < m_FirstFrame + m_Frames && stats.Frame != m_LastStats)
		{
			m_Results.push_back(stats);
			m_LastStats = stats.Frame;
		}
		// A GPU that had little to do runs slowly to save power, and needs a moment to speed up.
		if (m_FrameOfRun == 0)
			m_RunStart = std::chrono::steady_clock::now();
		else if (m_FrameOfRun == WarmUpFrames && std::chrono::steady_clock::now() - m_RunStart < std::chrono::milliseconds(300))
			--m_FrameOfRun;
		if (m_FrameOfRun == WarmUpFrames)
			m_FirstFrame = Renderer::GetFrameIndex();
		if (m_FrameOfRun > WarmUpFrames + m_Frames && (stats.Frame >= m_FirstFrame + m_Frames || m_FrameOfRun > WarmUpFrames + m_Frames + 30))
		{
			WriteRow();
			if (!NextRun())
				return;
		}

		SceneCase& current = m_Scenes[m_SceneIndex];
		if (!m_Scene)
		{
			m_Scene = std::make_unique<Scene>();
			current.Build(*m_Scene);
			PIL_INFO("{}", current.Name);
		}
		if (m_FrameOfRun == 0)
		{
			ResetOptions();
			current.Variants[m_Variant].Apply();
		}

		// The path starts over in every run, so that all of them draw the same frames.
		const float time = static_cast<float>(std::max(m_FrameOfRun - WarmUpFrames, 0)) / m_Frames;
		if (current.Update)
			current.Update(*m_Scene, time);
		RenderPassInfo pass;
		pass.Target = m_Target.get();
		pass.ClearColor = pass.ClearDepth = true;
		pass.ClearColorValue = { 0.1f, 0.12f, 0.15f, 1.0f };
		SceneRenderer::Render(*m_Scene, current.View(time), pass);
		++m_FrameOfRun;
	}

private:
	struct Variant
	{
		std::string Name;
		std::function<void()> Apply = [] {};
	};

	struct SceneCase
	{
		std::string Name;
		std::vector<Variant> Variants;
		std::function<void(Pillar::Scene&)> Build;
		std::function<Pillar::SceneView(float)> View;
		std::function<void(Pillar::Scene&, float)> Update;
	};

	struct Totals
	{
		std::string Scene, Variant;
		std::vector<double> Cpu, Gpu; // One number per round
	};

	static constexpr int WarmUpFrames = 20;

	static void ResetOptions()
	{
		Pillar::Renderer::GetOptions() = {};
		Pillar::Renderer3D::GetOptions() = {};
	}

	// ---- Scenes ----

	void AddScenes()
	{
		using namespace Pillar;
		static auto& options = Renderer3D::GetOptions();
		const Variant normal{ "normal" };
		const Variant noCulling{ "no culling", [] { options.Culling = false; } };
		const Variant noInstancing{ "no instancing", [] { options.Instancing = false; } };
		const Variant noDetail{ "no detail levels", [] { options.DetailLevels = false; } };
		const Variant smallTarget{ "small target", [] { options.SmallTarget = true; } };
		const Variant halfSize{ "half resolution", [] { options.Resolution = 0.5f; } };
		const Variant noShadows{ "no shadows", [] { options.Shadows = false; } };
		const Variant jagged{ "jagged edges", [] { options.Samples = 1; } };

		const Variant noMapping{ "no mapped buffers", [] { Renderer::GetOptions().MappedBuffers = false; } };
		const Variant noStateCache{ "no state cache", [] { Renderer::GetOptions().StateCache = false; } };

		const Variant fourCorners{ "4 corners a sprite", [] { Renderer::GetOptions().InstancedSprites = false; } };
		std::vector<Variant> sprites{ normal, fourCorners }, materials{ normal, noInstancing };
		if (Renderer::GetAPI() == RendererAPI::OpenGL) // On Vulkan these change nothing.
		{
			sprites.push_back(noMapping);
			materials.insert(materials.end(), { noStateCache, noMapping });
		}

		for (const int count : { 10000, 100000 })
		{
			m_Scenes.push_back({ "sprites " + std::to_string(count / 1000) + "k", sprites,
				[=](Scene& scene) { BuildSprites(scene, count); }, &ViewSprites });
		}
		m_Scenes.push_back({ "sprites 100k, 1% in view", { normal, noCulling },
			[](Scene& scene) { BuildSprites(scene, 100000); }, [](float time) {
				SceneView view = ViewSprites(time);
				view.Projection = OrthographicProjection(-6.4f, 6.4f, -3.6f, 3.6f, -200.0f, 200.0f);
				return view;
			} });
		m_Scenes.push_back({ "cubes 10k, 1 material", { normal, noCulling, noInstancing, noShadows, jagged },
			[](Scene& scene) { BuildCubes(scene, 10000, 1); }, &ViewField });
		m_Scenes.push_back({ "cubes 10k, 100 lamps", { normal },
			[](Scene& scene) { BuildCubes(scene, 10000, 1); AddLamps(scene, 100); }, &ViewField });
		for (const int count : { 1, 500 })
			m_Scenes.push_back({ "cubes 100k, " + std::to_string(count) + (count == 1 ? " material" : " materials"), { normal, noShadows },
				[=](Scene& scene) { BuildCubes(scene, 100000, count, 640.0f); }, &ViewField });
		m_Scenes.push_back({ "cubes 10k, 500 materials", materials,
			[](Scene& scene) { BuildCubes(scene, 10000, 500); }, &ViewField });
		for (const int moving : { 0, 10, 100 })
		{
			m_Scenes.push_back({ "trees 10k, " + std::to_string(moving) + "% moving", { normal },
				&BuildTrees, &ViewField, [=](Scene& scene, float time) { MoveTrees(scene, time, moving); } });
		}
		m_Scenes.push_back({ "detailed meshes 3k", { normal, noDetail, noShadows, jagged }, &BuildDetailed, &ViewField });
		m_Scenes.push_back({ "large surfaces", { normal, smallTarget, halfSize, noShadows, jagged }, &BuildSurfaces, &ViewSurfaces });
		if (const std::string model = GetArgument("--model", ""); !model.empty())
			m_Scenes.push_back({ "model x 400", { normal, noCulling, noInstancing, noDetail },
				[=](Scene& scene) { BuildModel(scene, model); }, &ViewField });
	}

	// The same "random" numbers on every computer.
	static float Random()
	{
		static uint32_t state = 1;
		state = state * 1664525u + 1013904223u;
		return static_cast<float>(state >> 8) / 16777216.0f;
	}

	static std::shared_ptr<Pillar::Texture2D> MakeTexture(int seed, Pillar::TextureStyle style)
	{
		constexpr uint32_t size = 64;
		std::vector<uint8_t> pixels(size * size * 4);
		for (uint32_t i = 0; i < size * size; ++i)
		{
			const bool dark = ((i % size) / 8 + (i / size) / 8) % 2 != 0;
			for (int channel = 0; channel < 3; ++channel)
				pixels[i * 4 + channel] = static_cast<uint8_t>((dark ? 120 : 200) + (seed * (37 + channel * 20)) % 56);
			pixels[i * 4 + 3] = 255;
		}
		Pillar::TextureImportSettings settings;
		settings.Style = style;
		Pillar::TextureSettings filter;
		filter.Mipmaps = style == Pillar::TextureStyle::Smooth;
		if (filter.Mipmaps)
			filter.Magnification = Pillar::TextureFilter::Linear;
		return Pillar::Texture2D::Create(Pillar::MakeTextureImage(pixels.data(), size, size, settings), filter);
	}

	static std::vector<Pillar::AssetID> MakeMaterials(int count)
	{
		using namespace Pillar;
		std::vector<AssetID> textures;
		for (int i = 0; i < std::min(count, 32); ++i)
			textures.push_back(AssetRegistry::Get().Add(MakeTexture(i, TextureStyle::Smooth)));
		std::vector<AssetID> materials;
		for (int i = 0; i < count; ++i)
		{
			MaterialData data;
			data.BaseColor = { 0.4f + Random() * 0.6f, 0.4f + Random() * 0.6f, 0.4f + Random() * 0.6f, 1.0f };
			data.BaseColorTexture = textures[i % textures.size()];
			data.Roughness = 0.3f + 0.7f * Random();
			materials.push_back(AssetRegistry::Get().Add(Material::Create(data)));
		}
		return materials;
	}

	static void BuildSprites(Pillar::Scene& scene, int count)
	{
		using namespace Pillar;
		std::shared_ptr<Texture2D> textures[4];
		for (int i = 0; i < 4; ++i)
			textures[i] = MakeTexture(i, TextureStyle::PixelArt);
		for (int i = 0; i < count; ++i)
		{
			Entity entity = scene.CreateEntity("Sprite");
			auto& transform = entity.GetComponent<TransformComponent>();
			transform.Position = { Random() * 128.0f - 64.0f, Random() * 72.0f - 36.0f, 0.0f };
			transform.Rotation = glm::angleAxis(Random() * glm::two_pi<float>(), glm::vec3(0, 0, 1));
			auto& sprite = entity.AddComponent<SpriteComponent>();
			sprite.Texture = textures[i % 4];
			sprite.Color = { Random(), Random(), Random(), 1.0f };
			sprite.ZIndex = static_cast<float>(i % 8);
		}
	}

	static Pillar::SceneView ViewSprites(float time)
	{
		const glm::vec3 position(std::sin(time * 6.0f) * 10.0f, 0.0f, 0.0f);
		return { glm::translate(glm::mat4(1.0f), -position), Pillar::OrthographicProjection(-64.0f, 64.0f, -36.0f, 36.0f, -200.0f, 200.0f) };
	}

	// Objects spread over a square.
	static glm::vec3 FieldPosition(int index, int count, float size = 200.0f)
	{
		const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
		return { (index % side + 0.5f) / side * size - size * 0.5f, 0.0f, (index / side + 0.5f) / side * size - size * 0.5f };
	}

	// Turns once around while standing in the middle, so most of the field is out of view.
	static Pillar::SceneView ViewField(float time)
	{
		const glm::vec3 eye(0.0f, 12.0f, 0.0f);
		const float angle = time * glm::two_pi<float>();
		return { glm::lookAt(eye, eye + glm::vec3(std::sin(angle), -0.25f, std::cos(angle)), glm::vec3(0, 1, 0)),
		         Pillar::PerspectiveProjection(glm::radians(60.0f), 16.0f / 9.0f, 0.1f) };
	}

	static void BuildCubes(Pillar::Scene& scene, int count, int materialCount, float size = 200.0f)
	{
		using namespace Pillar;
		const auto materials = MakeMaterials(materialCount);
		for (int i = 0; i < count; ++i)
		{
			Entity entity = scene.CreateEntity("Cube");
			auto& transform = entity.GetComponent<TransformComponent>();
			transform.Position = FieldPosition(i, count, size);
			transform.Rotation = glm::angleAxis(Random() * glm::two_pi<float>(), glm::vec3(0, 1, 0));
			entity.AddComponent<MeshRendererComponent>(BuiltinAssets::Cube).MaterialIDs = { materials[i % materialCount] };
		}
	}

	static void AddLamps(Pillar::Scene& scene, int count)
	{
		using namespace Pillar;
		for (int i = 0; i < count; ++i)
		{
			Entity entity = scene.CreateEntity("Lamp");
			entity.GetComponent<TransformComponent>().Position = FieldPosition(i, count) + glm::vec3(0, 2, 0);
			auto& lamp = entity.AddComponent<LampComponent>();
			lamp.Color = { Random(), Random(), Random() };
			lamp.Range = 15.0f;
		}
	}

	// 1,112 roots with 2 children each, and 3 more below each child: 10,008 objects in 3 levels.
	static void BuildTrees(Pillar::Scene& scene)
	{
		using namespace Pillar;
		const auto material = MakeMaterials(1)[0];
		constexpr int roots = 1112;
		const auto add = [&](Entity parent, const glm::vec3& position, float scale) {
			Entity entity = scene.CreateEntity(parent ? "Part" : "Root");
			auto& transform = entity.GetComponent<TransformComponent>();
			transform.Position = position;
			transform.Scale = glm::vec3(scale);
			entity.AddComponent<MeshRendererComponent>(BuiltinAssets::Cube).MaterialIDs = { material };
			if (parent)
				entity.SetParent(parent, false);
			return entity;
		};
		for (int i = 0; i < roots; ++i)
		{
			const Entity root = add({}, FieldPosition(i, roots), 1.0f);
			for (const float side : { -1.0f, 1.0f })
			{
				const Entity branch = add(root, { side, 1.0f, 0.0f }, 0.6f);
				for (int leaf = -1; leaf <= 1; ++leaf)
					add(branch, { side, 1.0f, static_cast<float>(leaf) }, 0.6f);
			}
		}
	}

	static void MoveTrees(Pillar::Scene& scene, float time, int percent)
	{
		using namespace Pillar;
		if (percent == 0)
			return;
		int index = 0;
		for (auto [entity, transform, tag] : scene.GetRegistry().view<TransformComponent, TagComponent>().each())
			if (index++ % 100 < percent)
				transform.Rotation = glm::angleAxis(time * 6.0f + index, glm::vec3(0, 1, 0));
	}

	// Bumpy balls of 8,000 triangles, most of them far away.
	static void BuildDetailed(Pillar::Scene& scene)
	{
		using namespace Pillar;
		constexpr uint32_t segments = 64, rings = 64;
		const auto point = [](float u, float v) {
			const float around = u * glm::two_pi<float>(), down = v * glm::pi<float>();
			const float radius = 0.8f + 0.06f * std::sin(around * 6.0f) * std::sin(down * 8.0f);
			return glm::vec3(std::cos(around) * std::sin(down), std::cos(down), -std::sin(around) * std::sin(down)) * radius;
		};
		std::vector<MeshVertex> vertices;
		std::vector<uint32_t> indices;
		for (uint32_t ring = 0; ring <= rings; ++ring)
		{
			for (uint32_t segment = 0; segment <= segments; ++segment)
			{
				const glm::vec2 at(static_cast<float>(segment) / segments, static_cast<float>(ring) / rings);
				MeshVertex vertex;
				vertex.Position = point(at.x, at.y);
				const float v = glm::clamp(at.y, 0.01f, 0.99f);
				vertex.Normal = glm::normalize(glm::cross(point(at.x, v + 0.005f) - point(at.x, v - 0.005f),
				                                          point(at.x + 0.005f, v) - point(at.x - 0.005f, v)));
				vertex.TexCoord = { at.x, 1.0f - at.y };
				vertices.push_back(vertex);
				if (ring == rings || segment == segments)
					continue;
				const uint32_t first = ring * (segments + 1) + segment, below = first + segments + 1;
				for (const uint32_t index : { first, below, below + 1, first, below + 1, first + 1 })
					indices.push_back(index);
			}
		}
		const AssetID mesh = AssetRegistry::Get().Add(Mesh::Create(OptimizeMesh(vertices, indices)));
		const auto materials = MakeMaterials(4);
		for (int i = 0; i < 3000; ++i)
		{
			Entity entity = scene.CreateEntity("Ball");
			entity.GetComponent<TransformComponent>().Position = FieldPosition(i, 3000);
			entity.AddComponent<MeshRendererComponent>(mesh).MaterialIDs = { materials[i % 4] };
		}
	}

	// A few large walls behind one another: nearly all the work is in colouring pixels.
	static void BuildSurfaces(Pillar::Scene& scene)
	{
		using namespace Pillar;
		const auto materials = MakeMaterials(8);
		for (int i = 0; i < 8; ++i)
		{
			Entity entity = scene.CreateEntity("Wall");
			auto& transform = entity.GetComponent<TransformComponent>();
			transform.Position = { 0.0f, 0.0f, -4.0f - i };
			transform.Rotation = glm::angleAxis(0.3f + 0.05f * i, glm::normalize(glm::vec3(1, 1, 0)));
			transform.Scale = { 30.0f, 30.0f, 0.1f };
			entity.AddComponent<MeshRendererComponent>(BuiltinAssets::Cube).MaterialIDs = { materials[i] };
		}
	}

	static Pillar::SceneView ViewSurfaces(float time)
	{
		return { glm::translate(glm::mat4(1.0f), glm::vec3(std::sin(time * 6.0f) * 0.5f, 0.0f, 0.0f)),
		         Pillar::PerspectiveProjection(glm::radians(60.0f), 16.0f / 9.0f, 0.1f) };
	}

	static void BuildModel(Pillar::Scene& scene, const std::string& file)
	{
		using namespace Pillar;
		std::string error;
		const auto model = ImportModel(std::filesystem::u8path(file), error);
		if (!model)
		{
			PIL_ERROR("Can't use '{}': {}", file, error);
			return;
		}

		auto& registry = AssetRegistry::Get();
		std::vector<AssetID> meshes, images, materials;
		for (const auto& mesh : model->Meshes)
			meshes.push_back(registry.Add(Mesh::Create(mesh.Data)));
		for (const auto& image : model->Images)
		{
			AssetMeta meta;
			meta.Texture = image.Settings;
			TextureSettings filter;
			filter.Mipmaps = image.Settings.Style == TextureStyle::Smooth;
			if (filter.Mipmaps)
				filter.Magnification = TextureFilter::Linear;
			const auto cooked = ReadCookedTexture(CookTexture(image.File, meta));
			const auto texture = cooked ? Texture2D::Create(*cooked, filter) : nullptr;
			images.push_back(texture ? registry.Add(texture) : AssetID());
		}
		const auto get = [](const std::vector<AssetID>& ids, int index) { return index < 0 ? AssetID() : ids[index]; };
		for (const auto& material : model->Materials)
		{
			MaterialData data = material.Data;
			data.BaseColorTexture = get(images, material.BaseColorImage);
			data.MetallicRoughnessTexture = get(images, material.MetallicRoughnessImage);
			data.NormalTexture = get(images, material.NormalImage);
			data.EmissiveTexture = get(images, material.EmissiveImage);
			materials.push_back(registry.Add(Material::Create(data)));
		}

		for (int copy = 0; copy < 400; ++copy)
		{
			Entity whole = scene.CreateEntity("Model");
			whole.GetComponent<TransformComponent>().Position = FieldPosition(copy, 400);
			std::vector<Entity> parts;
			for (const auto& node : model->Nodes)
			{
				Entity part = scene.CreateEntity(node.Name);
				part.GetComponent<TransformComponent>() = node.Transform;
				part.SetParent(node.Parent < 0 ? whole : parts[node.Parent], false);
				parts.push_back(part);
				if (node.Mesh < 0)
					continue;
				auto& renderer = part.AddComponent<MeshRendererComponent>(meshes[node.Mesh]);
				for (const int material : model->Meshes[node.Mesh].Materials)
					renderer.MaterialIDs.push_back(material < 0 ? BuiltinAssets::DefaultMaterial : materials[material]);
			}
		}
	}

	// ---- Runs ----

	bool NextRun()
	{
		m_FrameOfRun = 0;
		m_FirstFrame = UINT64_MAX - 1000000;
		m_Results.clear();
		SceneCase& current = m_Scenes[m_SceneIndex];
		if (++m_Variant < current.Variants.size())
			return true;
		m_Variant = 0;
		if (++m_Round < m_Rounds)
			return true;
		m_Round = 0;
		m_Scene.reset();
		if (++m_SceneIndex < m_Scenes.size())
			return true;

		m_File.close();
		ResetOptions();
		PrintSummary();
		PIL_INFO("Benchmark finished");
		m_Done = true;
		Pillar::Application::Get().Close();
		return false;
	}

	void WriteRow()
	{
		using namespace Pillar;
		const auto at = [this](float part, auto value) {
			std::vector<double> values;
			for (const FrameStats& stats : m_Results)
				values.push_back(static_cast<double>(value(stats)));
			if (values.empty())
				return 0.0;
			std::sort(values.begin(), values.end());
			return values[static_cast<size_t>(part * (values.size() - 1) + 0.5f)];
		};
		const auto frame = [](const FrameStats& s) { return s.FrameMs; };
		const auto cpu = [](const FrameStats& s) { return s.CpuMs; };
		const auto gpu = [](const FrameStats& s) { return s.GpuMs; };

		PROCESS_MEMORY_COUNTERS memory{ sizeof(memory) };
		GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
		GraphicsDevice& device = *Renderer::GetDevice();
		static constexpr const char* presentModes[] = { "vsync", "mailbox", "immediate" };
#ifdef NDEBUG
		const char* build = "Release";
#else
		const char* build = "Debug";
#endif
		const SceneCase& current = m_Scenes[m_SceneIndex];
		if (at(0.5f, [](const FrameStats& s) { return s.DrawCalls; }) == 0.0)
			PIL_ERROR("Nothing was drawn in '{}', so its times mean nothing", current.Name);
		if (m_Round == 0)
			m_Totals.push_back({ current.Name, current.Variants[m_Variant].Name });
		Totals& totals = m_Totals[m_Totals.size() - (m_Round == 0 ? 1 : current.Variants.size() - m_Variant)];
		totals.Cpu.push_back(at(0.5f, cpu));
		totals.Gpu.push_back(at(0.5f, gpu));

		m_File << std::fixed << std::setprecision(3)
			<< (Renderer::GetAPI() == RendererAPI::Vulkan ? "Vulkan" : "OpenGL") << ",\"" << device.GetAdapterName() << "\"," << build << ",\""
			<< current.Name << "\",\"" << current.Variants[m_Variant].Name << "\"," << m_Round << ',' << m_Results.size() << ','
			<< at(0.5f, frame) << ',' << at(0.99f, frame) << ',' << at(0.5f, cpu) << ',' << at(0.99f, cpu) << ','
			<< at(0.5f, [](const FrameStats& s) { return s.WaitMs; }) << ',' << at(0.5f, gpu) << ',' << at(0.99f, gpu) << ','
			<< std::setprecision(0) << at(0.5f, [](const FrameStats& s) { return s.DrawCalls; }) << ','
			<< at(0.5f, [](const FrameStats& s) { return s.Triangles; }) << ','
			<< at(0.5f, [](const FrameStats& s) { return s.PipelineBinds; }) << ','
			<< at(0.5f, [](const FrameStats& s) { return s.DescriptorBinds; }) << ','
			<< at(0.5f, [](const FrameStats& s) { return s.UploadedBytes / 1024; }) << ','
			<< Renderer3D::GetStats().Culled << ',' << device.QueryVideoMemory().Used / (1024 * 1024) << ','
			<< memory.PeakWorkingSetSize / (1024 * 1024) << ','
			<< presentModes[static_cast<int>(device.GetSwapchain().GetPresentMode())] << std::endl;
	}

	void MeasureLoading()
	{
		using namespace Pillar;
		auto& assets = AssetRegistry::Get();
		struct Load
		{
			std::string Path;
			double Ms;
		};
		std::vector<Load> loads;
		std::error_code error;
		for (const auto& entry : std::filesystem::recursive_directory_iterator(assets.GetRoot(), error))
		{
			const AssetID id = assets.FindByPath(entry.path().lexically_relative(assets.GetRoot()));
			const AssetType type = assets.GetType(id);
			const auto start = std::chrono::steady_clock::now();
			switch (type)
			{
			case AssetType::Texture: assets.GetTexture(id); break;
			case AssetType::Mesh: assets.GetMesh(id); break;
			case AssetType::Audio: assets.GetAudio(id); break;
			case AssetType::Animation: assets.GetAnimation(id); break;
			case AssetType::Material: assets.GetMaterial(id); break;
			default: continue;
			}
			loads.push_back({ assets.GetPath(id), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() });
		}
		std::sort(loads.begin(), loads.end(), [](const Load& a, const Load& b) { return a.Ms > b.Ms; });
		double total = 0.0;
		for (const Load& load : loads)
			total += load.Ms;
		PIL_INFO("{} assets in {:.1f} ms. The slowest:", loads.size(), total);
		for (size_t i = 0; i < std::min<size_t>(loads.size(), 15); ++i)
			PIL_INFO("{:>9.2f} ms  {}", loads[i].Ms, loads[i].Path);

		assets.ReleaseGraphics();
	}

	// The same textures again, this time ahead of their first use and while frames go on.
	void MeasurePreloading()
	{
		using namespace Pillar;
		auto& assets = AssetRegistry::Get();
		const auto now = std::chrono::steady_clock::now();
		const auto since = [now](auto start) { return std::chrono::duration<double, std::milli>(now - start).count(); };
		constexpr int quietFrames = 20;
		if (++m_FrameOfRun < quietFrames)
			return;
		if (m_FrameOfRun == quietFrames)
		{
			m_RunStart = now;
			assets.Preload(assets.List(AssetType::Texture));
		}
		else
			m_LongestFrame = std::max(m_LongestFrame, since(m_LastFrame));
		m_LastFrame = now;
		if (assets.GetPreloadCount())
			return;
		PIL_INFO("All textures in the background: {:.1f} ms over {} frames. The longest frame took {:.1f} ms",
		         since(m_RunStart), m_FrameOfRun - quietFrames, m_LongestFrame);
		m_Done = true;
		Application::Get().Close();
	}

	// One line per variant: the middle of its rounds, and the change against the first variant.
	void PrintSummary() const
	{
		const auto middle = [](std::vector<double> values) {
			std::sort(values.begin(), values.end());
			return values[values.size() / 2];
		};
		PIL_INFO("{:<28} {:<18} {:>10} {:>10} {:>10} {:>10}", "scene", "variant", "CPU ms", "GPU ms", "CPU", "GPU");
		const Totals* first = nullptr;
		for (const Totals& totals : m_Totals)
		{
			if (!first || first->Scene != totals.Scene)
				first = &totals;
			const double cpu = middle(totals.Cpu), gpu = middle(totals.Gpu);
			const auto change = [&](double value, double base) {
				return &totals == first || base <= 0.0 ? std::string("-") : fmt::format("{:+.0f}%", (value / base - 1.0) * 100.0);
			};
			PIL_INFO("{:<28} {:<18} {:>10.3f} {:>10.3f} {:>10} {:>10}", totals.Scene, totals.Variant, cpu, gpu,
			         change(cpu, middle(first->Cpu)), change(gpu, middle(first->Gpu)));
		}
	}

	// ---- Arguments ----

	static bool HasArgument(const char* name)
	{
		const auto& arguments = Pillar::Application::GetArguments();
		return std::find(arguments.begin(), arguments.end(), name) != arguments.end();
	}

	static std::string GetArgument(const char* name, const char* fallback)
	{
		const auto& arguments = Pillar::Application::GetArguments();
		const auto found = std::find(arguments.begin(), arguments.end(), name);
		return found != arguments.end() && found + 1 != arguments.end() ? *(found + 1) : fallback;
	}

	std::vector<SceneCase> m_Scenes;
	std::unique_ptr<Pillar::Scene> m_Scene;
	std::shared_ptr<Pillar::Framebuffer> m_Target;
	std::ofstream m_File;
	std::vector<Pillar::FrameStats> m_Results;
	std::vector<Totals> m_Totals;
	int m_Rounds = 5, m_Frames = 120;
	size_t m_SceneIndex = 0, m_Variant = 0;
	int m_Round = 0, m_FrameOfRun = 0;
	std::chrono::steady_clock::time_point m_RunStart, m_LastFrame;
	double m_LongestFrame = 0.0;
	uint64_t m_FirstFrame = UINT64_MAX - 1000000, m_LastStats = 0;
	bool m_Done = false;
};
