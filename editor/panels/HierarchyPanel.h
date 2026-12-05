#pragma once 
#include <imgui.h>
#include <entt/entt.hpp>
#include "../prefab/PrefabActions.h"

namespace FaluEngine
{
	class Scene;
	class Entity;
}


namespace Editor
{
	class HierarchyPanel
	{
	public:
		void draw(FaluEngine::Scene* scene);

		[[nodiscard]] entt::entity getSelected() const noexcept { return m_selected; }
		void setSelected(entt::entity e) noexcept { m_selected = e; }
		void clearSelected() noexcept { m_selected = entt::null; }
	private:
		void drawEntityNode(FaluEngine::Scene* scene, entt::entity entity);
		bool isDescendantOf(FaluEngine::Scene* scene, entt::entity ancestor, entt::entity node);

	private:

		entt::entity m_selected = entt::null;
		/// @brief プレハブ操作は描画の参照が無効にならないようにツリーの描画のあとにまとめて行う
		PrefabActions::Request m_pendingPrefab;
		char m_categoryFilter[128] = "";

	};
}
