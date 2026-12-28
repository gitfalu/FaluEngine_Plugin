#include "GameViewPanel.h"
#include "GameViewLayout.h"
#include "../EditorSettings.h"
#include "FaluEngine/Localization.h"
#include "renderer/dx11/DX11Renderer.h"
#include <imgui.h>
#include <algorithm>
#include <cstdio>

namespace Editor
{
	void GameViewPanel::beginFrame()
	{
		if (!m_settingsLoaded)
		{
			m_settingsLoaded = true;
			auto& s = EditorSettings::get();
			m_preset = std::clamp(s.getGameViewPreset(), 0, kGameViewPresetCount - 1);
			m_customWidth = std::clamp(s.getGameViewCustomWidth(), 16, 8192);
			m_customHeight = std::clamp(s.getGameViewCustomHeight(), 16, 8192);
		}

		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0.0f,0.0f });
		ImGui::Begin("Game View");
		
		const ImVec2 content = ImGui::GetCursorScreenPos();
		ImVec2 avail = ImGui::GetContentRegionAvail();
		const float toolbarH = ImGui::GetFrameHeight() + kToolbarHeightExtra;
		avail.y -= toolbarH;

		const GameViewLayout layout = computeGameViewLayout(avail.x, avail.y, m_preset, 
			m_customWidth, m_customHeight);
		m_width = static_cast<float>(layout.renderWidth);
		m_height = static_cast<float>(layout.renderHeight);
		m_scale = layout.scale;
		m_imageSize = { layout.displayWidth,layout.displayHeight };
		m_areaMin = { content.x,content.y + toolbarH };
		m_areaMax = { content.x + (std::max)(avail.x,1.0f),content.y + toolbarH + (std::max)(avail.y,1.0f) };
		m_screenPos = { m_areaMin.x + layout.offsetX,m_areaMin.y + layout.offsetY };

		const ImVec2 mouse = ImGui::GetMousePos();
		const float inv = m_scale > 0.0f ? 1.0f / m_scale : 1.0f;
		m_localMousePos = { (mouse.x - m_screenPos.x) * inv,(mouse.y - m_screenPos.y) * inv };

		ImGui::PopStyleVar();
		ImGui::End();
	}

	void GameViewPanel::drawToolbar()
	{
		ImGui::SetCursorPos({ 4.0f,25.0f });

		bool changed = false;
		ImGui::SetNextItemWidth(190.0f);
		if (ImGui::BeginCombo("##gameViewAspect", TR(kGameViewPresets[m_preset].label)))
		{
			for (int i = 0; i < kGameViewPresetCount; ++i)
			{
				if (ImGui::Selectable(TR(kGameViewPresets[i].label), i == m_preset))
				{
					m_preset = i;
					changed = true;
				}
			}
			ImGui::EndCombo();
		}

		if (m_preset == kGameViewCustomPreset)
		{
			ImGui::SameLine();
			int size[2] = { m_customWidth,m_customHeight };
			ImGui::SetNextItemWidth(150.0f);
			if (ImGui::InputInt2("##gameViewCustom", size))
			{
				m_customWidth = std::clamp(size[0], 16, 8192);
				m_customHeight = std::clamp(size[1], 16, 8192);
			}
			if(ImGui::IsItemDeactivatedAfterEdit())
			{
				changed = true;
			}
		}

		ImGui::SameLine();
		ImGui::TextDisabled("%d x %d (%.0f%%)", static_cast<int>(m_width), static_cast<int>(m_height), m_scale * 100.0f);

		if (changed)
		{
			auto& s = EditorSettings::get();
			s.setGameViewPreset(m_preset);
			s.setGameViewCustomSize(m_customWidth, m_customHeight);
			s.save();
		}
	}

	void GameViewPanel::drawImage(FaluEngine::DX11Renderer* renderer)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0.0f,0.0f });
		ImGui::Begin("Game View");
		ImGui::PopStyleVar();

		drawToolbar();

		// レターボックス
		ImGui::GetWindowDrawList()->AddRectFilled(
			{ m_areaMin.x,m_areaMin.y }, { m_areaMax.x,m_areaMax.y }, IM_COL32(0, 0, 0, 255));

		ImGui::SetCursorScreenPos({ m_screenPos.x,m_screenPos.y });
		if (renderer)
		{
			if (auto* srv = renderer->getGameSceneSRV()) {
				ImGui::Image(reinterpret_cast<ImTextureID>(srv), {m_imageSize.x,m_imageSize.y},
					{ 0.0f,0.0f }, { 1.0f,1.0f });
			}
			else
			{
				ImGui::TextDisabled("No primary camera in scene");
			}
		}
		ImGui::End();
	}
}
