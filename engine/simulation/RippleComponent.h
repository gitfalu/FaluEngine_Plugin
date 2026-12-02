/*****************************************************************//**
 * \file   RippleComponent.h
 * \brief  水面のパラメータを定義するスクリプト
 * 
 * \author tsunn
 * \date   November 2026
 *********************************************************************/
#pragma once
#include "RippleSolver.h"
#include <vector>
#include <memory>
#include <cstdint>
#include <FaluEngine/EngineExport.h>
#include <FaluEngine/Prop.h>

namespace FaluEngine
{
	struct MeshAsset;

	/// @brief シミュレーション負荷の計算値(Inspector表示・負荷チェック用)
	struct SimStats
	{
		float stepMs = 0.0f; // CPUシミュ時間(リアルタイム
		float meshMs = 0.0f; // 頂点生成+GPUアップロード時間(リアルタイム
		float avgTotalMs = 0.0f; // 指数移動平均
		uint32_t vertexCount = 0;
		int subSteps = 0;
	};

	/// @brief 水面コンポーネント：波紋(波動方程式)　+　うねり　をメッシュ頂点の動きで表現する
	struct FALU_SCENE_API RippleComponent
	{
		//===== 保存されるパラメータ ======
		FALU_PROP(bool, simulate, true);
		FALU_PROP(uint32_t, resolution, 128, FieldAttr::Range(2, 512, 1.0f));
		FALU_PROP(float, sizeX, 40.0f, FieldAttr::Range(0.1f, 2000.0f, 0.5f));
		FALU_PROP(float, sizeZ, 40.0f, FieldAttr::Range(0.1f, 2000.0f, 0.5f));
		FALU_PROP(bool, centered, true);
		FALU_PROP(float, uvTiling, 8.0f, FieldAttr::Range(0.0f, 100.0f, 0.1f));

		FALU_PROP(float, waveSpeed, 4.0f, FieldAttr::Range(0.0f, 50.0f, 0.1).Grouped("Ripple"));
		FALU_PROP(float, damping, 0.6f, FieldAttr::Range(0.0f, 10.0f, 0.01).Grouped("Ripple"));
		FALU_PROP(float, maxHeight, 1.5f, FieldAttr::Range(0.01f, 10.0f, 0.01).Grouped("Ripple"));
		FALU_PROP(int, absorbWidth, 8, FieldAttr::Range(0, 64, 1.0f).Grouped("Ripple"));
			
		FALU_PROP_ARRAY(GerstnerWave, waves, 4, &GerstnerWave::initDefault);
		FALU_PROP(float, waveTimeScale, 1.0f, FieldAttr::Range(0.0f, 10.0f, 0.01f).Grouped("Swell (Gerstner)"));


		// 自動雨滴
		FALU_PROP(float, dropPerSecond, 0.0f, FieldAttr::Range(0.0f, 200.0f, 0.1f).Grouped("Rain"));
		FALU_PROP(float, dropStrength, 0.4f, FieldAttr::Range(0.4f, 5.0f, 0.01f).Grouped("Rain"));
		FALU_PROP(float, dropRadius, 1.0f, FieldAttr::Range(0.05f, 20.0f, 0.05f).Grouped("Rain"));
		FALU_PROP(uint32_t, seed, 1, FieldAttr::Range(1, 1000000, 1.0f).Grouped("Rain"));

		//==== ランタイム状態 ======
		struct Impulse
		{
			float x, z, strength, radius; // ローカルXZ(メッシュ左下原点)
		};
		std::vector<Impulse> pending;
		RippleGrid grid;
		std::vector<glm::vec3> scratch;
		float time = 0.0f;
		float dropAccum = 0.0f;
		uint32_t rng = 0;
		std::weak_ptr<MeshAsset> ownedMesh; // 自分が生成下メッシュ(ほかメッシュへの誤書き込み防止)
		bool built = false;
		uint32_t builtResolution = 0;
		float builtSizeX = 0.0f, builtSizeZ = 0.0f;
		SimStats stats;
	};
}
