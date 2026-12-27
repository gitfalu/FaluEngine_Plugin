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
		/// @brief ヒエラルキーで行う操作の種類
		enum class EditKind { None,CreateChild,Unparent,SetParent,Delete};

		struct EditRequest
		{
			EditKind kind = EditKind::None;
			entt::entity target = entt::null;
			entt::entity parent = entt::null;
		};
		/// @brief 描画後に変更のリクエストを適用する
		/// @param scene 
		void applyPendingEdit(FaluEngine::Scene& scene);
		void drawEntityNode(FaluEngine::Scene* scene, entt::entity entity);
		bool isDescendantOf(FaluEngine::Scene* scene, entt::entity ancestor, entt::entity node);

	private:

		entt::entity m_selected = entt::null;
		/// @brief プレハブ操作は描画の参照が無効にならないようにツリーの描画のあとにまとめて行う
		PrefabActions::Request m_pendingPrefab;
		/// @brief 描画の後に行うためにリクエスト内容を保管する変数
		EditRequest m_pendingEdit;
		char m_categoryFilter[128] = "";

	};
}
