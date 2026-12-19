/*****************************************************************//**
 * \file   RiverFlowComponent.h
 * \brief  川の流れをスプラインに沿ったメッシュを使用してUVの流れで表現する
 * 
 * \author tsunn
 * \date   November 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/Prop.h>
#include "RiverSolver.h"
#include "RippleComponent.h" // SimStatsの使用
#include <memory>
#include <vector>
#include <cstdint>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	struct MeshAsset;

	/// @brief 川の流れを再現するコンポーネント
	struct FALU_SCENE_API RiverFlowComponent
	{
		FALU_PROP(bool, simulate, true);
		FALU_PROP_STRUCT(RiverParams, params, FieldAttr::Flatten());
		FALU_PROP_VECTOR(glm::vec3, points, 
			{ {0.0f,0.0f,-10.0f},{3.0f,0.0f,-3.0f},
			{-3.0f,0.0f,3.0f} ,{0.0f,0.0f,10.0f} });

		//=== ランタイムのみの情報 ====
		RiverPath path;
		std::vector<glm::vec3> builtPoints;
		std::vector<glm::vec3> scratch;
		std::weak_ptr<MeshAsset> ownedMesh;
		float time = 0.0f;
		bool built = false;
		uint32_t builtLengthSegments = 0, builtWidthSegments = 0;
		SimStats stats;
	};
}
