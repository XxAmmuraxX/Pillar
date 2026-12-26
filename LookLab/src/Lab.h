#pragma once

#include "LiveWork.h"
#include "Look.h"
#include "Pictures.h"
#include "Place.h"
#include "SplitPicture.h"
#include "Stage.h"
#include "Things.h"
#include "Visitor.h"

#include "Film.h"

#include "Pillar/Renderer/Renderer3D.h"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Everything that the lab does, without its panel (see Panel.cpp) and its window (see Main.cpp)
class Lab
{
public:
	enum class Shows { Now, Before, Both };

	explicit Lab(std::filesystem::path folder); // The folder LookLab of the project
	~Lab();

	void Update(float dt);
	void Draw();
	void DrawPanel();

	bool WantsToClose() const { return m_IsDone; }

	// As in the file do.json: tells the lab what to show. That is how somebody else can prepare something for the user.
	void Do(const nlohmann::json& order);

private:
	// Places
	void Enter(size_t place, const nlohmann::json& things = {});
	void Reload(); // The same place at the same spot, after its files have changed
	void GoTo(size_t view);
	size_t FindPlace(const std::string& name) const;

	// Pictures
	void Render(const Look& look, const Pillar::SceneView& view, const std::shared_ptr<Pillar::Framebuffer>& output);
	void Compose(const Pillar::SceneView& view, const std::shared_ptr<Pillar::Framebuffer>& output); // As m_Shows says. Null: to the window
	void Prepare(std::shared_ptr<Pillar::Framebuffer>& picture, uint32_t width, uint32_t height) const;
	Pillar::SceneView GetView(float shape, const Look& look) const;
	void ShowMe(); // Writes a picture and everything that belongs to it, so that others can see what is meant
	void TakeAll(bool everyPlace);
	void NextPicture();
	void SetPhoto(const std::filesystem::path& file);
	std::filesystem::path GetPictureFile(size_t place, size_t view) const;

	void HandleKeys();
	void MeasureCosts();
	void Tour(float dt);

	void SaveSession() const;
	bool LoadSession();
	void LookAtOrders();

	void DrawPlaces();
	void DrawComparison();
	void DrawEntry(const LookEntry& entry);
	void DrawLamps();
	void DrawThings();
	void DrawNews();
	void DrawLabels();
	void Say(const std::string& text, float seconds = 6.0f);

	std::filesystem::path m_Folder;
	std::vector<std::filesystem::path> m_Files; // Of the places
	std::vector<std::string> m_Titles;
	size_t m_Number = 0, m_View = 0;

	std::unique_ptr<Stage> m_Stage;
	std::unique_ptr<Place> m_Place;
	std::unique_ptr<Things> m_Things;
	Visitor m_You;
	std::string m_LastKind = "Balls";
	bool m_IsStill = false; // Time doesn't pass.

	Look m_Now, m_Before;
	Shows m_Shows = Shows::Now;
	float m_Line = 0.5f, m_Difference = 0.0f;
	bool m_DragsLine = false;
	std::shared_ptr<Pillar::Texture2D> m_Photo; // Instead of m_Before
	std::string m_PhotoName;

	std::shared_ptr<Pillar::Framebuffer> m_NowPicture, m_BeforePicture, m_Large;
	std::shared_ptr<SplitPicture> m_Split = std::make_shared<SplitPicture>();
	Pillar::PostProcessStack m_Window;

	std::unique_ptr<LiveWork> m_Live;
	Pictures m_Pictures;
	struct Job
	{
		size_t Place, View;
		std::filesystem::path File;
	};
	std::deque<Job> m_Jobs;
	int m_JobWaits = -1;
	bool m_ClosesAfterJobs = false;
	nlohmann::json m_AfterJobs; // Where the user was before
	Film m_Film;
	float m_FilmFor = 0.0f;
	std::optional<float> m_Tour; // How far, in views
	float m_TourPace = 0.25f;    // Views per second

	struct Cost
	{
		size_t Entry = 0;
		int Pictures = 0;
		float With = 0.0f, Without = 0.0f;
		int CountWith = 0, CountWithout = 0;
	};
	std::optional<Cost> m_Cost;
	std::map<std::string, float> m_Costs; // In milliseconds, by the key of the switch
	Look m_NowBeforeCosts;
	Shows m_ShowsBeforeCosts = Shows::Now;

	struct News
	{
		std::string Text;
		float Left;
	};
	std::vector<News> m_News;
	std::string m_Message; // From an order. Stays until the user closes it.
	std::filesystem::file_time_type m_OrderTime{}, m_PlaceTime{};
	float m_NextLook = 0.0f, m_NextSave = 4.0f, m_Leaves = -1.0f;
	bool m_ShowsPanel = true, m_IsDone = false;
	Pillar::Renderer3D::Stats m_Drawn;
	float m_Picture = 16.0f, m_Graphics = 0.0f, m_Processor = 0.0f; // Milliseconds, smooth
	char m_NewName[64] = "";
};
