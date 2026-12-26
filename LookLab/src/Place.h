#pragma once

#include "Look.h"

#include "Pillar/ECS/Entity.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Pillar {
	class Material;
}
class Stage;

// A place where the light can be judged: a model or two, lamps, and a few views that always stay the same.
//
// The file LookLab/places/<name>.json says what belongs to it. The models only bring the shapes, and marks with names:
//   Light | candle 3   A lamp of the group "candle". It shines the way down of the mark. How: see LampLook
//   Swing | Lamp       Hangs from its own origin and swings. The file says how far and what goes along.
//   Soft | ...         Can be walked through, such as leaves
class Place
{
public:
	struct View
	{
		std::string Name;
		glm::vec3 Eye{ 0.0f, 1.62f, 0.0f }, Target{ 0.0f, 1.62f, -1.0f };
		float FieldOfView = 60.0f; // From bottom to top, in degrees
	};

	// The files of all places, in the order that they ask for
	static std::vector<std::filesystem::path> FindAll(const std::filesystem::path& folder);

	// What the file of a place says. If somebody has saved views and looks of their own, those count instead of the ones
	// in it. They are in LookLab/saved, so the file of the place itself always stays as it came.
	static nlohmann::json Read(const std::filesystem::path& file, bool withSaved = true);
	static std::filesystem::path GetSavedFile(const std::filesystem::path& file);

	// False if something is missing. What isn't is there all the same, and GetProblem tells the rest.
	bool Load(Stage& stage, const std::filesystem::path& file);
	const std::string& GetProblem() const { return m_Problem; }
	// Writes the views and the look into the file of what is saved.
	bool Save() const;

	void SetTime(float seconds); // Everything that moves by itself is where it is at that time.
	void Update(float dt) { SetTime(m_Time + dt); }
	float GetTime() const { return m_Time; }

	// Gives the look to the sun, the lamps, the sky, the air and the renderer. Call it before every picture.
	void Apply(const Look& look, Stage& stage) const;

	std::string Name;  // Of the file
	std::string Title, About;
	std::vector<std::filesystem::path> ModelFolders; // Below the assets, for noticing changes
	std::vector<View> Views; // The first one is where somebody starts.
	Look Usual;              // As it is saved
	Look Original;           // As it came
	std::vector<std::pair<std::string, Look>> Looks; // Others, with names
	bool Flies = false;      // Too large for walking
	bool HasGround = true;   // An endless flat ground at a height of 0, for the feet

	// Where a lamp of this place is. Moved by swings
	struct Lamp
	{
		std::string Group;
		Pillar::Entity Light, Mark;
		float Phase = 0.0f; // So that no two flicker together
	};
	const std::vector<Lamp>& GetLamps() const { return m_Lamps; }
	// A lamp that somebody has put here. It belongs to a group as well.
	void AddLamp(const std::string& group, Pillar::Entity light);
	void ForgetLamp(Pillar::Entity light);

	// How a lamp shines when nobody has said anything else about its group
	static LampLook GuessLook(const std::string& group);

private:
	void Repaint(Stage& stage, Pillar::Entity model);
	void FindMarks(Stage& stage, Pillar::Entity model);

	struct Swing
	{
		std::string Name;
		Pillar::Entity Object;
		glm::vec3 Hangs{ 0.0f };
		glm::quat Rests{ 1.0f, 0.0f, 0.0f, 0.0f };
		float Angle = 4.0f, Seconds = 2.6f; // How far to one side in degrees, and how long there and back takes
		std::vector<std::string> Carries;   // The names of marks that go along
		struct Along
		{
			Pillar::Entity Object;
			glm::mat4 Rests{ 1.0f };
		};
		std::vector<Along> Others;
	};

	std::filesystem::path m_File;
	nlohmann::json m_Json;
	std::string m_Problem;
	std::vector<Lamp> m_Lamps;
	struct Glow
	{
		std::string Group;
		std::shared_ptr<Pillar::Material> Paint;
		float Strength; // When it is on
	};
	std::vector<Glow> m_Glows;
	std::vector<Swing> m_Swings;
	Pillar::Entity m_Sun, m_Air;
	float m_Time = 0.0f;
};
