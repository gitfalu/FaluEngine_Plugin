#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/Body.h>
#include <glm/glm.hpp>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	enum class FALU_SCENE_API BodyType {
		Static,
		Dynamic,
		Kinematic,
	};

	enum class FALU_SCENE_API ColliderShape {
		Box,
		Sphere,
		Capsule,
		HeightField,
		Cylinder,
		ConvexHull,
		Mesh,
	};
	/// @brief Body生成に使用する設定
	struct RigidbodySettings
	{
		BodyType bodyTyoe = BodyType::Dynamic;
		ColliderShape shape = ColliderShape::Box;
		glm::vec3 halfExtents{ 0.0f };
		float radius = 0.0f;
		float height = 0.0f;
		glm::vec3 center{ 0.0f };
		bool isTrigger = false;
		bool scaleWithTransform = false;
		float mass = 0.0f;
		float restitution = 0.0f;
		float friction = 0.0f;
		bool useGravity = false;

		bool operator==(const RigidbodySettings&) const = default;
	};

	struct FALU_SCENE_API RigidbodyComponent {
		BodyType bodyType = BodyType::Dynamic;
		ColliderShape shape = ColliderShape::Box;

		glm::vec3 halfExtents = { 0.5f,0.5f,0.5f };
		float radius = 0.5f;
		float height = 1.0f;

		glm::vec3 center = { 0.0f,0.0f,0.0f };

		bool isTrigger = false;
		// トランスフォームのスケールとコライダーのサイズをかけ合わせ大きさを決定する
		bool scaleWithTransform = true;

		float mass = 1.0f;
		float restitution = 0.3f;
		float friction = 0.5f;
		bool useGravity = true;

		const float* heightFieldData = nullptr;

		uint32_t heightFieldSamples = 0;

		glm::vec3 heightFieldScale = { 1.0f,1.0f,1.0f };

		glm::vec3 heightFieldOffset = { 0.0f,0.0f,0.0f };

		JPH::BodyID bodyID = JPH::BodyID();
		bool registered = false;

		// Body生成に失敗したことを確認
		bool registerFailed = false;

		RigidbodySettings appliedSettings;

		[[nodiscard]] RigidbodySettings settings() const
		{
			return { bodyType,shape,halfExtents,radius,height,center,
				isTrigger,scaleWithTransform,mass,restitution,friction,useGravity };
		}
	};
}

