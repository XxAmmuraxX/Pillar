// Turns a model into assets, like File > Import Model in the editor:
//
//   ImportModel <model.glb> <asset directory> <folder in it>
//   ImportModel Art/Brood/out/Mother/Mother.glb Sandbox/assets models/Mother
//
// Importing the same model again keeps the ID of every asset.
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ModelAssets.h"
#include "Pillar/Assets/ModelImporter.h"
#include "Pillar/Logger.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>

int main(int count, char** words)
{
	using namespace Pillar;
	if (count != 4)
	{
		std::printf("ImportModel <model.glb> <asset directory> <folder in it>\n");
		return 2;
	}
	Logger::Init();
	Logger::GetCoreLogger()->set_level(spdlog::level::warn);
	const auto start = std::chrono::steady_clock::now();
	const std::filesystem::path file = std::filesystem::u8path(words[1]), assets = std::filesystem::u8path(words[2]);
	if (!AssetRegistry::Get().Open(assets))
	{
		std::printf("Can't open the asset directory %s\n", words[2]);
		return 1;
	}
	std::string error;
	const auto model = ImportModel(file, error);
	if (!model)
	{
		std::printf("Can't import %s: %s\n", words[1], error.c_str());
		return 1;
	}
	const WrittenModel written = WriteModel(*model, assets / std::filesystem::u8path(words[3]));
	for (const auto* warnings : { &model->Warnings, &written.Warnings })
		for (const std::string& warning : *warnings)
			std::printf("Note: %s\n", warning.c_str());
	for (const ImportedMesh& mesh : model->Meshes)
		std::printf("%s: %zu points, %zu bones\n", mesh.Name.c_str(), mesh.Data.PositionStream.size(), mesh.Data.Skin.Bones.size());
	std::printf("%zu meshes, %zu images, %zu materials, %zu objects, %.1f s\n", model->Meshes.size(), model->Images.size(), model->Materials.size(), model->Nodes.size(),
	            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
	return written.Prefab ? 0 : 1;
}
