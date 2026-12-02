/*****************************************************************//**
 * \file   LogPanel.h
 * \brief  エディタにログを表示するパネル
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include "core/LogBuffer.h"
#include <vector>
#include <string>

namespace Editor
{
	/// @brief エンジン内のログ表示パネルクラス
	class LogPanel
	{
	public:
		void draw();
		
	private:
		std::vector<FaluEngine::LogEntry> m_cache;
		uint64_t m_cacheVersion = ~0ull;

		bool m_showInfo = true;
		bool m_showWarn = true;
		bool m_showError = true;
		bool m_autoScroll = true;
		char m_filter[128] = {};
	};
}
