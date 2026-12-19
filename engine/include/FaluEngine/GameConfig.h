/*****************************************************************//**
 * \file   GameConfig.h
 * \brief  ビルド後にゲームの実行ファイルが起動時に読む設定
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/EngineExport.h>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace FaluEngine
{
	enum class WindowMode : int
	{
		Windowed = 0, // 通常
		Borderless = 1, // 枠なし全画面
	};

	struct FALU_SCENE_API GameConfig
	{
		static constexpr const char* kFileName = "game.config.json";
		
		std::string productName = "Game";
		std::string windowTitle = "Game";
		uint32_t width = 1280;
		uint32_t height = 720;
		WindowMode windowMode = WindowMode::Windowed;
		bool resizable = true;
		bool vsync = true; 
		std::string startupScene = "assets/scenes/main.scene"; // 起動時に読み込むシーン(デフォルトはmain)
		std::vector<std::string> scenes; // ビルドに含めるシーンのリスト

		/// @brief 範囲外の値を補正する安全処理
		void sanitize();

		/// @brief キーを使用してファイルから読み込む
		/// @param path 
		/// @param out 
		/// @return 
		static bool load(const std::filesystem::path& path, GameConfig& out);
		bool save(const std::filesystem::path& path) const;

		/// @brief exe名に使えない文字を排除する
		/// @param name 
		/// @return 
		static std::string sanitizeFileName(const std::string& name);
	};
}
