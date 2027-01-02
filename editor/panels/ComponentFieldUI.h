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
#include <string>

#include <FaluEngine/Prop.h>
#include <nlohmann/json_fwd.hpp>
#include <vector>

struct ImGuiTextFilter;

namespace FaluEngine { class Scene; struct ComponentDesc; }

namespace Editor
{
	/// @brief アセットの参照欄を一つ描画する、複数呼び出すことで複数の参照欄の描画になる
	/// @param label 
	/// @param kind 
	/// @param ref 
	/// @return 
	bool drawAssetRefField(const char* label, FaluEngine::AssetKind kind, FaluEngine::AssetRef& ref);

	/// @brief EntityRef欄が参照するシーンを設定する	
	/// @param scene 
	void setFieldContext(FaluEngine::Scene* scene);

	/// @brief FALU_PROPの一覧からImGuiウィジェットを自動生成する
	/// @param fields 
	/// @param base 
	/// @return 
	bool drawFields(const std::vector<FaluEngine::FieldDesc>& fields, void* base,
		const nlohmann::json* defaults = nullptr, const ImGuiTextFilter* filter = nullptr);

	bool fieldMatches(const ImGuiTextFilter& filter, const FaluEngine::FieldDesc& field);

	/// @brief ComponentDescのフィールド定義からImGuiウィンドウウィジェットを自動生成する
	/// @param desc 
	/// @param component 
	/// @return 
	bool drawComponentFields(const FaluEngine::ComponentDesc& desc, void* component,
		const ImGuiTextFilter* filter = nullptr);

	/// @brief ほかのコンポーネントが必須としているコンポーネントではないか確認する(必須の場合警告ウィンドウ)
	/// @param scene 
	/// @param entity 
	/// @param typeId 
	/// @param label 
	/// @return 
	bool canRemoveComponent(FaluEngine::Scene* scene, entt::entity entity, 
		entt::id_type typeId, const char* label);

	/// @brief 追加メニューを描画する
	/// @param scene 
	/// @param entity 
	void drawAddMenu(FaluEngine::Scene* scene, entt::entity entity);
}
