// Teaches a creature to walk with its own muscles, or a person to keep their balance, without a window.
//
//   TrainBrain spider                         One of the ready-made creatures: spider, crab, dog, strider
//   TrainBrain person                         The person that comes with the Sandbox
//   TrainBrain matriarch                      The giant of The Brood, twenty tons and eight legs
//   TrainBrain assets/prefabs/boss.prefab.json   Or your own, saved as a prefab. With an AnimatorComponent
//                                             that has motions for standing and walking, it is a person.
//
// Options: --lessons 900 (0: only tests what --from knows)  --pupils 512  --folder training/spider  --from older.brain  --keep 20
//          --lost 0.35  --bumps 0.12  --pushes 1   How hard the school is: how many miss a leg, how high the bumps
//                                                  are, and how hard they get pushed
//          --hurry 0.8                            How fast they learn to walk. 1 is as fast as their legs allow
//          --assets Sandbox/assets                Where the motions of people are
//          --motions models/Person/Crouch.motion+models/Person/CrouchWalk.motion   More motions for people to practise
//          --hardness 0.5                         People get more to do the better they are. This is where they start, from 0 to 1.
//
// The folder gets a copy of the brain every few lessons and a list of how it went. scripts/View-Training.cmd
// shows both while the training goes on. The newest copy is the one to use in a game.

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/CreatureMaker.h"
#include "Pillar/Creatures/PersonSchool.h"
#include "Pillar/Creatures/WalkingSchool.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/Logger.h"
#include "Pillar/Motions/Motion.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <type_traits>

using Options = std::map<std::string, std::string>;

// Both schools work in the same way.
template <typename School>
static int Teach(School& school, const std::string& who, uint32_t pupils, Options& options);

int main(int count, char** words)
{
	using namespace Pillar;
	Options options{ { "--lessons", "" }, { "--pupils", "" }, { "--folder", "" }, { "--from", "" }, { "--keep", "20" }, { "--seed", "1" },
		{ "--lost", "" }, { "--bumps", "" }, { "--pushes", "" }, { "--hurry", "" }, { "--assets", "Sandbox/assets" }, { "--hardness", "" }, { "--motions", "" } };
	std::string who;
	for (int i = 1; i < count; ++i)
	{
		const auto option = options.find(words[i]);
		if (option != options.end() && i + 1 < count)
			option->second = words[++i];
		else if (who.empty() && words[i][0] != '-')
			who = words[i];
		else
		{
			std::printf("Unknown: %s\n", words[i]);
			return 1;
		}
	}
	if (who.empty())
	{
		std::printf("Say who should learn: spider, crab, dog, strider, person, matriarch, or the file of a prefab.\n"
			"Options: --lessons 900  --pupils 512  --folder training/spider  --from older.brain  --keep 20\n"
			"         --lost 0.35  --bumps 0.12  --pushes 1  --hurry 0.8  --assets Sandbox/assets  --hardness 0\n"
			"         --motions models/Person/Crouch.motion+models/Person/CrouchWalk.motion\n");
		return 1;
	}
	Logger::Init();

	Scene scene("Nursery");
	Entity creature;
	std::string file = who;
	if (std::filesystem::is_directory(std::filesystem::u8path(options["--assets"])))
		AssetRegistry::Get().Open(std::filesystem::u8path(options["--assets"]));
	if (who == "matriarch")
		file = options["--assets"] + "/models/Mother/MotherLegs.prefab.json";
	if (who == "person")
		file = options["--assets"] + "/models/Person/Person.prefab.json";
	const char* shapes[] = { "spider", "crab", "dog", "strider" };
	const auto shape = std::find(std::begin(shapes), std::end(shapes), who);
	if (shape != std::end(shapes))
		creature = MakeCreature(scene, static_cast<CreatureShape>(shape - std::begin(shapes)), glm::vec3(0.0f));
	else
		creature = PrefabSerializer(&scene).DeserializeFromFile(file);
	if (!creature)
	{
		std::printf("Can't read %s\n", file.c_str());
		return 1;
	}

	const auto set = [&](const char* name, float& value)
	{
		if (!options[name].empty())
			value = std::max(static_cast<float>(std::atof(options[name].c_str())), 0.0f);
	};
	const auto pupilsOr = [&](uint32_t usual) { return options["--pupils"].empty() ? usual : static_cast<uint32_t>(std::max(std::atoi(options["--pupils"].c_str()), 1)); };
	const uint32_t seed = static_cast<uint32_t>(std::atoi(options["--seed"].c_str()));
	if (creature.HasComponent<AnimatorComponent>())
	{
		PersonSchoolSettings settings;
		settings.Pupils = pupilsOr(settings.Pupils);
		settings.Seed = seed;
		set("--bumps", settings.Bumps);
		set("--pushes", settings.Pushes);
		if (options["--lessons"].empty())
			options["--lessons"] = "3000";
		if (who == "person" && options["--motions"].empty())
			options["--motions"] = "models/Person/Crouch.motion+models/Person/CrouchWalk.motion";
		std::istringstream names(options["--motions"]);
		for (std::string name; std::getline(names, name, '+');) // Windows splits what is typed at commas.
		{
			const AssetID id = AssetRegistry::Get().FindByPath(name);
			const auto motion = AssetRegistry::Get().GetMotion(id);
			if (!motion)
			{
				std::printf("There is no motion %s in %s.\n", name.c_str(), options["--assets"].c_str());
				return 1;
			}
			settings.Exercises.push_back({ id, motion->GetMoveSpeed() });
			std::printf("Also practises %s, at %.1f m/s\n", name.c_str(), motion->GetMoveSpeed());
		}
		Entity first; // Copying the one before is much faster than reading the file again.
		PersonSchool school([&](Scene& yard) { return first = first ? yard.DuplicateEntity(first) : PrefabSerializer(&yard).DeserializeFromFile(file); }, settings);
		school.SetHardness(static_cast<float>(std::atof(options["--hardness"].c_str())));
		return Teach(school, who, settings.Pupils, options);
	}
	SchoolSettings settings;
	if (who == "matriarch") // Streets are flat, but her muscles alone already stand up to usual pushes.
	{
		settings.LostLegs = 0.25f;
		settings.Bumps = 0.02f;
		settings.Pushes = 2.5f;
		settings.Hurry = 1.0f;
	}
	settings.Pupils = pupilsOr(512);
	settings.Seed = seed;
	set("--lost", settings.LostLegs);
	set("--bumps", settings.Bumps);
	set("--pushes", settings.Pushes);
	set("--hurry", settings.Hurry);
	if (options["--lessons"].empty())
		options["--lessons"] = "900";
	WalkingSchool school(creature, settings);
	return Teach(school, who, settings.Pupils, options);
}

template <typename School>
static int Teach(School& school, const std::string& who, uint32_t pupils, Options& options)
{
	using namespace Pillar;
	if (!school.GetProblem().empty())
	{
		std::printf("%s\n", school.GetProblem().c_str());
		return 1;
	}
	if (!options["--from"].empty())
	{
		const auto older = Brain::Load(std::filesystem::u8path(options["--from"]));
		if (!older || !school.StartFrom(*older))
		{
			std::printf("%s doesn't fit this body.\n", options["--from"].c_str());
			return 1;
		}
	}

	const auto examine = [&]
	{
		const auto before = school.Examine(nullptr, 20.0f);
		const auto after = school.Examine(school.GetBrain().get(), 20.0f);
		std::printf("Test without a brain: score %.3f, %.2f falls a minute, speed off by %.2f m/s\n", before.Reward, before.Falls, before.SpeedOff);
		std::printf("Test with the brain:  score %.3f, %.2f falls a minute, speed off by %.2f m/s\n", after.Reward, after.Falls, after.SpeedOff);
		return 0;
	};
	if (options["--lessons"] == "0") // Only the test
		return examine();

	std::filesystem::path folder = options["--folder"].empty() ? std::filesystem::path("training") / std::filesystem::u8path(who).stem().stem() : std::filesystem::u8path(options["--folder"]);
	std::error_code error;
	// An earlier training keeps its files, under another name.
	if (std::filesystem::exists(folder / "progress.csv", error))
	{
		std::filesystem::path older;
		for (int i = 1; older.empty() || std::filesystem::exists(older, error); ++i)
			older = std::filesystem::u8path(folder.u8string() + " " + std::to_string(i));
		std::filesystem::rename(folder, older, error);
		if (error)
		{
			std::printf("Can't move the earlier training out of the way. Is it open somewhere?\n");
			return 1;
		}
		std::printf("The earlier training is now in %s\n", older.u8string().c_str());
	}
	std::filesystem::create_directories(folder, error);
	std::ofstream list(folder / "progress.csv", std::ios::trunc);
	list << "lesson,seconds,hours,reward,falls,speedoff\n" << std::flush;
	const auto keep = [&](uint32_t lesson)
	{
		char name[32];
		std::snprintf(name, sizeof(name), "lesson_%05u.brain", lesson);
		return school.GetBrain()->Save(folder / name);
	};
	if (!keep(0) || !list)
	{
		std::printf("Can't write into %s\n", folder.u8string().c_str());
		return 1;
	}

	const uint32_t lessons = static_cast<uint32_t>(std::max(std::atoi(options["--lessons"].c_str()), 1)), every = static_cast<uint32_t>(std::max(std::atoi(options["--keep"].c_str()), 1));
	std::printf("%s: %u pupils, %u lessons, into %s\n", who.c_str(), pupils, lessons, folder.u8string().c_str());
	const auto& report = school.GetReport();
	while (report.Lessons < lessons)
	{
		school.TeachLesson();
		if (report.Lessons % every != 0 && report.Lessons != lessons)
			continue;
		keep(report.Lessons);
		list << report.Lessons << ',' << report.Seconds << ',' << report.Practice << ',' << report.Reward << ',' << report.Falls << ',' << report.SpeedOff << '\n' << std::flush;
		std::printf("lesson %u after %.0f s (%.1f hours of practice): score %.3f, %.2f falls a minute, speed off by %.2f m/s\n", report.Lessons, report.Seconds, report.Practice, report.Reward, report.Falls, report.SpeedOff);
		if constexpr (std::is_same_v<School, PersonSchool>)
			std::printf("    hardness %.2f, wildness %.3f\n", school.GetHardness(), report.Wildness);
		std::fflush(stdout);
	}
	return examine();
}
