/*****************************************************************//**
 * \file   Profiler.h
 * \brief  プロファイリングを行うためのデータ構造体やマクロの宣言を行う
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/EngineExport.h>

#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

namespace FaluEngine
{
	/// @brief １フレーム内の計測区間
	struct ProfileScopeRecord
	{
		const char* name = nullptr;
		uint16_t depth = 0;
		float startMs = 0.0f;
		float durationMs = 0.0f;
	};

	struct ProfileSummary
	{
		const char* name = nullptr;
		float lastMs = 0.0f;
		float avgMs = 0.0f;
		float peakMs = 0.0f;
		uint32_t calls = 0;
	};

	struct GPUScopeResult
	{
		const char* name = nullptr;
		float ms = 0.0f;
	};

	class FALU_CORE_API Profiler
	{
	public:
		static constexpr size_t kHistory = 240;

		static Profiler& get();

		void beginFrame();
		void endFrame();

		uint32_t beginScope(const char* name);
		void endScope(uint32_t index);

		void setGpuFrame(const std::vector<GPUScopeResult>& scopes, float totalMs);

		void setEnabled(bool v) noexcept { m_enabled = v; }
		[[nodiscard]] bool isEnabled() const noexcept { return m_enabled; }

		void setFrozen(bool v) { m_frozen = v; }
		[[nodiscard]] bool isFrozen() const noexcept { return m_frozen; }

		[[nodiscard]] const std::vector<ProfileScopeRecord>& lastFrameScopes() const noexcept { return m_shownScopes; }
		[[nodiscard]] const std::vector<ProfileSummary>& cpuSummary() const noexcept { return m_cpuSummary; }
		[[nodiscard]] const std::vector<GPUScopeResult>& gpuScopes() const noexcept { return m_gpuScopes; }
		[[nodiscard]] float lastFrameMs() const noexcept { return m_lastFrameMs; }
		[[nodiscard]] float gpuFrameMs() const noexcept { return m_gpuTotalMs; }
		[[nodiscard]] const float* cpuHistory() const noexcept { return m_cpuHistory; }
		[[nodiscard]] const float* gpuHistory() const noexcept { return m_gpuHistory; }
		[[nodiscard]] int historyOffset() const noexcept { return static_cast<int>(m_historyPos); }
	private:
		using Clock = std::chrono::steady_clock;

		bool m_enabled = true;
		bool m_frozen = false;
		bool m_inFrame = false;
		std::thread::id m_mainThread;

		Clock::time_point m_frameStart{};
		std::vector<ProfileScopeRecord> m_current;
		std::vector<ProfileScopeRecord> m_shownScopes;
		std::vector<Clock::time_point> m_scopeStart;
		uint16_t m_depth = 0;

		std::vector<ProfileSummary> m_cpuSummary;
		std::vector<GPUScopeResult> m_gpuScopes;
		float m_gpuTotalMs = 0.0f;
		float m_lastFrameMs = 0.0f;

		float m_cpuHistory[kHistory] = {};
		float m_gpuHistory[kHistory] = {};
		size_t m_historyPos = 0;
	};

	struct ProfileScope
	{
		explicit ProfileScope(const char* name) : index(Profiler::get().beginScope(name)) {}
		~ProfileScope() { Profiler::get().endScope(index); }
		ProfileScope(const ProfileScope&) = delete;
		ProfileScope& operator=(const ProfileScope&) = delete;
		uint32_t index;
	};
}

#define FALU_PROF_CAT2(a,b) a##b
#define FALU_PROF_CAT(a,b) FALU_PROF_CAT2(a,b)

#define FALU_PROFILE_SCOPE(name) ::FaluEngine::ProfileScope FALU_PROF_CAT(_faluProf,__LINE__)(name)

#define FALU_PROFILE_BEGIN(var,name) const uint32_t var = ::FaluEngine::Profiler::get().beginScope(name)
#define FALU_PROFILE_END(var) ::FaluEngine::Profiler::get().endScope(var)
