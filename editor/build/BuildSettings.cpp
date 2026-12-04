#include "BuildSettings.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>

namespace Editor
{
	using json = nlohmann::json;
	namespace fs = std::filesystem;

	bool BuildSettings::load(const fs::path& root)
	{
		bool any = false;
		any |= FaluEngine::GameConfig::load(settingsDir(root) / "GameConfig.json", game);

		std::ifstream ifs(settingsDir(root) / "BuildSettings.json", std::ios::binary);
		if (ifs)
		{
			std::stringstream ss;
			ss << ifs.rdbuf();
			json j = json::parse(ss.str(), nullptr, false);
			if (!j.is_discarded() && j.is_object())
			{
				if (j.contains("outputDir") && j["outputDir"].is_string()) outputDir = j["outputDir"].get<std::string>();
				if (j.contains("includePdb") && j["includePdb"].is_boolean()) includePdb = j["includePdb"].get<bool>();
				if (j.contains("cleanOutput") && j["cleanOutput"].is_boolean()) cleanOutput = j["cleanOutput"].get<bool>();
				if (j.contains("runAfterBuild") && j["runAfterBuild"].is_boolean()) runAfterBuild = j["runAfterBuild"].get<bool>();
				any = true;
			}
		}
		return any;
	}

	bool BuildSettings::save(const std::filesystem::path& root) const
	{
		std::error_code ec;
		fs::create_directories(settingsDir(root), ec);
		bool ok = game.save(settingsDir(root) / "GameConfig.json");

		json j = {
			{"outputDir",outputDir},
			{"includePdb",includePdb},
			{"cleanOutput",cleanOutput},
			{"runAfterBuild",runAfterBuild}
		};

		std::ofstream ofs(settingsDir(root) / "BuildSettings.json", std::ios::binary | std::ios::trunc);
		if (!ofs) return false;
		ofs << j.dump(2);

		return ok && static_cast<bool>(ofs);
	}

	std::filesystem::path BuildSettings::resolvedOutputDir(const std::filesystem::path& root) const
	{
		if (outputDir.empty())
			return (root / "Builds" / fromU8(FaluEngine::GameConfig::sanitizeFileName(game.productName))).lexically_normal();
		fs::path p = fromU8(outputDir);
		if (p.is_relative()) p = root / p;

		return p.lexically_normal();
	}


}
