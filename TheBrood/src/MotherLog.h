#pragma once

#include "MotherMind.h"

#include <cstdio>
#include <cstdlib>

// For measuring how she moves: her body, her head and all feet in every picture. Writes to the file that the
// environment variable BROOD_LOG names, or nothing at all.
class MotherLog
{
public:
	explicit MotherLog(const char* variable = "BROOD_LOG")
	{
		if (const char* file = std::getenv(variable))
			m_File = std::fopen(file, "w");
	}
	~MotherLog()
	{
		if (m_File)
			std::fclose(m_File);
	}
	MotherLog(const MotherLog&) = delete;
	MotherLog& operator=(const MotherLog&) = delete;

	void Write(float dt, Stage& stage, const MotherBody& mother, const MotherMind& mind)
	{
		if (!m_File)
			return;
		const glm::vec3 body = mother.GetPlace(), head = mother.GetFace(), gaze = mother.GetGaze(), ahead = mother.GetForward();
		std::fprintf(m_File, "%f,%d,%d,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f", dt, static_cast<int>(mind.GetMode()), stage.Bodies.GetNeck(mother.Head).IsGliding ? 1 : 0, body.x, body.y, body.z, head.x, head.y, head.z, gaze.x, gaze.y, gaze.z, ahead.x, ahead.z);
		for (Pillar::Entity sole : mother.Soles)
		{
			const glm::vec3 foot = stage.Level.GetWorldPosition(sole), wanted = stage.Creatures.GetFootPosition(sole);
			std::fprintf(m_File, ",%d,%f,%f,%f,%f", stage.Creatures.IsPlanted(sole) ? 1 : 0, foot.x, foot.y, foot.z, glm::length(foot - wanted));
		}
		const Pillar::CreatureState state = stage.Creatures.GetState(mother.Walker);
		const glm::vec3 up = glm::normalize(glm::vec3(stage.Level.ComputeWorldTransform(mother.Walker)[1]));
		std::fprintf(m_File, ",%f,%f,%f,%f", up.x, up.z, state.Shift.x, state.Shift.z);
		for (Pillar::Entity sole : mother.Soles)
			std::fprintf(m_File, ",%f", stage.Creatures.GetLoad(sole));
		std::fprintf(m_File, "\n");
	}

private:
	std::FILE* m_File = nullptr;
};
