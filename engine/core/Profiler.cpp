#include "core/Profiler.h"

#include <algorithm>
#include <cstring>

namespace FaluEngine
{
	namespace
	{
		constexpr size_t kMaxScopePerFrame = 2048;
		constexpr uint32_t kInvalid = 0xFFFFFFFFu;
		constexpr float kAvgAlpha = 0.1f;
		constexpr float kPeakDecay = 0.985f;
	}

	Profiler& Profiler::get()
	{
		static Profiler instance;
		return instance;
	}

	void Profiler::beginFrame()
	{
		if (!m_enabled) return;
		if (m_mainThread == std::thread::id{})
		{
			m_mainThread = std::this_thread::get_id();
			m_current.reserve(512);
			m_scopeStart.reserve(512);
		}
		m_current.clear();
		m_scopeStart.clear();
		m_depth = 0;
		m_frameStart = Clock::now();
		m_inFrame = true;
	}

	void Profiler::endFrame()
	{
		if (!m_enabled || !m_inFrame) return;
		m_inFrame = false;

		const float frameMs = std::chrono::duration<float, std::milli>(Clock::now() - m_frameStart).count();

		if (m_frozen) return;

		m_lastFrameMs = frameMs;
		m_shownScopes = m_current;

		for (auto& s : m_cpuSummary) { s.lastMs = 0.0f; s.calls = 0; }
		for (const auto& r : m_current)
		{
			ProfileSummary* found = nullptr;
			for (auto& s : m_cpuSummary)
			{
				if (s.name == r.name || std::strcmp(s.name, r.name) == 0) { found = &s; break; }
			}
			if (!found)
			{
				m_cpuSummary.push_back({ r.name,0.0f,0.0f,0 });
				found = &m_cpuSummary.back();
			}

			found->lastMs += r.durationMs;
			found->calls++;
		}
		for (auto& s : m_cpuSummary)
		{
			s.avgMs = (s.avgMs == 0.0f) ? s.lastMs : s.avgMs + (s.lastMs - s.avgMs) * kAvgAlpha;
			s.peakMs = (std::max)(s.lastMs, s.peakMs * kPeakDecay);
		}

		m_cpuHistory[m_historyPos] = frameMs;
		m_gpuHistory[m_historyPos] = m_gpuTotalMs;
		m_historyPos = (m_historyPos + 1) % kHistory;
	}

	uint32_t Profiler::beginScope(const char* name)
	{
		if (!m_enabled || !m_inFrame) return kInvalid;
		if (std::this_thread::get_id() != m_mainThread) return kInvalid;
		if (m_current.size() > kMaxScopePerFrame) return kInvalid;

		const auto now = Clock::now();
		ProfileScopeRecord rec;
		rec.name = name;
		rec.depth = m_depth++;
		rec.startMs = std::chrono::duration<float, std::milli>(now - m_frameStart).count();
		m_current.push_back(rec);
		m_scopeStart.push_back(now);

		return static_cast<uint32_t>(m_current.size() - 1);
	}

	void Profiler::endScope(uint32_t index)
	{
		if (index == kInvalid || index >= m_current.size()) return;
		m_current[index].durationMs =
			std::chrono::duration<float, std::milli>(Clock::now() - m_scopeStart[index]).count();
		if (m_depth > 0) --m_depth;
	}

	void Profiler::setGpuFrame(const std::vector<GPUScopeResult>& scopes, float totalMs)
	{
		if (m_frozen) return;
		m_gpuTotalMs = totalMs;
		m_gpuScopes = scopes;
	}


}
