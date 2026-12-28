#include "SceneViewPanel.h"
#include "renderer/dx11/DX11Renderer.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/Localization.h"
#include "scene/SceneManager.h"
#include "tools/TerrainSculptTool.h"
#include "../sceneview/SceneViewMath.h"
#include "../sceneview/SceneViewOverlay.h"
#include "../sceneview/SceneViewPicking.h"
#include <imgui.h>
#include <ImGuizmo.h>
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <entt/entt.hpp>
#include <cmath>

namespace Editor
{
	void SceneViewPanel::beginFrame()
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0.0f,0.0f });
		ImGui::Begin("Scene View");
		ImGui::PopStyleVar();

		m_focused = ImGui::IsWindowFocused() || ImGui::IsWindowHovered();
		
		drawToolbar();
		m_imagePos = ImGui::GetCursorScreenPos();

		ImVec2 size = ImGui::GetContentRegionAvail();
		if (size.x < 1.0f) size.x = 1.0f;
		if (size.y < 1.0f) size.y = 1.0f;
		// RTと表示サイズを一致させる
		m_width = std::floor(size.x);
		m_height = std::floor(size.y);

		ImGui::End();
	}

	void SceneViewPanel::drawToolbar()
	{
		// Gizmo Mode Change
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { 4.0f,4.0f });

		if (ImGui::RadioButton("T", m_mode == GizmoMode::Translate))
			m_mode = GizmoMode::Translate;
		ImGui::SameLine();
		if (ImGui::RadioButton("R", m_mode == GizmoMode::Rotate))
			m_mode = GizmoMode::Rotate;
		ImGui::SameLine();
		if (ImGui::RadioButton("S", m_mode == GizmoMode::Scale))
			m_mode = GizmoMode::Scale;

		ImGui::SameLine(0.0f, 16.0f);
		ImGui::Checkbox(TR("Grid"), &m_showGrid);
		ImGui::SameLine();
		ImGui::Checkbox(TR("Helpers"), &m_showHelpers);
		ImGui::SameLine();
		ImGui::Checkbox(TR("Colliders"), &m_showColliders);

		ImGui::PopStyleVar();
	}

	void SceneViewPanel::drawImage(FaluEngine::DX11Renderer* renderer)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0.0f,0.0f });
		ImGui::Begin("Scene View");
		ImGui::PopStyleVar();

		if (renderer)
		{
			if (auto* srv = renderer->getSceneSRV())
			{
				ImVec2 size = { m_width,m_height };
				ImGui::Image(
					reinterpret_cast<ImTextureID>(srv),
					size,
					{ 0.0f,0.0f }, { 1.0f,1.0f }
				);
				m_imageSize = size;
			}
		}
	}
	void SceneViewPanel::drawGizmo(FaluEngine::Scene* scene, entt::entity selected,FaluEngine::DX11Renderer* renderer)
	{
		ImGuizmo::BeginFrame();

		if (!scene || selected == entt::null) return;
		// UIは3DGizmoの対象外
		if (scene->registry().all_of<FaluEngine::RectTransformComponent>(selected)) return;
		if (!scene->registry().all_of<FaluEngine::TransformComponent,
			FaluEngine::CameraComponent>(entt::null))
		{
			// Find the has CameraComponent
		}
		ImGuizmo::SetOrthographic(false);

		ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
		ImGuizmo::SetRect(
			m_imagePos.x,m_imagePos.y,
			m_imageSize.x,m_imageSize.y
		);
		
		// ImGuizmoを使用したグリッドの表示
		glm::mat4 view = renderer->getView();
		glm::mat4 projection = renderer->getProjection();

		if (!scene->registry().all_of<FaluEngine::TransformComponent>(selected))return;
		auto& transform = scene->registry().get<FaluEngine::TransformComponent>(selected);
		glm::mat4 worldMatrix = transform.worldMatrix;

		ImGuizmo::OPERATION operation;
		switch (m_mode)
		{
		case Editor::GizmoMode::Rotate:
			operation = ImGuizmo::ROTATE;
			break;
		case Editor::GizmoMode::Scale:
			operation = ImGuizmo::SCALE;
			break;
		default:
			operation = ImGuizmo::TRANSLATE;
			break;
		}

		
		ImGuizmo::Manipulate(
			glm::value_ptr(view),
			glm::value_ptr(projection),
			operation,
			ImGuizmo::WORLD,
			glm::value_ptr(worldMatrix)
		);

		if (ImGuizmo::IsUsing()) {
			glm::vec3 translation, scale, skew;
			glm::vec4 perspective;
			glm::quat rotation;
			glm::decompose(worldMatrix, scale, rotation, translation, skew, perspective);

			auto& rel = scene->registry().get<FaluEngine::RelationshipComponent>(selected);
			if (rel.parent != entt::null)
			{
				auto& parentTransform = scene->registry()
					.get<FaluEngine::TransformComponent>(rel.parent);
				glm::mat4 parentInv = glm::inverse(parentTransform.worldMatrix);
				glm::mat4 local = parentInv * worldMatrix;
				glm::decompose(local, scale, rotation, translation, skew, perspective);
			}
			transform.position = translation;
			transform.setRotationQuat(glm::normalize(rotation));
			transform.scale = scale;

			FaluEngine::SceneManager::get().markDirty();
		}
	}

	void SceneViewPanel::drawOverlays(FaluEngine::Scene* scene, entt::entity selected,FaluEngine::DX11Renderer* renderer)
	{
		if (!scene || !renderer) return;

		SceneViewOverlay::Context ctx;
		ctx.scene = scene;
		ctx.drawList = ImGui::GetWindowDrawList();
		ctx.viewProj = renderer->getProjection() * renderer->getView();
		ctx.cameraPos = renderer->getCameraPosition();
		ctx.imagePos = { m_imagePos.x,m_imagePos.y };
		ctx.imageSize = { m_imageSize.x,m_imageSize.y };

		ctx.drawList->PushClipRect(m_imagePos, { m_imagePos.x + m_imageSize.x,m_imagePos.y + m_imageSize.y }, true);
		// グリッド描画は3D空間に行う
		SceneViewOverlay::drawSelection(ctx, selected);
		if (m_showHelpers) SceneViewOverlay::drawHelpers(ctx, selected);
		if (m_showColliders) SceneViewOverlay::drawColliders(ctx, selected);
		ctx.drawList->PopClipRect();
	}

	void SceneViewPanel::handlePicking(FaluEngine::Scene* scene, FaluEngine::DX11Renderer* renderer)
	{
		if (!scene || !renderer)return;

		const ImVec2 mouse = ImGui::GetMousePos();
		const bool inImage = mouse.x >= m_imagePos.x && mouse.x < m_imagePos.x + m_imageSize.x &&
			mouse.y >= m_imagePos.y && mouse.y < m_imagePos.y + m_imageSize.y;

		const bool toolBusy = ImGuizmo::IsUsing() || ImGuizmo::IsOver() ||
			Editor::TerrainSculptTool::get().enabled ||
			ImGui::IsMouseDown(ImGuiMouseButton_Right) ||
			ImGui::IsMouseDown(ImGuiMouseButton_Middle);

		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) 
		{
			// Alt+左はカメラ回転
			m_clickPending = inImage && ImGui::IsWindowHovered() && !toolBusy &&
				!ImGui::GetIO().KeyAlt;
			m_clickStart = mouse;
		}

		// ドラッグではなくクリックの時だけ選択を行う
		if (m_clickPending && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
		{
			m_clickPending = false;
			const float dx = mouse.x - m_clickStart.x, dy = mouse.y - m_clickStart.y;
			if (dx * dx + dy * dy <= 16.0f && inImage && !toolBusy)
			{
				SceneViewMath::Ray ray;
				if (SceneViewMath::screenToRay(mouse.x - m_imagePos.x, mouse.y - m_imagePos.y,
					m_imageSize.x, m_imageSize.y, renderer->getView(), renderer->getProjection(),
					renderer->getCameraPosition(), ray))
				{
					m_picked = pickEntity(*scene, ray).entity;
					m_hasPick = true;
				}
			}
		}
	}

	void SceneViewPanel::drawTerrainBrush(FaluEngine::DX11Renderer* renderer)
	{
		auto& tool = Editor::TerrainSculptTool::get();
		glm::vec3 center;
		if (!tool.enabled || !tool.getLastHit(center) || !renderer) return;

		glm::mat4 view = renderer->getView();
		glm::mat4 proj = renderer->getProjection();
		glm::mat4 viewProj = proj * view;

		auto worldToScreen = [&](const glm::vec3& worldPos, ImVec2& outScreen) -> bool
			{
				glm::vec2 s;
				if (!SceneViewMath::worldToScreen(worldPos, viewProj, 
					{ m_imagePos.x,m_imagePos.y }, { m_imageSize.x,m_imageSize.y }, s))
					return false;
				outScreen = { s.x,s.y };
				return true;
			};

		constexpr int kSegments = 48;
		std::vector<ImVec2> points;
		points.reserve(kSegments + 1);

		for (int i = 0; i <= kSegments; ++i)
		{
			float t = (static_cast<float>(i) / kSegments) * 6.2831853f;
			glm::vec3 worldPos = center + glm::vec3(std::cos(t), 0.0f, std::sin(t)) * tool.radius;

			ImVec2 screen;
			if (!worldToScreen(worldPos, screen)) { points.clear(); break; }
			points.push_back(screen);
		}

		if (points.size() > 1)
		{
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			drawList->AddPolyline(points.data(), static_cast<int>(points.size()),
				IM_COL32(80, 220, 120, 255), ImDrawFlags_Closed, 2.0f);
		}
	}

	void SceneViewPanel::endFrame()
	{
		ImGui::End();
	}

}
