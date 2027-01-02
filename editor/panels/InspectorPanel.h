#pragma once
#include "ComponentFieldUI.h"
#include "scene/SceneManager.h"
#include "FaluEngine/Scene.h"
#include <imgui.h>
#include <entt/entt.hpp>
#include "../prefab/PrefabActions.h"
#include <utility>
#include <string>
#include <unordered_set>
#include <d3d11.h>
#include <glm/gtc/quaternion.hpp>

namespace FaluEngine
{
	class Scene;
	struct MaterialAsset;
	struct ComponentDesc;
}

namespace Editor
{
	class InspectorPanel
	{
	public:
		void draw(FaluEngine::Scene* scene, entt::entity selected,ID3D11Device* device);

		[[nodiscard]] PrefabActions::Request takePrefabRequest() { 
			return std::exchange(m_prefabRequest, PrefabActions::Request{}); }

	private:
		PrefabActions::Request m_prefabRequest;
		ImGuiTextFilter m_filter;
		/// @brief 項目だけが一致したコンポーネントの描画中に指定
		const ImGuiTextFilter* m_fieldFilter = nullptr;
		/// @brief 編集後に保存していないマテリアル
		std::unordered_set<std::string> m_unsavedMaterials;
	private:
		/// @brief 
		/// @param desc 
		/// @param scene 
		/// @param entity 
		/// @return 
		[[nodiscard]] bool hasMatchingField(const FaluEngine::ComponentDesc& desc,
			FaluEngine::Scene* scene, entt::entity entity) const;
		/// @brief 見出しの右クリックメニュー
		/// @param scene 
		/// @param entity 
		/// @param desc 
		/// @return 
		bool drawComponentMenu(FaluEngine::Scene* scene, entt::entity entity,
			const FaluEngine::ComponentDesc& desc);
		/// @brief ComponentRegistryの登録順に所有するすべてのコンポーネントを表示
		/// @param scene 
		/// @param entity 
		/// @param device 
		void drawComponents(FaluEngine::Scene* scene, entt::entity entity, ID3D11Device* device);

		/// @brief 通常のコンポーネント描画だけでは足りない描画を行う
		/// @param scene 
		/// @param entity 
		/// @param device 
		void drawComponentExtra(FaluEngine::Scene* scene, entt::entity entity,entt::id_type type, ID3D11Device* device);

		void addAnimatorIfNeeded(FaluEngine::Scene* scene, entt::entity entity, const std::string& meshBefore);

		void drawMeshExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawMaterialSlots(FaluEngine::Scene* scene, entt::entity entity);
		void drawRigidbodyExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawTerrainExtra(FaluEngine::Scene* scene, entt::entity entity,ID3D11Device* device);
		void drawRippleExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawClothExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawRiverExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawScriptExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawNativeScriptExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawLightExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawAudioExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawRectTransformExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawSpriteAnimatorExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawButtonExtra(FaluEngine::Scene* scene, entt::entity entity);
		void drawAnimatorExtra(FaluEngine::Scene* scene, entt::entity entity);

		void drawMaterialEditor(FaluEngine::MaterialAsset* material,
			const std::string& materialPath);

		template<typename T>
		static entt::id_type typeOf() { return entt::type_hash<T>::value(); }
	};
}
