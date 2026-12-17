/*****************************************************************//**
 * \file   SceneViewOverlay.h
 * \brief  シーンで選択しているオブジェクトの強調表示
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <imgui.h>
#include <glm/glm.hpp>
#include <entt/entt.hpp>

namespace FaluEngine { class Scene; }

namespace Editor::SceneViewOverlay
{
	struct Context
	{
		FaluEngine::Scene* scene = nullptr;
		ImDrawList* drawList = nullptr;
		glm::mat4 viewProj{ 1.0f };
		glm::vec3 cameraPos{ 0.0f };
		glm::vec2 imagePos{ 0.0f };
		glm::vec2 imageSize{ 1.0f };
	};
	/// @brief グリッド表示
	/// @param ctx 
	void drawGrid(const Context& ctx);
	/// @brief 選択オブジェクトの強調
	/// @param ctx 
	/// @param selected 
	void drawSelection(const Context& ctx, entt::entity selected);
	/// @brief 選択オブジェクトのコライダー表示
	/// @param ctx 
	/// @param selcted 
	void drawColliders(const Context& ctx, entt::entity selected);
	/// @brief ヘルパー表示
	/// @param ctx 
	/// @param selected 
	void drawHelpers(const Context& ctx, entt::entity selected);
}
