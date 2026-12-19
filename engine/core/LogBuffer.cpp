#include "LogBuffer.h"

namespace FaluEngine
{
	class RingBufferSink final : public spdlog::sinks::base_sink<std::mutex>
	{
	protected:
		void sink_it_(const spdlog::details::log_msg& msg) override
		{
			LogEntry e;
			e.level = msg.level;
			e.logger.assign(msg.logger_name.data(), msg.logger_name.size());
			e.text.assign(msg.payload.data(), msg.payload.size());
			LogBuffer::get().push(std::move(e));
		}
		void flush_() override {}
	};

	LogBuffer& LogBuffer::get()
	{
		static LogBuffer s_instance;
		return s_instance;
	}

	std::shared_ptr<spdlog::sinks::sink> LogBuffer::createSink()
	{
		return std::make_shared<RingBufferSink>();
	}

	void LogBuffer::snapshot(std::vector<LogEntry>& out, uint64_t& version) const
	{
		std::lock_guard<std::mutex> lk(m_mutex);
		out.assign(m_entries.begin(), m_entries.end());
		version = m_version;
	}

	uint64_t LogBuffer::version() const
	{
		std::lock_guard<std::mutex> lk(m_mutex);
		return m_version;
	}

	void LogBuffer::clear()
	{
		std::lock_guard<std::mutex> lk(m_mutex);
		m_entries.clear();
		++m_version;
	}

	void LogBuffer::push(LogEntry&& e)
	{
		std::lock_guard<std::mutex> lk(m_mutex);
		e.seq = ++m_seq;
		m_entries.push_back(std::move(e));
		if (m_entries.size() > kMaxEntries) m_entries.pop_front();
		++m_version;
	}
}
