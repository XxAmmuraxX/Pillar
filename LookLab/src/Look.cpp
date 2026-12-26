#include "Look.h"

#include <algorithm>
#include <type_traits>

using nlohmann::json;

bool LampLook::operator==(const LampLook& other) const
{
	return On == other.On && Color == other.Color && Strength == other.Strength && Range == other.Range && Size == other.Size && Angle == other.Angle &&
	       Edge == other.Edge && Shadows == other.Shadows && Start == other.Start && InAir == other.InAir && Flicker == other.Flicker && Bulb == other.Bulb;
}

const std::vector<LookEntry>& GetLookEntries()
{
	using L = Look;
	static const std::vector<LookEntry> entries = {
		{ "Light that bounces", "bounces", "Bounces off walls", "Small measuring points all over the place catch the light with rays. So a red wall makes the floor red, and a corner that nothing lights stays dark. Only with Vulkan.", &L::Bounces },
		{ "Light that bounces", "bounceStrength", "How much##bounces", "1 is as much as there really would be.", &L::BounceStrength, 0.0f, 4.0f, "%.2f", false, &L::Bounces },
		{ "Light that bounces", "bounceFlat", "Flat light on top", "The light from everywhere only gets to where one can see the sky from now. This much of it comes on top in every corner, as before.", &L::BounceFlat, 0.0f, 2.0f, "%.2f", false, &L::Bounces },
		{ "Light that bounces", "bounceSpacing", "Points are apart", "Those next to you. Closer together shows smaller things, but the fine ones don't reach as far then.", &L::BounceSpacing, 0.3f, 4.0f, "%.2f m", true, &L::Bounces },
		{ "Light that bounces", "bounceRays", "Rays for each point", "And picture: 16, 32 or 64. More is smoother, and takes longer.", &L::BounceRays, 16.0f, 64.0f, "%.0f", true, &L::Bounces },

		{ "Darker corners", "corners", "Darker corners", "Little of the light from all around gets into corners, creases, and below things. So they are darker.", &L::Corners },
		{ "Darker corners", "cornerShade", "How dark##corners2", "1 is about as much as there really would be.", &L::CornerShade, 0.0f, 3.0f, "%.2f", false, &L::Corners },
		{ "Darker corners", "cornerRadius", "How wide##corners2", "How far away something can be and still darken a place", &L::CornerRadius, 0.05f, 3.0f, "%.2f m", true, &L::Corners },
		{ "Darker corners", "cornerThickness", "Things are thick", "The picture only shows their front. Light gets past behind thin ones, so they leave no dark edge around them.", &L::CornerThickness, 0.02f, 2.0f, "%.2f m", true, &L::Corners },
		{ "Darker corners", "cornerLamps", "Straight light, too", "Light straight from a lamp has shadows of its own, so 0 is right. More draws everything like with a pencil.", &L::CornerLamps, 0.0f, 1.0f, "%.2f", false, &L::Corners },

		{ "Mirrors", "mirrors", "Mirrors and shiny things", "Mirrors, polished floors, wet streets and glass show what is around them. Each pixel of them sends a ray to find that out. Only with Vulkan.", &L::Mirrors },
		{ "Mirrors", "mirrorStrength", "How much##mirrors", "1 is as much as there really would be.", &L::MirrorStrength, 0.0f, 3.0f, "%.2f", false, &L::Mirrors },
		{ "Mirrors", "mirrorSpread", "How blurred", "Rough surfaces blur what they show, the more the farther away it is. 1 is right, and 0 makes everything a perfect mirror.", &L::MirrorSpread, 0.0f, 2.0f, "%.2f", false, &L::Mirrors },
		{ "Mirrors", "mirrorRoughest", "Up to this rough", "A mirror is 0, and a dry street is almost 1. Rougher ones than this don't take part. More takes longer.", &L::MirrorRoughest, 0.05f, 1.0f, "%.2f", false, &L::Mirrors },
		{ "Mirrors", "mirrorReach", "As far as##mirrors", "What is farther away than this isn't in any mirror.", &L::MirrorReach, 5.0f, 1000.0f, "%.0f m", true, &L::Mirrors },
		{ "Mirrors", "wet", "Wet ground", "As after rain: everything is darker and smoother, and puddles stand where the ground is flat.", &L::Wet },
		{ "Mirrors", "wetAmount", "How wet", "0 is dry, and 1 is soaked.", &L::WetAmount, 0.0f, 1.0f, "%.2f", false, &L::Wet },
		{ "Mirrors", "wetPuddles", "Puddles", "How much of the ground is under water", &L::WetPuddles, 0.0f, 1.0f, "%.2f", false, &L::Wet },
		{ "Mirrors", "wetSize", "Puddles are apart", "From one to the next", &L::WetSize, 0.2f, 20.0f, "%.1f m", true, &L::Wet },

		{ "Beams in the air", "beams", "Light in the air", "Dust and fog throw back a little of the light that passes through them. So you see beams, and the shadows of things in the middle of a room.", &L::Beams },
		{ "Beams in the air", "beamStrength", "How strong##beams", "1 is about as much as there really would be for this much dust.", &L::BeamStrength, 0.0f, 5.0f, "%.2f", true, &L::Beams },
		{ "Beams in the air", "beamDust", "Dust", "How much of the light clear air throws back in each metre. Fog comes on top.", &L::BeamDust, 0.0f, 0.3f, "%.4f", true, &L::Beams },
		{ "Beams in the air", "beamForward", "Brighter towards lamps", "Dust sends most light on almost straight. 0 is the same from everywhere.", &L::BeamForward, 0.0f, 0.9f, "%.2f", false, &L::Beams },
		{ "Beams in the air", "beamUneven", "Uneven", "How much thicker and thinner the air is from place to place. It drifts slowly.", &L::BeamUneven, 0.0f, 1.0f, "%.2f", false, &L::Beams },
		{ "Beams in the air", "beamSun", "Sun in the air", "How much of the sun's light takes part", &L::BeamSun, 0.0f, 5.0f, "%.2f", true, &L::Beams },
		{ "Beams in the air", "beamReach", "As far as##beams", "Farther away than this, you see no light in the air.", &L::BeamReach, 5.0f, 500.0f, "%.0f m", true, &L::Beams },
		{ "Beams in the air", "beamSteps", "How exact##beams", "How often each pixel looks at each lamp on its way. More makes fine beams clearer and takes longer.", &L::BeamSteps, 2.0f, 32.0f, "%.0f", true, &L::Beams },

		{ "Eye", "exposure", "Exposure", "How much light the eye takes in. 2 makes everything twice as bright.", &L::Exposure, 0.05f, 16.0f, "%.2f", true },
		{ "Eye", "glow", "Glow", "Some of all light spreads on its way through the eye. So lamps glow.", &L::Glow },
		{ "Eye", "glowStrength", "How much##glow", "The share that spreads. 0.05 is about like an eye.", &L::GlowStrength, 0.0f, 0.5f, "%.3f", true, &L::Glow },
		{ "Eye", "glowWidth", "How wide##glow", "", &L::GlowWidth, 0.0f, 1.0f, "%.2f", false, &L::Glow },
		{ "Eye", "adapts", "Gets used to the dark", "And to bright places. It takes a moment.", &L::Adapts },
		{ "Eye", "adaptStrength", "How much##adapt", "1 makes every place equally bright, also those that should be dark.", &L::AdaptStrength, 0.0f, 1.0f, "%.2f", false, &L::Adapts },
		{ "Eye", "adaptNormal", "Needs no adjusting at", "How bright the lit part of what you see is, where the light looks right as it is", &L::AdaptNormal, 0.0005f, 4.0f, "%.4f", true, &L::Adapts },
		{ "Eye", "adaptLimit", "At most", "In both directions. 1 is twice or half the light, and 2 is four times or a quarter.", &L::AdaptLimit, 0.0f, 6.0f, "%.1f stops", false, &L::Adapts },
		{ "Eye", "adaptToBright", "Into the light", "How fast", &L::AdaptToBright, 0.1f, 10.0f, "%.1f", true, &L::Adapts },
		{ "Eye", "adaptToDark", "Into the dark", "How fast. Real eyes take longer for this than for the other way.", &L::AdaptToDark, 0.1f, 10.0f, "%.1f", true, &L::Adapts },
		{ "Eye", "curve", "Very bright light", "How it becomes something that a screen can show", &L::Curve, 0.0f, 1.0f, "", false, nullptr,
		  { { "clear", "Clear", "Everything that a screen can show stays as it is. What is brighter ends up almost white." },
		    { "film", "Like film", "Bright things stay apart from each other, and bright colours get paler." } } },
		{ "Eye", "filmContrast", "Contrast##film", "Of film. 1 is flat.", &L::FilmContrast, 0.8f, 1.8f, "%.2f", false, nullptr, {}, &L::Curve, 1 },
		{ "Eye", "filmColor", "Colour##film", "Of film. 0 is grey.", &L::FilmColor, 0.0f, 2.0f, "%.2f", false, nullptr, {}, &L::Curve, 1 },
		{ "Eye", "hideSteps", "No stripes in the dark", "A screen has few dark colours, and in a smooth dark wall one can see where one ends. A tiny bit of noise hides that.", &L::HideSteps },

		{ "Sun and sky light", "sun", "Sun", "Light from one direction that reaches everything", &L::Sun },
		{ "Sun and sky light", "sunColor", "Its colour", "", &L::SunColor, 0.0f, 1.0f, "", false, &L::Sun },
		{ "Sun and sky light", "sunStrength", "Its strength", "1 shows white paper in the sun as nearly white.", &L::SunStrength, 0.0f, 20.0f, "%.2f", true, &L::Sun },
		{ "Sun and sky light", "sunTurn", "Direction", "Where it stands: 0 is ahead (-Z), 90 to the right (+X)", &L::SunTurn, -180.0f, 180.0f, "%.0f degrees", false, &L::Sun },
		{ "Sun and sky light", "sunHeight", "Height", "0 is at the horizon and 90 straight above.", &L::SunHeight, -5.0f, 90.0f, "%.0f degrees", false, &L::Sun },
		{ "Sun and sky light", "ambientColor", "Light from everywhere", "Stands in for all light that comes from other walls or from the sky. It is the same in every corner.", &L::AmbientColor },
		{ "Sun and sky light", "ambient", "Its strength##ambient", "0 leaves everything black that no lamp reaches.", &L::Ambient, 0.0f, 3.0f, "%.3f", true },

		{ "Lamps", "lamps", "Lamps", "All of them", &L::Lamps },
		{ "Lamps", "lampStrength", "All together", "Turns all lamps up or down.", &L::LampStrength, 0.0f, 10.0f, "%.2f", true, &L::Lamps },

		{ "Shadows", "sunShadows", "Of the sun", "", &L::SunShadows, 0.0f, 1.0f, "", false, &L::Sun },
		{ "Shadows", "shadowDistance", "As far as", "How far away there are any. Shorter makes the near ones sharper.", &L::ShadowDistance, 5.0f, 400.0f, "%.0f m", true, &L::SunShadows },
		{ "Shadows", "lampShadows", "Of lamps with a beam", "Such as torches, street lamps, and lamps with a shade", &L::BeamShadows, 0.0f, 1.0f, "", false, &L::Lamps },
		{ "Shadows", "bulbShadows", "Of bulbs", "Lamps that shine all around", &L::BulbShadows, 0.0f, 1.0f, "", false, &L::Lamps },
		{ "Shadows", "shadowWay", "How a bulb does it", "", &L::ShadowWay, 0.0f, 2.0f, "", false, &L::BulbShadows,
		  { { "six pictures", "Six flat pictures", "Looks out of the six sides of a box around the bulb." },
		    { "two bowls", "Two bent pictures", "One looks up and one down, and each shows half of everything, like a mirror ball." },
		    { "rays", "Rays", "No pictures: every pixel looks along the way to the lamp. Beams do that too then. Only with Vulkan." } } },
		{ "Shadows", "softShadows", "Softer far from what casts them", "The larger a lamp is, the more. Otherwise all edges are equally sharp.", &L::SoftShadows, 0.0f, 1.0f, "", false, &L::Lamps },
		{ "Shadows", "keepShadowMaps", "Keep what didn't change", "Pictures in which nothing moves aren't drawn again. This changes nothing that you see, only how fast it is.", &L::KeepShadowMaps, 0.0f, 1.0f, "", false, &L::Lamps },
		{ "Shadows", "shadowRays", "Rays for each lamp", "Only for rays: how many each pixel sends to each lamp that matters there. More makes soft edges smoother, and takes longer.", &L::ShadowRays, 1.0f, 32.0f, "%.0f", true, &L::Lamps },
		{ "Shadows", "shadowDetail", "How sharp##lamps", "1 is about one pixel in a shadow picture for each one that you see.", &L::ShadowDetail, 0.125f, 4.0f, "%.2f", true, &L::Lamps },

		{ "Sky", "sky", "Sky", "What is seen where there is nothing", &L::Sky },
		{ "Sky", "skyZenith", "Above", "", &L::SkyZenith, 0.0f, 1.0f, "", false, &L::Sky },
		{ "Sky", "skyHorizon", "Horizon", "", &L::SkyHorizon, 0.0f, 1.0f, "", false, &L::Sky },
		{ "Sky", "skyGround", "Below", "", &L::SkyGround, 0.0f, 1.0f, "", false, &L::Sky },
		{ "Sky", "skyStrength", "Its strength##sky", "", &L::SkyStrength, 0.0f, 10.0f, "%.2f", true, &L::Sky },
		{ "Sky", "sunSize", "Size of the sun", "The real one is half a degree wide.", &L::SunSize, 0.0f, 12.0f, "%.2f degrees", true, &L::Sky },
		{ "Sky", "sunBrightness", "Its brightness", "How much brighter it is than what it lights", &L::SunBrightness, 0.0f, 400.0f, "%.0f", true, &L::Sky },
		{ "Sky", "sunGlow", "Glow around it", "", &L::SunGlow, 0.0f, 6.0f, "%.2f", true, &L::Sky },
		{ "Sky", "clouds", "Clouds", "How much of the sky they cover", &L::Clouds, 0.0f, 1.0f, "%.2f", false, &L::Sky },

		{ "Air", "fog", "Fog", "Hides what is far away behind its own light", &L::Fog },
		{ "Air", "fogColor", "Its colour##fog", "", &L::FogColor, 0.0f, 1.0f, "", false, &L::Fog },
		{ "Air", "fogStrength", "How bright", "", &L::FogStrength, 0.0f, 10.0f, "%.3f", true, &L::Fog },
		{ "Air", "fogDensity", "How thick", "How much of the light gets lost in each metre", &L::FogDensity, 0.0f, 1.0f, "%.4f", true, &L::Fog },
		{ "Air", "fogHeight", "Thickest up to", "At this height it is as thick as that.", &L::FogHeight, -50.0f, 100.0f, "%.1f m", false, &L::Fog },
		{ "Air", "fogFalloff", "Thinner above", "By this share in each metre. 0 is the same everywhere.", &L::FogFalloff, 0.0f, 3.0f, "%.3f", true, &L::Fog },
		{ "Air", "fogStart", "Begins at", "Up to this distance the air is clear.", &L::FogStart, 0.0f, 200.0f, "%.1f m", true, &L::Fog },
		{ "Air", "fogMost", "Hides at most", "However far away something is", &L::FogMost, 0.0f, 1.0f, "%.2f", false, &L::Fog },
		{ "Air", "fogSun", "Sun in it", "How much it shines when you look towards the sun", &L::FogSun, 0.0f, 5.0f, "%.2f", true, &L::Fog },
		{ "Air", "fogFocus", "Only close to it", "More is closer to the sun.", &L::FogFocus, 1.0f, 100.0f, "%.0f", true, &L::Fog },

		{ "Edges and details", "smoothEdges", "Smooth edges", "Four samples for each pixel at the edges of things", &L::SmoothEdges },
		{ "Edges and details", "detailLevels", "Simpler shapes far away", "", &L::DetailLevels },
		{ "Edges and details", "depthFirst", "Distances first", "Draws how far away everything is before anything else. Then no light is worked out for what something hides. This changes nothing that you see, only how fast it is. Darker corners need it anyway.", &L::DepthFirst },
		{ "Edges and details", "sharpness", "Sharpness", "How large the picture is before it gets enlarged to the window. Less is blurry, but faster.", &L::Sharpness, 0.25f, 1.0f, "%.2f" },

		{ "Drawing style", "inkLines", "Ink lines", "Around everything", &L::InkLines },
		{ "Drawing style", "inkThickness", "Thickness", "", &L::InkThickness, 0.5f, 10.0f, "%.1f pixels", false, &L::InkLines },
		{ "Drawing style", "inkFolds", "Folds", "Lines where a surface bends", &L::InkFolds, 0.0f, 1.0f, "%.2f", false, &L::InkLines },
		{ "Drawing style", "dots", "Dots in a few colours", "The style of The Brood", &L::Dots },
		{ "Drawing style", "dotSize", "Size of the dots", "", &L::DotSize, 0.5f, 4.0f, "%.1f", false, &L::Dots },
		{ "Drawing style", "dotBrightness", "Brightness", "", &L::DotBrightness, 0.3f, 3.0f, "%.2f", false, &L::Dots },
		{ "Drawing style", "dotContrast", "Contrast", "", &L::DotContrast, 0.0f, 2.0f, "%.2f", false, &L::Dots },
		{ "Drawing style", "inks", "Print in a few inks", "", &L::Inks },
		{ "Drawing style", "grey", "Grey", "Shows how bright things are, without their colours", &L::Grey },
		{ "Drawing style", "fringes", "Colour fringes", "", &L::Fringes },
		{ "Drawing style", "fringeStrength", "How strong##fringes", "", &L::FringeStrength, 0.0f, 1.0f, "%.2f", false, &L::Fringes },
		{ "Drawing style", "darkCorners", "Dark edges of the picture", "", &L::DarkCorners },
		{ "Drawing style", "cornerStrength", "How strong##corners", "", &L::CornerStrength, 0.0f, 1.0f, "%.2f", false, &L::DarkCorners },
	};
	return entries;
}

bool IsDifferent(const LookEntry& entry, const Look& a, const Look& b)
{
	return std::visit([&](auto member) { return a.*member != b.*member; }, entry.Value);
}

void Copy(const LookEntry& entry, const Look& from, Look& to)
{
	std::visit([&](auto member) { to.*member = from.*member; }, entry.Value);
}

bool AreSame(const Look& a, const Look& b)
{
	const auto& entries = GetLookEntries();
	return a.LampGroups == b.LampGroups && std::none_of(entries.begin(), entries.end(), [&](const LookEntry& entry) { return IsDifferent(entry, a, b); });
}

namespace {

	// Numbers as somebody would write them, and not as 0.30000001192092896
	double Round(float value)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%.6g", value);
		return std::strtod(text, nullptr);
	}
	json Write(bool value) { return value; }
	json Write(float value) { return Round(value); }
	json Write(const glm::vec3& value) { return { Round(value.x), Round(value.y), Round(value.z) }; }

	void Read(const json& from, bool& to)
	{
		if (from.is_boolean())
			to = from.get<bool>();
	}
	void Read(const json& from, float& to)
	{
		if (from.is_number())
			to = from.get<float>();
	}
	void Read(const json& from, glm::vec3& to)
	{
		if (from.is_array() && from.size() == 3 && std::all_of(from.begin(), from.end(), [](const json& part) { return part.is_number(); }))
			to = { from[0].get<float>(), from[1].get<float>(), from[2].get<float>() };
	}

	// Calls use(name, one, other) for everything in both.
	template<typename A, typename B, typename Use>
	void ForEach(A& a, B& b, const Use& use)
	{
		use("on", a.On, b.On);
		use("color", a.Color, b.Color);
		use("strength", a.Strength, b.Strength);
		use("range", a.Range, b.Range);
		use("size", a.Size, b.Size);
		use("angle", a.Angle, b.Angle);
		use("edge", a.Edge, b.Edge);
		use("shadows", a.Shadows, b.Shadows);
		use("start", a.Start, b.Start);
		use("inAir", a.InAir, b.InAir);
		use("flicker", a.Flicker, b.Flicker);
		use("bulb", a.Bulb, b.Bulb);
	}

}

json ToJson(const Look& look)
{
	static const Look usual;
	json result = json::object();
	for (const LookEntry& entry : GetLookEntries())
		if (IsDifferent(entry, look, usual))
		{
			if (const auto* choice = std::get_if<int Look::*>(&entry.Value))
				result[entry.Key] = entry.Choices[look.**choice].Key;
			else
				std::visit([&](auto member) { if constexpr (!std::is_same_v<decltype(member), int Look::*>) result[entry.Key] = Write(look.*member); }, entry.Value);
		}
	// Lamps completely, because what is usual for them depends on their name.
	for (const auto& [name, lamp] : look.LampGroups)
	{
		json group = json::object();
		ForEach(lamp, lamp, [&](const char* key, const auto& value, const auto&) { group[key] = Write(value); });
		result["groups"][name] = std::move(group);
	}
	return result;
}

void FromJson(const json& json, Look& look)
{
	if (!json.is_object())
		return;
	for (const LookEntry& entry : GetLookEntries())
		if (const auto value = json.find(entry.Key); value != json.end())
		{
			if (const auto* choice = std::get_if<int Look::*>(&entry.Value))
			{
				for (int i = 0; i < static_cast<int>(entry.Choices.size()); ++i)
					if (value->is_string() && value->get<std::string>() == entry.Choices[i].Key)
						look.**choice = i;
			}
			else
				std::visit([&](auto member) { if constexpr (!std::is_same_v<decltype(member), int Look::*>) Read(*value, look.*member); }, entry.Value);
		}
	if (const auto groups = json.find("groups"); groups != json.end() && groups->is_object())
		for (const auto& [name, group] : groups->items())
		{
			LampLook& lamp = look.LampGroups[name];
			ForEach(lamp, lamp, [&, &from = group](const char* key, auto& value, auto&) {
				if (const auto found = from.find(key); found != from.end())
					Read(*found, value);
			});
		}
}
