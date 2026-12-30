/*****************************************************************//**
 * \file   SceneDelta.h
 * \brief  シーンJSONの差分の作成・適用・説明の抽出
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace Editor
{
	struct Change
	{
		nlohmann::json::json_pointer path;
		std::optional<nlohmann::json> before;
		std::optional<nlohmann::json> after;
		// 空でなければ配列の一部だけの変更
		std::vector<uint32_t> indices;
	};

	struct ChangeSummary
	{
		enum class Action { Added, Removed, Reparented, Renamed, Modified, Reordered };
		Action action = Action::Modified;
		std::string target;
		std::string field;
		int others = 0;
	};

	[[nodiscard]] nlohmann::json toKeyedState(const nlohmann::json& sceneRoot);

	[[nodiscard]] nlohmann::json toSceneJson(const nlohmann::json& state);

	[[nodiscard]] std::vector<Change> diffState(const nlohmann::json& before, const nlohmann::json& after);

	void applyChanges(nlohmann::json& state, const std::vector<Change>& changes, bool forward);

	[[nodiscard]] ChangeSummary summarize(const nlohmann::json& before, const nlohmann::json& after,
		const std::vector<Change>& changes);
	[[nodiscard]] size_t estimateBytes(const std::vector<Change>& changes);
}
