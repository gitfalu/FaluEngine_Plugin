/*****************************************************************//**
 * \file   ComponentFieldUI.h
 * \brief  
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <entt/entt.hpp>
#include <functional>

#include <FaluEngine/Prop.h>
#include <vector>

namespace FaluEngine { class Scene; struct ComponentDesc; }

namespace Editor
{
	/// @brief EntityRef欄が参照するシーンを設定する	
	/// @param scene 
	void setFieldContext(FaluEngine::Scene* scene);

	/// @brief FALU_PROPの一覧からImGuiウィジェットを自動生成する
	/// @param fields 
	/// @param base 
	/// @return 
	bool drawFields(const std::vector<FaluEngine::FieldDesc>& fields, void* base);

	/// @brief ComponentDescのフィールド定義からImGuiウィンドウウィジェットを自動生成する
	/// @param desc 
	/// @param component 
	/// @return 
	bool drawComponentFields(const FaluEngine::ComponentDesc& desc, void* component);

	/// @brief ほかのコンポーネントが必須としているコンポーネントではないか確認する(必須の場合警告ウィンドウ)
	/// @param scene 
	/// @param entity 
	/// @param typeId 
	/// @param label 
	/// @return 
	bool canRemoveComponent(FaluEngine::Scene* scene, entt::entity entity, 
		entt::id_type typeId, const char* label);

	/// @brief 登録済みコンポーネントのうちskip対象でないものを自動UIで描画する
	/// @param scene 
	/// @param entity 
	/// @param skip 
	void drawRegistryComponents(FaluEngine::Scene* scene, entt::entity entity,
		const std::function<bool(entt::id_type)>& skip);

	/// @brief 追加メニュー(検索窓付き)
	/// @param scene 
	/// @param entity 
	void drawRegistryAddMenu(FaluEngine::Scene* scene, entt::entity entity);
}
