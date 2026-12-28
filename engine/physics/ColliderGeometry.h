/*****************************************************************//**
 * \file   ColliderGeometry.h
 * \brief  単純3D図形の当たり判定を定義する
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once 
#include "physics/RigidbodyComponent.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>

namespace FaluEngine
{
	struct WorldPose
	{
		glm::vec3 position{ 0.0f };
		glm::quat rotation{ 1.0f,0.0f,0.0f,0.0f };
		glm::vec3 scale{ 1.0f };
	};

	inline WorldPose decomposeWorld(const glm::mat4& w)
	{
		WorldPose p;
		p.position = glm::vec3(w[3]);
		for (int i = 0; i < 3; ++i)
		{
			const float len = glm::length(glm::vec3(w[i]));
			p.scale[i] = len > 1e-6f ? len : 1.0f;
		}

		const glm::mat3 r(
			glm::vec3(w[0]) / p.scale.x,
			glm::vec3(w[1]) / p.scale.y,
			glm::vec3(w[2]) / p.scale.z
		);
		p.rotation = glm::normalize(glm::quat_cast(r));
		return p;
	}

	struct ColliderDimensions
	{
		glm::vec3 scale{ 1.0f };
		glm::vec3 halfExtents{ 0.5f };
		float radius = 0.5f;
		float halfHeight = 0.5f;
		glm::vec3 center{ 0.0f };
	};
	/// @brief コライダーの大きさを形とスケールをもとに解決する
	/// @param rb 
	/// @param worldScale 
	/// @return 
	inline ColliderDimensions resolveColliderDimensions(
		const RigidbodyComponent& rb, const glm::vec3& worldScale)
	{
		ColliderDimensions d;
		d.scale = rb.scaleWithTransform
			? (glm::max)(glm::abs(worldScale), glm::vec3(1e-3f))
			: glm::vec3(1.0f);
		const glm::vec3& s = d.scale;

		d.halfExtents = (glm::max)(rb.halfExtents * s, glm::vec3(0.005f));
		d.center = rb.center * s;

		const float minSize = rb.shape == ColliderShape::Cylinder ? 0.01f : 0.005f;
		const float radialScale = rb.shape == ColliderShape::Sphere
			? (std::max)({ s.x,s.y,s.z })
			: (std::max)(s.x, s.z);
		d.radius = (std::max)(rb.radius * radialScale, minSize);
		d.halfHeight = (std::max)(rb.height * 0.5f * s.y, minSize);
		return d;
	}
}
