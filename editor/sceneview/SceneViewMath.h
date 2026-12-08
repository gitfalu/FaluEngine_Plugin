/*****************************************************************//**
 * \file   SceneViewMath.h
 * \brief  SceneViewのマウスピックとオーバーレイのための計算処理(Rayなど)
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Editor::SceneViewMath
{
	struct Ray
	{
		glm::vec3 origin{ 0.0f };
		glm::vec3 dir{ 0.0f,0.0f,1.0f };
	};

	struct Bounds
	{
		glm::vec3 min{ std::numeric_limits<float>::max() };
		glm::vec3 max{ std::numeric_limits<float>::lowest() };
		[[nodiscard]] bool valid() const { return min.x <= max.x && min.y <= max.y && min.z <= max.z; }
		void expand(const glm::vec3& p) { min = glm::min(min, p); max = glm::max(max, p); }
	};

	inline bool screenToRay(float mouseX, float mouseY, float imageW, float imageH,
		const glm::mat4& view, const glm::mat4& proj, const glm::vec3& cameraPos, Ray& out)
	{
		if (imageW < 1.0f || imageH < 1.0f) return false;
		const float ndcX = (mouseX / imageW) * 2.0f - 1.0f;
		const float ndcY = 1.0f - (mouseY / imageH) * 2.0f;

		const glm::mat4 invVP = glm::inverse(proj * view);
		glm::vec4 world = invVP * glm::vec4(ndcX, ndcY, 0.5f, 1.0f);
		if (std::fabs(world.w) < 1e-8f) return false;
		world /= world.w;

		const glm::vec3 d = glm::vec3(world) - cameraPos;
		const float len = glm::length(d);
		if (!(len > 1e-8f) || !std::isfinite(len)) return false;
		out.origin = cameraPos;
		out.dir = d / len;
		return true;
	}

	inline bool worldToScreen(const glm::vec3& p, const glm::mat4& viewProj,
		const glm::vec2& imagePos, const glm::vec2& imageSize, glm::vec2& out)
	{
		const glm::vec4 clip = viewProj * glm::vec4(p, 1.0f);
		if (clip.w <= 1.0f) return false;
		const glm::vec2 ndc = glm::vec2(clip.x, clip.y) / clip.w;
		out.x = imagePos.x + (ndc.x * 0.5f + 0.5f) * imageSize.x;
		out.y = imagePos.y + (1.0f - (ndc.y * 0.5f + 0.5f)) * imageSize.y;
		return true;
	}


	inline bool projectSegment(const glm::vec3& a, const glm::vec3& b, const glm::mat4& viewProj,
		const glm::vec2& imagePos, const glm::vec2& imageSize, glm::vec2& outA, glm::vec2& outB)
	{
		constexpr float kNearW = 0.1f;

		glm::vec4 ca = viewProj * glm::vec4(a, 1.0f);
		glm::vec4 cb = viewProj * glm::vec4(b, 1.0f);
		const bool aIn = ca.w > kNearW, bIn = cb.w > kNearW;
		if (!aIn && !bIn) return false;
		if (!aIn || !bIn)
		{
			const float t = (kNearW - ca.w) / (cb.w - ca.w);
			const glm::vec4 c = ca + (cb - ca) * t;
			if (!aIn) ca = c; else cb = c;
		}
		auto toScreen = [&](const glm::vec4& c)
			{
				const glm::vec2 ndc = glm::vec2(c.x, c.y) / c.w;
				return glm::vec2(imagePos.x + (ndc.x * 0.5f + 0.5f) * imageSize.x,
					imagePos.y + (1.0f -(ndc.y * 0.5f + 0.5f)) * imageSize.y);
			};
		outA = toScreen(ca);
		outB = toScreen(cb);
		return true;
	}

	inline bool rayAABB(const Ray& r, const glm::vec3& mn, const glm::vec3& mx, float& tNear)
	{
		float t0 = 0.0f, t1 = std::numeric_limits<float>::max();
		for (int i = 0; i < 3; ++i)
		{
			if (std::fabs(r.dir[i]) < 1e-12f)
			{
				if (r.origin[i] < mn[i] || r.origin[i] > mx[i]) return false;
				continue;
			}
			const float inv = 1.0f / r.dir[i];
			float ta = (mn[i] - r.origin[i]) * inv;
			float tb = (mx[i] - r.origin[i]) * inv;
			if (ta > tb)std::swap(ta, tb);
			t0 = (std::max)(t0, ta);
			t1 = (std::min)(t1, tb);
			if (t0 > t1) return false;
		}

		tNear = t0;
		return true;
	}

	inline bool rayTriangle(const Ray& r, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float& t)
	{
		const glm::vec3 e1 = b - a, e2 = c - a;
		const glm::vec3 p = glm::cross(r.dir, e2);
		const float det = glm::dot(e1, p);

		// 真横から見た面などのレイと平行なオブジェクトは選択対象外
		if (std::fabs(det) <= 1e-6f * glm::length(e1) * glm::length(p)) return false;
		const float invDet = 1.0f / det;
		const glm::vec3 s = r.origin - a;
		const float u = glm::dot(s, p) * invDet;
		if (u < 0.0f || u > 1.0f) return false;
		const glm::vec3 q = glm::cross(s, e1);
		const float v = glm::dot(r.dir, q) * invDet;
		if (v < 0.0f || u + v > 1.0f) return false;
		const float tt = glm::dot(e2, q) * invDet;
		if (tt <= 1e-6f) return false;
		t = tt;
		return true;
	}

	inline Ray toLocal(const Ray& r, const glm::mat4& invWorld)
	{
		return { glm::vec3(invWorld * glm::vec4(r.origin,1.0f)),
			glm::vec3(invWorld * glm::vec4(r.dir,0.0f)) };
	}

	inline void boundsCorners(const Bounds& b, const glm::mat4& world, glm::vec3(&out)[8])
	{
		for (int i = 0; i < 8; ++i)
		{
			const glm::vec3 local((i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z);
			out[i] = glm::vec3(world * glm::vec4(local, 1.0f));
		}
	}

	inline bool pointRayDistance(const Ray& r, const glm::vec3& p, float& distance, float& t)
	{
		const glm::vec3 w = p - r.origin;
		t = glm::dot(w, r.dir);
		if (t <= 0.0f) return false;
		distance = glm::length(glm::cross(r.dir, w));
		return true;
	}
}
