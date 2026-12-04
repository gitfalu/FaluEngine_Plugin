/*****************************************************************//**
 * \file   BuildSettings.h
 * \brief  ビルド設定データとそれに付随するヘルパ関数
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include "FaluEngine/GameConfig.h"
#include <filesystem>
#include <string>

namespace Editor
{
	inline std::filesystem::path fromU8(const std::string& s)
	{
		return std::filesystem::path(std::u8string(s.begin(), s.end()));
	}

	struct BuildSettings
	{
		FaluEngine::GameConfig game; // game.config.jsonとして書き出される内容
		std::string outputDir; // 出力先ディレクトリ
		bool includePdb = false; // デバッグ情報も出力に含めるか
		bool cleanOutput = true; // 出力先を殻にしてから書き出す
		bool runAfterBuild = false; // ビルド後にそのまま起動するか

		static std::filesystem::path settingsDir(const std::filesystem::path& root) { return root / "ProjectSettings"; }

		/// @brief 読み込み
		/// @param root 読み込み先ディレクトリ
		/// @return 読み込み成功フラグ
		bool load(const std::filesystem::path& root);
		/// @brief 保存
		/// @param root 保存先ディレクトリ
		/// @return 保存の成功フラグ
		bool save(const std::filesystem::path& root) const;

		/// @brief 出力先ディレクトリ解決
		/// @param root出力先ディレクトリ
		/// @return 出力先ディレクトリの絶対パス
		[[nodiscard]] std::filesystem::path resolvedOutputDir(const std::filesystem::path& root) const;
	};
}
