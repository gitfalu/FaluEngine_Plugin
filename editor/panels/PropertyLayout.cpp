#include "PropertyLayout.h"
#include <imgui.h>
#include <algorithm>
#include <cfloat>

namespace Editor::PropertyLayout
{
	namespace
	{
		bool s_contextRequest = false;
	}

	
	void label(const char* label, const char* tooltip, bool modified, float trailing)
	{
		const float font = ImGui::GetFontSize();
		const float x = ImGui::GetCursorPosX();
		const float column = std::clamp(ImGui::GetWindowWidth() * 0.4f, font * 6.0f, font * 14.0f);
		const float valueX = (std::max)(column, x + font * 3.0f);

		ImGui::AlignTextToFramePadding();
		const ImVec2 pos = ImGui::GetCursorScreenPos();
		ImGui::PushClipRect(pos,
			ImVec2(pos.x + valueX - x - ImGui::GetStyle().ItemSpacing.x, pos.y + ImGui::GetFrameHeight()), true);
		if (modified) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.45f, 0.75f, 1.0f, 1.0f));
		ImGui::TextUnformatted(label);
		if (modified) ImGui::PopStyleColor();
		const bool hovered = ImGui::IsItemHovered();
		ImGui::PopClipRect();

		if (hovered)
		{
			if (tooltip) ImGui::SetTooltip("%s\n%s", label, tooltip);
			else ImGui::SetTooltip("%s", label);
			if (ImGui::IsMouseReleased(ImGuiMouseButton_Right)) s_contextRequest = true;
		}

		ImGui::SameLine(valueX);
		ImGui::SetNextItemWidth(trailing > 0.0f ? -trailing : -FLT_MIN);
	}

	bool takeContextRequest()
	{
		const bool r = s_contextRequest;
		s_contextRequest = false;
		return r;
	}

}
