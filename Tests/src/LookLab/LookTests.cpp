// The files of the look lab: a look comes back as it was saved, and every place says things that exist.

#include "Look.h"
#include "Place.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace {

const std::filesystem::path Folder = std::filesystem::u8path(LOOKLAB_FOLDER);

nlohmann::json Read(const std::filesystem::path& file)
{
	std::ifstream stream(file);
	return nlohmann::json::parse(stream, nullptr, false);
}

// Files keep five digits, so that people can read them.
float Shorten(float value)
{
	char text[32];
	std::snprintf(text, sizeof(text), "%.3f", value);
	return std::strtof(text, nullptr);
}

// A look in which nothing is as usual
Look MakeOther()
{
	Look look;
	float number = 0.11f;
	for (const LookEntry& entry : GetLookEntries())
	{
		if (const auto* isOn = std::get_if<bool Look::*>(&entry.Value))
			look.**isOn = !(look.**isOn);
		else if (const auto* value = std::get_if<float Look::*>(&entry.Value))
			look.**value = Shorten(look.**value + number);
		else
			look.*std::get<glm::vec3 Look::*>(entry.Value) = { Shorten(number), 0.5f, Shorten(1.0f - number) };
		number += 0.007f;
	}
	LampLook lamp;
	lamp.On = false;
	lamp.Color = { 0.1f, 0.2f, 0.3f };
	lamp.Strength = 7.5f;
	lamp.Range = 12.0f;
	lamp.Size = 0.5f;
	lamp.Angle = 33.0f;
	lamp.Edge = 0.25f;
	lamp.Shadows = false;
	lamp.Flicker = 0.75f;
	look.LampGroups["candle"] = lamp;
	return look;
}

TEST(LookLabTests, ALookComesBackAsItWasSaved)
{
	const Look other = MakeOther();
	Look back;
	FromJson(nlohmann::json::parse(ToJson(other).dump()), back);
	for (const LookEntry& entry : GetLookEntries())
		EXPECT_FALSE(IsDifferent(entry, other, back)) << entry.Key;
	ASSERT_EQ(back.LampGroups.count("candle"), 1u);
	EXPECT_TRUE(back.LampGroups["candle"] == other.LampGroups.at("candle"));
}

TEST(LookLabTests, WhatAFileDoesNotMentionStays)
{
	Look look = MakeOther();
	FromJson({ { "exposure", 2.0f }, { "groups", { { "candle", { { "strength", 1.0f } } } } } }, look);
	const Look before = MakeOther();
	EXPECT_FLOAT_EQ(look.Exposure, 2.0f);
	for (const LookEntry& entry : GetLookEntries())
		if (std::string(entry.Key) != "exposure")
			EXPECT_FALSE(IsDifferent(entry, look, before)) << entry.Key;
	LampLook lamp = before.LampGroups.at("candle");
	lamp.Strength = 1.0f;
	EXPECT_TRUE(look.LampGroups["candle"] == lamp);
}

TEST(LookLabTests, EveryNameIsUsedOnce)
{
	std::set<std::string> names;
	for (const LookEntry& entry : GetLookEntries())
	{
		EXPECT_TRUE(names.insert(entry.Key).second) << entry.Key;
		EXPECT_LT(entry.Low, entry.IsSwitch() ? 2.0f : entry.High) << entry.Key;
	}
}

// A name that nobody knows would do nothing, and nobody would notice.
TEST(LookLabTests, PlacesOnlyNameWhatExists)
{
	std::set<std::string> known = { "groups" };
	for (const LookEntry& entry : GetLookEntries())
		known.insert(entry.Key);
	const auto files = Place::FindAll(Folder / "places");
	ASSERT_GE(files.size(), 5u);
	for (const auto& file : files)
	{
		SCOPED_TRACE(file.filename().u8string());
		const nlohmann::json place = Read(file);
		ASSERT_TRUE(place.is_object());
		EXPECT_FALSE(place.value("title", "").empty());
		EXPECT_FALSE(place.value("about", "").empty());
		EXPECT_FALSE(place.value("views", nlohmann::json::array()).empty());
		for (const auto& view : place["views"])
		{
			EXPECT_FALSE(view.value("name", "").empty());
			EXPECT_EQ(view.value("eye", nlohmann::json::array()).size(), 3u);
			EXPECT_EQ(view.value("target", nlohmann::json::array()).size(), 3u);
		}

		std::string models;
		for (const std::string model : place.value("models", nlohmann::json::array()))
		{
			const auto prefab = Folder / "../Sandbox/assets/models" / model / (model.substr(model.find_last_of('/') + 1) + ".prefab.json");
			std::ifstream stream(prefab);
			ASSERT_TRUE(stream.is_open()) << model << " isn't there";
			std::stringstream text;
			text << stream.rdbuf();
			models += text.str();
		}

		std::vector<nlohmann::json> looks = { place.value("look", nlohmann::json::object()) };
		const nlohmann::json others = place.value("looks", nlohmann::json::object());
		looks.insert(looks.end(), others.begin(), others.end());
		for (const auto& look : looks)
		{
			for (const auto& [name, value] : look.items())
				EXPECT_EQ(known.count(name), 1u) << name;
			const nlohmann::json groups = look.value("groups", nlohmann::json::object());
			for (const auto& [group, lamp] : groups.items())
				EXPECT_TRUE(group == "torch" || models.find("\"Light | " + group + " 1\"") != std::string::npos) << "No lamp belongs to " << group;
		}
		const nlohmann::json swings = place.value("swings", nlohmann::json::object()), glows = place.value("glows", nlohmann::json::object());
		for (const auto& [name, swing] : swings.items())
			EXPECT_NE(models.find("\"Swing | " + name + "\""), std::string::npos) << name;
		for (const auto& [material, group] : glows.items())
			EXPECT_NE(models.find("\"Light | " + group.get<std::string>() + " 1\""), std::string::npos) << group;
	}
}

} // namespace
