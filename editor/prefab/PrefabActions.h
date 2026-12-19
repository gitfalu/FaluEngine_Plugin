/*****************************************************************//**
 * \file   PrefabActions.h
 * \brief  
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <entt/entt.hpp>
#include <string>

namespace FaluEngine { class Scene; }
namespace Editor::PrefabActions
{

	/// @brief プレハブに行う操作の列挙
	enum class Kind
	{
		None,
		Create,
		Apply,
		Revert,
		Unpack,
		Instantiate,
	};

	/// @brief プレハブに操作を行う時に使用する情報
	struct Request
	{
		Kind kind = Kind::None;
		entt::entity entity = entt::null;
		entt::entity parent = entt::null;
		std::string assetPath;
	};

	/// @brief 操作の実行
	/// @param scene 
	/// @param request 
	/// @param currentSelection 
	/// @return 
	entt::entity execute(FaluEngine::Scene& scene, const Request& request, entt::entity currentSelection);

	/// @brief プレハブを作成/更新しているかをチェックする
	/// @return 
	bool consumeAssetsChanged();
	
	/// @brief アセットパスが有効なものかを確認する(.prefab)
	/// @param assetPath 
	/// @return 
	bool isPrefabPath(const std::string& assetPath);
}
