#include "FaluEngine/GameConfig.h"
#include "core/Logger.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <sstream>

namespace FaluEngine
{
	using json = nlohmann::json;

	void GameConfig::sanitize()
	{
		width = std::clamp<uint32_t>(width, 320u, 16384u);
		height = std::clamp<uint32_t>(height, 320u, 16384u);
		if (windowMode != WindowMode::Windowed && windowMode != WindowMode::Borderless)
			windowMode = WindowMode::Windowed;
		productName = sanitizeFileName(productName);
		if (windowTitle.empty())windowTitle = productName;
	}

	bool GameConfig::load(const std::filesystem::path& path, GameConfig& out)
	{
		std::ifstream ifs(path, std::ios::binary);
		if (!ifs) return false;
		std::stringstream ss;
		ss << ifs.rdbuf();
		json j = json::parse(ss.str(), nullptr,/*allow_exceptions*/ false);
		if (j.is_discarded() || !j.is_object()) return false;

		auto str = [&](const char* k, std::string& v) {
			if (j.contains(k) && j[k].is_string())
				v = j[k].get<std::string>();
			};
		auto u32 = [&](const char* k, uint32_t& v) {
			if (j.contains(k) && j[k].is_number())
				v = j[k].get<uint32_t>();
			};
		auto boolean = [&](const char* k, bool& v) {
			if (j.contains(k) && j[k].is_boolean())
				v = j[k].get<bool>();
			};

		str("productName", out.productName);
		str("windowTitle", out.windowTitle);
		u32("width", out.width);
		u32("height", out.height);
		boolean("resizable", out.resizable);
		boolean("vsync", out.vsync);
		str("startupScene", out.startupScene);

		if (j.contains("windowMode") && j["windowMode"].is_string())
		{
			const std::string m = j["windowMode"].get<std::string>();
			out.windowMode = (m == "borderless") ? WindowMode::Borderless : WindowMode::Windowed;
		}
		if (j.contains("scenes") && j["scenes"].is_array())
		{
			out.scenes.clear();
			for (auto& s : j["scenes"])
				if (s.is_string()) out.scenes.push_back(s.get<std::string>());
		}
		out.sanitize();
		return true;
	}

	bool GameConfig::save(const std::filesystem::path& path) const
	{
		json j = {
			{"productName", productName},
			{"windowTitle", windowTitle},
			{"width", width},
			{"height", height},
			{"windowMode", windowMode == WindowMode::Borderless ? "borderless" : "windowed"},
			{"resizable", resizable},
			{"vsync", vsync},
			{"startupScene", startupScene},
			{"scenes", scenes}
		};

		std::error_code ec;
		if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
		std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
		if (!ofs) return false;
		ofs << j.dump(2);
		return static_cast<bool>(ofs);
	}

	std::string GameConfig::sanitizeFileName(const std::string& name)
	{
		// 許可される記号群
		static const std::string kInvalid = "<>:\"/\\|?*";
		std::string out;
		for (unsigned char c : name)
		{
			if (c < 0x20 || kInvalid.find(static_cast<char>(c)) != std::string::npos) continue;
			out += static_cast<char>(c);
		}

		while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
		while (!out.empty() && out.front() == ' ') out.erase(out.begin());
		return out.empty() ? std::string("Game") : out;
	}
}
