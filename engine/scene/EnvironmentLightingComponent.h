/*****************************************************************//**
 * \file   EnvironmentLightingComponent.h
 * \brief  環境光の調整と陰影の切り分け表示
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/Prop.h>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	struct FALU_SCENE_API EnvironmentLightingComponent
	{
		FALU_PROP(bool, enabled, true);

		FALU_PROP(glm::vec3, ambientColor, glm::vec3(1.0f), FieldAttr::Color().Grouped("Ambient").Tip("影の部分に足す色"));
		FALU_PROP(float, ambientIntensity, 0.03f, FieldAttr::Range(0.0f, 1.0f, 0.005f).Grouped("Ambient").Tip("上げると影が明るくなる(薄くなる)"));

		FALU_PROP(float, iblDiffuse, 1.0f, FieldAttr::Range(0.0f, 2.0f, 0.01f).Grouped("IBL").Tip("空から受ける光"));
		FALU_PROP(float, iblSpecular, 1.0f, FieldAttr::Range(0.0f, 2.0f, 0.01f).Grouped("IBL").Tip("空の映り込みの強さ"));

		FALU_PROP(int, sceneViewMode, 0, FieldAttr::Combo("Final\0Direct Light\0Indirect Light\0Sun Shadow\0").Grouped("Debug").Tip("SceneViewだけに反映する表示"));
	};
}
