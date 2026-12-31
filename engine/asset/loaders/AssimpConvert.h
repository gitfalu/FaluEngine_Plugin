/*****************************************************************//**
 * \file   AssimpConvert.h
 * \brief  Assimpからエンジンの座標系への変換ヘルパ関数
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <assimp/matrix4x4.h>
#include <assimp/quaternion.h>
#include <assimp/vector3.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace FaluEngine::AssimpConvert
{
	inline glm::vec3 toVector(const aiVector3D& v) { return { -v.x,v.y,v.z }; }

	inline glm::vec3 toScale(const aiVector3D& v) { return { v.x,v.y,v.z }; }

	inline glm::quat toQuat(const aiQuaternion& q) { return { q.w,q.x,-q.y,-q.z }; }

	inline glm::mat4 toMatrix(const aiMatrix4x4& m)
	{
		return glm::mat4(
			 m.a1, -m.b1, -m.c1, -m.d1,
			-m.a2,  m.b2,  m.c2,  m.d2,
			-m.a3,  m.b3,  m.c3,  m.d3,
			-m.a4,  m.b4,  m.c4,  m.d4
		);
	}
}
