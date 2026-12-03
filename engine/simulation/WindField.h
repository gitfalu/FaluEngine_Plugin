/*****************************************************************//**
 * \file   WindField.h
 * \brief  風をシーン内に発生させるための情報とヘルパ関数
 * 
 * \author falu
 * \date   November 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/Prop.h>
#include <glm/glm.hpp>
#include <cmath>

namespace FaluEngine
{
	/// @brief 風を構成する値群
	struct WindParams
	{
		FALU_PROP(float, directionDeg, 0.0f, FieldAttr::Range(-360.0f, 360.0f, 1.0f));
		FALU_PROP(float, pitchDeg, 0.0f, FieldAttr::Range(-90.0f, 90.0f, 1.0f));
		FALU_PROP(float, speed, 0.0f, FieldAttr::Range(0.0f, 100.0f, 0.1f));
		FALU_PROP(float, gustStrength, 0.4f, FieldAttr::Range(0.0f, 1.5f, 0.01f));
		FALU_PROP(float, gustFrequency, 0.3f, FieldAttr::Range(0.0f, 5.0f, 0.01f));
		FALU_PROP(float, turbulence, 0.25f, FieldAttr::Range(0.0f, 1.0f, 0.01f));
		FALU_PROP(float, turbulenceScale, 0.35f, FieldAttr::Range(0.0f, 3.0f, 0.01f));
	};

	/// @brief 風の方向をパラメータから算出
	/// @param w 
	/// @return 
	inline glm::vec3 windDirection(const WindParams& w)
	{
		constexpr float kDeg = 3.14159265358979f / 180.0f;
		const float yaw = w.directionDeg * kDeg, pitch = w.pitchDeg * kDeg;
		const float cp = std::cos(pitch);
		return { cp * std::cos(yaw),std::sin(pitch),cp * std::sin(yaw) };
	}

	/// @brief 
	/// @param w 
	/// @param p 
	/// @param t 
	/// @return 
	inline glm::vec3 evalWind(const WindParams& w, const glm::vec3& p, float t)
	{
		if (w.speed <= 0.0f) return glm::vec3(0.0f);
		constexpr float kTwoPi = 6.28318530717959f;
		const glm::vec3 dir = windDirection(w);

		const float along = glm::dot(p, dir);
		const float gust = 1.0f + w.gustStrength * std::sin(kTwoPi * (w.gustFrequency * t - 0.04f * along));
		const float k = w.turbulenceScale;
		const glm::vec3 turb(
			std::sin(k * p.x * 1.7f + t * 2.3f + p.z * 0.9f),
			std::sin(k * p.y * 2.1f + t * 1.9f + p.x * 1.3f),
			std::sin(k * p.z * 1.5f + t * 2.7f + p.y * 1.1f)
		);
		return dir * (w.speed * (std::max)(gust, 0.0f)) + turb * (w.speed * w.turbulence);
	}
}
