/*****************************************************************//**
 * \file   WindComponent.h
 * \brief  シーン全体に影響する風を起こすコンポーネント
 * 
 * \author falu
 * \date   November 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/Prop.h>
#include "WindField.h"
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	/// @brief シーン全体に風を起こすコンポーネント
	struct FALU_SCENE_API WindComponent
	{
		FALU_PROP(bool, enabled, true);
		FALU_PROP_STRUCT(WindParams, params, FieldAttr::Flatten());

		WindComponent() { params.speed = 4.0f; }
	};
}
