/*****************************************************************//**
 * \file   ComponentActions.h
 * \brief  コンポーネントの値のリセット・コピー・貼り付け
 * 
 * \author tsunn
 * \date   January 2027
 *********************************************************************/
#pragma once
#include "FaluEngine/ComponentRegistry.h"
#include <nlohmann/json.hpp>
#include <vector>

namespace Editor::ComponentActions
{
	/// @brief 生成直後のコンポーネントの値
	/// @param desc 
	/// @param component 
	/// @return 
	nlohmann::json defaultValues(const FaluEngine::ComponentDesc& desc);

	/// @brief 現在のFALU_PROPの値
	/// @param field 
	/// @param base 
	/// @param values 
	/// @return 
	nlohmann::json currentValues(const FaluEngine::ComponentDesc& desc, void* component);

	/// @brief 項目へ値を適用し変化した分onChangedを呼ぶ
	/// @param field 
	/// @param value 
	/// @return 
	bool applyField(const FaluEngine::FieldDesc& field,void* base, const nlohmann::json& values);

	/// @brief Inspectorに見えている項目へ値を適用する(非表示・読み取り専用は触らない)
	/// @param desc 
	/// @param component 
	/// @param value 
	/// @return 
	bool applyValues(const FaluEngine::ComponentDesc& desc, void* component, const nlohmann::json& values);

	void copy(const FaluEngine::ComponentDesc& desc, void* component);
	[[nodiscard]] bool canPaste(const FaluEngine::ComponentDesc& desc);
	bool paste(const FaluEngine::ComponentDesc& desc, void* component);
}
