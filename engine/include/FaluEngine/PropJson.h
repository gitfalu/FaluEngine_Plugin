/*****************************************************************//**
 * \file   PropJson.h
 * \brief  
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/EngineExport.h>
#include <FaluEngine/Prop.h>
#include <nlohmann/json_fwd.hpp>
#include <vector>


namespace FaluEngine
{
	class NativeScript;
	struct NativeScriptComponent;

	/// @brief Jsonデータに保存情報を流す
	/// @param fields 
	/// @param base 
	/// @param out 
	/// @return 
	FALU_SCENE_API void propsToJson(const std::vector<FieldDesc>& fields, void* base, nlohmann::json& out);

	/// @brief Jsonデータから保存情報を取得しエンティティに流す
	/// @param fields 
	/// @param base 
	/// @param in 
	/// @return 
	FALU_SCENE_API void propsFromJson(const std::vector<FieldDesc>& fields, void* base, const nlohmann::json& in);

	/// @brief NativeScriptに保存していた情報をインスタンスに流す
	/// @param nsc 
	/// @param script 
	/// @return 
	FALU_SCENE_API void loadScriptFields(const NativeScriptComponent& nsc, NativeScript& script);

	/// @brief スクリプトインスタンスの保存情報をNativeScriptに保存する
	/// @param nsc 
	/// @param script 
	/// @return 
	FALU_SCENE_API void storeScriptFields(NativeScriptComponent& nsc, NativeScript& script);
}
