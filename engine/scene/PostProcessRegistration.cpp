/*****************************************************************//**
 * \file   PostProcessRegistration.cpp
 * \brief  コンポーネントとして認識させるためのスクリプト
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#include "FaluEngine/ComponentRegistry.h"
#include "FaluEngine/Scene.h"
#include "scene/PostProcessComponent.h"
#include "scene/EnvironmentLightingComponent.h"

namespace FaluEngine
{
	FALU_REGISTER_COMPONENT(PostProcessComponent, "postprocess", "Post Process", "Rendering");
	FALU_REGISTER_COMPONENT(EnvironmentLightingComponent, "environmentlighting", "Environment Lighting", "Rendering");
}
