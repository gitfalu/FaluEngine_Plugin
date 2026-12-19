/*****************************************************************//**
 * \file   ClothComponent.h
 * \brief  PBRの布を風で揺らすメッシュベースのコンポーネント
 * 
 * \author falu
 * \date   November 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/Prop.h>
#include "ClothSolver.h"
#include "RippleComponent.h"
#include <memory>
#include <vector>
#include <cstdint>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	struct MeshAsset;

	struct FALU_SCENE_API ClothComponent
	{
		// 保存するデータ
		FALU_PROP(bool, simulate, true);
		FALU_PROP(uint32_t, resX, 24, FieldAttr::Range(2, 120, 1.0f));
		FALU_PROP(uint32_t, resY, 24, FieldAttr::Range(2, 120, 1.0f));
		FALU_PROP(float, width, 2.0f, FieldAttr::Range(0.05f, 100.0f, 0.005f));
		FALU_PROP(float, height, 2.0f, FieldAttr::Range(0.05f, 100.0f, 0.005f));
		FALU_PROP(int, pinMode, 0, FieldAttr::Combo("Top Edge\0Top Corners\0None\0"));
		FALU_PROP(bool, doubleSided, true);
		FALU_PROP(float, uvTiling, 1.0f, FieldAttr::Range(0.0f, 50.0f, 0.05f));

		FALU_PROP(int, substeps, 4, FieldAttr::Range(1, 16, 0.2f).Grouped("Physics"));
		FALU_PROP(float, iterations, 6, FieldAttr::Range(1, 32, 0.2f).Grouped("Physics"));
		FALU_PROP(float, stiffness, 1.0f, FieldAttr::Range(0.0f, 1.0f, 0.005f).Grouped("Physics"));
		FALU_PROP(float, bendStiffness, 0.3f, FieldAttr::Range(0.0f, 1.0f, 0.005f).Grouped("Physics"));
		FALU_PROP(float, damping, 0.2f, FieldAttr::Range(0.0f, 10.0f, 0.01f).Grouped("Physics"));
		FALU_PROP(float, gravity, 9.8f, FieldAttr::Range(0.0f, 50.0f, 0.1f).Grouped("Physics"));
		FALU_PROP(float, airDrag, 0.25f, FieldAttr::Range(0.0f, 5.0f, 0.005f).Grouped("Physics"));
		FALU_PROP(float, areaDensity, 0.5f, FieldAttr::Range(0.01f, 10.0f, 0.01f).Grouped("Physics"));
		FALU_PROP(float, thickness, 0.02f, FieldAttr::Range(0.0f, 0.5f, 0.001f).Grouped("Physics"));
		FALU_PROP(float, windInfluence, 1.0f, FieldAttr::Range(0.0f, 10.0f, 0.05f).Grouped("Physics"));

		FALU_PROP(bool, groundEnabled, false,FieldAttr().Grouped("Collision"));
		FALU_PROP(float, groundY, 0.0f,FieldAttr::Range(0.0f,0.0f,0.05f).Grouped("Collision"));
		FALU_PROP(float, friction, 0.5f,FieldAttr::Range(0.0f,1.0f,0.005f).Grouped("Collision"));
		FALU_PROP_ARRAY(ClothSphere, spheres, 4, nullptr, FieldAttr().Grouped("Collision"));

		//=== ランタイムで使用する情報 =====
		ClothSim sim;
		std::vector<glm::vec3> scratchPos, scratchNrm;
		std::weak_ptr<MeshAsset> ownedMesh;
		float time = 0.0f;
		int warmup = 0;
		bool built = false;
		uint32_t builtResX = 0, builtResY = 0;
		float builtW = 0.0f, builtH = 0.0f;
		int builtPin = -1;
		bool builtDouble = false;
		SimStats stats;
	};
}
