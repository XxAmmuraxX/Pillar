#pragma once

#include "DemoCreatures.h"
#include "PhysicsStage.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/ECS/Systems/CreatureSystem.h"
#include "Pillar/Renderer/Projection.h"
#include "Platform/Environment.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

// The folder that a training writes to while it runs in another program. This only ever reads it.
//
// There is a file for some of the lessons, such as lesson_00340.brain. progress.csv has a line for each of them.
class TrainingFolder
{
public:
	using Time = std::filesystem::file_time_type;

	struct Lesson
	{
		int Number = 0;
		std::filesystem::path File;
		Time Written;
	};
	// A line of progress.csv
	struct Progress
	{
		int Lesson = 0;
		float Seconds = 0.0f, Hours = 0.0f; // Of training, and of walking by all pupils together
		float Score = 0.0f, Falls = 0.0f, SpeedOff = 0.0f;
	};

	void Open(const std::filesystem::path& folder)
	{
		*this = {};
		m_Folder = folder.lexically_normal();
		if (!m_Folder.has_filename()) // It ends in a slash.
			m_Folder = m_Folder.parent_path();
	}

	// Looks what is new. Cheap enough for once a second. A folder that isn't there is simply empty.
	void Look()
	{
		namespace fs = std::filesystem;
		std::vector<Lesson> lessons;
		std::error_code problem;
		for (fs::directory_iterator file(m_Folder, problem), end; !problem && file != end; file.increment(problem))
		{
			Lesson lesson;
			std::error_code unreadable;
			lesson.Written = file->last_write_time(unreadable);
			lesson.File = file->path();
			if (!unreadable && ReadNumber(lesson.File.filename().u8string(), lesson.Number))
				lessons.push_back(std::move(lesson));
		}
		m_IsThere = fs::is_directory(m_Folder, problem);
		std::sort(lessons.begin(), lessons.end(), [](const Lesson& a, const Lesson& b) { return a.Number < b.Number; });

		// A training always begins with lesson 0. What is older than that is left over from the one before.
		m_HasRestarted = false;
		if (!lessons.empty() && lessons.front().Number == 0)
		{
			const Time began = lessons.front().Written;
			lessons.erase(std::remove_if(lessons.begin(), lessons.end(), [&](const Lesson& one) { return one.Written < began; }), lessons.end());
			m_HasRestarted = m_Began != Time{} && began != m_Began;
			m_Began = began;
		}
		m_Lessons = std::move(lessons);
		ReadProgress();
	}

	const std::filesystem::path& GetFolder() const { return m_Folder; }
	bool IsThere() const { return m_IsThere; }
	bool HasRestarted() const { return m_HasRestarted; } // Since the last look
	const std::vector<Lesson>& GetLessons() const { return m_Lessons; } // The newest is the last.
	const std::vector<Progress>& GetProgress() const { return m_Progress; }

private:
	static bool ReadNumber(const std::string& name, int& number)
	{
		const std::string before = "lesson_", after = ".brain";
		if (name.size() < before.size() + after.size() + 5 || name.size() > before.size() + after.size() + 8
			|| name.compare(0, before.size(), before) != 0 || name.compare(name.size() - after.size(), after.size(), after) != 0)
			return false;
		number = 0;
		for (size_t i = before.size(); i < name.size() - after.size(); ++i)
		{
			if (name[i] < '0' || name[i] > '9')
				return false;
			number = number * 10 + (name[i] - '0');
		}
		return true;
	}

	void ReadProgress()
	{
		const std::filesystem::path path = m_Folder / "progress.csv";
		std::error_code problem;
		const auto size = std::filesystem::file_size(path, problem);
		const Time written = problem ? Time{} : std::filesystem::last_write_time(path, problem);
		if (problem)
		{
			m_Progress.clear();
			m_ReadSize = 0;
			return;
		}
		if (size == m_ReadSize && written == m_ReadTime)
			return;
		std::ifstream file(path, std::ios::binary);
		if (!file)
			return; // Next time
		m_ReadSize = size;
		m_ReadTime = written;
		m_Progress.clear();
		std::string line;
		while (std::getline(file, line) && !file.eof()) // The last line only counts when it is complete.
		{
			std::replace(line.begin(), line.end(), ',', ' ');
			std::istringstream words(line);
			Progress now;
			if (!(words >> now.Lesson >> now.Seconds >> now.Hours >> now.Score >> now.Falls >> now.SpeedOff))
				continue; // The names of the columns, or damaged
			if (!m_Progress.empty() && now.Lesson <= m_Progress.back().Lesson)
				m_Progress.clear(); // It began again.
			m_Progress.push_back(now);
		}
	}

	std::filesystem::path m_Folder;
	std::vector<Lesson> m_Lessons;
	std::vector<Progress> m_Progress;
	Time m_Began{}, m_ReadTime{};
	std::uintmax_t m_ReadSize = 0;
	bool m_IsThere = false, m_HasRestarted = false;
};

// Watch creatures learn to walk while they are still learning. The training is another program, which now
// and then writes down what the brain knows. Here, creatures side by side try out some of these brains, and the
// newest one as soon as it is there.
class TrainingViewLayer : public Pillar::Layer
{
public:
	TrainingViewLayer() : Layer("TrainingViewLayer") {}

	void OnAttach() override
	{
		Pillar::Application::Get().GetWindow().SetVSync(true); // The training needs the computer more than this.
		std::string folder = Pillar::ReadEnvironmentVariable("PILLAR_TRAINING");
		if (folder.empty())
			folder = "training/spider";
		m_Training.Open(folder);
		m_Kind = m_Training.GetFolder().filename() == "dog" ? DemoCreature::Dog : DemoCreature::Spider; // Until the first brain says it

		m_Materials.Create();
		const auto paint = [](const glm::vec3& color, float roughness = 0.6f)
		{
			Pillar::MaterialData data;
			data.BaseColor = glm::vec4(color, 1.0f);
			data.Roughness = roughness;
			return Pillar::AssetRegistry::Get().Add(Pillar::Material::Create(data));
		};
		for (size_t i = 0; i < Lanes; ++i)
			m_Paints[i] = paint(ColorOf(i));
		m_Line = paint({ 0.93f, 0.93f, 0.9f }, 0.9f);
		m_Mat = paint({ 0.80f, 0.62f, 0.34f }, 0.9f);
		m_Bump[0] = paint({ 0.62f, 0.66f, 0.60f }, 0.9f);
		m_Bump[1] = paint({ 0.52f, 0.57f, 0.52f }, 0.9f);

		m_Stage = std::make_unique<PhysicsStage>(m_Materials, -9.81f);
		m_Creatures = std::make_unique<Pillar::CreatureSystem>(&m_Stage->Physics);
		m_Creatures->OnAttach(&m_Stage->Scene);
		for (size_t i = 0; i <= Lanes; ++i)
			m_Stage->AddPicture(Pillar::BuiltinAssets::Cube, m_Line, { PlaceOf(i) - LaneWidth * 0.5f, 0.0f, 0.0f }, { 0.05f, 0.012f, LaneLength * 2.0f }, false);
		m_Stage->AddPicture(Pillar::BuiltinAssets::Cube, m_Mat, { PlaceOf(Newest), 0.0f, 0.0f }, { LaneWidth, 0.006f, LaneLength * 2.0f }, false);

		Begin();
		LookForBrains();
	}

	void OnDetach() override
	{
		SetLooking(false);
		if (m_Creatures)
			m_Creatures->OnDetach();
		m_Creatures.reset();
		m_Stage.reset();
	}

	void OnUpdate(float dt) override
	{
		dt = std::min(dt, 0.05f); // If the computer is busy, this gets slower instead of taking more of it.
		if (!ImGui::GetIO().WantTextInput)
			HandleKeys(dt);
		m_NoteFor = std::max(m_NoteFor - dt, 0.0f);
		for (Walker& walker : m_Walkers)
			walker.NewFor = std::max(walker.NewFor - dt, 0.0f);
		if ((m_UntilLook -= dt) <= 0.0f)
			LookForBrains();

		const float time = m_IsPaused ? 0.0f : m_IsSlow ? dt * 0.2f : dt;
		if (time > 0.0f)
			MakeWish(time);
		m_Stage->OnUpdate(time);
		m_Creatures->OnUpdate(time);
		if (time > 0.0f)
			LookAfterThem(time);

		// The camera goes along with the group.
		const glm::vec3 before = m_Focus;
		m_Focus = glm::mix(m_Focus, glm::vec3(m_Drift, 0.0f, m_Middle), 1.0f - std::exp(-1.5f * dt));
		if (m_Follows)
			m_Eye += m_Focus - before;

		const uint32_t width = Pillar::Renderer::GetFrameWidth(), height = Pillar::Renderer::GetFrameHeight();
		if (width == 0 || height == 0)
			return;
		const Pillar::SceneView view{ glm::lookAt(m_Eye, m_Eye + GetForward(), glm::vec3(0.0f, 1.0f, 0.0f)),
			Pillar::PerspectiveProjection(glm::radians(50.0f), static_cast<float>(width) / height, 0.05f) };
		m_ToScreen = view.Projection * view.View;
		Pillar::RenderPassInfo pass;
		pass.Name = "Training view";
		pass.ClearColor = pass.ClearDepth = true;
		pass.ClearColorValue = { 0.55f, 0.68f, 0.82f, 1.0f };
		Pillar::SceneRenderer::Render(m_Stage->Scene, view, pass);
	}

	void OnImGuiRender() override
	{
		DrawLabels();
		if (m_ShowPanel)
			DrawPanel();
	}

private:
	static constexpr size_t Lanes = 5, Newest = Lanes - 1; // The first one has no brain.
	static constexpr float LaneWidth = 3.0f, LaneLength = 27.0f; // The length is from the middle to each end.
	static constexpr float TurnsAt = 13.0f; // How far they walk before they turn around
	static constexpr float BumpHeight = 0.17f; // Metres
	static constexpr float SoftPush = 0.7f, HardPush = 1.4f; // Compared to the top speed of its legs
	static constexpr uint16_t OnlyGround = 0x0001, OnlyCreatures = 0x8000; // They don't touch each other.

	// One creature in its lane
	struct Walker
	{
		int Lesson = -1; // Of its brain. Below 0: none
		TrainingFolder::Time Written;
		std::shared_ptr<const Pillar::Brain> Mind;

		Pillar::Entity Body; // Null as long as there is no brain for this lane
		std::vector<Pillar::Entity> Feet, LooseLegs;
		bool WasDown = false, IsUnfit = false; // Unfit: the brain is for another body, or too old.
		int Falls = 0;
		float StandsFor = 0.0f; // Seconds since it was put down
		glm::vec3 Asked{ 0.0f }, Wanted{ 0.0f }, Going{ 0.0f }; // Speeds. The last two are smoothed.
		float SpeedOff = 0.0f, WatchedFor = 0.0f;
		float NewFor = 0.0f; // Seconds in which the label still shines
	};

	// What they are asked to do, one after the other
	struct Wish
	{
		const char* Name;
		float Seconds;
		float Pace;             // 1 is as fast as their legs allow.
		float Sideways = 0.0f;  // 1 is to the right, without looking there.
		float Curves = 0.0f;    // How far they turn to each side, in radians
	};
	static constexpr size_t WishCount = 7;
	static const Wish& GetWish(size_t number)
	{
		static const Wish wishes[WishCount] = {
			{ "walk slowly", 3.5f, 0.25f },
			{ "walk fast", 5.0f, 0.75f },
			{ "stand still", 2.0f, 0.0f },
			{ "walk in curves", 7.0f, 0.5f, 0.0f, 0.8f },
			{ "go right, but look ahead", 2.5f, 0.35f, 1.0f },
			{ "go left, but look ahead", 2.5f, 0.35f, -1.0f },
			{ "walk", 4.0f, 0.5f }
		};
		return wishes[number % WishCount];
	}

	// ---- The brains ----

	void LookForBrains()
	{
		m_UntilLook = 1.0f;
		const bool wasEmpty = m_Walkers[Newest].Lesson < 0;
		m_Training.Look();
		const auto& lessons = m_Training.GetLessons();
		if (m_Training.HasRestarted())
		{
			m_Damaged.clear();
			for (size_t i = 1; i < Lanes; ++i)
				Forget(i);
		}

		// The newest one that can be read
		m_NewestDamaged = -1;
		const TrainingFolder::Lesson* newest = nullptr;
		for (size_t i = lessons.size(); i-- > 0 && !newest;)
		{
			if (Has(Newest, lessons[i]) || Give(Newest, lessons[i]))
				newest = &lessons[i];
			else if (m_NewestDamaged < 0)
				m_NewestDamaged = lessons[i].Number;
		}
		if (!newest)
			return; // Whoever walks already keeps walking.
		if (m_Training.HasRestarted())
			Say("The training has started again from the beginning.");
		else if (m_Walkers[Newest].NewFor == ShinesFor)
			Say(wasEmpty ? "This is lesson " + std::to_string(newest->Number) + ". Newer ones will come by themselves."
				: "Lesson " + std::to_string(newest->Number) + " is here! The golden " + GetName() + " has the new brain.");
		ChooseEarlierOnes(newest->Number);
	}

	// Spreads the lanes in the middle over the training so far. They only change now and then, so that there is
	// time to watch them.
	void ChooseEarlierOnes(int newest)
	{
		constexpr size_t count = Newest - 1;
		constexpr std::array<float, count> shares = { 0.1f, 0.3f, 0.6f };
		std::vector<const TrainingFolder::Lesson*> all;
		for (const auto& lesson : m_Training.GetLessons())
			if (lesson.Number > 0 && lesson.Number < newest && !IsDamaged(lesson))
				all.push_back(&lesson);

		std::array<const TrainingFolder::Lesson*, count> wanted{};
		size_t next = 0; // Each lane gets a later lesson than the one before.
		for (size_t i = 0; i < count && next < all.size(); ++i)
		{
			const size_t last = all.size() > count ? all.size() - (count - i) : i;
			while (all.size() > count && next < last && std::abs(all[next + 1]->Number - shares[i] * newest) <= std::abs(all[next]->Number - shares[i] * newest))
				++next;
			wanted[i] = all[next++];
		}
		bool isInOrder = true;
		for (size_t i = 1; i <= count; ++i)
			isInOrder &= m_Walkers[i].Lesson < 0 || (m_Walkers[i].Lesson > std::max(m_Walkers[i - 1].Lesson, 0) && m_Walkers[i].Lesson < newest);
		for (size_t i = 0; i < count; ++i)
		{
			const int now = m_Walkers[i + 1].Lesson;
			if (wanted[i] && (now < 0 || !isInOrder || wanted[i]->Number > now * 1.7f || wanted[i]->Number * 1.7f < now) && !Has(i + 1, *wanted[i]))
				Give(i + 1, *wanted[i]);
		}
	}

	bool Has(size_t lane, const TrainingFolder::Lesson& lesson) const { return m_Walkers[lane].Lesson == lesson.Number && m_Walkers[lane].Written == lesson.Written; }

	bool IsDamaged(const TrainingFolder::Lesson& lesson) const
	{
		return std::any_of(m_Damaged.begin(), m_Damaged.end(), [&](const TrainingFolder::Lesson& one) { return one.Number == lesson.Number && one.Written == lesson.Written; });
	}

	// False if the file is damaged.
	bool Give(size_t lane, const TrainingFolder::Lesson& lesson)
	{
		if (IsDamaged(lesson))
			return false;
		const std::shared_ptr<Pillar::Brain> brain = Pillar::Brain::Load(lesson.File);
		if (!brain)
		{
			m_Damaged.push_back(lesson);
			return false;
		}
		Walker& walker = m_Walkers[lane];
		walker.Lesson = lesson.Number;
		walker.Written = lesson.Written;
		walker.Mind = brain;
		walker.NewFor = ShinesFor;
		walker.Falls = 0;
		walker.SpeedOff = walker.WatchedFor = 0.0f;
		if (lane == Newest)
			ChooseKind(brain->Purpose);
		if (walker.Body) // It goes on walking, and thinks with the new brain from now on.
			walker.Body.GetComponent<Pillar::MuscleComponent>().Mind = brain;
		else
			PutDown(lane, { PlaceOf(lane) + m_Drift, 0.0f, m_Middle }, m_LookAt);
		return true;
	}

	// A brain says how many legs it is for, such as "walk 1, 3D, 4 legs".
	void ChooseKind(const std::string& purpose)
	{
		DemoCreature kind = m_Kind;
		if (purpose.find("3D, 6 legs") != std::string::npos)
			kind = DemoCreature::Spider;
		else if (purpose.find("3D, 8 legs") != std::string::npos)
			kind = DemoCreature::Crab;
		else if (purpose.find("3D, 4 legs") != std::string::npos)
			kind = DemoCreature::Dog;
		else if (purpose.find("3D, 2 legs") != std::string::npos)
			kind = DemoCreature::Strider;
		if (kind == m_Kind)
			return;
		m_Kind = kind;
		m_LostLegs = 0;
		for (size_t i = 0; i < Lanes; ++i)
			if (m_Walkers[i].Body)
				PutDown(i, { PlaceOf(i) + m_Drift, 0.0f, m_Middle }, m_LookAt);
	}

	void Forget(size_t lane)
	{
		Remove(m_Walkers[lane]);
		m_Walkers[lane] = {};
	}

	void Say(const std::string& note)
	{
		m_Note = note;
		m_NoteFor = ShinesFor;
	}

	// ---- The creatures ----

	const char* GetName() const { return m_Kind == DemoCreature::Dog ? "dog" : m_Kind == DemoCreature::Crab ? "crab" : m_Kind == DemoCreature::Strider ? "strider" : "spider"; }
	static float PlaceOf(size_t lane) { return (lane - (Lanes - 1) * 0.5f) * LaneWidth; }
	static glm::vec3 ColorOf(size_t lane)
	{
		// Grey without a brain, a stronger blue for later lessons, and gold for the newest
		static const glm::vec3 colors[Lanes] = { { 0.45f, 0.45f, 0.46f }, { 0.62f, 0.78f, 0.93f }, { 0.32f, 0.58f, 0.88f }, { 0.12f, 0.33f, 0.68f }, { 1.0f, 0.66f, 0.12f } };
		return colors[lane];
	}

	static glm::vec3 AheadOf(float yaw) { return { -std::sin(yaw), 0.0f, -std::cos(yaw) }; }
	static glm::vec3 RightOf(float yaw) { return { std::cos(yaw), 0.0f, -std::sin(yaw) }; }
	static float ShortWay(float angle) { return std::remainder(angle, glm::two_pi<float>()); }
	static float GetYaw(const Walker& walker)
	{
		const glm::vec3 ahead = PhysicsStage::Transform(walker.Body).Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
		return std::abs(ahead.x) + std::abs(ahead.z) > 1e-3f ? std::atan2(-ahead.x, -ahead.z) : 0.0f;
	}

	void Remove(Walker& walker)
	{
		for (Pillar::Entity leg : walker.LooseLegs)
			m_Stage->Scene.DestroyEntity(leg);
		walker.LooseLegs.clear();
		if (walker.Body)
			m_Stage->Scene.DestroyEntity(walker.Body);
		walker.Body = {};
		walker.Feet.clear();
	}

	void PutDown(size_t lane, const glm::vec3& place, float yaw)
	{
		Walker& walker = m_Walkers[lane];
		Remove(walker);
		walker.Body = MakeDemoCreature(m_Stage->Scene, m_Kind, place + glm::vec3(0.0f, m_HasBumps ? BumpHeight : 0.0f, 0.0f), m_Materials, m_Paints[lane]);
		PhysicsStage::Transform(walker.Body).Rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
		auto& collider = walker.Body.GetComponent<Pillar::Collider3DComponent>(); // Its legs get the same.
		collider.CategoryBits = OnlyCreatures;
		collider.MaskBits = OnlyGround;
		walker.Body.GetComponent<Pillar::CreatureComponent>().GroundMask = OnlyGround;
		walker.Body.AddComponent<Pillar::MuscleComponent>().Mind = walker.Mind;
		walker.Feet = FindFeet(walker.Body); // Always in the same order, so that everyone loses the same leg
		walker.WasDown = false;
		walker.StandsFor = 0.0f;
		walker.Asked = walker.Wanted = walker.Going = glm::vec3(0.0f);
	}

	// All of them side by side at the start, with all their legs
	void Begin()
	{
		m_Step = 0;
		m_StepTime = m_Way = m_LookAt = m_Drift = 0.0f;
		m_IsTurning = false;
		m_Middle = TurnsAt;
		m_Focus = { 0.0f, 0.0f, m_Middle };
		m_LostLegs = 0;
		for (size_t i = 0; i < Lanes; ++i)
		{
			m_Walkers[i].Falls = 0;
			m_Walkers[i].SpeedOff = m_Walkers[i].WatchedFor = 0.0f;
			if (i == 0 || m_Walkers[i].Mind)
				PutDown(i, { PlaceOf(i), 0.0f, m_Middle }, m_LookAt);
		}
		ResetCamera();
	}

	// Everyone is asked for the same: the same speed, in the same direction.
	void MakeWish(float time)
	{
		const float lookedAt = m_LookAt;
		m_StepTime += time;
		if (m_IsTurning && m_StepTime >= TurnSeconds)
		{
			m_IsTurning = false;
			m_Way = ShortWay(m_Way + glm::pi<float>());
			m_StepTime = 0.0f;
		}
		else if (!m_IsTurning && m_StepTime >= GetWish(m_Step).Seconds)
		{
			m_Step = (m_Step + 1) % WishCount;
			m_StepTime = 0.0f;
			m_IsTurning = AheadOf(m_Way).z * m_Middle > TurnsAt; // At the end of the lanes they go back.
		}

		const Wish& wish = GetWish(m_Step);
		glm::vec3 move(0.0f);
		if (m_IsTurning)
			m_LookAt = m_Way + glm::pi<float>() * std::min(m_StepTime / (TurnSeconds - 0.6f), 1.0f);
		else
		{
			m_LookAt = m_Way + wish.Curves * std::sin(glm::two_pi<float>() * m_StepTime / wish.Seconds);
			move = (wish.Sideways != 0.0f ? RightOf(m_LookAt) * wish.Sideways : AheadOf(m_LookAt)) * wish.Pace * m_TopSpeed;
		}
		// Curves lead all of them to the side and back again, so their lanes move with them.
		m_Drift += move.x * time;
		if (wish.Curves == 0.0f && wish.Sideways == 0.0f)
			m_Drift *= std::exp(-time);

		const float turn = ShortWay(m_LookAt - lookedAt) / time;
		for (size_t i = 0; i < Lanes; ++i)
		{
			Walker& walker = m_Walkers[i];
			if (!walker.Body)
				continue;
			auto& creature = walker.Body.GetComponent<Pillar::CreatureComponent>();
			creature.Move = move;
			if (glm::length(move) > 0.0f) // Like a player who keeps it in its lane, but not very well
				creature.Move.x += glm::clamp((PlaceOf(i) + m_Drift - PhysicsStage::Transform(walker.Body).Position.x) * 0.5f, -0.25f, 0.25f);
			const float off = ShortWay(m_LookAt - GetYaw(walker));
			const bool mayRest = glm::length(move) == 0.0f && !m_IsTurning && std::abs(off) < 0.2f;
			creature.Turn = mayRest ? 0.0f : glm::clamp(turn + off * 2.0f, -1.7f, 1.7f);
		}
	}

	void LookAfterThem(float time)
	{
		if (m_PushesOften && (m_UntilPush -= time) <= 0.0f)
			PushThem(SoftPush);

		// The group is where the one in the middle is, so that a single one can't lead it away.
		std::vector<float> places;
		for (const Walker& walker : m_Walkers)
			if (walker.Body)
				places.push_back(PhysicsStage::Transform(walker.Body).Position.z);
		std::sort(places.begin(), places.end());
		const float middle = (places[(places.size() - 1) / 2] + places[places.size() / 2]) * 0.5f;
		if (std::isfinite(middle))
			m_Middle = glm::clamp(middle, -LaneLength, LaneLength);

		for (size_t i = 0; i < Lanes; ++i)
		{
			Walker& walker = m_Walkers[i];
			if (!walker.Body)
				continue;
			const Pillar::CreatureState state = m_Creatures->GetState(walker.Body);
			walker.Falls += state.IsLimp && !walker.WasDown;
			walker.WasDown = state.IsLimp;
			if (state.HasMuscles)
			{
				walker.IsUnfit = walker.Mind && !state.HasBrain;
				m_TopSpeed = state.TopSpeed;
			}

			// How far it was off in the last minute or so, compared to the speed that it was
			// asked. It may take a moment to speed up, and its body may sway while it steps.
			const glm::vec3 more = walker.Body.GetComponent<Pillar::CreatureComponent>().Move - walker.Asked;
			walker.Asked += more * std::min(m_TopSpeed * time / 0.6f / std::max(glm::length(more), 1e-4f), 1.0f);
			const float share = 1.0f - std::exp(-time / 0.3f);
			walker.Going = glm::mix(walker.Going, m_Stage->Physics.GetLinearVelocity(walker.Body), share);
			walker.Wanted = glm::mix(walker.Wanted, walker.Asked, share);
			const glm::vec3 off = walker.Going - walker.Wanted;
			if ((walker.StandsFor += time) > 1.5f) // It starts from a standstill.
			{
				walker.WatchedFor += time;
				walker.SpeedOff = glm::mix(walker.SpeedOff, glm::length(glm::vec2(off.x, off.z)), std::min(std::max(time / walker.WatchedFor, time / 60.0f), 1.0f));
			}

			// Tears off what the others have lost already, too. That only works once it stands.
			if (state.HasMuscles && static_cast<int>(walker.LooseLegs.size()) < m_LostLegs)
			{
				const size_t order[] = { 1, 3, 5, 0 }; // Not all on one side
				const entt::entity leg = m_Creatures->TearOff(walker.Feet[order[walker.LooseLegs.size()] % walker.Feet.size()]);
				if (leg != entt::null)
					walker.LooseLegs.push_back(Pillar::Entity(leg, &m_Stage->Scene));
			}

			const glm::vec3 place = PhysicsStage::Transform(walker.Body).Position;
			const bool isNear = std::abs(place.z - m_Middle) < 6.0f && std::abs(place.x - PlaceOf(i) - m_Drift) < LaneWidth * 0.9f && place.y > -1.0f && place.y < 5.0f;
			if (!isNear) // Also if it is nowhere at all
				PutDown(i, { PlaceOf(i) + m_Drift, 0.0f, m_Middle }, m_LookAt);
		}
	}

	int GetMostLostLegs() const { return m_Kind == DemoCreature::Strider ? 0 : m_Kind == DemoCreature::Dog ? 1 : 3; }

	void PushThem(float speed)
	{
		m_UntilPush = 7.0f;
		const float way = m_Stage->Random(0.0f, glm::two_pi<float>());
		for (const Walker& walker : m_Walkers)
			if (walker.Body)
				m_Stage->Physics.AddVelocity(walker.Body, glm::vec3(std::cos(way), 0.0f, std::sin(way)) * speed * m_TopSpeed);
		if (m_NoteFor > 0.0f)
			return; // Something that matters more
		Say("Push!");
		m_NoteFor = 1.0f;
	}

	void TearLegsOff()
	{
		if (m_LostLegs < GetMostLostLegs())
		{
			++m_LostLegs;
			Say("One leg less for everyone. R gives them back.");
		}
		else
			Say("They need the legs that are left. R gives the others back.");
	}

	// Every lane has the same bumps, or it wouldn't be fair.
	void SetBumps(bool hasBumps)
	{
		m_HasBumps = hasBumps;
		for (Pillar::Entity bump : m_Bumps)
			m_Stage->Scene.DestroyEntity(bump);
		m_Bumps.clear();
		const float width = LaneWidth * 0.5f;
		for (int row = 0; hasBumps && row < static_cast<int>(LaneLength * 2.0f / width); ++row)
			for (int side = 0; side < 2; ++side)
			{
				const float height = m_Stage->Random(0.01f, BumpHeight);
				for (size_t i = 0; i < Lanes; ++i)
					m_Bumps.push_back(m_Stage->AddBox({ width, height, width }, { PlaceOf(i) + (side - 0.5f) * width, height * 0.5f, (row + 0.5f) * width - LaneLength }, m_Bump[(row + side) % 2]));
			}
		for (size_t i = 0; i < Lanes; ++i) // The ground under them has changed.
			if (m_Walkers[i].Body)
				PutDown(i, { PlaceOf(i) + m_Drift, 0.0f, m_Middle }, m_LookAt);
	}

	// ---- What can be read ----

	static ImU32 InkOf(size_t lane, float alpha = 1.0f)
	{
		const glm::vec3 color = lane == Newest - 1 ? glm::vec3(0.22f, 0.47f, 0.88f) : lane == 0 ? glm::vec3(0.62f) : ColorOf(lane); // Dark ones are hard to see on the panel.
		return ImGui::ColorConvertFloat4ToU32({ color.r, color.g, color.b, alpha });
	}

	std::string TitleOf(size_t lane) const
	{
		const Walker& walker = m_Walkers[lane];
		if (lane == 0)
			return "no brain";
		return (lane == Newest ? "newest: lesson " : "lesson ") + std::to_string(walker.Lesson);
	}

	// Text with a dark plate behind it. The place is the middle of its lower edge.
	static void DrawPlate(const ImVec2& place, const std::string& title, const std::string& below, ImU32 mark, float size, bool shines)
	{
		ImDrawList* list = ImGui::GetBackgroundDrawList();
		ImFont* font = ImGui::GetFont();
		const float less = size * 0.8f, edge = size * 0.4f, dot = mark ? size * 0.75f : 0.0f;
		const ImVec2 first = font->CalcTextSizeA(size, 1e9f, 0.0f, title.c_str()), second = below.empty() ? ImVec2(0.0f, 0.0f) : font->CalcTextSizeA(less, 1e9f, 0.0f, below.c_str());
		const float width = std::max(first.x + dot, second.x) + edge * 2.0f, height = first.y + second.y + edge * 1.4f;
		const ImVec2 corner(std::round(place.x - width * 0.5f), std::round(place.y - height)), other(corner.x + width, corner.y + height);
		list->AddRectFilled(corner, other, IM_COL32(16, 19, 26, 205), 5.0f);
		if (shines)
			list->AddRect(corner, other, IM_COL32(255, 205, 90, 255), 5.0f, 0, 2.5f);
		const float left = corner.x + (width - first.x - dot) * 0.5f, top = corner.y + edge * 0.7f;
		if (mark)
			list->AddCircleFilled({ left + dot * 0.35f, top + first.y * 0.5f }, size * 0.28f, mark);
		list->AddText(font, size, { left + dot, top }, IM_COL32(255, 255, 255, 255), title.c_str());
		if (!below.empty())
			list->AddText(font, less, { corner.x + (width - second.x) * 0.5f, top + first.y }, IM_COL32(200, 205, 214, 255), below.c_str());
	}

	void DrawLabels() const
	{
		const ImGuiViewport* window = ImGui::GetMainViewport();
		const float size = ImGui::GetFontSize() * 1.15f;
		for (size_t i = 0; i < Lanes; ++i)
		{
			const Walker& walker = m_Walkers[i];
			if (!walker.Body)
				continue;
			const glm::vec4 place = m_ToScreen * glm::vec4(PhysicsStage::Transform(walker.Body).Position + glm::vec3(0.0f, 0.65f, 0.0f), 1.0f);
			if (place.w < 0.1f)
				continue; // Behind the camera
			const std::string falls = walker.IsUnfit ? "This brain does not fit." : walker.WasDown ? "is down" : (walker.Falls == 0 ? "no fall" : std::to_string(walker.Falls) + (walker.Falls == 1 ? " fall" : " falls")) + " in " + ShortTimeOf(walker.WatchedFor);
			DrawPlate({ window->Pos.x + (place.x / place.w * 0.5f + 0.5f) * window->Size.x, window->Pos.y + (0.5f - place.y / place.w * 0.5f) * window->Size.y },
				TitleOf(i), falls, InkOf(i), size, walker.NewFor > 0.0f);
		}

		const Wish& now = GetWish(m_Step);
		char wish[96];
		if (m_IsTurning || now.Pace == 0.0f)
			std::snprintf(wish, sizeof(wish), "They are all asked to: %s", m_IsTurning ? "turn around" : now.Name);
		else
			std::snprintf(wish, sizeof(wish), "They are all asked to: %s, %.1f m/s", now.Name, now.Pace * m_TopSpeed);
		const float begin = m_ShowPanel ? std::min(m_PanelEnd, window->Pos.x + window->Size.x * 0.5f) : window->Pos.x; // Beside the panel
		const float middle = (begin + window->Pos.x + window->Size.x) * 0.5f, top = window->Pos.y + size * 3.0f;
		DrawPlate({ middle, top }, wish, "", 0, size, false);
		if (m_NoteFor > 0.0f)
			DrawPlate({ middle, top + size * 2.2f }, m_Note, "", 0, size, true);
		else if (m_IsPaused)
			DrawPlate({ middle, top + size * 2.2f }, "Pause. P goes on.", "", 0, size, false);
	}

	static std::string ShortTimeOf(float seconds)
	{
		const int all = static_cast<int>(seconds);
		return all < 100 ? std::to_string(all) + " s" : std::to_string(all / 60) + " min";
	}

	static std::string DurationOf(float seconds)
	{
		char text[48];
		const int all = static_cast<int>(std::max(seconds, 0.0f));
		if (all < 60)
			std::snprintf(text, sizeof(text), "%d seconds", all);
		else if (all < 3600)
			std::snprintf(text, sizeof(text), "%d min %d s", all / 60, all % 60);
		else
			std::snprintf(text, sizeof(text), "%d h %d min", all / 3600, all / 60 % 60);
		return text;
	}

	void DrawPanel()
	{
		ImGui::SetNextWindowPos({ 12.0f, 12.0f }, ImGuiCond_FirstUseEver);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, { 0.32f, 0.35f, 0.42f, 1.0f }); // So that empty boxes can be seen
		if (ImGui::Begin("Watch the training", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			DrawProgress();
			ImGui::Separator();
			DrawTable();
			ImGui::Separator();
			DrawButtons();
			const float end = ImGui::GetWindowPos().x + ImGui::GetWindowWidth();
			m_PanelEnd = ImGui::GetWindowPos().x < 100.0f + ImGui::GetMainViewport()->Pos.x ? end : ImGui::GetMainViewport()->Pos.x;
		}
		ImGui::End();
		ImGui::PopStyleColor();
	}

	void DrawProgress()
	{
		const auto& lessons = m_Training.GetLessons();
		const auto& progress = m_Training.GetProgress();
		if (lessons.empty())
		{
			ImGui::Text("There is no brain to watch yet.");
			ImGui::Text(m_Training.IsThere() ? "It shows up by itself. This folder is still empty:" : "Start the training now. It makes this folder:");
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + CurveWidth);
			ImGui::TextDisabled("%s", m_Training.GetFolder().u8string().c_str());
			ImGui::PopTextWrapPos();
			return;
		}
		if (m_Walkers[Newest].Lesson >= 0)
		{
			if (m_Walkers[Newest].Lesson == 0)
				ImGui::Text("The brain has not learned anything yet.");
			else
				ImGui::Text("The newest brain has had %d lessons.", m_Walkers[Newest].Lesson);
			const auto age = std::chrono::duration_cast<std::chrono::seconds>(TrainingFolder::Time::clock::now() - m_Walkers[Newest].Written).count();
			if (age < 600)
				ImGui::TextDisabled("It came %s ago.", DurationOf(static_cast<float>(age)).c_str());
			else
				ImGui::TextDisabled("Nothing new for %s. Maybe the training is over.", DurationOf(static_cast<float>(age)).c_str());
		}
		if (m_NewestDamaged >= 0)
			ImGui::Text("The file of lesson %d is damaged, so it is left out.", m_NewestDamaged);
		if (progress.empty())
		{
			ImGui::Text("The curves come with the first results.");
			return;
		}
		ImGui::Text("The training has taken %s so far.", DurationOf(progress.back().Seconds).c_str());
		ImGui::Text("In that time they have walked for %.0f hours,", progress.back().Hours);
		ImGui::Text("because many copies practise at the same time.");
		ImGui::Spacing();
		DrawCurve("Score. Higher is better.", "%.2f", &TrainingFolder::Progress::Score, false);
		DrawCurve("Falls in a minute. Lower is better.", "%.1f", &TrainingFolder::Progress::Falls, true);
		DrawCurve("Speed is off by, in m/s. Lower is better.", "%.2f", &TrainingFolder::Progress::SpeedOff, true);
		ImGui::TextDisabled("In school it is harder: pushes, bumps, and lost legs.");
	}

	// One number over all lessons. Shows the lesson under the mouse.
	void DrawCurve(const char* title, const char* format, float TrainingFolder::Progress::* value, bool startsAtZero) const
	{
		const auto& progress = m_Training.GetProgress();
		char text[64];
		std::snprintf(text, sizeof(text), format, progress.back().*value);
		ImGui::TextUnformatted(title);
		const float width = CurveWidth, height = 46.0f, labels = 40.0f;
		ImGui::SameLine(width - ImGui::CalcTextSize(text).x + ImGui::GetStyle().WindowPadding.x);
		ImGui::TextUnformatted(text);

		const ImVec2 corner = ImGui::GetCursorScreenPos();
		ImGui::PushID(title);
		ImGui::InvisibleButton("curve", { width, height });
		const bool isUnderMouse = ImGui::IsItemHovered();
		ImGui::PopID();

		float least = progress.front().*value, most = least;
		for (const auto& one : progress)
		{
			least = std::min(least, one.*value);
			most = std::max(most, one.*value);
		}
		if (startsAtZero)
			least = std::min(least, 0.0f);
		if (most - least < 0.01f)
			most = least + 0.01f;
		const float first = static_cast<float>(progress.front().Lesson), last = static_cast<float>(progress.back().Lesson);
		const float left = corner.x + labels, right = corner.x + width - 5.0f, top = corner.y + 5.0f, bottom = corner.y + height - 5.0f;
		const auto at = [&](const TrainingFolder::Progress& one)
		{
			return ImVec2(last > first ? left + (one.Lesson - first) / (last - first) * (right - left) : right, bottom - (one.*value - least) / (most - least) * (bottom - top));
		};

		ImDrawList* list = ImGui::GetWindowDrawList();
		const ImU32 faint = ImGui::GetColorU32(ImGuiCol_TextDisabled), grid = ImGui::GetColorU32(ImGuiCol_Border, 0.6f), blue = IM_COL32(57, 135, 229, 255);
		list->AddLine({ left, top }, { right, top }, grid);
		list->AddLine({ left, bottom }, { right, bottom }, grid);
		const float size = ImGui::GetFontSize();
		std::snprintf(text, sizeof(text), format, most);
		list->AddText({ corner.x, top - size * 0.5f }, faint, text);
		std::snprintf(text, sizeof(text), format, least);
		list->AddText({ corner.x, bottom - size * 0.5f }, faint, text);

		const size_t stride = progress.size() / 300 + 1;
		std::vector<ImVec2> points;
		for (size_t i = (progress.size() - 1) % stride; i < progress.size(); i += stride)
			points.push_back(at(progress[i]));
		list->AddPolyline(points.data(), static_cast<int>(points.size()), blue, 0, 2.0f);
		// The brains that walk here
		for (size_t lane = 1; lane < Lanes; ++lane)
			for (const auto& one : progress)
				if (one.Lesson == m_Walkers[lane].Lesson)
				{
					list->AddCircleFilled(at(one), 5.5f, ImGui::GetColorU32(ImGuiCol_WindowBg));
					list->AddCircleFilled(at(one), 4.0f, InkOf(lane));
				}

		if (!isUnderMouse)
			return;
		const auto nearest = std::min_element(progress.begin(), progress.end(), [&](const auto& a, const auto& b) { return std::abs(at(a).x - ImGui::GetMousePos().x) < std::abs(at(b).x - ImGui::GetMousePos().x); });
		list->AddLine({ at(*nearest).x, top }, { at(*nearest).x, bottom }, faint);
		list->AddCircleFilled(at(*nearest), 3.5f, IM_COL32_WHITE);
		std::snprintf(text, sizeof(text), format, *nearest.*value);
		ImGui::SetTooltip("Lesson %d: %s", nearest->Lesson, text);
	}

	void DrawTable() const
	{
		if (!ImGui::BeginTable("walkers", 3, ImGuiTableFlags_SizingFixedFit))
			return;
		ImGui::TableSetupColumn("Here", 0, 170.0f);
		ImGui::TableSetupColumn("Falls", 0, 90.0f);
		ImGui::TableSetupColumn("Speed is off by", 0, 110.0f);
		ImGui::TableHeadersRow();
		for (size_t i = 0; i < Lanes; ++i)
		{
			const Walker& walker = m_Walkers[i];
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			const float size = ImGui::GetFontSize();
			const ImVec2 place = ImGui::GetCursorScreenPos();
			ImGui::GetWindowDrawList()->AddCircleFilled({ place.x + size * 0.4f, place.y + size * 0.5f }, size * 0.32f, InkOf(i, walker.Body ? 1.0f : 0.3f));
			ImGui::Dummy({ size * 0.8f, size });
			ImGui::SameLine();
			if (!walker.Body)
			{
				ImGui::TextDisabled("waits for a lesson");
				continue;
			}
			ImGui::TextUnformatted(TitleOf(i).c_str());
			ImGui::TableNextColumn();
			ImGui::Text("%d in %s", walker.Falls, ShortTimeOf(walker.WatchedFor).c_str()); // The count begins again with every brain.
			ImGui::TableNextColumn();
			if (walker.WatchedFor > 1.0f)
				ImGui::Text("%.2f m/s", walker.SpeedOff);
			else
				ImGui::TextDisabled("...");
		}
		ImGui::EndTable();
	}

	void DrawButtons()
	{
		if (ImGui::Button("Push them (B)"))
			PushThem(HardPush);
		ImGui::SameLine();
		if (ImGui::Button("Tear a leg off (L)"))
			TearLegsOff();
		ImGui::SameLine();
		if (ImGui::Button("Start again (R)"))
			Begin();
		bool hasBumps = m_HasBumps;
		if (ImGui::Checkbox("Bumps (G)", &hasBumps))
			SetBumps(hasBumps);
		ImGui::SameLine();
		ImGui::Checkbox("Slow motion (T)", &m_IsSlow);
		ImGui::SameLine();
		ImGui::Checkbox("Pause (P)", &m_IsPaused);
		ImGui::Checkbox("Push them now and then", &m_PushesOften);
		ImGui::SameLine();
		ImGui::Checkbox("Camera goes along", &m_Follows);
		ImGui::TextUnformatted("Right mouse button: look around.  W A S D Q E: fly\n"
			"C: camera back.  F1: hide this.  Esc: close");
	}

	// ---- The player ----

	glm::vec3 GetForward() const { return { std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch), -std::cos(m_Yaw) * std::cos(m_Pitch) }; }

	void ResetCamera()
	{
		m_Eye = m_Focus + glm::vec3(-3.9f, 7.2f, 15.0f); // The panel hides the left side.
		m_Yaw = 0.0f;
		m_Pitch = -0.44f;
	}

	void SetLooking(bool looking)
	{
		if (looking != m_IsLooking)
			Pillar::Input::SetCursorMode(looking ? Pillar::CursorMode::Locked : Pillar::CursorMode::Normal);
		m_IsLooking = looking;
	}

	void HandleKeys(float dt)
	{
		using Pillar::Input;
		if (Input::IsKeyJustPressed(PIL_KEY_ESCAPE))
			Pillar::Application::Get().Close();
		if (Input::IsKeyJustPressed(PIL_KEY_R))
			Begin();
		if (Input::IsKeyJustPressed(PIL_KEY_B))
			PushThem(HardPush);
		if (Input::IsKeyJustPressed(PIL_KEY_L))
			TearLegsOff();
		if (Input::IsKeyJustPressed(PIL_KEY_G))
			SetBumps(!m_HasBumps);
		if (Input::IsKeyJustPressed(PIL_KEY_T))
			m_IsSlow = !m_IsSlow;
		if (Input::IsKeyJustPressed(PIL_KEY_P))
			m_IsPaused = !m_IsPaused;
		if (Input::IsKeyJustPressed(PIL_KEY_C))
			ResetCamera();
		if (Input::IsKeyJustPressed(PIL_KEY_F1))
			m_ShowPanel = !m_ShowPanel;

		const bool isOverPanel = ImGui::GetIO().WantCaptureMouse && !m_IsLooking;
		SetLooking(Input::IsMouseButtonDown(PIL_MOUSE_BUTTON_RIGHT) && !isOverPanel);
		if (m_IsLooking)
		{
			const auto [x, y] = Input::GetMouseDelta();
			m_Yaw += x * 0.0025f;
			m_Pitch = std::clamp(m_Pitch - y * 0.0025f, -1.5f, 1.5f);
		}

		const auto key = [](int positive, int negative) { return float(Input::IsKeyDown(positive)) - float(Input::IsKeyDown(negative)); };
		const float speed = Input::IsKeyDown(PIL_KEY_LEFT_SHIFT) ? 25.0f : 8.0f;
		const glm::vec3 right(std::cos(m_Yaw), 0.0f, std::sin(m_Yaw));
		m_Eye += (GetForward() * key(PIL_KEY_W, PIL_KEY_S) + right * key(PIL_KEY_D, PIL_KEY_A) + glm::vec3(0.0f, key(PIL_KEY_E, PIL_KEY_Q), 0.0f)) * speed * dt;
		m_Eye.y = std::max(m_Eye.y, 0.3f);
	}

	static constexpr float CurveWidth = 380.0f;
	static constexpr float ShinesFor = 5.0f, TurnSeconds = 3.4f;

	TrainingFolder m_Training;
	std::vector<TrainingFolder::Lesson> m_Damaged;
	int m_NewestDamaged = -1;
	DemoCreature m_Kind = DemoCreature::Spider;
	float m_UntilLook = 0.0f, m_NoteFor = 0.0f;
	std::string m_Note;

	PhysicsDemoMaterials m_Materials;
	std::array<Pillar::AssetID, Lanes> m_Paints;
	std::array<Pillar::AssetID, 2> m_Bump;
	Pillar::AssetID m_Line, m_Mat;
	std::unique_ptr<PhysicsStage> m_Stage;
	std::unique_ptr<Pillar::CreatureSystem> m_Creatures;
	std::array<Walker, Lanes> m_Walkers;
	std::vector<Pillar::Entity> m_Bumps;

	size_t m_Step = 0; // Of the wishes
	float m_StepTime = 0.0f;
	float m_Way = 0.0f, m_LookAt = 0.0f; // Where the lanes lead to now, and where they should look
	float m_Drift = 0.0f;  // How far all of them should be to the side of their lanes
	float m_Middle = 0.0f; // Where the group is along the lanes
	float m_TopSpeed = 1.5f, m_UntilPush = 7.0f;
	bool m_IsTurning = false, m_HasBumps = false, m_PushesOften = true;
	int m_LostLegs = 0;

	glm::mat4 m_ToScreen{ 1.0f };
	glm::vec3 m_Eye{ 0.0f }, m_Focus{ 0.0f }; // The camera follows the focus, and that follows the group.
	float m_Yaw = 0.0f, m_Pitch = 0.0f, m_PanelEnd = 0.0f;
	bool m_Follows = true, m_IsLooking = false, m_IsSlow = false, m_IsPaused = false, m_ShowPanel = true;
};
