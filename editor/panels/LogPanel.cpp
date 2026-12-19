#include "LogPanel.h"
#include "FaluEngine/Localization.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>

namespace Editor
{
	static bool containsNoCase(const std::string& hay, const char* needle)
	{
		if (!needle[0]) return true;
		auto it = std::search(hay.begin(), hay.end(), needle, needle + strlen(needle),
			[](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); });
		return it != hay.end();
	}

	void LogPanel::draw()
	{
		ImGui::Begin("Log");

		auto& buf = FaluEngine::LogBuffer::get();
		if (buf.version() != m_cacheVersion)
			buf.snapshot(m_cache, m_cacheVersion);

		if (ImGui::Button(TR("Clear"))) buf.clear();
		ImGui::SameLine(); ImGui::Checkbox("Info", &m_showInfo);
		ImGui::SameLine(); ImGui::Checkbox("Warn", &m_showWarn);
		ImGui::SameLine(); ImGui::Checkbox("Error", &m_showError);
		ImGui::SameLine(); ImGui::Checkbox(TR("Auto Scroll"), &m_autoScroll);
		ImGui::SameLine(); ImGui::SetNextItemWidth(-1);
		ImGui::InputTextWithHint("##LogFilter", TR("Search..."), m_filter, sizeof(m_filter));

		ImGui::Separator();
		ImGui::BeginChild("$$LogScroll", ImVec2(0, 0), false,ImGuiWindowFlags_HorizontalScrollbar);

		for (const auto& e : m_cache)
		{
			using L = spdlog::level::level_enum;
			const bool isErr = e.level >= L::err;
			const bool isWarn = e.level == L::warn;
			const bool isInfo = !isErr && !isWarn;
			if ((isErr && !m_showError) || (isWarn && !m_showWarn) || (isInfo && !m_showInfo)) continue;
			if (!containsNoCase(e.text, m_filter)) continue;

			ImVec4 col = isErr ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f)
				: isWarn ? ImVec4(1.0f, 0.85f, 0.3f, 1.0f)
				: (e.level <= L::debug ? ImVec4(0.6f, 0.6f, 0.6f, 1.0f) : ImVec4(0.9f, 0.9f, 0.9f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_Text, col);
			ImGui::TextUnformatted(("[" + e.logger + "] " + e.text).c_str());
			ImGui::PopStyleColor();
		}

		if (m_autoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f)
			ImGui::SetScrollHereY(1.0f);

		ImGui::EndChild();
		ImGui::End();
	}
}
