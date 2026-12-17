#pragma once
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	class Entity;
	class CollisionInfo;

	class FALU_CORE_API NativeScript
	{
	public:
		virtual ~NativeScript() = default;
		virtual void onInit(Entity& entity) {}
		virtual void onUpdate(Entity& entity, float deltaTime) {}
		virtual void onDestroy(Entity& entity) {}
		virtual void onClick(Entity& entity) {}

		//===== 物理コールバック ==========
		
		/// @brief コライダーに接触した瞬間を検知
		/// @param self 
		/// @param info 
		virtual void onCollisionEnter(Entity& self, const CollisionInfo& info) {}
		/// @brief コライダーに接触している事を検知
		/// @param self 
		/// @param info 
		virtual void onCollisionStay(Entity& self, const CollisionInfo& info) {}
		/// @brief コライダーへの接触解除を検知
		/// @param self 
		/// @param info 
		virtual void onCollisionExit(Entity& self, const CollisionInfo& info) {}
		/// @brief トリガー領域に侵入したことを検知
		/// @param self 
		/// @param info 
		virtual void onTriggerEnter(Entity& self, const CollisionInfo& info) {}
		/// @brief トリガー領域にいることを検知
		/// @param self 
		/// @param info 
		virtual void onTriggerStay(Entity& self, const CollisionInfo& info) {}
		/// @brief トリガー領域から出た瞬間を検知
		/// @param self 
		/// @param info 
		virtual void onTriggerExit(Entity& self, const CollisionInfo& info) {}
	};
}
