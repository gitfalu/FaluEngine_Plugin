/*****************************************************************//**
 * \file   PrimitiveFactory.h
 * \brief  矩形３Dモデルの管理を行う
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include "FaluEngine/Entity.h"
#include "asset/loaders/PrimitiveMeshBuilder.h"
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	class Scene;

	/// @brief プリミティブのエンティティを作成する
	/// @param scene 
	/// @param type 
	/// @param withCollider 
	/// @return 
	FALU_SCENE_API Entity createPrimitiveEntity(Scene& scene, PrimitiveType type, bool withCollider = true);

	/// @brief エディタメニュー表示用の名称を取得
	/// @param type 
	/// @return 
	FALU_SCENE_API const char* primitiveDisplayName(PrimitiveType type);
}
