/*****************************************************************//**
 * \file   CollisionInfo.h
 * \brief  接触判定を行った際に参照する情報
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <glm/glm.hpp>
#include <FaluEngine/Entity.h>

namespace FaluEngine
{
	/// @brief 衝突・トリガーのコールバックに渡される情報
	struct CollisionInfo
	{
		Entity other; // 衝突相手のエンティティ
		glm::vec3 point{ 0.0f }; // 接触位置
		glm::vec3 normal{ 0.0f }; // 接触法線
		float penetrationDepth = 0.0f; //めり込み量
		bool isTrigger = false;
	};
}
