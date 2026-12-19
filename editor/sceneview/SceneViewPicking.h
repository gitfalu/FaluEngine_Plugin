/*****************************************************************//**
 * \file   SceneViewPicking.h
 * \brief  シーンビュー内でマウスによるオブジェクトピックを行うための関群
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include "SceneViewMath.h"
#include <entt/entt.hpp>

namespace FaluEngine { class Scene; struct MeshAsset; }

namespace Editor
{
	struct PickHit
	{
		entt::entity entity = entt::null;
		float distance = (std::numeric_limits<float>::max)();
	};

	/// @brief メッシュのローカル空間でのAABB
	/// @param mesh 
	/// @return 
	SceneViewMath::Bounds meshLocalBounds(const FaluEngine::MeshAsset& mesh);

	/// @brief レイに最初に当たったEntityを返すマウスピック処理
	/// @param scene 
	/// @param ray 
	/// @return 
	PickHit pickEntity(FaluEngine::Scene& scene, const SceneViewMath::Ray& ray);
}
