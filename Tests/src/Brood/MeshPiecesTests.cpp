#include "MeshPieces.h"

#include <gtest/gtest.h>

#include <algorithm>

using namespace Pillar;

namespace {

	// A flat square that stands upright. Each has vertices of its own, like everything that comes out of a model file.
	void AddSquare(std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& corner, float size)
	{
		const uint32_t first = static_cast<uint32_t>(vertices.size());
		for (const glm::vec2& at : { glm::vec2(0.0f, 0.0f), glm::vec2(1.0f, 0.0f), glm::vec2(1.0f, 1.0f), glm::vec2(0.0f, 1.0f) })
			vertices.push_back({ corner + glm::vec3(at * size, 0.0f), { 0.0f, 0.0f, 1.0f }, at });
		for (const uint32_t index : { 0u, 1u, 2u, 2u, 3u, 0u })
			indices.push_back(first + index);
	}

	// Two panes of a window next to each other, and a frame of two squares that touch. The frame has a material of its own.
	MeshData MakeWindow()
	{
		std::vector<MeshVertex> vertices;
		std::vector<uint32_t> indices;
		AddSquare(vertices, indices, { 0.0f, 0.0f, 0.0f }, 1.0f);
		AddSquare(vertices, indices, { 2.0f, 0.0f, 0.0f }, 1.0f);
		AddSquare(vertices, indices, { 0.0f, 3.0f, 0.0f }, 1.0f);
		AddSquare(vertices, indices, { 1.0f, 3.0f, 0.0f }, 1.0f);
		return MeshData::Pack(vertices, std::move(indices), { { 0, 12 }, { 12, 12 } });
	}

}

TEST(MeshPiecesTests, WhatTouchesIsOnePiece)
{
	const MeshData window = MakeWindow();
	ASSERT_TRUE(window.IsValid());
	const Pieces pieces = FindPieces(window);
	ASSERT_EQ(pieces.Boxes.size(), 3u) << "two panes, and one frame";
	const bool hasFrame = std::any_of(pieces.Boxes.begin(), pieces.Boxes.end(), [](const auto& piece) { return glm::distance(piece.second.second - piece.second.first, glm::vec3(2.0f, 1.0f, 0.0f)) < 0.01f; });
	EXPECT_TRUE(hasFrame);
	for (const uint32_t piece : pieces.Of)
		EXPECT_EQ(pieces.Boxes.count(piece), 1u);
}

TEST(MeshPiecesTests, OnlyWhatIsAskedForGoes)
{
	const MeshData window = MakeWindow();
	int asked = 0;
	const MeshData left = WithoutPieces(window, [&](const glm::vec3& low, const glm::vec3& high) {
		++asked;
		EXPECT_TRUE(glm::all(glm::lessThanEqual(low, high)));
		return low.x > 1.5f && high.y < 1.5f; // The right pane
	});
	EXPECT_GT(asked, 0);
	ASSERT_TRUE(left.IsValid());
	ASSERT_EQ(left.Levels[0].SubMeshes.size(), 2u) << "the materials stay where they are";
	EXPECT_EQ(left.Levels[0].SubMeshes[0].IndexCount, 6u);
	EXPECT_EQ(left.Levels[0].SubMeshes[1].IndexCount, 12u);
	EXPECT_EQ(FindPieces(left).Boxes.size(), 2u);
	for (uint32_t i = 0; i < left.PositionStream.size(); ++i)
		EXPECT_FALSE(left.Unpack(i).Position.x > 1.5f && left.Unpack(i).Position.y < 1.5f);

	// With everything gone, there is no mesh any more.
	EXPECT_FALSE(WithoutPieces(window, [](const glm::vec3&, const glm::vec3&) { return true; }).IsValid());
}
