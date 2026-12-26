// The lab's panel: everything that can be clicked and pulled

#include "Lab.h"

#include "Pillar.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Pillar;

namespace {

	const ImVec4 Different(1.0f, 0.78f, 0.35f, 1.0f), Quiet(0.62f, 0.64f, 0.68f, 1.0f), Wrong(1.0f, 0.42f, 0.36f, 1.0f);

	// Whether this graphics card can do it, with this graphics API
	bool IsPossible(const LookEntry& entry, int choice)
	{
		return std::string(entry.Key) != "shadowWay" || Renderer3D::Supports(static_cast<BulbShadows>(choice));
	}

	void Explain(const char* text)
	{
		if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("%s", text);
	}

	bool Pick(const char* name, bool isOn)
	{
		if (isOn)
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		const bool isPressed = ImGui::Button(name);
		if (isOn)
			ImGui::PopStyleColor();
		return isPressed;
	}

	// Goes on in the same line if the next button still fits.
	void NextButton(const char* name)
	{
		const float needs = ImGui::CalcTextSize(name).x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
		if (ImGui::GetItemRectMax().x + needs < ImGui::GetWindowPos().x + ImGui::GetContentRegionMax().x)
			ImGui::SameLine();
	}

}

void Lab::DrawPanel()
{
	DrawLabels();
	DrawNews();
	if (!m_ShowsPanel)
		return;
	const ImGuiViewport* window = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos({ window->Pos.x + 14.0f, window->Pos.y + 14.0f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize({ 390.0f, window->Size.y - 28.0f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.86f);
	if (ImGui::Begin("Look lab (H hides this)"))
	{
		DrawPlaces();
		DrawXray();
		DrawComparison();
		const char* section = "";
		bool isOpen = false;
		for (const LookEntry& entry : GetLookEntries())
		{
			if (std::string(section) != entry.Section)
			{
				section = entry.Section;
				const bool isDifferent = std::any_of(GetLookEntries().begin(), GetLookEntries().end(), [&](const LookEntry& other) { return std::string(other.Section) == section && IsDifferent(other, m_Now, m_Before); }) ||
				                         (std::string(section) == "Lamps" && m_Now.LampGroups != m_Before.LampGroups);
				if (isDifferent)
					ImGui::PushStyleColor(ImGuiCol_Text, Different);
				const bool startsOpen = std::string(section) == "Light that bounces" || std::string(section) == "Darker corners" || std::string(section) == "Mirrors" || std::string(section) == "Beams in the air" || std::string(section) == "Eye" || std::string(section) == "Lamps" || std::string(section) == "Sun and sky light" || std::string(section) == "Shadows";
				isOpen = ImGui::CollapsingHeader(section, startsOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
				if (isDifferent)
					ImGui::PopStyleColor();
			}
			if (!isOpen)
				continue;
			DrawEntry(entry);
			if (std::string(entry.Key) == "lampStrength")
				DrawLamps();
		}
		DrawThings();

		ImGui::SeparatorText("What it costs");
		ImGui::Text("%.0f pictures per second", 1000.0f / std::max(m_Picture, 0.1f));
		ImGui::Text("Graphics card %.2f ms, processor %.2f ms", m_Graphics, m_Processor);
		ImGui::Text("%u parts, %u draw calls", m_Drawn.Meshes, m_Drawn.DrawCalls + m_Drawn.ShadowDrawCalls);
		ImGui::Text("%u lamps, %u of them with shadows", m_Drawn.Lamps, m_Drawn.LampShadows);
		if (m_Drawn.LampMaps > 0)
			ImGui::Text("%u shadow pictures, %u of them drawn just now", m_Drawn.LampMaps, m_Drawn.LampMapsDrawn);
		if (m_Drawn.RayThings > 0)
			ImGui::Text("%u parts for rays, %u triangles sorted just now", m_Drawn.RayThings, m_Drawn.RayTriangles);
		if (m_Drawn.BounceRays > 0)
			ImGui::Text("%u rays of the measuring points", m_Drawn.BounceRays);
		const bool isVulkan = Renderer::GetAPI() == RendererAPI::Vulkan;
		ImGui::Text("Drawn with %s", isVulkan ? "Vulkan" : "OpenGL");
		if (GraphicsDevice::IsBackendBuilt(RendererAPI::Vulkan))
		{
			ImGui::SameLine();
			if (ImGui::Button(isVulkan ? "Try OpenGL" : "Try Vulkan"))
				StartAgain(isVulkan ? RendererAPI::OpenGL : RendererAPI::Vulkan);
			Explain("Closes the lab and opens it again, at the same spot with the same settings. Both should look the same. Only Vulkan can send rays.");
		}
		if (ImGui::Button("Measure every switch (M)"))
			MeasureCosts();
		Explain("Turns each switch off and on for a moment, and writes next to it how long the graphics card needs for it");
		ImGui::SeparatorText("Keys");
		ImGui::TextColored(Quiet, "W A S D Q E: move,  Shift: quickly,  Ctrl: slowly\nRight mouse button: look around.  Tab: the mouse looks around until Tab\nF: walk or fly.  T: torch.  C: next kind of bulb shadows\nL: light X-ray.  K: hold its spot\n1 to 9: views.  F5 to F9: places\n"
		                          "B: before or now.  V: both.  N: before becomes like now\nEnter: put the last thing here again.  G: move it.  X: away with it\nR: everything here as it came.  Z: time stands still\nP: show me.  F12: take all pictures\nEsc: leave");
	}
	ImGui::End();
}

void Lab::DrawPlaces()
{
	for (size_t i = 0; i < m_Files.size(); ++i)
	{
		if (i > 0)
			NextButton(m_Titles[i].c_str());
		if (Pick(m_Titles[i].c_str(), i == m_Number) && i != m_Number)
		{
			Enter(i);
			return;
		}
	}
	if (!m_Place->About.empty())
	{
		ImGui::PushTextWrapPos();
		ImGui::TextColored(Quiet, "%s", m_Place->About.c_str());
		ImGui::PopTextWrapPos();
	}
	if (!m_Place->GetProblem().empty())
	{
		ImGui::PushTextWrapPos();
		ImGui::TextColored(Wrong, "%s", m_Place->GetProblem().c_str());
		ImGui::PopTextWrapPos();
	}
	for (size_t i = 0; i < m_Place->Views.size(); ++i)
	{
		const std::string name = std::to_string(i + 1) + " " + m_Place->Views[i].Name;
		if (i > 0)
			NextButton(name.c_str());
		if (Pick(name.c_str(), i == m_View))
			GoTo(i);
	}
	NextButton("+ this one");
	if (ImGui::Button("+ this one"))
	{
		m_Place->Views.push_back({ "View " + std::to_string(m_Place->Views.size() + 1), m_You.GetEye(), m_You.GetEye() + m_You.GetAhead() * 3.0f, m_You.FieldOfView });
		m_View = m_Place->Views.size() - 1;
		m_Place->Save();
		Say("This view is saved");
		m_LastReset.reset();
	}
	Explain("Keeps where you are as one more view of this place");
	NextButton("Tour");
	if (ImGui::Button("Tour"))
		m_Tour = 0.0f, m_TourPace = 0.25f;
	Explain("Flies through all views. Esc stops it.");

	// The same place at night, for example
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Look:");
	const auto look = [&](const char* name, const Look& one, const char* hint) {
		NextButton(name);
		if (Pick(name, AreSame(m_Now, one)))
			m_Now = one;
		Explain(hint);
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
			m_Before = one, m_Photo.reset();
	};
	look("Usual", m_Place->Usual, "As this place is saved. Right mouse button: before = this one");
	for (size_t i = 0; i < m_Place->Looks.size(); ++i)
	{
		ImGui::PushID(static_cast<int>(i));
		look(m_Place->Looks[i].first.c_str(), m_Place->Looks[i].second, "Another look of this place. Right mouse button: before = this one");
		ImGui::PopID();
	}
	bool walks = !m_You.IsFlying();
	if (ImGui::Checkbox("Walk (F)", &walks))
		m_You.SetFlying(!walks);
	ImGui::SameLine();
	ImGui::Checkbox("Time stands still (Z)", &m_IsStill);
	ImGui::SetNextItemWidth(150.0f);
	ImGui::SliderFloat("Zoom", &m_You.FieldOfView, 100.0f, 15.0f, "%.0f degrees");
	if (m_You.IsFlying())
	{
		ImGui::SameLine();
		ImGui::SetNextItemWidth(80.0f);
		ImGui::SliderFloat("Pace", &m_You.Pace, 0.2f, 20.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
	}
}

void Lab::DrawComparison()
{
	ImGui::SeparatorText("Compare");
	const auto choice = [&](const char* name, Shows shows, const char* hint) {
		if (Pick(name, m_Shows == shows))
			m_Shows = shows;
		Explain(hint);
		ImGui::SameLine();
	};
	choice("Before (B)", Shows::Before, "How it was");
	choice("Now", Shows::Now, "How it is");
	choice("Both (V)", Shows::Both, "Before on the left, and now on the right. Pull the line, or turn the mouse wheel.");
	if (ImGui::Button("Before = now (N)"))
		m_Before = m_Now, m_Photo.reset();
	Explain("What you see now is what you compare with from here on.");
	if (ImGui::Button("Undo: now = before"))
		m_Now = m_Before;
	Explain("Takes back everything that is different. A click with the right mouse button takes back one setting.");
	ImGui::SameLine();
	if (ImGui::Button("Last picture"))
		SetPhoto(m_Folder / "pictures" / "last" / GetPictureFile(m_Number, m_View).filename());
	Explain("Compares with the picture of this view that F12 took the time before last. For changes that have no switch");
	if (m_Photo)
	{
		ImGui::SameLine();
		if (ImGui::Button("No picture"))
			m_Photo.reset();
	}
	if (m_Shows == Shows::Both)
	{
		bool shows = m_Difference > 0.0f;
		if (ImGui::Checkbox("Only the difference", &shows))
			m_Difference = shows ? 4.0f : 0.0f;
		Explain("Grey is the same. Brighter means that it is brighter now.");
		if (shows)
		{
			ImGui::SameLine();
			ImGui::SetNextItemWidth(110.0f);
			ImGui::SliderFloat("##difference", &m_Difference, 1.0f, 30.0f, "%.0f times", ImGuiSliderFlags_Logarithmic);
		}
	}
	ImGui::TextUnformatted("Bulb shadows (C):");
	const char* ways[] = { "None", "Six flat", "Two bent", "Rays" };
	for (int way = 0; way < 4; ++way)
	{
		const bool isPossible = way == 0 || Renderer3D::Supports(static_cast<BulbShadows>(way - 1));
		ImGui::SameLine();
		ImGui::BeginDisabled(!isPossible);
		if (Pick(ways[way], way == (m_Now.BulbShadows ? m_Now.ShadowWay + 1 : 0)))
		{
			m_Now.BulbShadows = way > 0;
			if (way > 0)
				m_Now.ShadowWay = way - 1;
		}
		ImGui::EndDisabled();
	}

	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Light bounces off walls:");
	ImGui::BeginDisabled(!BounceLight::IsSupported());
	for (const bool bounces : { false, true })
	{
		ImGui::SameLine();
		if (Pick(bounces ? "On##bounces" : "Off##bounces", m_Now.Bounces == bounces))
			m_Now.Bounces = bounces;
	}
	ImGui::EndDisabled();
	if (!BounceLight::IsSupported())
	{
		ImGui::SameLine();
		ImGui::TextColored(Quiet, "(needs Vulkan)");
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Darker corners:");
	for (const bool corners : { false, true })
	{
		ImGui::SameLine();
		if (Pick(corners ? "On##corners" : "Off##corners", m_Now.Corners == corners))
			m_Now.Corners = corners;
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Mirrors and shiny things:");
	ImGui::BeginDisabled(!BounceLight::IsSupported());
	for (const bool mirrors : { false, true })
	{
		ImGui::SameLine();
		if (Pick(mirrors ? "On##mirrors" : "Off##mirrors", m_Now.Mirrors == mirrors))
			m_Now.Mirrors = mirrors;
	}
	ImGui::EndDisabled();
	if (!BounceLight::IsSupported())
	{
		ImGui::SameLine();
		ImGui::TextColored(Quiet, "(needs Vulkan)");
	}

	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Wet ground:");
	for (const bool wet : { false, true })
	{
		ImGui::SameLine();
		if (Pick(wet ? "On##wet" : "Off##wet", m_Now.Wet == wet))
			m_Now.Wet = wet;
	}

	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Beams in the air:");
	for (const bool beams : { false, true })
	{
		ImGui::SameLine();
		if (Pick(beams ? "On##beams" : "Off##beams", m_Now.Beams == beams))
			m_Now.Beams = beams;
	}

	if (ImGui::Button("Save this look"))
	{
		m_Place->Usual = m_Now;
		if (m_Place->Save())
			Say("Saved. This place looks like that until you reset it.");
		m_LastReset.reset();
	}
	Explain("This place looks like that from now on, also when you come back. A reset brings the original back.");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(120.0f);
	ImGui::InputTextWithHint("##name", "name", m_NewName, sizeof(m_NewName));
	ImGui::SameLine();
	if (ImGui::Button("Keep as") && m_NewName[0])
	{
		auto& looks = m_Place->Looks;
		const auto same = std::find_if(looks.begin(), looks.end(), [&](const auto& one) { return one.first == m_NewName; });
		if (same != looks.end())
			same->second = m_Now;
		else
			looks.push_back({ m_NewName, m_Now });
		m_Place->Save();
		m_LastReset.reset();
		m_NewName[0] = 0;
	}
	Explain("Keeps this look under a name of its own. It then has a button at the top.");
	if (ImGui::Button("Reset this place (R)"))
	{
		Reset(false);
		return;
	}
	Explain("Everything here as it came: the look, the views, and nothing that you have put here. You can take it back.");
	ImGui::SameLine();
	if (ImGui::Button("Reset all"))
	{
		Reset(true);
		return;
	}
	Explain("The same for all five places");
	if (m_LastReset)
	{
		ImGui::SameLine();
		if (ImGui::Button("Take it back"))
		{
			TakeBackReset();
			return;
		}
		Explain("Everything as it was before the reset, with all that you had saved");
	}
	if (ImGui::Button("Show me (P)"))
		ShowMe();
	Explain("Saves a picture with all settings in LookLab/shown, so that Claude can see what you mean");
	ImGui::SameLine();
	if (ImGui::Button("Take all pictures (F12)"))
		TakeAll(false);
	Explain("All views of this place, always the same ones, into LookLab/pictures");
	ImGui::SameLine();
	if (ImGui::Button("of all places"))
		TakeAll(true);
}

// How the light gets to where it is
void Lab::DrawXray()
{
	ImGui::SeparatorText("Light X-ray (L)");
	const auto turn = [](const char* name, bool& isOn, const char* hint) {
		NextButton(name);
		if (Pick(name, isOn))
			isOn = !isOn;
		Explain(hint);
	};
	const bool canRay = BounceLight::IsSupported();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Show:");
	turn("Lamps", m_Xray.Lamps, "A ball where each lamp is, and lines around all that it can reach. The one that you look at says more about itself.");
	ImGui::BeginDisabled(!canRay);
	turn("Rays", m_Xray.Rays, "Light on its way. It leaves the lamps and the sun, bounces off things, and takes their colours with it. The sparks show where it goes.");
	turn("This spot", m_Xray.Spot, "Where one spot gets its light from: the one under the mouse pointer, or in the middle while the mouse looks around");
	turn("Points", m_Xray.Points, "The measuring points for light that bounces. Each ball shows how much light comes to it from each side.");
	turn("Rays of a point", m_Xray.PointRays, "All rays of the measuring point that matters most for the spot, in the colour of the light that they have found");
	ImGui::EndDisabled();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Light:");
	const auto show = [&](const char* name, LightXray::Light light, const char* hint) {
		NextButton(name);
		if (Pick(name, m_Xray.Shows == light))
			m_Xray.Shows = light;
		Explain(hint);
	};
	show("All of it", LightXray::Light::All, "As always");
	show("Only straight", LightXray::Light::Straight, "Only what comes straight from lamps and the sun");
	show("Only bounced", LightXray::Light::Bounced, "Only what comes from walls and from the sky");
	show("Only corners", LightXray::Light::Corners, "Not light at all, but how much of it gets into each corner: white is all of it. Needs the darker corners to be on.");
	show("Only mirrored", LightXray::Light::Mirrored, "Only what mirrors, floors and glass show of what is around them. Needs mirrors to be on.");
	show("Only in the air", LightXray::Light::Air, "Only what dust and fog throw back of the light that passes through them. Needs beams in the air to be on.");
	turn("White walls", m_Xray.WhiteWalls, "As if everything was painted white. Then one only sees the light.");

	if (!canRay)
		ImGui::TextColored(Quiet, "Rays need Vulkan: see \"What it costs\" further down.");
	if (!m_Xray.Draws())
		return;
	const bool needsSpot = m_Xray.Spot || m_Xray.PointRays, needsPoints = m_Xray.Points || m_Xray.PointRays;
	ImGui::PushTextWrapPos();
	if (canRay && needsPoints && !m_Now.Bounces)
	{
		ImGui::TextColored(Different, "There are no measuring points as long as light doesn't bounce off walls.");
		if (ImGui::SmallButton("Switch that on"))
			m_Now.Bounces = true;
	}
	if (canRay && m_Xray.Spot)
		ImGui::TextColored(Quiet, "A line in the colour of its light: this lamp reaches the spot. Red and in pieces: something is in the way there. Light blue: the measuring points that it asks, wider for those that count more.");
	ImGui::PopTextWrapPos();
	if (canRay && needsSpot)
	{
		ImGui::Checkbox("Hold the spot (K)", &m_HoldsSpot);
		Explain("It stays where it is, so that you can walk around it and look at its rays from the side.");
	}
	ImGui::PushItemWidth(150.0f);
	if (canRay && m_Xray.Rays)
	{
		int rays = static_cast<int>(m_Xray.RaysPerLamp), bounces = static_cast<int>(m_Xray.RayBounces);
		ImGui::SliderInt("Rays of each lamp", &rays, 1, 256, "%d", ImGuiSliderFlags_Logarithmic);
		ImGui::SliderInt("How often they bounce", &bounces, 0, 4);
		m_Xray.RaysPerLamp = static_cast<uint32_t>(std::clamp(rays, 1, 256));
		m_Xray.RayBounces = static_cast<uint32_t>(std::clamp(bounces, 0, 4));
	}
	if (canRay && m_Xray.Points)
	{
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Points:");
		const char* names[] = { "All", "Closest", "2", "3", "Farthest" };
		for (int box = -1; box < 4; ++box)
		{
			NextButton(names[box + 1]);
			if (Pick(names[box + 1], m_Xray.Box == box))
				m_Xray.Box = box;
			Explain("There are four boxes of points around you, one inside of the other. Each is twice as large as the one before, and its points are twice as far apart.");
		}
	}
	ImGui::SliderFloat("Darker behind it", &m_Xray.Dims, 0.0f, 1.0f, "%.2f");
	ImGui::SliderFloat("Through walls", &m_Xray.ThroughWalls, 0.0f, 1.0f, "%.2f");
	Explain("How well you see what is behind something");
	ImGui::PopItemWidth();
}

// What the lamps are called, where they are in the picture
void Lab::DrawLampNames()
{
	if (!m_Xray.Lamps || !m_Now.Lamps)
		return;
	const ImGuiViewport* window = ImGui::GetMainViewport();
	const SceneView view = GetView(window->Size.x / std::max(window->Size.y, 1.0f), m_Now);
	struct Name { const Place::Lamp* Lamp; float Distance; ImVec2 At; };
	std::vector<Name> names;
	const Name* ahead = nullptr;
	float best = 0.9f;
	for (const Place::Lamp& lamp : m_Place->GetLamps())
	{
		const auto look = m_Now.LampGroups.find(lamp.Group);
		if (look == m_Now.LampGroups.end() || !look->second.On || look->second.Strength <= 0.0f)
			continue;
		const glm::vec3 place = m_Stage->Level.GetWorldPosition(lamp.Light);
		const glm::vec4 at = view.GetViewProjection() * glm::vec4(place, 1.0f);
		if (at.w > 0.2f && std::abs(at.x) < at.w && std::abs(at.y) < at.w)
			names.push_back({ &lamp, glm::distance(place, m_You.GetEye()), { window->Pos.x + (at.x / at.w * 0.5f + 0.5f) * window->Size.x, window->Pos.y + (0.5f - at.y / at.w * 0.5f) * window->Size.y } });
	}
	std::sort(names.begin(), names.end(), [](const Name& a, const Name& b) { return a.Distance < b.Distance; });
	for (const Name& name : names)
	{
		const float facing = glm::dot(m_Stage->Level.GetWorldPosition(name.Lamp->Light) - m_You.GetEye(), m_You.GetAhead()) / std::max(name.Distance, 1e-3f);
		if (facing > best)
			best = facing, ahead = &name;
	}
	ImDrawList* list = ImGui::GetBackgroundDrawList();
	std::vector<std::pair<ImVec2, ImVec2>> taken; // No name on top of another one
	const auto write = [&](const Name& name, bool isAhead) {
		const LampLook& look = m_Now.LampGroups.at(name.Lamp->Group);
		char text[200];
		if (!isAhead)
			std::snprintf(text, sizeof(text), "%s", name.Lamp->Group.c_str());
		else if (look.Angle > 0.0f)
			std::snprintf(text, sizeof(text), "%s\nstrength %.1f, reaches %.1f m\nbeam of %.0f degrees, %s\n%.1f m from you", name.Lamp->Group.c_str(), look.Strength, look.Range, look.Angle * 2.0f, look.Shadows ? "casts shadows" : "no shadows", name.Distance);
		else
			std::snprintf(text, sizeof(text), "%s\nstrength %.1f, reaches %.1f m\nshines all around, %s\n%.1f m from you", name.Lamp->Group.c_str(), look.Strength, look.Range, look.Shadows ? "casts shadows" : "no shadows", name.Distance);
		const ImVec2 size = ImGui::CalcTextSize(text), at(name.At.x + 14.0f, name.At.y - 8.0f), low(at.x - 5.0f, at.y - 3.0f), high(at.x + size.x + 5.0f, at.y + size.y + 3.0f);
		for (const auto& [otherLow, otherHigh] : taken)
			if (low.x < otherHigh.x && high.x > otherLow.x && low.y < otherHigh.y && high.y > otherLow.y)
				return;
		taken.push_back({ low, high });
		list->AddRectFilled(low, high, IM_COL32(14, 16, 20, isAhead ? 215 : 150), 4.0f);
		list->AddText(at, isAhead ? IM_COL32(255, 250, 240, 255) : IM_COL32(215, 215, 215, 230), text);
	};
	if (ahead)
		write(*ahead, true);
	for (size_t i = 0; i < names.size() && i < 24; ++i)
		if (&names[i] != ahead && names[i].Distance < 25.0f)
			write(names[i], false);
}

void Lab::DrawEntry(const LookEntry& entry)
{
	if ((entry.Switch && !(m_Now.*entry.Switch)) || (entry.Choosing && m_Now.*entry.Choosing != entry.Chosen))
		return;
	const bool isDifferent = IsDifferent(entry, m_Now, m_Before);
	bool isExplained = false;
	ImGui::PushID(entry.Key);
	if (isDifferent)
		ImGui::PushStyleColor(ImGuiCol_Text, Different);
	if (entry.Switch)
		ImGui::Indent(12.0f);
	ImGui::SetNextItemWidth(170.0f);
	if (const auto* on = std::get_if<bool Look::*>(&entry.Value))
	{
		ImGui::Checkbox(entry.Label, &(m_Now.*(*on)));
		if (const auto cost = m_Costs.find(entry.Key); cost != m_Costs.end())
		{
			ImGui::SameLine();
			ImGui::TextColored(Quiet, "%.2f ms", std::max(cost->second[0], 0.0f));
		}
	}
	else if (const auto* choice = std::get_if<int Look::*>(&entry.Value))
	{
		int& now = m_Now.**choice;
		const auto cost = m_Costs.find(entry.Key);
		const auto label = [&](int i) {
			if (!IsPossible(entry, i))
				return entry.Choices[i].Label + std::string(" (not here)");
			char time[32] = "";
			if (cost != m_Costs.end())
				std::snprintf(time, sizeof(time), " (%.2f ms)", cost->second[i]);
			return entry.Choices[i].Label + std::string(time);
		};
		if (entry.Choices.size() == 2) // Then nobody has to open a list to see that there is another one.
		{
			ImGui::BeginGroup();
			ImGui::AlignTextToFramePadding();
			ImGui::Text("%s:", entry.Label);
			for (int i = 0; i < 2; ++i)
			{
				const std::string name = label(i);
				NextButton(name.c_str());
				if (Pick(name.c_str(), i == now))
					now = i;
				Explain(entry.Choices[i].Hint);
				isExplained |= ImGui::IsItemHovered();
			}
			ImGui::EndGroup();
		}
		else if (ImGui::BeginCombo(entry.Label, label(now).c_str()))
		{
			for (int i = 0; i < static_cast<int>(entry.Choices.size()); ++i)
			{
				if (ImGui::Selectable(label(i).c_str(), i == now))
					now = i;
				Explain(entry.Choices[i].Hint);
			}
			ImGui::EndCombo();
		}
		if (!IsPossible(entry, now))
		{
			ImGui::PushTextWrapPos();
			ImGui::TextColored(Wrong, GraphicsDevice::IsBackendBuilt(RendererAPI::Vulkan) && Renderer::GetAPI() != RendererAPI::Vulkan ?
				"OpenGL can't send rays. You see six flat pictures. The lab can start again with Vulkan: see \"What it costs\"." :
				"This graphics card can't send rays. You see six flat pictures.");
			ImGui::PopTextWrapPos();
		}
	}
	else if (const auto* number = std::get_if<float Look::*>(&entry.Value))
		ImGui::SliderFloat(entry.Label, &(m_Now.*(*number)), entry.Low, entry.High, entry.Format, entry.IsFine ? ImGuiSliderFlags_Logarithmic : 0);
	else
		ImGui::ColorEdit3(entry.Label, &(m_Now.*std::get<glm::vec3 Look::*>(entry.Value)).x, ImGuiColorEditFlags_NoInputs);
	if (isDifferent)
		ImGui::PopStyleColor();
	if (!isExplained && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort) && (*entry.Hint || isDifferent))
		ImGui::SetTooltip("%s%s%s", entry.Hint, *entry.Hint && isDifferent ? "\n" : "", isDifferent ? "Not as before. Right mouse button: take it back" : "");
	if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
		Copy(entry, m_Before, m_Now);
	if (std::string_view(entry.Key) == "adaptNormal")
	{
		ImGui::TextColored(Quiet, "You see %.4f, and it lets in %.2f times the light", m_NowWatcher.Eye.GetBrightness(), m_NowWatcher.Eye.GetExposure());
		ImGui::SameLine();
		if (ImGui::SmallButton("Take this"))
			m_Now.AdaptNormal = std::max(m_NowWatcher.Eye.GetBrightness(), entry.Low);
		Explain("From now on, what you see at the moment needs no adjusting.");
	}
	if (entry.Switch)
		ImGui::Unindent(12.0f);
	ImGui::PopID();
}

void Lab::DrawLamps()
{
	if (!m_Now.Lamps)
		return;
	for (auto& [name, lamp] : m_Now.LampGroups)
	{
		const size_t count = std::count_if(m_Place->GetLamps().begin(), m_Place->GetLamps().end(), [&, &group = name](const Place::Lamp& one) { return one.Group == group; });
		if (count == 0)
			continue;
		const auto before = m_Before.LampGroups.find(name);
		const bool isDifferent = before != m_Before.LampGroups.end() && lamp != before->second;
		ImGui::PushID(name.c_str());
		ImGui::Checkbox("##on", &lamp.On);
		ImGui::SameLine();
		ImGui::ColorEdit3("##color", &lamp.Color.x, ImGuiColorEditFlags_NoInputs);
		ImGui::SameLine();
		if (isDifferent)
			ImGui::PushStyleColor(ImGuiCol_Text, Different);
		const bool isOpen = ImGui::TreeNode("##lamps", count > 1 ? "%s (%d)" : "%s", name.c_str(), static_cast<int>(count));
		if (isDifferent)
			ImGui::PopStyleColor();
		if (isDifferent && ImGui::IsItemClicked(ImGuiMouseButton_Right))
			lamp = before->second;
		Explain(isDifferent ? "Not as before. Right mouse button: take it back" : "");
		if (isOpen)
		{
			const auto slide = [](const char* label, float& value, float low, float high, const char* format, const char* hint, bool isFine = true) {
				ImGui::SetNextItemWidth(150.0f);
				ImGui::SliderFloat(label, &value, low, high, format, isFine ? ImGuiSliderFlags_Logarithmic : 0);
				Explain(hint);
			};
			slide("Strength", lamp.Strength, 0.0f, 500.0f, "%.2f", "1 is as bright at a distance of one metre as a sun of strength 1.");
			slide("Reach", lamp.Range, 0.5f, 150.0f, "%.1f m", "Nothing further away gets any of it.");
			slide("Size", lamp.Size, 0.0f, 3.0f, "%.2f m", "Of the glowing part. What comes closer than this hardly gets any brighter.");
			slide("Beam", lamp.Angle, 0.0f, 85.0f, lamp.Angle > 0.0f ? "%.0f degrees" : "all around", "From its middle to its edge. 0 shines all around.", false);
			if (lamp.Angle > 0.0f)
				slide("Soft edge", lamp.Edge, 0.0f, 1.0f, "%.2f", "", false);
			ImGui::Checkbox("Casts shadows", &lamp.Shadows);
			slide("Shadows start at", lamp.Start, 0.005f, 1.0f, "%.3f m", "What is closer to the lamp casts none, such as its own glass.", true);
			slide("In the air", lamp.InAir, 0.0f, 50.0f, "%.2f times", "How much of its light you see on its way through dust and fog, if there are beams in the air. 1 is as for all others.");
			slide("Flickers", lamp.Flicker, 0.0f, 1.0f, "%.2f", "", false);
			slide("Bulb", lamp.Bulb, 0.0f, 500.0f, "%.1f times", "How bright its glowing part looks. It lights nothing, but the brighter it is, the more glow there is around it.");
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
}

void Lab::DrawThings()
{
	if (!ImGui::CollapsingHeader("Put something here", ImGuiTreeNodeFlags_DefaultOpen))
		return;
	bool isFirst = true;
	for (const Things::Kind& kind : Things::GetKinds())
	{
		if (!isFirst)
			NextButton(kind.Label);
		isFirst = false;
		if (ImGui::Button(kind.Label))
		{
			m_LastKind = kind.Name;
			if (!m_Things->PutAhead(kind.Name, m_You))
				Say(std::string("There is no model for it: ") + kind.Label);
		}
		Explain(kind.Hint);
	}
	ImGui::TextColored(Quiet, "It lands where you look. Enter puts down another one.");
	if (m_Things->IsEmpty())
		return;
	if (ImGui::Button("Come here"))
		if (const auto hit = m_Stage->Physics.Raycast(m_You.GetEye(), m_You.GetEye() + m_You.GetAhead() * 100.0f, Stage::GroundBit))
			m_Things->ComeHere(hit.Point);
	Explain("Creatures go to where you look.");
	ImGui::SameLine();
	if (ImGui::Button("Remove one (X)") && m_Things->Remove(m_You))
	{
		Reload();
		return;
	}
	ImGui::SameLine();
	if (ImGui::Button("Remove all"))
	{
		m_Things->Clear();
		Reload();
	}
}

void Lab::DrawLabels()
{
	DrawLampNames();
	const ImGuiViewport* window = ImGui::GetMainViewport();
	ImDrawList* list = ImGui::GetBackgroundDrawList();
	const auto label = [&](float x, const char* text, bool isLeft) {
		const ImVec2 size = ImGui::CalcTextSize(text), at(isLeft ? x - size.x - 16.0f : x + 16.0f, window->Pos.y + 16.0f);
		list->AddRectFilled({ at.x - 9.0f, at.y - 5.0f }, { at.x + size.x + 9.0f, at.y + size.y + 5.0f }, IM_COL32(16, 18, 22, 190), 5.0f);
		list->AddText(at, IM_COL32(245, 243, 238, 255), text);
	};
	const std::string before = m_Photo ? "BEFORE: " + m_PhotoName : "BEFORE";
	const float middle = window->Pos.x + window->Size.x * 0.5f;
	if (m_Shows == Shows::Both)
	{
		const float x = window->Pos.x + window->Size.x * m_Line;
		if (m_Difference == 0.0f)
			label(x, before.c_str(), true), label(x, "NOW", false);
		// The line can be pulled.
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const bool isNear = !ImGui::GetIO().WantCaptureMouse && !m_You.HasMouse() && std::abs(mouse.x - x) < 10.0f;
		if (isNear || m_DragsLine)
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
		if (isNear && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			m_DragsLine = true;
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
			m_DragsLine = false;
		if (m_DragsLine)
			m_Line = std::clamp((mouse.x - window->Pos.x) / window->Size.x, 0.0f, 1.0f);
		list->AddCircleFilled({ x, window->Pos.y + window->Size.y * 0.5f }, 9.0f, IM_COL32(255, 255, 255, 230));
	}
	else if (m_Shows == Shows::Before)
		label(middle, before.c_str(), false);
}

void Lab::DrawNews()
{
	const ImGuiViewport* window = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos({ window->Pos.x + window->Size.x - 18.0f, window->Pos.y + window->Size.y - 18.0f }, ImGuiCond_Always, { 1.0f, 1.0f });
	ImGui::SetNextWindowBgAlpha(0.82f);
	if (m_News.empty() && m_Message.empty() && m_Live->Mistake.empty())
		return;
	ImGui::SetNextWindowSizeConstraints({ 0.0f, 0.0f }, { 620.0f, 500.0f });
	ImGui::Begin("News", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
	ImGui::PushTextWrapPos(600.0f);
	if (!m_Live->Mistake.empty())
		ImGui::TextColored(Wrong, "%s", m_Live->Mistake.substr(0, 1200).c_str());
	if (!m_Message.empty())
	{
		ImGui::TextUnformatted(m_Message.c_str());
		if (ImGui::SmallButton("OK"))
			m_Message.clear();
	}
	for (const News& news : m_News)
		ImGui::TextColored(Quiet, "%s", news.Text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::End();
}
