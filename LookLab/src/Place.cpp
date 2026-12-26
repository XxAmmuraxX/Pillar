#include "Place.h"

#include "Stage.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/FogComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Rendering/SkyComponent.h"
#include "Pillar/ECS/Components/Rendering/WetnessComponent.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Utils/AssetManager.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <unordered_map>

using namespace Pillar;
using nlohmann::json;

namespace {

	bool StartsWith(const std::string& text, const char* start) { return text.rfind(start, 0) == 0; }

	glm::vec3 ReadPlace(const json& from, const char* key, const glm::vec3& usual)
	{
		const auto found = from.find(key);
		if (found == from.end() || !found->is_array() || found->size() != 3)
			return usual;
		return { (*found)[0].get<float>(), (*found)[1].get<float>(), (*found)[2].get<float>() };
	}
	json WritePlace(const glm::vec3& place)
	{
		const auto round = [](float value) { return std::round(value * 1000.0) / 1000.0; };
		return { round(place.x), round(place.y), round(place.z) };
	}

	// A lamp that isn't well: mostly bright, with short gaps
	float Unsteady(float time, float phase)
	{
		const auto wave = [&](float speed, float shift) { return std::sin(time * speed + phase * shift); };
		const float slow = wave(2.3f, 1.7f) + wave(3.9f, 4.1f), quick = wave(31.0f, 2.9f) * wave(47.0f, 5.3f);
		const float gap = std::clamp(slow - 0.9f, 0.0f, 1.0f);
		return std::clamp(1.0f - gap * (0.55f + 0.6f * quick) - 0.05f * (1.0f + quick), 0.0f, 1.0f);
	}

}

std::vector<std::filesystem::path> Place::FindAll(const std::filesystem::path& folder)
{
	std::vector<std::pair<double, std::filesystem::path>> found;
	std::error_code error;
	for (const auto& entry : std::filesystem::directory_iterator(folder, error))
	{
		if (entry.path().extension() != ".json")
			continue;
		std::ifstream file(entry.path());
		const json content = json::parse(file, nullptr, false);
		found.push_back({ content.is_object() ? content.value("order", 100.0) : 100.0, entry.path() });
	}
	std::sort(found.begin(), found.end());
	std::vector<std::filesystem::path> files;
	for (auto& [order, path] : found)
		files.push_back(std::move(path));
	return files;
}

std::filesystem::path Place::GetSavedFile(const std::filesystem::path& file)
{
	return file.parent_path().parent_path() / "saved" / file.filename();
}

json Place::Read(const std::filesystem::path& file, bool withSaved)
{
	const auto read = [](const std::filesystem::path& path) {
		std::ifstream in(path);
		return in ? json::parse(in, nullptr, false) : json();
	};
	json place = read(file);
	if (const json saved = withSaved ? read(GetSavedFile(file)) : json(); place.is_object() && saved.is_object())
	{
		for (const char* part : { "views", "look" })
			if (saved.contains(part))
				place[part] = saved[part];
		if (saved.contains("looks") && saved["looks"].is_object()) // The place can have got new ones since then.
			place["looks"].update(saved["looks"]);
	}
	return place;
}

LampLook Place::GuessLook(const std::string& group)
{
	LampLook look;
	if (group == "torch")
	{
		look.Color = { 1.0f, 0.90f, 0.74f };
		look.Strength = 12.0f;
		look.Range = 25.0f;
		look.Size = 0.3f;
		look.Angle = 24.0f;
		look.Edge = 0.7f;
		look.InAir = 0.25f; // It is right next to the eye.
		look.On = false;
	}
	else if (group == "beam")
	{
		look.Color = { 1.0f, 0.95f, 0.88f };
		look.Strength = 14.0f;
		look.Range = 14.0f;
		look.Angle = 32.0f;
	}
	return look;
}

bool Place::Load(Stage& stage, const std::filesystem::path& path)
{
	m_File = path;
	Name = path.stem().u8string();
	m_Json = Read(path);
	if (!m_Json.is_object())
	{
		m_Problem = path.filename().u8string() + " can't be read. Is there a comma missing?";
		m_Json = json::object();
	}
	Title = m_Json.value("title", Name);
	About = m_Json.value("about", std::string());
	Flies = m_Json.value("flies", false);
	HasGround = m_Json.value("ground", true);
	for (const json& view : m_Json.value("views", json::array()))
	{
		View one;
		one.Name = view.value("name", std::string("View ") + std::to_string(Views.size() + 1));
		one.Eye = ReadPlace(view, "eye", one.Eye);
		one.Target = ReadPlace(view, "target", one.Eye + glm::vec3(0.0f, 0.0f, -1.0f));
		one.FieldOfView = view.value("fieldOfView", one.FieldOfView);
		Views.push_back(one);
	}
	if (Views.empty())
		Views.push_back({ "Start" });

	// The light. The model may have brought a sun of its own, which would only be in the way.
	for (const json& name : m_Json.value("models", json::array()))
	{
		const std::string model = name.get<std::string>(), folder = "models/" + model, last = model.substr(model.find_last_of('/') + 1);
		ModelFolders.push_back(std::filesystem::u8path(folder));
		const std::string prefab = AssetManager::GetAssetPath(folder + "/" + last + ".prefab.json");
		std::error_code error;
		Entity root = std::filesystem::exists(std::filesystem::u8path(prefab), error) ? PrefabSerializer(&stage.Level).DeserializeFromFile(prefab) : Entity();
		if (!root)
		{
			m_Problem += "The model " + folder + " isn't there yet. Art/Lab/README.md says how it is made.\n";
			continue;
		}
		const json hidden = m_Json.value("without", json::array());
		std::vector<Entity> gone;
		for (Entity part : stage.Level.GetEntityAndDescendants(root))
		{
			const std::string& tag = part.GetComponent<TagComponent>().Tag;
			if (std::any_of(hidden.begin(), hidden.end(), [&](const json& start) { return StartsWith(tag, start.get<std::string>().c_str()); }))
				gone.push_back(part);
			if (part.HasComponent<DirectionalLightComponent>())
				part.RemoveComponent<DirectionalLightComponent>();
			if (part.HasComponent<LampComponent>()) // Those have no group.
				part.RemoveComponent<LampComponent>();
		}
		for (Entity part : gone)
			if (stage.Level.GetRegistry().valid(part))
				stage.Level.DestroyEntity(part);
		Repaint(stage, root);
		FindMarks(stage, root);
		const json soft = m_Json.value("soft", json::array());
		MakeSolid(root, [&](Entity part) {
			const std::string& tag = part.GetComponent<TagComponent>().Tag;
			return !StartsWith(tag, "Soft") && !StartsWith(tag, "Swing") && std::none_of(soft.begin(), soft.end(), [&](const json& start) { return StartsWith(tag, start.get<std::string>().c_str()); });
		});
	}
	if (HasGround)
		stage.AddBlock({ 0.0f, -1.0f, 0.0f }, { 1000.0f, 1.0f, 1000.0f });

	m_Sun = stage.Level.CreateEntity("Sun of the lab");
	m_Sun.AddComponent<DirectionalLightComponent>();
	m_Air = stage.Level.CreateEntity("Air of the lab");

	for (const Lamp& lamp : m_Lamps)
		Usual.LampGroups.emplace(lamp.Group, GuessLook(lamp.Group));
	Usual.LampGroups.emplace("torch", GuessLook("torch"));
	const Look blank = Usual; // With all groups
	FromJson(m_Json.value("look", json::object()), Usual);
	Original = blank;
	if (const json original = Read(path, false); original.is_object())
		FromJson(original.value("look", json::object()), Original);
	const json looks = m_Json.value("looks", json::object());
	for (const auto& [name, look] : looks.items())
	{
		Look other = blank;
		FromJson(look, other);
		Looks.push_back({ name, std::move(other) });
	}
	SetTime(0.0f);
	return m_Problem.empty();
}

// Copies of some materials of a model, so that the files stay as they are:
//   paint   Other colours, for models that were made for another place
//   glows   What glows as long as a group of lamps is on, such as the glass of a bulb
void Place::Repaint(Stage& stage, Entity model)
{
	AssetRegistry& assets = AssetRegistry::Get();
	const json paints = m_Json.value("paint", json::object()), glows = m_Json.value("glows", json::object());
	std::unordered_map<AssetID, AssetID> others;
	for (Entity part : stage.Level.GetEntityAndDescendants(model))
	{
		if (!part.HasComponent<MeshRendererComponent>())
			continue;
		for (AssetID& id : part.GetComponent<MeshRendererComponent>().MaterialIDs)
		{
			if (const auto known = others.find(id); known != others.end())
			{
				id = known->second;
				continue;
			}
			// models/Lab/Hallway/Bulb.material.json
			std::string name = assets.GetPath(id);
			name = name.substr(name.find_last_of("/\\") + 1);
			name = name.substr(0, name.find(".material"));
			const size_t line = name.rfind(" _ "); // Some have the name of their object in front.
			const auto find = [&](const json& list) { return list.contains(name) || line == std::string::npos ? list.find(name) : list.find(name.substr(line + 3)); };
			const auto paint = find(paints), glow = find(glows);
			if (paint == paints.end() && glow == glows.end())
				continue;
			MaterialData data = assets.GetMaterial(id)->GetData();
			if (paint != paints.end())
			{
				data.BaseColor = glm::vec4(ReadPlace(*paint, "color", data.BaseColor), data.BaseColor.a);
				data.Roughness = paint->value("roughness", data.Roughness);
				data.Metallic = paint->value("metallic", data.Metallic);
				data.EmissiveStrength = paint->value("glow", data.EmissiveStrength);
			}
			auto material = Material::Create(data);
			if (glow != glows.end()) // Its lamp stands for the light that it gives.
			{
				data.GivesLight = false;
				material->SetData(data);
				m_Glows.push_back({ glow->get<std::string>(), material, data.EmissiveStrength });
			}
			id = others[id] = assets.Add(std::move(material));
		}
	}
}

void Place::FindMarks(Stage& stage, Entity model)
{
	const json swings = m_Json.value("swings", json::object());
	std::vector<std::pair<std::string, Entity>> marks;
	for (Entity part : stage.Level.GetEntityAndDescendants(model))
	{
		const std::string tag = part.GetComponent<TagComponent>().Tag;
		const size_t line = tag.find(" | ");
		if (line == std::string::npos)
			continue;
		const std::string kind = tag.substr(0, line), name = tag.substr(line + 3);
		marks.push_back({ name, part });
		if (kind == "Light")
		{
			Lamp lamp;
			lamp.Mark = part;
			// "candle 3" belongs to the group "candle".
			const size_t space = name.find_last_of(' ');
			const bool hasNumber = space != std::string::npos && space + 1 < name.size() && std::all_of(name.begin() + space + 1, name.end(), [](unsigned char c) { return std::isdigit(c); });
			lamp.Group = hasNumber ? name.substr(0, space) : name;
			lamp.Phase = 1.7f * static_cast<float>(m_Lamps.size());
			lamp.Light = stage.Level.CreateEntity("Lamp of the lab");
			lamp.Light.AddComponent<LampComponent>();
			m_Lamps.push_back(lamp);
		}
		else if (kind == "Swing")
		{
			Swing swing;
			swing.Name = name;
			swing.Object = part;
			swing.Hangs = stage.Level.GetWorldPosition(part);
			swing.Rests = part.GetComponent<TransformComponent>().Rotation;
			if (const auto found = swings.find(name); found != swings.end())
			{
				swing.Angle = found->value("angle", swing.Angle);
				swing.Seconds = std::max(found->value("seconds", swing.Seconds), 0.1f);
				swing.Carries = found->value("carries", std::vector<std::string>());
			}
			m_Swings.push_back(std::move(swing));
		}
	}
	for (Swing& swing : m_Swings)
		for (const std::string& name : swing.Carries)
			for (const auto& [other, object] : marks)
				if (other == name && object != swing.Object)
					swing.Others.push_back({ object, stage.Level.ComputeWorldTransform(object) });
}

bool Place::Save() const
{
	json file;
	file["views"] = json::array();
	for (const View& view : Views)
		file["views"].push_back({ { "name", view.Name }, { "eye", WritePlace(view.Eye) }, { "target", WritePlace(view.Target) }, { "fieldOfView", std::round(view.FieldOfView) } });
	file["look"] = ToJson(Usual);
	file["looks"] = json::object();
	for (const auto& [name, look] : Looks)
		file["looks"][name] = ToJson(look);
	const auto path = GetSavedFile(m_File);
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);
	std::ofstream out(path);
	out << file.dump(1, '\t') << "\n";
	return static_cast<bool>(out);
}

void Place::SetTime(float seconds)
{
	m_Time = seconds;
	for (const Swing& swing : m_Swings)
	{
		// Slowly round in an ellipse, as things do that somebody has touched a while ago
		const float turn = glm::two_pi<float>() * seconds / swing.Seconds, angle = glm::radians(swing.Angle);
		const glm::quat tilt = glm::angleAxis(angle * std::sin(turn), glm::vec3(0.0f, 0.0f, 1.0f)) * glm::angleAxis(angle * 0.35f * std::sin(turn * 1.013f + 1.2f), glm::vec3(1.0f, 0.0f, 0.0f));
		Entity(swing.Object).GetComponent<TransformComponent>().Rotation = tilt * swing.Rests;
		const glm::mat4 moves = glm::translate(glm::mat4(1.0f), swing.Hangs) * glm::mat4_cast(tilt) * glm::translate(glm::mat4(1.0f), -swing.Hangs);
		for (const Swing::Along& other : swing.Others)
		{
			const glm::mat4 now = moves * other.Rests;
			auto& transform = Entity(other.Object).GetComponent<TransformComponent>();
			transform.Position = now[3];
			transform.Rotation = glm::normalize(glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(now[0])), glm::normalize(glm::vec3(now[1])), glm::normalize(glm::vec3(now[2])))));
		}
	}
}

void Place::AddLamp(const std::string& group, Entity light)
{
	m_Lamps.push_back({ group, light, Entity(), 1.7f * static_cast<float>(m_Lamps.size()) });
}

void Place::ForgetLamp(Entity light)
{
	m_Lamps.erase(std::remove_if(m_Lamps.begin(), m_Lamps.end(), [&](const Lamp& lamp) { return lamp.Light == light; }), m_Lamps.end());
}

void Place::Apply(const Look& look, Stage& stage) const
{
	// The sun. The strongest directional light is the one whose light from everywhere counts, so it stays even without any.
	Entity sun = m_Sun, air = m_Air;
	auto& light = sun.GetComponent<DirectionalLightComponent>();
	light.Color = look.SunColor;
	light.Intensity = look.Sun ? look.SunStrength : 0.0f;
	light.AmbientColor = look.AmbientColor;
	light.AmbientIntensity = look.Ambient;
	light.CastsShadows = look.SunShadows;
	light.ShadowDistance = look.ShadowDistance;
	const float turn = glm::radians(look.SunTurn), height = glm::radians(look.SunHeight);
	const glm::vec3 toSun(std::sin(turn) * std::cos(height), std::sin(height), -std::cos(turn) * std::cos(height));
	sun.GetComponent<TransformComponent>().Rotation = glm::quatLookAt(-toSun, std::abs(toSun.y) > 0.999f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f));

	// The sky and the air
	if (look.Sky)
	{
		auto& sky = air.HasComponent<SkyComponent>() ? air.GetComponent<SkyComponent>() : air.AddComponent<SkyComponent>();
		sky.ZenithColor = look.SkyZenith;
		sky.HorizonColor = look.SkyHorizon;
		sky.GroundColor = look.SkyGround;
		sky.Intensity = look.SkyStrength;
		sky.SunSize = glm::radians(look.SunSize * 0.5f);
		sky.SunBrightness = look.SunBrightness;
		sky.SunGlow = look.SunGlow;
		sky.Clouds = look.Clouds;
		sky.Time = m_Time;
	}
	else if (air.HasComponent<SkyComponent>())
		air.RemoveComponent<SkyComponent>();
	air.GetComponent<TransformComponent>().Position.y = look.FogHeight;
	if (look.Fog)
	{
		auto& fog = air.HasComponent<FogComponent>() ? air.GetComponent<FogComponent>() : air.AddComponent<FogComponent>();
		fog.Color = look.FogColor;
		fog.Intensity = look.FogStrength;
		fog.Density = look.FogDensity;
		fog.Falloff = look.FogFalloff;
		fog.Start = look.FogStart;
		fog.Most = look.FogMost;
		fog.SunGlow = look.FogSun;
		fog.SunFocus = look.FogFocus;
	}
	else if (air.HasComponent<FogComponent>())
		air.RemoveComponent<FogComponent>();
	if (air.HasComponent<WetnessComponent>())
		air.RemoveComponent<WetnessComponent>();
	if (look.Wet)
	{
		auto& rain = air.AddComponent<WetnessComponent>();
		rain.Amount = look.WetAmount;
		rain.Puddles = look.WetPuddles;
		rain.PuddleSize = look.WetSize;
	}

	for (const Lamp& one : m_Lamps)
	{
		const auto group = look.LampGroups.find(one.Group);
		const LampLook shine = group != look.LampGroups.end() ? group->second : GuessLook(one.Group);
		Entity bulb = one.Light;
		auto& lamp = bulb.GetComponent<LampComponent>();
		lamp.Shape = shine.Angle > 0.0f ? LampShape::Spot : LampShape::Point;
		lamp.Color = shine.Color;
		lamp.Intensity = look.Lamps && shine.On ? shine.Strength * look.LampStrength * glm::mix(1.0f, Unsteady(m_Time, one.Phase), shine.Flicker) : 0.0f;
		lamp.Range = shine.Range;
		lamp.Size = shine.Size;
		lamp.OuterAngle = glm::radians(std::min(shine.Angle, 85.0f));
		lamp.InnerAngle = lamp.OuterAngle * (1.0f - std::clamp(shine.Edge, 0.0f, 1.0f));
		lamp.ShadowStart = shine.Start;
		lamp.InAir = shine.InAir;
		lamp.CastsShadows = shine.Shadows && (shine.Angle > 0.0f ? look.BeamShadows : look.BulbShadows);
		if (one.Mark)
		{
			const glm::mat4 mark = stage.Level.ComputeWorldTransform(one.Mark);
			auto& transform = bulb.GetComponent<TransformComponent>();
			transform.Position = mark[3];
			const glm::vec3 down = -glm::normalize(glm::vec3(mark[1]));
			transform.Rotation = glm::quatLookAt(down, std::abs(down.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f));
		}
	}

	for (const Glow& glow : m_Glows)
	{
		const auto group = look.LampGroups.find(glow.Group);
		const bool isOn = look.Lamps && group != look.LampGroups.end() && group->second.On && group->second.Strength > 0.0f && look.LampStrength > 0.0f;
		// All lamps of a group share a bulb. So it only flickers along where there is just one of them.
		const auto isOwn = [&](const Lamp& one) { return one.Group == glow.Group; };
		const auto lamp = std::find_if(m_Lamps.begin(), m_Lamps.end(), isOwn);
		const bool isAlone = isOn && std::count_if(m_Lamps.begin(), m_Lamps.end(), isOwn) == 1;
		const float steady = isAlone ? glm::mix(1.0f, Unsteady(m_Time, lamp->Phase), group->second.Flicker) : 1.0f;
		MaterialData data = glow.Paint->GetData();
		data.EmissiveStrength = isOn ? glow.Strength * group->second.Bulb * steady : 0.0f;
		glow.Paint->SetData(data);
	}

	auto& options = Renderer3D::GetOptions();
	options.Samples = look.SmoothEdges ? 4 : 1;
	options.DetailLevels = look.DetailLevels;
	options.DepthFirst = look.DepthFirst;
	options.Resolution = look.Sharpness;
	options.Bulbs = static_cast<BulbShadows>(look.ShadowWay);
	options.SoftLampShadows = look.SoftShadows;
	options.KeepLampShadows = look.KeepShadowMaps;
	options.LampShadowDetail = look.ShadowDetail;
	options.LampShadowRays = static_cast<uint32_t>(std::max(look.ShadowRays, 1.0f) + 0.5f);

	ScreenEffects& effects = stage.Effects;
	effects.InkLines->SetEnabled(look.InkLines);
	effects.InkLines->SetThickness(look.InkThickness);
	effects.InkLines->SetFolds(look.InkFolds);
	effects.Stipple->SetEnabled(look.Dots);
	StippleLook dots = effects.Stipple->GetLook();
	if (dots.DotSize != look.DotSize || dots.Exposure != look.DotBrightness || dots.Contrast != look.DotContrast)
	{
		dots.DotSize = look.DotSize;
		dots.Exposure = look.DotBrightness;
		dots.Contrast = look.DotContrast;
		effects.Stipple->SetLook(dots);
	}
	effects.Gradient->SetEnabled(look.Inks && !look.Dots);
	effects.Grayscale->SetEnabled(look.Grey);
	effects.Fringes->SetEnabled(look.Fringes);
	effects.Fringes->SetIntensity(look.FringeStrength);
	effects.Vignette->SetEnabled(look.DarkCorners);
	effects.Vignette->SetIntensity(look.CornerStrength);
}
