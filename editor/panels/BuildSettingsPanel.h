/*****************************************************************//**
 * \file   BuildSettingsPanel.h
 * \brief  ビルド設定の編集とビルド実行を行うパネル
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include "../build/BuildPipeline.h"
#include "../build/BuildSettings.h"
#include <functional>
#include <string>
#include <vector>

namespace Editor
{
	/// @brief ビルド設定ウィンドウクラス：設定パラメータや出力先ディレクトリなどの設定を内包
	class BuildSettingsPanel
	{
	public:
		/// @brief ウィンドウを開く
		void open() { m_open = true; }

		/// @brief ビルド開始
		/// @param runAfter ビルド後実行の有無
		void requestBuild(bool runAfter);

		/// @brief 描画
		/// @param isSceneDirty 
		void draw(const std::function<bool()>& isSceneDirty);

		/// @brief ビルド中か確認
		/// @return 
		[[nodiscard]] bool isBuilding() const noexcept { return m_pipeline.isRunning(); }

	private:
		void ensureLoaded();
		void refreshScenes();
		void startBuild(bool runAfter);
		void pollResult();
		void save();

		bool isSceneIncluded(const std::string& path) const;
		void setSceneIncluded(const std::string& path, bool included);

		bool m_open = false;
		bool m_loaded = false;

		BuildSettings m_settings;
		std::vector<std::string> m_scenes; // assets/scenes 以下のシーン(アセットパス)

		BuildPipeline m_pipeline;
		BuildReport m_report;
		bool m_hasReport = false;
		bool m_runAfterThisBuild = false;
	};
}
