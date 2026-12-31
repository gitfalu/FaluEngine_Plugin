#include "AnimationClipAsset.h"
#include "AnimationCache.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>

namespace FaluEngine
{
	namespace
	{
		std::shared_ptr<AnimationClipAsset> loadClipAsset(const std::string& path)
		{
			std::ifstream ifs(PathResolver::resolve(path), std::ios::binary);
			if (!ifs) return nullptr;

			const auto j = nlohmann::json::parse(ifs, nullptr, false);
			if (!j.is_object() || !j.contains("source") || !j["source"].is_string()
				|| !j.contains("clip") || !j["clip"].is_string())
			{
				LOG_ERROR("AnimationClipAsset: invalid file '{}'", path);
				return nullptr;
			}

			auto asset = std::make_shared<AnimationClipAsset>();
			asset->sourcePath = PathResolver::normalizeAssetPath(j["source"].get<std::string>());
			asset->clipName = j["clip"].get < std::string>();
			return asset;
		}

		std::string toFileName(std::string name)
		{
			for (auto& c : name)
				if (std::string_view("\\/:*?\"<>|").find(c) != std::string_view::npos) c = '_';
			return name;
		}

		
	}

	void registerAnimationClipLoader()
	{
		AssetManager::get().registerLoader<AnimationClipAsset>(
			[](const std::string& p) { return loadClipAsset(p); });
	}
	int extractAnimationClips(const std::string& sourceAssetPath)
	{
		const auto& clips = AnimationCache::get().getAnimations(sourceAssetPath);
		if (clips.empty()) return -1;

		const auto source = PathResolver::resolve(sourceAssetPath);
		const std::string stem = PathResolver::toUtf8(source.stem());

		int created = 0;
		for (const auto& clip : clips)
		{
			const std::string fileName = (clips.size() == 1)
				? stem : stem + "_" + toFileName(clip->name);
			const auto outPath = source.parent_path() / PathResolver::fromUtf8(fileName + ".fanim");

			std::error_code ec;
			if (std::filesystem::exists(outPath, ec)) continue;

			nlohmann::json j;
			j["version"] = 1;
			j["source"] = PathResolver::normalizeAssetPath(sourceAssetPath); 
			j["clip"] = clip->name;

			std::ofstream ofs(outPath, std::ios::binary);

			ofs << j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
			if (ofs) ++created;
			else LOG_ERROR("AnimationClipAsset: write failed '{}'", PathResolver::toUtf8(outPath));
		}
		return created;
	}
}
