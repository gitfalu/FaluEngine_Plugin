/*****************************************************************//**
 * \file   LogBuffer.h
 * \brief  エディタに表示するログ
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <spdlog/spdlog.h>
#include <spdlog/sinks/base_sink.h>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "FaluEngine/EngineExport.h"

namespace FaluEngine
{
	struct LogEntry
	{
		uint64_t seq = 0;
		spdlog::level::level_enum level = spdlog::level::info;
		std::string logger;
		std::string text;
	};

	class FALU_CORE_API LogBuffer
	{
	public:
		static LogBuffer& get();

		std::shared_ptr<spdlog::sinks::sink> createSink();

		void snapshot(std::vector<LogEntry>& out, uint64_t& version) const;
		uint64_t version() const;
		void clear();

		static constexpr size_t kMaxEntries = 5000;

	private:
		friend class RingBufferSink;
		void push(LogEntry&& e);

		mutable std::mutex m_mutex;
		std::deque<LogEntry> m_entries;
		uint64_t m_seq = 0;
		uint64_t m_version = 0;
	};
}
