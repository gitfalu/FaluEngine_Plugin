/*****************************************************************//**
 * \file   DirectoryWatcher.h
 * \brief  ContentBrowserのリアルタイム更新のためのディレクトリ観察クラス
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif // !NOMINMAX
#include <Windows.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <thread>

namespace Editor
{
	/// @brief 指定のフォルダ以下の追加・削除・名前変更をOSの通知で検知して適用する
	/// ポーリングと異なり変更時以外はCPUを使わないコンテンツブラウザの自動更新
	class DirectoryWatcher
	{
	public:
		DirectoryWatcher() = default;
		~DirectoryWatcher() { stop(); }
		DirectoryWatcher(const DirectoryWatcher&) = delete;
		DirectoryWatcher& operator=(const DirectoryWatcher&) = delete;

		bool start(const std::filesystem::path& dir);
		void stop();

		bool pollChangeed(uint64_t quietMs = 200);
	private:
		void threadMain(std::filesystem::path dir);

		std::thread m_thread;
		HANDLE m_stopEvent = nullptr;
		std::atomic<bool> m_dirty{ false };
		std::atomic<uint64_t> m_lastChangeTick{ 0 };
	};
}
