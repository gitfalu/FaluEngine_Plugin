/*****************************************************************//**
 * \file   ComponentRegistration.cpp
 * \brief  シミュレーション系コンポーネントをComponentRegistryへ登録する
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#include "FaluEngine/ComponentRegistry.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Component.h"
#include "simulation/RippleComponent.h"

namespace FaluEngine
{
	/// @brief 
	FALU_REGISTER_COMPONENT(RippleComponent, "ripple", "Water Ripple", "Water",
		[](ComponentBuilder<RippleComponent>& b) {b.requireComponents<MeshComponent>(); });
}
