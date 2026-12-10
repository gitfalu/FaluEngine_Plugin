#include "ProfilerPanel.h"
#include "core/Profiler.h"
#include "FaluEngine/Localization.h"

#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <cstring>

namespace Editor
{
	using FaluEngine::Profiler;

	/// @brief 名前から色を作成する
	/// @param name 色の名称
	/// @param alpha 透明度
	static ImU32 colorFromName(const char* name, float alpha = 1.0f)
	{
		uint32_t h = 2166136261u;
		for (const char* p = name; *p; ++p) { h ^= static_cast<uint8_t>(*p); h *= 16777619u; }
		const float hue = static_cast<float>(h % 360u) / 360.0f;
		ImVec4 c;
		ImGui::ColorConvertHSVtoRGB(hue, 0.55f, 0.85f, c.x, c.y, c.z);
		c.w = alpha;
		return ImGui::ColorConvertFloat4ToU32(c);
	}

	/// @brief 予算に対する余裕を色で表現する
	/// @param ms 実際の算出値
	/// @param budget 予算
	/// @return 
	static ImVec4 budgetColor(float ms, float budget)
	{
		if (ms < budget * 0.75f) return { 0.45f,0.85f,0.45f,1.0f };
		if (ms < budget)		 return { 0.95f,0.85f,0.35f,1.0f };
		return { 0.95f,0.40f,0.35f,1.0f };
	}


	void ProfilerPanel::draw(bool* open)
	{
		if (open && !*open) return;
		if (!ImGui::Begin(TR("Profiler"), open)) { ImGui::End(); return; }

		auto& prof = Profiler::get();

		bool enabled = prof.isEnabled();
		if (ImGui::Checkbox(TR("Enable"), &enabled)) prof.setEnabled(enabled);
		ImGui::SameLine();
		bool frozen = prof.isFrozen();
		if (ImGui::Checkbox(TR("Freeze"), &frozen)) prof.setFrozen(frozen);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
		ImGui::DragFloat(TR("Budget (ms)"), &m_targetMs, 0.1f, 1.0f, 100.0f, ".2f");

		const float cpu = prof.lastFrameMs();
		const float gpu = prof.gpuFrameMs();
		ImGui::TextColored(budgetColor(cpu, m_targetMs), "CPU: %.2f ms", cpu);
		ImGui::SameLine();
		ImGui::TextColored(budgetColor(gpu, m_targetMs), "GPU: %.2f ms", gpu);
		ImGui::SameLine();
		// ボトルネックとなっている場所を明示する	
		if (cpu > 0.0f && gpu > 0.0f)
			ImGui::TextDisabled("  %s", cpu >= gpu ? TR("Bottleneck: CPU") : TR("Bottoleneck: GPU"));

		ImGui::SameLine();
		drawFrameGraphs();

		if (ImGui::BeginTabBar("##profilerTabs"))
		{
			if (ImGui::BeginTabItem(TR("Timeline"))) { drawTimeline(); ImGui::EndTabItem(); }
			if (ImGui::BeginTabItem(TR("CPU"))) { drawCpuTable(); ImGui::EndTabItem(); }
			if (ImGui::BeginTabItem(TR("GPU"))) { drawGpuTable(); ImGui::EndTabItem(); }
			ImGui::EndTabBar();
		}
		ImGui::End();
	}

	void ProfilerPanel::drawFrameGraphs()
	{
		auto& prof = Profiler::get();
		const float h = ImGui::GetFrameHeight() * 2.5f;
		const float maxMs = m_targetMs * 2.0f;
		const ImVec2 size(-FLT_MIN, h);

		ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(0.45f, 0.75f, 1.0f, 1.0f));
		ImGui::PlotLines("##cpuHist", prof.cpuHistory(), static_cast<int>(Profiler::kHistory),
			prof.historyOffset(), "CPU", 0.0f, maxMs, size);
		ImGui::PopStyleColor();

		ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(1.0f, 0.65f, 0.3f, 1.0f));
		ImGui::PlotLines("##gpuHist", prof.gpuHistory(), static_cast<int>(Profiler::kHistory),
			prof.historyOffset(), "GPU", 0.0f, maxMs, size);
		ImGui::PopStyleColor();
	}

	void ProfilerPanel::drawTimeline()
	{
		const auto& prof = Profiler::get();
		const auto& scopes = prof.lastFrameScopes();
		const float frameMs = (std::max)(prof.lastFrameMs(), 0.001f);

		const float rowH = ImGui::GetFontSize() + 4.0f;
		uint16_t maxDepth = 0;
		for (const auto& s : scopes) maxDepth = (std::max)(maxDepth, s.depth);

		const float width = (std::max)(ImGui::GetContentRegionAvail().x, 100.0f);
		const float height = rowH * static_cast<float>(maxDepth + 1) + 4.0f;

		ImGui::InvisibleButton("##timeline", ImVec2(width, height));
		const ImVec2 p0 = ImGui::GetItemRectMin();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		dl->AddRectFilled(p0, ImVec2(p0.x + width, p0.y + height), IM_COL32(25, 25, 28, 255));

		// フレーム予算ライン
		const float budgetX = p0.x + width * (std::min)(m_targetMs / frameMs, 1.0f);
		if (m_targetMs < frameMs)
			dl->AddLine(ImVec2(budgetX, p0.y), ImVec2(budgetX, p0.y + height), IM_COL32(255, 90, 80, 200), 1.5f);

		const ImVec2 mouse = ImGui::GetMousePos();
		int hovered = -1;
		for (size_t i = 0; i < scopes.size(); ++i)
		{
			const auto& s = scopes[i];
			const float x0 = p0.x + width * (s.startMs / frameMs);
			const float x1 = (std::max)(x0 + 1.0f, p0.x + width * ((s.startMs + s.durationMs) / frameMs));
			const float y0 = p0.y + 2.0f + rowH * s.depth;
			const float y1 = y0 + rowH - 1.0f;

			const bool isHover = ImGui::IsItemHovered() &&
				mouse.x >= x0 && mouse.x <= x1 && mouse.y >= y0 && mouse.y <= y1;
			if (isHover) hovered = static_cast<int>(i);

			dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1),
				colorFromName(s.name, isHover ? 1.0f : 0.85f), 2.0f);
			if (x1 - x0 > 40.0f)
			{
				dl->PushClipRect(ImVec2(x0, y0), ImVec2(x1, y1), true);
				dl->AddText(ImVec2(x0 + 3.0f, y0 + 1.0f), IM_COL32(20, 20, 20, 255), s.name);
				dl->PopClipRect();
			}
		}
		if (hovered >= 0)
		{
			const auto& s = scopes[hovered];
			ImGui::BeginTooltip();
			ImGui::Text("%s", s.name);
			ImGui::Text("%.3f ms (%.1f%%)", s.durationMs, 100.0f * s.durationMs / frameMs);
			ImGui::TextDisabled("start +%.3f ms", s.startMs);
			ImGui::EndTooltip();
		}
		ImGui::TextDisabled("%s", TR("Bar width = time. Hover for details. Red line = budget."));
	}

	void ProfilerPanel::drawCpuTable()
	{
		auto& prof = Profiler::get();
		std::vector<FaluEngine::ProfileSummary> rows = prof.cpuSummary();
		std::sort(rows.begin(), rows.end(),
			[](const auto& a, const auto& b) { return a.avgMs > b.avgMs; });
		const float frameMs = (std::max)(prof.lastFrameMs(), 0.001f);

		if (!ImGui::BeginTable("##cpuTable", 5,
			ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn(TR("Name"), ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn(TR("Avg (ms)"), ImGuiTableColumnFlags_WidthFixed,ImGui::GetFontSize() * 5.5f);
		ImGui::TableSetupColumn(TR("Peal (ms)"), ImGuiTableColumnFlags_WidthFixed,ImGui::GetFontSize() * 5.5f);
		ImGui::TableSetupColumn(TR("Calls"), ImGuiTableColumnFlags_WidthFixed,ImGui::GetFontSize() * 3.5f);
		ImGui::TableSetupColumn(TR("Load"), ImGuiTableColumnFlags_WidthFixed,ImGui::GetFontSize() * 8.0f);
		ImGui::TableHeadersRow();

		for (const auto& r : rows)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn(); ImGui::TextUnformatted(r.name);
			ImGui::TableNextColumn(); ImGui::Text("%.3f",r.avgMs);
			ImGui::TableNextColumn(); ImGui::Text("%.3f",r.peakMs);
			ImGui::TableNextColumn(); ImGui::Text("%u",r.calls);
			ImGui::TableNextColumn();
			ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImGui::ColorConvertU32ToFloat4(colorFromName(r.name)));
			ImGui::ProgressBar((std::min)(r.avgMs / frameMs, 1.0f), ImVec2(-FLT_MIN, 0.0f), "");
			ImGui::PopStyleColor();
		}
		ImGui::EndTable();
		ImGui::TextDisabled("%s", TR("Nested scopes include their children's time."));
	}

	void ProfilerPanel::drawGpuTable()
	{
		auto& prof = Profiler::get();
		std::vector<FaluEngine::GPUScopeResult> rows;
		// 同一名称で２回描画される場合は合算
		for (const auto& g : prof.gpuScopes())
		{
			auto it = std::find_if(rows.begin(), rows.end(),
				[&](const auto& r) {return std::strcmp(r.name, g.name) == 0; });
			if(it == rows.end()) rows.push_back(g); else it->ms += g.ms;
		}
		std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {return a.ms > b.ms; });
		const float total = (std::max)(prof.gpuFrameMs(), 0.001f);

		if (!ImGui::BeginTable("##gpuTable", 3,
			ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn(TR("Pass"), ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("ms", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5.5f);
		ImGui::TableSetupColumn(TR("Load"), ImGuiTableColumnFlags_WidthFixed,ImGui::GetFontSize() * 8.0f);
		ImGui::TableHeadersRow();
		
		for (const auto& r : rows)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn(); ImGui::TextUnformatted(r.name);
			ImGui::TableNextColumn(); ImGui::Text("%.3f", r.ms);
			ImGui::TableNextColumn();
			ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImGui::ColorConvertU32ToFloat4(colorFromName(r.name)));
			ImGui::ProgressBar((std::min)(r.ms / total, 1.0f), ImVec2(-FLT_MIN, 0.0f), "");
			ImGui::PopStyleColor();
		}
		ImGui::EndTable();
		ImGui::TextDisabled("%s", TR("GPU results arrive a few frames late."));
	}

}
