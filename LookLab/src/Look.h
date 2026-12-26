#pragma once

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <map>
#include <string>
#include <variant>
#include <vector>

// How a group of lamps shines, such as all candles of a chandelier
struct LampLook
{
	bool On = true;
	glm::vec3 Color{ 1.0f, 0.82f, 0.62f };
	float Strength = 4.0f; // 1 is as bright at a distance of one metre as a sun of strength 1.
	float Range = 9.0f;    // Nothing further away gets any of it.
	float Size = 0.08f;    // Of the glowing part, in metres
	float Angle = 0.0f;    // From the middle of the beam to its edge, in degrees. 0 shines all around.
	float Edge = 0.5f;     // How soft that edge is, from 0 to 1
	bool Shadows = true;   // As far as the look has any (see Look::BeamShadows)
	float Start = 0.1f;    // What is closer to it casts none, such as its own glass. In metres
	float InAir = 1.0f;    // How much of its light one sees on its way (see Look::Beams)
	float Flicker = 0.0f;  // 0 is steady, 1 is a lamp that is about to die.
	float Bulb = 1.0f;     // How bright its glowing part looks, compared to how the model has it. It lights nothing.

	bool operator==(const LampLook& other) const;
	bool operator!=(const LampLook& other) const { return !(*this == other); }
};

// Everything about the picture that can be turned up, down or off. The lab keeps two of them: how it was, and how it is.
// A new feature of the engine gets a switch here that is off at first. So whatever was saved before looks as it did.
struct Look
{
	// The eye
	float Exposure = 1.0f;
	bool Glow = false;                       // Around everything that is bright
	float GlowStrength = 0.05f, GlowWidth = 0.7f;
	bool Adapts = false;                     // Like eyes that get used to the dark
	float AdaptStrength = 0.6f, AdaptNormal = 0.18f, AdaptLimit = 1.5f, AdaptToBright = 3.0f, AdaptToDark = 1.0f; // Pillar::Eye::Settings
	int Curve = 0;                           // Pillar::ToneCurve
	float FilmContrast = 1.15f, FilmColor = 1.1f;
	bool HideSteps = false;                  // Stripes in dark walls

	// Light
	bool Sun = false;
	glm::vec3 SunColor{ 1.0f, 0.96f, 0.90f };
	float SunStrength = 1.0f, SunTurn = 0.0f, SunHeight = 45.0f; // Where it stands, in degrees. 0 shines from -Z, 90 from +X.
	glm::vec3 AmbientColor{ 0.75f, 0.85f, 1.0f };
	float Ambient = 0.1f;
	bool Lamps = true;
	float LampStrength = 1.0f; // Of all of them
	bool Bounces = false;      // Off walls (Pillar::BounceLight::Settings)
	float BounceStrength = 1.0f, BounceFlat = 0.0f, BounceSpacing = 0.7f, BounceRays = 64.0f;
	bool Corners = false;      // Little light gets into them (Pillar::CornerShade)
	float CornerShade = 1.0f, CornerRadius = 0.6f, CornerThickness = 0.25f, CornerLamps = 0.0f;
	bool Mirrors = false;      // Smooth surfaces show what is around them (Pillar::Reflections)
	float MirrorStrength = 1.0f, MirrorRoughest = 0.45f, MirrorSpread = 1.0f, MirrorReach = 150.0f;

	bool Wet = false;          // After rain (Pillar::WetnessComponent)
	float WetAmount = 1.0f, WetPuddles = 0.45f, WetSize = 3.0f;

	bool Beams = false;        // Light on its way through dust and fog (Pillar::LightBeams)
	float BeamStrength = 1.0f, BeamDust = 0.015f, BeamForward = 0.5f, BeamUneven = 0.3f, BeamReach = 80.0f, BeamSun = 1.0f, BeamSteps = 8.0f;

	// Shadows
	bool SunShadows = true;
	float ShadowDistance = 60.0f;
	bool BeamShadows = true;   // Of lamps with a beam
	bool BulbShadows = false;  // Of lamps that shine all around
	int ShadowWay = 0;         // Pillar::BulbShadows
	bool SoftShadows = false;
	bool KeepShadowMaps = true;
	float ShadowDetail = 1.0f;
	float ShadowRays = 4.0f;   // For each lamp, if ShadowWay says that there are any

	// The sky
	bool Sky = false;
	glm::vec3 SkyZenith{ 0.30f, 0.47f, 0.76f }, SkyHorizon{ 0.76f, 0.84f, 0.92f }, SkyGround{ 0.35f, 0.33f, 0.30f };
	float SkyStrength = 1.0f, SunSize = 0.53f, SunBrightness = 60.0f, SunGlow = 0.6f, Clouds = 0.0f;

	// The air
	bool Fog = false;
	glm::vec3 FogColor{ 0.62f, 0.67f, 0.72f };
	float FogStrength = 1.0f, FogDensity = 0.03f, FogHeight = 0.0f, FogFalloff = 0.0f, FogStart = 0.0f, FogMost = 1.0f, FogSun = 0.0f, FogFocus = 8.0f;

	// Edges and details
	bool SmoothEdges = true, DetailLevels = true, DepthFirst = true;
	float Sharpness = 1.0f;

	// On top of the finished picture
	bool InkLines = false;
	float InkThickness = 2.0f, InkFolds = 0.5f;
	bool Dots = false;
	float DotSize = 0.6f, DotBrightness = 1.0f, DotContrast = 0.7f;
	bool Inks = false, Grey = false;
	bool Fringes = false;
	float FringeStrength = 0.3f;
	bool DarkCorners = false;
	float CornerStrength = 0.5f;

	std::map<std::string, LampLook> LampGroups;
};

// One line of the panel, and one name in the files
struct LookEntry
{
	const char* Section;
	const char* Key;
	const char* Label;
	const char* Hint;
	std::variant<bool Look::*, float Look::*, glm::vec3 Look::*, int Look::*> Value;
	float Low = 0.0f, High = 1.0f;
	const char* Format = "%.2f";
	bool IsFine = false;               // Small values matter more than large ones.
	bool Look::* Switch = nullptr;     // This only matters while that is on.
	struct Choice { const char *Key, *Label, *Hint; };
	std::vector<Choice> Choices = {};  // For whole numbers: what each of them stands for
	int Look::* Choosing = nullptr;    // This only matters while that is
	int Chosen = 0;                    // this one.

	bool IsSwitch() const { return std::holds_alternative<bool Look::*>(Value); }
	bool IsChoice() const { return std::holds_alternative<int Look::*>(Value); }
};
const std::vector<LookEntry>& GetLookEntries();

// Whether something is different, so that the panel can show it
bool IsDifferent(const LookEntry& entry, const Look& a, const Look& b);
void Copy(const LookEntry& entry, const Look& from, Look& to);
bool AreSame(const Look& a, const Look& b);

// Writes only what isn't as in Look(). Reading leaves everything as it is that the file says nothing about.
nlohmann::json ToJson(const Look& look);
void FromJson(const nlohmann::json& json, Look& look);
