#include "Lab.h"

#include "Pillar.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Renderer/LiveShaders.h"
#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/Texture.h"

#include <glm/gtc/constants.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>

using namespace Pillar;
using nlohmann::json;

namespace {

	json ReadJson(const std::filesystem::path& file)
	{
		std::ifstream in(file);
		return in ? json::parse(in, nullptr, false) : json();
	}

	std::filesystem::file_time_type GetTime(const std::filesystem::path& path)
	{
		std::error_code error;
		const auto time = std::filesystem::last_write_time(path, error);
		return error ? std::filesystem::file_time_type{} : time;
	}

	json ToJson(const LightXray& xray)
	{
		return { { "shows", static_cast<int>(xray.Shows) }, { "whiteWalls", xray.WhiteWalls }, { "lamps", xray.Lamps }, { "rays", xray.Rays }, { "raysPerLamp", xray.RaysPerLamp },
			     { "rayBounces", xray.RayBounces }, { "spot", xray.Spot }, { "spotEye", { xray.SpotEye.x, xray.SpotEye.y, xray.SpotEye.z } }, { "spotWay", { xray.SpotWay.x, xray.SpotWay.y, xray.SpotWay.z } },
			     { "points", xray.Points }, { "box", xray.Box }, { "pointRays", xray.PointRays }, { "dims", xray.Dims }, { "throughWalls", xray.ThroughWalls } };
	}
	// What isn't there stays.
	void FromJson(const json& from, LightXray& xray)
	{
		if (!from.is_object())
			return;
		xray.Shows = static_cast<LightXray::Light>(std::clamp(from.value("shows", static_cast<int>(xray.Shows)), 0, static_cast<int>(LightXray::Light::Air)));
		xray.WhiteWalls = from.value("whiteWalls", xray.WhiteWalls);
		xray.Lamps = from.value("lamps", xray.Lamps);
		xray.Rays = from.value("rays", xray.Rays);
		xray.RaysPerLamp = std::clamp(from.value("raysPerLamp", xray.RaysPerLamp), 1u, 256u);
		xray.RayBounces = std::min(from.value("rayBounces", xray.RayBounces), 4u);
		xray.Spot = from.value("spot", xray.Spot);
		xray.Points = from.value("points", xray.Points);
		xray.Box = from.value("box", xray.Box);
		xray.PointRays = from.value("pointRays", xray.PointRays);
		xray.Dims = from.value("dims", xray.Dims);
		xray.ThroughWalls = from.value("throughWalls", xray.ThroughWalls);
		for (auto [key, place] : { std::pair("spotEye", &xray.SpotEye), std::pair("spotWay", &xray.SpotWay) })
			if (const auto found = from.find(key); found != from.end() && found->is_array() && found->size() == 3)
				*place = { (*found)[0], (*found)[1], (*found)[2] };
	}

	const char* GetName(Lab::Shows shows) { return shows == Lab::Shows::Now ? "now" : shows == Lab::Shows::Before ? "before" : "both"; }
	Lab::Shows GetShows(const std::string& name) { return name == "before" ? Lab::Shows::Before : name == "both" ? Lab::Shows::Both : Lab::Shows::Now; }

}

Lab::Lab(std::filesystem::path folder) : m_Folder(std::move(folder))
{
	m_Window.Init(16, 16);
	m_Window.AddEffect(m_Split);
	m_Files = Place::FindAll(m_Folder / "places");
	for (const auto& file : m_Files)
		m_Titles.push_back(ReadJson(file).value("title", file.stem().u8string()));
	m_Live = std::make_unique<LiveWork>(std::vector<std::filesystem::path>{ "models/Lab" });
	m_Live->OnNews = [this](const std::string& text) { Say(text); };
	m_Live->OnFiles = [this](const std::vector<std::filesystem::path>& files) {
		const bool isHere = m_Place && std::any_of(files.begin(), files.end(), [&](const auto& file) {
			return std::any_of(m_Place->ModelFolders.begin(), m_Place->ModelFolders.end(), [&](const auto& folder) { return file.generic_u8string().rfind(folder.generic_u8string() + "/", 0) == 0; });
		});
		if (isHere)
			Reload();
		Say(std::to_string(files.size()) + (files.size() == 1 ? " file" : " files") + " of the models changed" + (isHere ? "" : ", but not of this place"));
	};

	const char* pictures = std::getenv("LAB_PICTURES");
	const char* film = std::getenv("LAB_FILM");
	const char* place = std::getenv("LAB_PLACE");
	const char* order = std::getenv("LAB_DO");
	m_OrderTime = GetTime(m_Folder / "do.json");
	if (pictures || film || place || order)
	{
		Enter(place ? FindPlace(place) : 0);
		if (order && !std::getenv("LAB_TIMES"))
			Do(ReadJson(std::filesystem::u8path(order)));
	}
	else
	{
		// What was prepared while the lab was closed is still news.
		const bool isNew = m_OrderTime > GetTime(m_Folder / "session.json");
		if (!LoadSession())
			Enter(0);
		if (isNew && m_OrderTime != std::filesystem::file_time_type{})
			Do(ReadJson(m_Folder / "do.json"));
	}
	if (std::getenv("LAB_TIMES")) // Views times orders, and then it closes. LAB_DO can hold a list of orders.
	{
		const char* only = std::getenv("LAB_VIEW");
		const json orders = order ? ReadJson(std::filesystem::u8path(order)) : json::object();
		m_Times.emplace();
		m_Times->Orders = orders.is_array() ? orders.get<std::vector<json>>() : std::vector<json>{ orders };
		m_Times->View = only ? std::max(std::atoi(only), 1) - 1 : 0;
		m_Times->LastView = only ? m_Times->View : std::max<size_t>(m_Place->Views.size(), 1) - 1;
		m_ClosesAfterJobs = true;
		Application::Get().GetWindow().SetVSync(false);
	}
	if (pictures) // All views of one place or of all of them, and then it closes.
	{
		const char* only = std::getenv("LAB_VIEW"); // Counted from 1
		for (size_t i = 0; i < m_Files.size(); ++i)
			if (!place || i == m_Number)
			{
				const size_t views = Place::Read(m_Files[i]).value("views", json::array()).size();
				for (size_t view = 0; view < std::max<size_t>(views, 1); ++view)
					if (!only || std::atoi(only) == static_cast<int>(view) + 1)
						m_Jobs.push_back({ i, view, std::filesystem::u8path(pictures) / (m_Files[i].stem().u8string() + " " + std::to_string(view + 1) + ".png") });
			}
		m_ClosesAfterJobs = true;
		Application::Get().GetWindow().SetVSync(false);
	}
	else if (film)
	{
		const char* seconds = std::getenv("LAB_FILM_FOR");
		const char* height = std::getenv("LAB_FILM_HEIGHT");
		m_FilmFor = seconds ? std::strtof(seconds, nullptr) : 10.0f;
		m_Film.Start(film, height ? std::atoi(height) : 1080);
		if (std::getenv("LAB_TOUR"))
		{
			m_Tour = 0.0f;
			m_TourPace = static_cast<float>(m_Place->Views.size() - 1) / m_FilmFor;
		}
		Application::Get().GetWindow().SetVSync(false);
	}
	if (const char* keys = std::getenv("LAB_KEYS"))
		Keys::Read(keys);
}

Lab::~Lab()
{
	if (!m_ClosesAfterJobs && m_FilmFor == 0.0f && !std::getenv("LAB_PLACE"))
		SaveSession();
	m_You.LetGo();
	m_Film.Stop();
	m_Things.reset();
	m_Place.reset();
	m_Stage.reset();
	m_Window.Shutdown();
}

void Lab::Say(const std::string& text, float seconds)
{
	PIL_INFO("{}", text);
	m_News.push_back({ text, seconds });
	if (m_News.size() > 6)
		m_News.erase(m_News.begin());
}

size_t Lab::FindPlace(const std::string& name) const
{
	for (size_t i = 0; i < m_Files.size(); ++i)
		if (m_Files[i].stem().u8string() == name)
			return i;
	const int number = std::atoi(name.c_str());
	return number > 0 && static_cast<size_t>(number) <= m_Files.size() ? number - 1 : 0;
}

void Lab::Enter(size_t number, const json& things)
{
	m_You.LetGo();
	m_Things.reset();
	m_Place.reset();
	m_Stage.reset(); // The last one has to be gone first.
	m_Tour.reset();
	m_Number = number;
	m_Stage = std::make_unique<Stage>();
	m_Place = std::make_unique<Place>();
	const auto file = number < m_Files.size() ? m_Files[number] : std::filesystem::path();
	if (!m_Place->Load(*m_Stage, file))
		PIL_WARN("{}", m_Place->GetProblem());
	m_PlaceTime = GetTime(file);
	m_Things = std::make_unique<Things>(*m_Stage, *m_Place);
	m_You = {};
	m_You.Load(*m_Stage, *m_Place);
	m_You.Pace = m_Place->Flies ? 4.0f : 1.0f;
	m_Now = m_Before = m_Place->Usual;
	m_Photo.reset();
	m_Costs.clear();
	m_Stage->Update(1.0f / 60.0f); // Now the physics knows where the ground is.
	m_Things->FromJson(things.is_array() ? things : ReadJson(file).value("things", json::array()));
	GoTo(0);
}

void Lab::Reload()
{
	const Look now = m_Now, before = m_Before;
	const glm::vec3 eye = m_You.GetEye();
	const float yaw = m_You.GetYaw(), pitch = m_You.GetPitch(), field = m_You.FieldOfView;
	const bool flies = m_You.IsFlying();
	const size_t view = m_View;
	const auto photo = m_Photo;
	Enter(m_Number, m_Things->ToJson());
	// Groups that are new keep what the file says about them.
	const auto merge = [&](const Look& look) {
		Look result = look;
		for (const auto& [name, lamp] : m_Place->Usual.LampGroups)
			result.LampGroups.emplace(name, lamp);
		return result;
	};
	m_Now = merge(now);
	m_Before = merge(before);
	m_Photo = photo;
	m_View = view;
	m_You.PutAt(eye, yaw, pitch);
	m_You.FieldOfView = field;
	m_You.SetFlying(flies);
}

void Lab::GoTo(size_t view)
{
	if (view >= m_Place->Views.size())
		return;
	m_View = view;
	const Place::View& one = m_Place->Views[view];
	m_You.SetFlying(true);
	m_You.PutAt(one.Eye, one.Target);
	m_You.FieldOfView = one.FieldOfView;
	m_NowWatcher.Sees = m_BeforeWatcher.Sees = m_NowWatcher.KnowsLight = m_BeforeWatcher.KnowsLight = false; // As if you had been there for a while.
}

void Lab::Reset(bool everyPlace)
{
	LastReset last{ GetSession(), {} };
	for (size_t place = 0; place < m_Files.size(); ++place)
	{
		if (!everyPlace && place != m_Number)
			continue;
		const auto file = Place::GetSavedFile(m_Files[place]);
		std::ifstream in(file, std::ios::binary);
		if (!in)
			continue;
		last.Files.push_back({ file, std::string(std::istreambuf_iterator<char>(in), {}) });
		in.close();
		std::error_code error;
		std::filesystem::remove(file, error);
	}
	Enter(m_Number);
	m_Shows = Shows::Now;
	m_Line = 0.5f;
	m_Difference = 0.0f;
	m_IsStill = false;
	m_Message.clear();
	m_LastReset = std::move(last);
	Say(everyPlace ? "All places are as they came" : "This place is as it came");
}

void Lab::TakeBackReset()
{
	if (!m_LastReset)
		return;
	const LastReset last = *std::exchange(m_LastReset, {});
	for (const auto& [file, text] : last.Files)
		std::ofstream(file, std::ios::binary) << text;
	Enter(FindPlace(last.Session.value("place", std::string())), last.Session.value("things", json::array()));
	LoadSession(last.Session);
	Say("Everything is as it was before the reset");
}

void Lab::Do(const json& order)
{
	if (!order.is_object())
	{
		if (!order.is_null())
			Say("do.json can't be read");
		return;
	}
	if (const auto place = order.find("place"); place != order.end())
		if (const size_t number = FindPlace(place->is_string() ? place->get<std::string>() : place->dump()); number != m_Number || order.value("again", false))
			Enter(number);
	if (order.value("clear", false))
		Enter(m_Number, json::array());
	if (const int view = order.value("view", 0); view > 0)
		GoTo(static_cast<size_t>(view) - 1);
	if (const auto eye = order.find("eye"); eye != order.end() && eye->size() == 3)
	{
		const json target = order.value("target", json::array({ 0, 0, 0 }));
		m_You.SetFlying(true);
		m_You.PutAt({ (*eye)[0], (*eye)[1], (*eye)[2] }, { target[0], target[1], target[2] });
	}
	if (order.value("beforeIsNow", false))
		m_Before = m_Now, m_Photo.reset();
	if (order.value("usual", false))
		m_Now = m_Before = m_Place->Usual;
	const auto take = [&](const char* key, Look& target) { // One with a name, from the file of the place
		if (const std::string name = order.value(key, std::string()); !name.empty())
			for (const auto& [other, look] : m_Place->Looks)
				if (other == name)
					target = look;
	};
	take("look", m_Now);
	take("beforeLook", m_Before);
	FromJson(order.value("before", json::object()), m_Before);
	FromJson(order.value("now", json::object()), m_Now);
	if (order.contains("show"))
		m_Shows = GetShows(order["show"].get<std::string>());
	m_Line = order.value("line", m_Line);
	m_Difference = order.value("difference", 0.0f);
	m_IsStill = order.value("still", m_IsStill);
	m_Things->FromJson(order.value("things", json::array()));
	if (const auto xray = order.find("xray"); xray != order.end())
	{
		m_Xray = LightXray();
		FromJson(*xray, m_Xray);
		m_HoldsSpot = xray->contains("spotEye");
	}
	if (order.contains("fly"))
		m_You.SetFlying(order["fly"].get<bool>());
	m_Message = order.value("say", std::string());
	if (const std::string renderer = order.value("renderer", std::string()); renderer == "vulkan" || renderer == "opengl")
		if (const RendererAPI api = renderer == "vulkan" ? RendererAPI::Vulkan : RendererAPI::OpenGL; api != Renderer::GetAPI())
			StartAgain(api);
}

void Lab::LookAtOrders()
{
	if (m_NextLook > 0.0f)
		return;
	m_NextLook = 0.25f;
	if (const auto time = GetTime(m_Folder / "do.json"); time != m_OrderTime && time != std::filesystem::file_time_type{})
	{
		m_OrderTime = time;
		Do(ReadJson(m_Folder / "do.json"));
	}
	// Somebody has changed the file of this place. The picture follows, but not what the user is comparing it with.
	if (m_Number < m_Files.size())
		if (const auto time = GetTime(m_Files[m_Number]); time != m_PlaceTime && time != std::filesystem::file_time_type{})
		{
			m_PlaceTime = time;
			if (!ReadJson(m_Files[m_Number]).is_object())
			{
				Say("The file of this place can't be read");
				return;
			}
			Reload();
			m_Now = m_Place->Usual;
			std::error_code error;
			const bool hasOwn = std::filesystem::exists(Place::GetSavedFile(m_Files[m_Number]), error);
			Say(hasOwn ? "The file of this place has changed, but what you have saved counts. A reset shows the new one." : "The file of this place has changed");
		}
}

SceneView Lab::GetView(float shape, const Look& look) const
{
	SceneView view = m_You.GetView(shape);
	view.Exposure = look.Exposure;
	return view;
}

void Lab::Prepare(std::shared_ptr<Framebuffer>& picture, uint32_t width, uint32_t height) const
{
	if (!picture || picture->GetWidth() != width || picture->GetHeight() != height)
		picture = Framebuffer::Create({ width, height });
}

void Lab::Render(const Look& look, Watcher& watcher, const SceneView& view, const std::shared_ptr<Framebuffer>& output)
{
	SceneView eye = view;
	eye.Exposure = look.Exposure;
	eye.Finish.Glow = look.Glow ? look.GlowStrength : 0.0f;
	eye.Finish.GlowWidth = look.GlowWidth;
	eye.Finish.Curve = static_cast<ToneCurve>(look.Curve);
	eye.Finish.FilmContrast = look.FilmContrast;
	eye.Finish.FilmColor = look.FilmColor;
	eye.Finish.HideSteps = look.HideSteps;
	if (look.Corners)
		eye.Corners = { look.CornerShade, look.CornerRadius, look.CornerThickness, look.CornerLamps };
	if (look.Mirrors)
		eye.Mirrors = { look.MirrorStrength, look.MirrorRoughest, look.MirrorReach, look.MirrorSpread };
	if (look.Beams)
		eye.Beams = { look.BeamStrength, look.BeamDust, look.BeamForward, look.BeamUneven, look.BeamReach, look.BeamSun, static_cast<uint32_t>(look.BeamSteps + 0.5f), m_Place->GetTime() };
	if (look.Adapts)
	{
		if (!watcher.Sees)
			watcher.Eye.Forget();
		watcher.Sees = true;
		eye.Adapts = &watcher.Eye;
	}
	if (look.Bounces)
	{
		if (!watcher.KnowsLight)
			watcher.Bounces.Forget();
		BounceLight::Settings& bounces = watcher.Bounces.Use;
		bounces.Strength = look.BounceStrength;
		bounces.Flat = look.BounceFlat;
		bounces.Spacing = look.BounceSpacing;
		bounces.Rays = static_cast<uint32_t>(look.BounceRays + 0.5f);
		eye.Bounces = &watcher.Bounces;
	}
	watcher.KnowsLight = look.Bounces;
	if (!m_HidesXray)
		eye.Xray = m_Xray;
	m_Place->Apply(look, *m_Stage);
	m_Stage->Effects.Output = output;
	m_Stage->Effects.Render(m_Stage->Level, eye, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
	m_Stage->Effects.Output.reset();
	m_Drawn = Renderer3D::GetStats();
}

void Lab::Compose(const SceneView& view, const std::shared_ptr<Framebuffer>& output)
{
	const bool hasPhoto = m_Photo != nullptr;
	if (m_Shows == Shows::Now || (m_Shows == Shows::Before && !hasPhoto))
	{
		const bool isNow = m_Shows == Shows::Now;
		Render(isNow ? m_Now : m_Before, isNow ? m_NowWatcher : m_BeforeWatcher, view, output);
		Watcher& other = isNow ? m_BeforeWatcher : m_NowWatcher;
		other.Sees = other.KnowsLight = false;
		return;
	}
	const uint32_t width = output ? output->GetWidth() : Renderer::GetFrameWidth(), height = output ? output->GetHeight() : Renderer::GetFrameHeight();
	Prepare(m_NowPicture, width, height);
	Render(m_Now, m_NowWatcher, view, m_NowPicture);
	if (hasPhoto)
		m_Split->SetOther(m_Photo);
	else
	{
		Prepare(m_BeforePicture, width, height);
		Render(m_Before, m_BeforeWatcher, view, m_BeforePicture);
		m_Split->SetOther(m_BeforePicture);
	}
	m_Split->OtherIsLeft = true;
	m_Split->Line = m_Shows == Shows::Before ? 2.0f : m_Line;
	m_Split->Difference = m_Shows == Shows::Both ? m_Difference : 0.0f;
	m_Window.Process(m_NowPicture, output);
}

void Lab::HandleKeys()
{
	if (ImGui::GetIO().WantTextInput)
		return;
	const auto pressed = [](int key) { return Keys::JustPressed(key); };
	for (int i = 0; i < 9; ++i)
		if (pressed(PIL_KEY_1 + i))
			GoTo(static_cast<size_t>(i));
	for (int i = 0; i < 5; ++i)
		if (pressed(PIL_KEY_F5 + i) && static_cast<size_t>(i) < m_Files.size())
			Enter(static_cast<size_t>(i));
	if (pressed(PIL_KEY_B))
		m_Shows = m_Shows == Shows::Before ? Shows::Now : Shows::Before;
	if (pressed(PIL_KEY_V))
		m_Shows = m_Shows == Shows::Both ? Shows::Now : Shows::Both;
	if (pressed(PIL_KEY_N))
	{
		m_Before = m_Now;
		m_Photo.reset();
		Say("\"Before\" is now the same as \"now\"");
	}
	if (pressed(PIL_KEY_C))
		NextBulbShadows();
	if (pressed(PIL_KEY_L))
		SwitchXray();
	if (pressed(PIL_KEY_K))
		m_HoldsSpot = !m_HoldsSpot;
	if (pressed(PIL_KEY_T))
		m_Now.LampGroups["torch"].On = !m_Now.LampGroups["torch"].On;
	if (pressed(PIL_KEY_F))
		m_You.SetFlying(!m_You.IsFlying());
	if (pressed(PIL_KEY_P))
		ShowMe();
	if (pressed(PIL_KEY_G))
		m_Things->Grab(m_You);
	if (pressed(PIL_KEY_ENTER))
		m_Things->PutAhead(m_LastKind, m_You);
	if (pressed(PIL_KEY_X) || pressed(PIL_KEY_DELETE))
		if (m_Things->Remove(m_You))
			Reload();
	if (pressed(PIL_KEY_R))
		Reset(false);
	if (pressed(PIL_KEY_Z))
		m_IsStill = !m_IsStill;
	if (pressed(PIL_KEY_H) || pressed(PIL_KEY_F1))
		m_ShowsPanel = !m_ShowsPanel;
	if (pressed(PIL_KEY_M))
		MeasureCosts();
	if (pressed(PIL_KEY_F12))
		TakeAll(false);
	if (pressed(PIL_KEY_ESCAPE))
	{
		if (m_Tour || m_You.HasMouse())
			m_Tour.reset(), m_You.LetGo();
		else
			m_IsDone = true;
	}
	if (m_Shows == Shows::Both && m_You.HasMouse())
		m_Line = std::clamp(m_Line + Input::GetScrollDelta().second * 0.02f, 0.0f, 1.0f);
}

void Lab::Update(float dt)
{
	if (m_Film.IsRunning())
		dt = m_Film.GetStep();
	dt = std::min(dt, 0.1f);
	Keys::Update(dt);
	m_NextLook -= dt;
	for (News& news : m_News)
		news.Left -= dt;
	m_News.erase(std::remove_if(m_News.begin(), m_News.end(), [](const News& news) { return news.Left <= 0.0f; }), m_News.end());

	m_Live->Update();
	m_Pictures.Update();
	if (m_Leaves > 0.0f && (m_Leaves -= dt) <= 0.0f)
	{
		SaveSession();
		if (!m_NextRenderer.empty())
			LiveWork::SetForNextProgram("PILLAR_RENDERER", m_NextRenderer);
		if (m_Live->StartNewProgram())
			m_IsDone = true;
		else
			Say("The new lab doesn't start");
	}
	else if (m_Leaves < 0.0f && m_Live->HasNewProgram() && !m_ClosesAfterJobs && !m_Film.IsRunning())
	{
		Say("There is a new version of the lab. It opens in a moment, at the same spot.");
		m_Leaves = 1.5f;
	}
	if (m_FilmFor == 0.0f && !m_ClosesAfterJobs)
	{
		LookAtOrders();
		if ((m_NextSave -= dt) < 0.0f) // Even if it breaks, nothing is lost.
			m_NextSave = 4.0f, SaveSession();
	}

	HandleKeys();
	NextPicture();
	m_Xray.Time += dt;
	if (m_Tour)
		Tour(dt);
	else
		m_You.Update(dt);
	const float passes = m_IsStill || !m_Jobs.empty() ? 0.0f : dt;
	if (passes > 0.0f)
		m_Place->Update(passes);
	m_Things->Update(passes);
	m_Things->Carry(m_You);
	m_Stage->Update(dt); // You walk even while time stands still.
	m_Things->Follow(passes);
	m_You.Follow(dt);
	for (auto [watcher, look] : { std::pair(&m_NowWatcher, &m_Now), std::pair(&m_BeforeWatcher, &m_Before) })
		if (look->Adapts)
			watcher->Eye.Update(dt, { look->AdaptStrength, look->AdaptNormal, look->AdaptLimit, look->AdaptToBright, look->AdaptToDark });
		else
			watcher->Sees = false;

	const FrameStats& stats = Renderer::GetStats();
	const auto smooth = [](float& value, float now) { value += (now - value) * 0.06f; };
	smooth(m_Picture, dt * 1000.0f);
	smooth(m_Graphics, stats.GpuMs);
	smooth(m_Processor, stats.CpuMs);
	if (m_Cost)
		MeasureCosts();
	if (m_Times)
		MeasureTimes();
}

void Lab::Draw()
{
	if (!m_Jobs.empty() && m_JobWaits == 0)
	{
		const Job job = m_Jobs.front();
		m_Jobs.pop_front();
		Prepare(m_Large, 1920, 1080);
		const SceneView view = GetView(16.0f / 9.0f, m_Now);
		m_HidesXray = !m_ClosesAfterJobs; // These are for comparing how it looks.
		PointXray(view);
		Compose(view, m_Large);
		m_HidesXray = false;
		m_Pictures.Take(*m_Large, job.File);
		PIL_INFO("{}: {} parts, {} lamps, {} with shadows, {} shadow pictures, {} drawn, {} draw calls for those, {:.2f} ms on the graphics card, brightness {:.4f}", job.File.filename().u8string(), m_Drawn.Meshes,
			m_Drawn.Lamps, m_Drawn.LampShadows, m_Drawn.LampMaps, m_Drawn.LampMapsDrawn, m_Drawn.ShadowDrawCalls, Renderer::GetStats().GpuMs, m_NowWatcher.Eye.GetBrightness());
		m_JobWaits = -1;
	}
	if (m_Film.IsRunning())
	{
		Compose(GetView(16.0f / 9.0f, m_Now), m_Film.GetPicture());
		m_Film.Add();
		if (m_Film.GetTime() >= m_FilmFor)
			m_IsDone = true;
		return;
	}
	if (m_Times)
	{
		Prepare(m_Large, 1920, 1080);
		Compose(GetView(16.0f / 9.0f, m_Now), m_Large);
		return;
	}
	const uint32_t width = Renderer::GetFrameWidth(), height = Renderer::GetFrameHeight();
	if (width == 0 || height == 0)
		return;
	const SceneView view = GetView(static_cast<float>(width) / static_cast<float>(height), m_Now);
	PointXray(view);
	Compose(view, nullptr);
}

bool Lab::IsXrayOn() const { return m_Xray.Draws() || m_Xray.Shows != LightXray::Light::All || m_Xray.WhiteWalls; }

void Lab::SwitchXray()
{
	if (IsXrayOn())
	{
		m_LastXray = m_Xray;
		m_Xray.Lamps = m_Xray.Rays = m_Xray.Spot = m_Xray.Points = m_Xray.PointRays = m_Xray.WhiteWalls = false;
		m_Xray.Shows = LightXray::Light::All;
	}
	else if (m_LastXray.Draws() || m_LastXray.Shows != LightXray::Light::All || m_LastXray.WhiteWalls)
		m_Xray = m_LastXray;
	else
		m_Xray.Lamps = m_Xray.Rays = true;
}

void Lab::PointXray(const SceneView& view)
{
	if (m_HoldsSpot)
		return;
	glm::vec2 place(0.0f);
	const ImGuiViewport* window = ImGui::GetMainViewport();
	const ImGuiIO& mouse = ImGui::GetIO();
	if (!m_You.HasMouse() && m_Jobs.empty() && !m_ClosesAfterJobs)
	{
		if (mouse.WantCaptureMouse) // While something in the panel is clicked, it stays where it was.
			return;
		place = { (mouse.MousePos.x - window->Pos.x) / std::max(window->Size.x, 1.0f) * 2.0f - 1.0f, 1.0f - (mouse.MousePos.y - window->Pos.y) / std::max(window->Size.y, 1.0f) * 2.0f };
		if (glm::any(glm::greaterThan(glm::abs(place), glm::vec2(1.0f))))
			place = glm::vec2(0.0f);
	}
	const glm::vec3 way(place.x / view.Projection[0][0], place.y / view.Projection[1][1], -1.0f);
	m_Xray.SpotEye = m_You.GetEye();
	m_Xray.SpotWay = glm::normalize(glm::transpose(glm::mat3(view.View)) * way);
}

// The same way through all views, for a film or for a first look
void Lab::Tour(float dt)
{
	const auto& views = m_Place->Views;
	*m_Tour += dt * m_TourPace;
	if (views.size() < 2 || *m_Tour >= static_cast<float>(views.size() - 1))
	{
		if (!m_Film.IsRunning())
			m_Tour.reset();
		return;
	}
	const int from = static_cast<int>(*m_Tour), last = static_cast<int>(views.size()) - 1;
	const float t = *m_Tour - static_cast<float>(from);
	const auto along = [&](glm::vec3 Place::View::* part) {
		// Catmull and Rom: through all of them, without corners
		const glm::vec3 a = views[std::max(from - 1, 0)].*part, b = views[from].*part, c = views[std::min(from + 1, last)].*part, d = views[std::min(from + 2, last)].*part;
		return 0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t);
	};
	glm::vec3 eye = along(&Place::View::Eye);
	if (!m_Place->HasGround) // The ground has hills, and the way between two views knows nothing about them.
		if (const auto ground = m_Stage->Physics.Raycast(eye + glm::vec3(0.0f, 60.0f, 0.0f), eye - glm::vec3(0.0f, 60.0f, 0.0f), Stage::GroundBit))
			eye.y = std::max(eye.y, ground.Point.y + 0.45f);
	m_You.PutAt(eye, along(&Place::View::Target));
	m_You.FieldOfView = glm::mix(views[from].FieldOfView, views[from + 1].FieldOfView, t);
}

std::filesystem::path Lab::GetPictureFile(size_t place, size_t view) const
{
	return m_Folder / "pictures" / (m_Files[place].stem().u8string() + " " + std::to_string(view + 1) + ".png");
}

void Lab::TakeAll(bool everyPlace)
{
	if (!m_Jobs.empty())
		return;
	SaveSession();
	m_AfterJobs = ReadJson(m_Folder / "session.json");
	for (size_t place = 0; place < m_Files.size(); ++place)
	{
		if (!everyPlace && place != m_Number)
			continue;
		const size_t views = place == m_Number ? m_Place->Views.size() : Place::Read(m_Files[place]).value("views", json::array()).size();
		for (size_t view = 0; view < views; ++view)
		{
			// The last ones stay, for a comparison.
			const auto file = GetPictureFile(place, view), old = file.parent_path() / "last" / file.filename();
			std::error_code error;
			std::filesystem::create_directories(old.parent_path(), error);
			std::filesystem::remove(old, error);
			std::filesystem::rename(file, old, error);
			m_Jobs.push_back({ place, view, file });
		}
	}
	Say(std::to_string(m_Jobs.size()) + " pictures for LookLab/pictures");
}

void Lab::MeasureTimes()
{
	constexpr int Settles = 30, Counts = 40;
	Times& times = *m_Times;
	if (times.Pictures == 0)
	{
		m_Now = m_Before = m_Place->Usual;
		m_Shows = Shows::Now;
		Do(times.Orders[times.Order]);
		GoTo(times.View);
	}
	if (++times.Pictures <= Settles)
		return;
	const FrameStats& stats = Renderer::GetStats();
	times.Graphics += stats.GpuMs / Counts;
	times.Processor += stats.CpuMs / Counts;
	for (const PassStats& pass : stats.Passes)
		times.Passes[pass.Name] += pass.GpuMs / Counts;
	if (times.Pictures < Settles + Counts)
		return;
	std::string passes;
	for (const auto& [name, time] : times.Passes)
		if (time > 0.05)
			passes += fmt::format(", {} {:.2f}", name, time);
	PIL_INFO("Times: view {}, {}: graphics card {:.2f} ms, processor {:.2f} ms, {} lamps with shadows, {} pictures for them, {} drawn{}", times.View + 1, times.Orders[times.Order].value("name", std::string()),
		times.Graphics, times.Processor, m_Drawn.LampShadows, m_Drawn.LampMaps, m_Drawn.LampMapsDrawn, passes);
	times.Pictures = 0;
	times.Graphics = times.Processor = 0.0;
	times.Passes.clear();
	if (++times.Order < times.Orders.size())
		return;
	times.Order = 0;
	if (times.View++ == times.LastView)
	{
		m_Times.reset();
		m_IsDone = true;
	}
}

void Lab::NextPicture()
{
	if (m_Jobs.empty())
	{
		if (m_ClosesAfterJobs && !m_Times && !m_Pictures.IsBusy() && m_JobWaits < 0)
			m_IsDone = true;
		if (!m_AfterJobs.is_null() && m_JobWaits < 0)
		{
			const json before = std::exchange(m_AfterJobs, json());
			const glm::vec3 eye(before["eye"][0], before["eye"][1], before["eye"][2]);
			if (const size_t place = FindPlace(before.value("place", std::string())); place != m_Number)
				Enter(place, before.value("things", json::array())), LoadSession();
			m_You.PutAt(eye, before.value("yaw", 0.0f), before.value("pitch", 0.0f));
			m_You.SetFlying(before.value("flies", true));
			m_You.FieldOfView = before.value("fieldOfView", 60.0f);
		}
		return;
	}
	if (m_JobWaits > 0)
	{
		--m_JobWaits;
		return;
	}
	if (m_JobWaits == 0)
		return; // Draw takes it.
	const Job& job = m_Jobs.front();
	if (job.Place != m_Number)
		Enter(job.Place);
	GoTo(job.View);
	m_Place->SetTime(0.0f); // So that everything hangs where it did last time.
	const char* waits = std::getenv("LAB_WAIT"); // For creatures that have to get to their feet
	m_JobWaits = m_ClosesAfterJobs && waits ? std::atoi(waits) : 8; // Eyes need a few pictures to get used to a place.
}

void Lab::SetPhoto(const std::filesystem::path& file)
{
	std::error_code error;
	m_Photo.reset();
	if (std::filesystem::exists(file, error))
		if (const auto image = Texture2D::ReadImage(file.u8string()))
			m_Photo = Texture2D::Create(*image);
	m_PhotoName = file.filename().u8string();
	if (!m_Photo)
		Say("There is no picture " + m_PhotoName + " yet. F12 takes them.");
}

void Lab::ShowMe()
{
	char name[64];
	const std::time_t now = std::time(nullptr);
	std::tm time{};
#ifdef _WIN32
	localtime_s(&time, &now);
#else
	localtime_r(&now, &time);
#endif
	std::strftime(name, sizeof(name), "%Y-%m-%d %H-%M-%S", &time);
	const auto folder = m_Folder / "shown";
	std::error_code error;
	std::filesystem::create_directories(folder, error);
	Prepare(m_Large, 1920, 1080);
	Compose(GetView(16.0f / 9.0f, m_Now), m_Large);
	m_Pictures.Take(*m_Large, folder / (std::string(name) + ".png"));
	SaveSession();
	std::filesystem::copy_file(m_Folder / "session.json", folder / (std::string(name) + ".json"), std::filesystem::copy_options::overwrite_existing, error);
	Say("Saved. Tell Claude what you see here.");
}

void Lab::SaveSession() const
{
	if (m_Place && m_Jobs.empty())
		std::ofstream(m_Folder / "session.json") << GetSession().dump(1, '\t') << "\n";
}

json Lab::GetSession() const
{
	json session;
	session["place"] = m_Place->Name;
	session["view"] = m_View + 1;
	const glm::vec3 eye = m_You.GetEye(), target = eye + m_You.GetAhead();
	session["eye"] = { eye.x, eye.y, eye.z };
	session["target"] = { target.x, target.y, target.z };
	session["yaw"] = m_You.GetYaw();
	session["pitch"] = m_You.GetPitch();
	session["fieldOfView"] = m_You.FieldOfView;
	session["flies"] = m_You.IsFlying();
	session["shows"] = GetName(m_Shows);
	session["line"] = m_Line;
	session["panel"] = m_ShowsPanel;
	session["still"] = m_IsStill;
	session["xray"] = ToJson(m_Xray);
	session["holdsSpot"] = m_HoldsSpot;
	if (m_Now.Adapts)
		session["brightnessOfWhatYouSee"] = m_NowWatcher.Eye.GetBrightness();
	session["now"] = ToJson(m_Now);
	session["before"] = ToJson(m_Before);
	session["things"] = m_Things->ToJson();
	session["millisecondsOfTheGraphicsCard"] = m_Graphics;
	return session;
}

bool Lab::LoadSession() { return LoadSession(ReadJson(m_Folder / "session.json")); }

bool Lab::LoadSession(const json& session)
{
	if (!session.is_object() || !session.contains("eye"))
		return false;
	if (!m_Place)
		Enter(FindPlace(session.value("place", std::string())), session.value("things", json::array()));
	// What isn't in the file is as in Look(), not as in the place.
	const auto read = [&](const char* key) {
		Look look;
		look.LampGroups = m_Place->Usual.LampGroups;
		FromJson(session.value(key, json::object()), look);
		return look;
	};
	m_Now = read("now");
	m_Before = read("before");
	m_Shows = GetShows(session.value("shows", std::string("now")));
	m_Line = session.value("line", 0.5f);
	m_ShowsPanel = session.value("panel", true);
	m_IsStill = session.value("still", false);
	m_Xray = LightXray();
	FromJson(session.value("xray", json::object()), m_Xray);
	m_HoldsSpot = session.value("holdsSpot", false);
	m_View = static_cast<size_t>(std::max(session.value("view", 1), 1)) - 1;
	const json eye = session["eye"];
	m_You.PutAt({ eye[0].get<float>(), eye[1].get<float>(), eye[2].get<float>() }, session.value("yaw", 0.0f), session.value("pitch", 0.0f));
	m_You.FieldOfView = session.value("fieldOfView", 60.0f);
	m_You.SetFlying(session.value("flies", true));
	return true;
}

void Lab::NextBulbShadows()
{
	const char* names[] = { "Bulbs cast no shadows", "Shadows of bulbs: six flat pictures", "Shadows of bulbs: two bent pictures", "Shadows of bulbs: rays" };
	int way = m_Now.BulbShadows ? m_Now.ShadowWay + 1 : 0;
	do
		way = (way + 1) % 4;
	while (way > 0 && !Renderer3D::Supports(static_cast<BulbShadows>(way - 1)));
	m_Now.BulbShadows = way > 0;
	if (way > 0)
		m_Now.ShadowWay = way - 1;
	m_News.clear();
	Say(names[way]);
}

void Lab::StartAgain(RendererAPI api)
{
	const bool isVulkan = api == RendererAPI::Vulkan;
	m_NextRenderer = isVulkan ? "vulkan" : "opengl";
	Say(isVulkan ? "The lab starts again with Vulkan, at the same spot." : "The lab starts again with OpenGL, at the same spot.");
	m_Leaves = 0.5f;
}

// Draws with and without each switch in turn, and compares how long the graphics card needs. The first call starts it.
void Lab::MeasureCosts()
{
	constexpr int Round = 14, Settles = 6, Rounds = 6; // Its times arrive a few pictures late.
	const auto& entries = GetLookEntries();
	const auto isCounted = [&](const LookEntry& entry) { return (entry.IsSwitch() || entry.IsChoice()) && (!entry.Switch || m_NowBeforeCosts.*entry.Switch); };
	const auto start = [&](size_t entry) {
		m_Cost = Cost();
		m_Cost->Entry = entry;
		if (entry < entries.size())
			m_Cost->Ways.resize(entries[entry].IsChoice() ? entries[entry].Choices.size() : 2);
	};
	if (!m_Cost)
	{
		m_NowBeforeCosts = m_Now;
		m_ShowsBeforeCosts = std::exchange(m_Shows, Shows::Now);
		m_Costs.clear();
		start(std::find_if(entries.begin(), entries.end(), isCounted) - entries.begin());
		Application::Get().GetWindow().SetVSync(false);
		Say("Each switch gets turned off and on, to see what it costs");
		return;
	}
	Cost& cost = *m_Cost;
	const LookEntry& entry = entries[cost.Entry];
	const int ways = static_cast<int>(cost.Ways.size());
	if (cost.Pictures % Round >= Settles)
	{
		Cost::Way& way = cost.Ways[cost.Pictures / Round % ways];
		way.Sum += Renderer::GetStats().GpuMs;
		++way.Count;
	}
	++cost.Pictures;
	const int now = cost.Pictures / Round % ways;
	m_Now = m_NowBeforeCosts;
	if (const auto* choice = std::get_if<int Look::*>(&entry.Value))
		m_Now.**choice = now;
	else
		m_Now.*std::get<bool Look::*>(entry.Value) = now == 0;
	if (cost.Pictures < Round * Rounds / 2 * ways)
		return;
	std::vector<float>& result = m_Costs[entry.Key];
	result.clear();
	for (const Cost::Way& way : cost.Ways)
		result.push_back(way.Sum / std::max(way.Count, 1));
	if (entry.IsSwitch())
		result = { result[0] - result[1] };
	const size_t next = std::find_if(entries.begin() + cost.Entry + 1, entries.end(), isCounted) - entries.begin();
	start(next);
	if (next < entries.size())
		return;
	m_Cost.reset();
	m_Now = m_NowBeforeCosts;
	m_Shows = m_ShowsBeforeCosts;
	Application::Get().GetWindow().SetVSync(true);
	Say("Now each switch says what it costs");
}
