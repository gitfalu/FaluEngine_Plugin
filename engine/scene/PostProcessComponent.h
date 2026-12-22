/*****************************************************************//**
 * \file   PostProcessComponent.h
 * \brief  ポストプロセスを行うための情報
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/Prop.h>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	struct FALU_SCENE_API PostProcessComponent
	{
		FALU_PROP(bool, enabled, true);

		FALU_PROP(bool, bloom, true, FieldAttr().Grouped("Bloom").Tip("明るい部分をにじませる"));
		FALU_PROP(float, bloomThreshold, 0.8f, FieldAttr::Range(0.0f, 1.5f, 0.01f).Grouped("Bloom").Tip("この明るさを超えた部分が光る"));
		FALU_PROP(float, bloomIntensity, 0.35f, FieldAttr::Range(0.0f, 2.0f, 0.01f).Grouped("Bloom").Tip("光るにじみの強さ"));

		FALU_PROP(bool, fxaa, true, FieldAttr().Grouped("Anti-Aliasing").Tip("輪郭のギザギザを軽減する"));

		FALU_PROP(float, exposure, 1.0f, FieldAttr::Range(0.2f, 3.0f, 0.01f).Grouped("Anti-Aliasing").Tip("全体の明るさ"));
		FALU_PROP(float, contrast, 1.05f, FieldAttr::Range(0.5f, 1.5f, 0.01f).Grouped("Anti-Aliasing").Tip("明暗の差"));
		FALU_PROP(float, saturation, 1.1f, FieldAttr::Range(0.0f, 2.0f, 0.01f).Grouped("Anti-Aliasing").Tip("色の鮮やかさ"));

		FALU_PROP(float, vignetteIntensity, 0.25f, FieldAttr::Range(0.0f, 1.0f, 0.01f).Grouped("Vignette").Tip("画面の四隅を暗くする強さ"));
		FALU_PROP(float, vignetteSmoothness, 0.5f, FieldAttr::Range(0.05f, 1.0f, 0.01f).Grouped("Vignette").Tip("暗くなる範囲の滑らかさ"));
	};
}
