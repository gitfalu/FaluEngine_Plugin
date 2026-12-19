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
#include "simulation/ClothComponent.h"
#include "simulation/WindComponent.h"
#include "simulation/RiverFlowComponent.h"

namespace FaluEngine
{
	/// @brief 水面コンポーネントをレジスターに登録
	FALU_REGISTER_COMPONENT(RippleComponent, "ripple", "Water Ripple", "Water",
		[](ComponentBuilder<RippleComponent>& b) {b.requireComponents<MeshComponent>(); });

	/// @brief 布のコンポーネントをレジスターに登録
	FALU_REGISTER_COMPONENT(ClothComponent, "cloth", "Cloth", "Cloth / Wind",
		[](ComponentBuilder<ClothComponent>& b) {b.requireComponents<MeshComponent>(); });

	/// @brief 風のコンポーネントをレジスターに登録
	FALU_REGISTER_COMPONENT(WindComponent, "wind", "Wind", "Cloth / Wind");

	/// @brief 川のコンポーネントをレジスターに登録
	FALU_REGISTER_COMPONENT(RiverFlowComponent, "river", "River Flow", "River",
		[](ComponentBuilder<RiverFlowComponent>& b) { b.requireComponents<MeshComponent>(); });
}
