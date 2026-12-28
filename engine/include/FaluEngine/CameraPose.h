/*****************************************************************//**
 * \file   CameraPose.h
 * \brief  カメラの姿勢を制御するためのヘルパ関数
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include "FaluEngine/Component.h"

namespace FaluEngine
{
	/// @brief Transformのワールド姿勢をカメラへ反映する
	/// @param camera 
	/// @param t 
	inline void applyTransformToCamera(Camera& camera, TransformComponent& t)
	{
		const glm::vec3 worldPos(t.worldMatrix[3]);
		const glm::vec3 axisX(t.worldMatrix[0]), axisY(t.worldMatrix[1]), axisZ(t.worldMatrix[2]);
		const float lx = glm::length(axisX), ly = glm::length(axisY), lz = glm::length(axisZ);
		glm::vec3 euler = t.getEulerDegrees();
		if (lx > 1e-6f && ly > 1e-6f && lz > 1e-6f)
		{
			const glm::quat worldRot = glm::normalize(glm::quat_cast(
				glm::mat3(axisX / lx, axisY / ly, axisZ / lz)));
			euler = TransformComponent::quatToEulerClosest(worldRot, euler);
		}

		camera.SetPose(worldPos, euler.x, euler.y);
	}
}
