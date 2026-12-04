/*****************************************************************//**
 * \file   PlatformUtil.h
 * \brief  
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <filesystem>
#include <optional>
#include <string>

namespace Editor
{
	/// @brief フォルダを選択するダイアログ(サブ画面)を出力
	/// @param title 
	/// @param initial 
	/// @return 
	std::optional<std::filesystem::path> pickFolder(const std::wstring& title, const std::filesystem::path& initial);

	/// @brief エクスプローラーでフォルダを開く
	/// @param folder 
	/// @return 
	bool openInExplorer(const std::filesystem::path& folder);

	/// @brief exeを起動する
	/// @param exe 
	/// @return 
	bool launchExecutable(const std::filesystem::path& exe);
}
