/*****************************************************************//**
 * \file   BuildPipeline.h
 * \brief  
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include "BuildSettings.h"
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Editor
{
	struct BuildReport
	{
		bool success = false;
		bool cancelled = false;
		std::string error; // 失敗理由
		std::vector<std::string> warnings;
		uint64_t fileCount = 0;
		uint64_t byteCount = 0;
		double seconds = 0.0f;
		std::filesystem::path outputDir; // 出力先ディレクトリ
		std::filesystem::path exePath; // 出力ファイルディレクトリ
	};

	class BuildPipeline
	{
	public:
		using LogFn = std::function<void(const std::string&)>;

		~BuildPipeline();

		/// @brief ビルド開始
		/// @param settings ビルド設定データ
		/// @param root 出力先ディレクトリ
		/// @param log ビルドログ格納先
		/// @return 
		bool start(const BuildSettings& settings, const std::filesystem::path& root, LogFn log = {});

		/// @brief ビルドを中断する
		void cancel();

		[[nodiscard]] bool isRunning() const noexcept { return m_running.load(); }
		[[nodiscard]] float progress() const noexcept { return m_progress.load(); }
		[[nodiscard]] std::string status() const;

		bool takeReport(BuildReport& out);

		/// @brief 同期実行
		/// @param settings 
		/// @param root 
		/// @param progress 
		/// @param cancel 
		/// @param log 
		/// @param setStatus 
		/// @return 
		static BuildReport run(const BuildSettings& settings, const std::filesystem::path& root,
			std::atomic<float>* progress = nullptr, std::atomic<bool>* cancel = nullptr, const LogFn& log = {},
			const std::function<void(const std::string&)>& setStatus = {});

		/// @brief 除外するモジュールかを確認する関数
		/// @param relative 
		/// @param includePdb 
		/// @return 
		static bool excludeModule(const std::filesystem::path& relative, bool includePdb);

		/// @brief 除外するアセットかを確認する関数
		/// @param relative 
		/// @return 
		static bool excludeAsset(const std::filesystem::path& relative);

		static constexpr const char* kRuntimeExeName = "FaluEngine.exe"; // 出力データ名
		static constexpr const char* kMarkerFileName = ".falu_build"; // 
	private:
		void join();

		std::unique_ptr<std::thread> m_thread;
		std::atomic<bool> m_running{ false };
		std::atomic<bool> m_cancel{ false };
		std::atomic<float> m_progress{ 0.0f };

		mutable std::mutex m_mutex;
		std::string m_status;
		BuildReport m_report;
		bool m_hasReport = false;
	};
}
