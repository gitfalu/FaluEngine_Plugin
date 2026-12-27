
#pragma once
#include <chrono>
#include <functional>
#include <string>
#include <filesystem>
#include <unordered_map>
#include <FaluEngine/EngineExport.h>



class FALU_CORE_API FileWatcher
{
public:
	/// @brief 監視対象パスと、変更検知時のコールバックを登録
	/// @param path 
	/// @param onChanged 
	void watch(const std::string& path, std::function<void()> onChanged, const std::string& tag = {});

	/// @brief 毎フレーム更新
	void poll();

private:
	struct Entry
	{
		std::filesystem::path path;
		std::filesystem::path fullpath;
		std::filesystem::file_time_type lastWriteTime;
		std::function<void()> onChanged;
	};
	static constexpr std::chrono::milliseconds kPollInterval{ 500 };

	std::unordered_map<std::string, Entry> m_watched;
	std::chrono::steady_clock::time_point m_lastPoll{};
};