#include "SceneViewOverlay.h"
#include "SceneViewMath.h"
#include "SceneViewPicking.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Component.h"
#include "asset/loaders/MeshLoader.h"
#include "physics/ColliderGeometry.h"
#include "FaluEngine/CameraPose.h"
#include "physics/RigidbodyComponent.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace Editor::SceneViewOverlay
{
	using namespace SceneViewMath;

	namespace
	{
		constexpr ImU32 kSelectionColor = IM_COL32(255, 170, 40, 255);
		constexpr ImU32 kRangeColor = IM_COL32(255, 220, 90, 170);
		constexpr ImU32 kCameraColor = IM_COL32(230, 230, 230, 200);

		ImU32 withAlpha(int r, int g, int b, float a)
		{
			return IM_COL32(r, g, b, static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f));
		}

		void line(const Context& c, const glm::vec3& a, const glm::vec3& b, ImU32 col, float thickness = 1.0f)
		{
			glm::vec2 sa, sb;
			if (projectSegment(a, b, c.viewProj, c.imagePos, c.imageSize, sa, sb))
				c.drawList->AddLine({ sa.x,sa.y }, { sb.x,sb.y }, col, thickness);
		}

		void circle(const Context& c, const glm::vec3& center, const glm::vec3& u, const glm::vec3& v,
			float radius, ImU32 col, float thickness = 1.0f, int segments = 48)
		{
			glm::vec3 prev = center + u * radius;
			for (int i = 1; i <= segments; ++i)
			{
				const float t = glm::two_pi<float>() * static_cast<float>(i) / static_cast<float>(segments);
				const glm::vec3 p = center + (u * std::cos(t) + v * std::sin(t)) * radius;
				line(c, prev, p, col, thickness);
				prev = p;
			}
		}

		glm::vec3 axisOf(const glm::mat4& w, int i)
		{
			const glm::vec3 a(w[i]);
			const float len = glm::length(a);
			return len > 1e-8f ? a / len : glm::vec3(i == 0, i == 1, i == 2);
		}

		bool project(const Context& c, const glm::vec3& p, ImVec2& out)
		{
			glm::vec2 s;
			if (!worldToScreen(p, c.viewProj, c.imagePos, c.imageSize, s)) return false;
			out = { s.x,s.y };
			return true;
		}

		//====== アイコン描画 ========

		void drawLightIcon(const Context& c, const glm::vec3& pos, const FaluEngine::LightComponent& lc, bool selected)
		{
			ImVec2 s;
			if (!project(c, pos, s)) return;
			const ImU32 fill = IM_COL32(static_cast<int>(lc.color.r * 255), static_cast<int>(lc.color.g * 255),
				static_cast<int>(lc.color.b * 255), 230);
			c.drawList->AddCircleFilled(s, 6.0f, fill, 16);
			c.drawList->AddCircle(s, 7.0f, IM_COL32(20, 20, 20, 230), 16, 1.5f);

			// 8光線
			for (int i = 0; i < 8; ++i)
			{
				const float a = glm::two_pi<float>() * static_cast<float>(i) / 8.0f;
				const ImVec2 d(std::cos(a), std::sin(a));
				c.drawList->AddLine({ s.x + d.x * 9.0f,s.y + d.y * 9.0f }, { s.x + d.x * 13.0f,s.y + d.y * 13.0f }, fill, 1.5f);
			}
			if (selected) c.drawList->AddCircle(s, 16.0f, kSelectionColor, 24, 2.0f);
		}

		void drawCameraIcon(const Context& c, const glm::vec3& pos, bool selected)
		{
			ImVec2 s;
			if (!project(c, pos, s))return;
			const ImVec2 mn(s.x - 8.0f, s.y - 5.0f), mx(s.x + 8.0f, s.y + 5.0f);
			c.drawList->AddRectFilled(mn, mx, IM_COL32(90, 90, 90, 230), 2.0f);
			c.drawList->AddRect(mn, mx, kCameraColor, 2.0f, 0, 1.5f);
			c.drawList->AddTriangleFilled(
				{ mx.x,s.y }, { mx.x + 7.0f,s.y - 5.0f }, { mx.x + 7.0f,s.y + 5.0f }, kCameraColor);
			if (selected)c.drawList->AddCircle(s, 16.0f, kSelectionColor, 24, 2.0f);
		}

		void drawAudioIcon(const Context& c, const glm::vec3& pos, bool selected)
		{
			ImVec2 s;
			if (!project(c, pos, s))return;
			const ImU32 col = IM_COL32(90, 200, 130, 230);
			c.drawList->AddQuadFilled(
				{ s.x,s.y - 7.0f }, { s.x + 7.0f,s.y }, { s.x,s.y + 7.0f }, { s.x - 7.0f,s.y }, col);
			c.drawList->AddQuad(
				{ s.x,s.y - 8.0f }, { s.x + 8.0f,s.y }, { s.x,s.y + 8.0f }, { s.x - 8.0f,s.y }, IM_COL32(20, 20, 20, 230), 1.5f);
			if (selected) c.drawList->AddCircle(s, 16.0f, kSelectionColor, 24, 2.0f);
		}

		//==== 範囲描画 =======
		void drawLightRange(const Context& c, const glm::mat4& w, const FaluEngine::LightComponent& lc)
		{
			const glm::vec3 pos(w[3]);
			const glm::vec3 right = axisOf(w, 0), up = axisOf(w, 1), fwd = axisOf(w, 2);

			switch (lc.type)
			{
			case FaluEngine::LightType::Point:
				circle(c, pos, right, up, lc.range, kRangeColor, 1.5f);
				circle(c, pos, right, fwd, lc.range, kRangeColor, 1.5f);
				circle(c, pos, up, fwd, lc.range, kRangeColor, 1.5f);
				break;

			case FaluEngine::LightType::Spot:
			{
				auto cone = [&](float halfAngleDeg, ImU32 col, bool edges)
					{
						const float a = glm::radians(std::clamp(halfAngleDeg, 0.1f, 89.0f));
						const float d = lc.range * std::cos(a);
						const float r = lc.range * std::sin(a);
						const glm::vec3 center = pos + fwd * d;
						circle(c, center, right, up, r, col, 1.5f);
						if (edges)
						{
							line(c, pos, center + right * r, col, 1.5f);
							line(c, pos, center - right * r, col, 1.5f);
							line(c, pos, center + up * r, col, 1.5f);
							line(c, pos, center - up * r, col, 1.5f);
						}
					};
				cone(lc.spotOuter, kRangeColor, true);
				cone(lc.spotInner, withAlpha(255,220,90,0.45f), false);
				line(c, pos, pos + fwd * lc.range, withAlpha(255, 220, 90, 0.5f), 1.0f);
				break;
			}
			default: // Directional
			{
				const float len = 3.0f;
				const glm::vec3 tip = pos + fwd * len;
				line(c, pos, tip, kRangeColor, 2.0f);
				const glm::vec3 base = tip - fwd * 0.5f;
				for (const glm::vec3& s : { right,-right,up,-up })
					line(c, tip, base + s * 0.25f, kRangeColor, 2.0f);
				break;
			}
			}
		}

		void drawCameraFrustum(const Context& c,FaluEngine::TransformComponent& t, const FaluEngine::CameraComponent& cc)
		{
			// ゲーム画面と同じ姿勢を使用
			FaluEngine::Camera posed = cc.camera;
			FaluEngine::applyTransformToCamera(posed, t);
			const glm::vec3 pos = posed.getPosition();
			const glm::vec3 right = posed.getRight(), up = posed.getUp(), fwd = posed.getFront();
			const float fovRad = glm::radians((std::max)(cc.camera.getFovDeg(), 1.0f));
			const float aspect = (std::max)(cc.camera.getAspectRatio(), 0.1f);
			const float nearD = (std::max)(cc.camera.getNearClip(), 0.01f);
			const float farD = (std::min)((std::max)(cc.camera.getFarClip(), nearD + 0.1f), 25.0f);

			glm::vec3 nearC[4], farC[4];
			const float sx[4] = { -1.0f,1.0f,1.0f,-1.0f }, sy[4] = { -1.0f,-1.0f,1.0f,1.0f };

			for (int i = 0; i < 4; ++i)
			{
				const float hn = nearD * std::tan(fovRad * 0.5f), hf = farD * std::tan(fovRad * 0.5f);
				nearC[i] = pos + fwd * nearD + right * (sx[i] * hn * aspect) + up * (sy[i] * hn);
				farC[i] = pos + fwd * farD + right * (sx[i] * hf * aspect) + up * (sy[i] * hf);
			}
			for (int i = 0; i < 4; ++i)
			{
				const int j = (i + 1) % 4;
				line(c, nearC[i], nearC[j], kCameraColor, 1.5f);
				line(c, farC[i], farC[j], kCameraColor, 1.5f);
				line(c, nearC[i], farC[i], kCameraColor, 1.5f);
			}
			// 上方向矢印
			const glm::vec3 tip = (farC[2] + farC[3]) * 0.5f + up * (glm::length(farC[3] - farC[2]) * 0.2f);
			line(c, farC[2], tip, kCameraColor, 1.5f);
			line(c, farC[3], tip, kCameraColor, 1.5f);
		}
	}


	void drawGrid(const Context& ctx)
	{
		const float height = (std::max)(std::fabs(ctx.cameraPos.y), 1.0f);
		const float step = std::pow(10.0f, std::floor(std::log10(height)));
		constexpr int kHalfLines = 40;
		const float extent = static_cast<float>(kHalfLines) * step;
		const float cx = std::floor(ctx.cameraPos.x / step) * step;
		const float cz = std::floor(ctx.cameraPos.z / step) * step;

		constexpr int kPieces = 8;
		auto fadedLine = [&](const glm::vec3& a, const glm::vec3& b, int r, int g, int b1, float baseAlpha, float thickness)
			{
				for (int i = 0; i < kPieces; ++i)
				{
					const glm::vec3& p0 = glm::mix(a, b, static_cast<float>(i) / kPieces);
					const glm::vec3& p1 = glm::mix(a, b, static_cast<float>(i + 1) / kPieces);
					const glm::vec3 mid = (p0 + p1) * 0.5f;
					const float dist = std::hypot(mid.x - ctx.cameraPos.x, mid.z - ctx.cameraPos.z);
					const float fade = std::clamp(1.0f - dist / extent, 0.0f, 1.0f);
					if (fade <= 0.01f) continue;
					line(ctx, p0, p1, withAlpha(r, g, b1, baseAlpha * fade * fade), thickness);
				}
			};
		for (int i = -kHalfLines; i <= kHalfLines; ++i)
		{
			const float x = cx + static_cast<float>(i) * step;
			const float z = cz + static_cast<float>(i) * step;
			const bool majorX = std::llround(x / step) % 10 == 0;
			const bool majorZ = std::llround(z / step) % 10 == 0;

			if (std::fabs(x) > 1e-4f) fadedLine({ x,0.0f,cz - extent }, { x,0.0f,cz + extent }, 200, 200, 200, majorX ? 0.38f : 0.17f, 1.0f);
			if (std::fabs(z) > 1e-4f) fadedLine({ cx - extent,0.0f,z }, { cx + extent,0.0f,z }, 200, 200, 200, majorZ ? 0.38f : 0.17f, 1.0f);
		}
		// 原点を通る軸
		fadedLine({ cx - extent,0.0f,0.0f }, { cx + extent,0.0f,0.0f }, 230, 70, 70, 0.9f, 1.5f);
		fadedLine({ 0.0f,0.0f,cz - extent }, { 0.0f,0.0f,cz + extent }, 70, 110, 240, 0.9f, 1.5f);
	}

	void drawSelection(const Context& ctx, entt::entity selected)
	{
		using namespace FaluEngine;
		if (!ctx.scene || selected == entt::null || !ctx.scene->registry().valid(selected)) return;
		auto& reg = ctx.scene->registry();
		if (!reg.all_of<TransformComponent, MeshComponent>(selected)) return;
		const auto& mc = reg.get<MeshComponent>(selected);
		if (!mc.cachedMesh) return;

		const Bounds b = meshLocalBounds(*mc.cachedMesh);
		if (!b.valid()) return;
		glm::vec3 p[8];
		boundsCorners(b, reg.get<TransformComponent>(selected).worldMatrix, p);
		// １２本の辺
		for (int i = 0; i < 8; ++i)
			for (int bit = 0; bit < 3; ++bit)
				if (!(i & (1 << bit))) line(ctx, p[i], p[i | (1 << bit)], kSelectionColor, 2.0f);
	}

	void drawColliders(const Context& ctx, entt::entity selected)
	{
		using namespace FaluEngine;
		if (!ctx.scene) return;
		auto& reg = ctx.scene->registry();

		auto arc = [&](const glm::vec3& center, const glm::vec3& u, const glm::vec3& v, float radius,
			float a0, float a1, ImU32 col, float th)
			{
				constexpr int kSeg = 16;
				glm::vec3 prev = center + (u * std::cos(a0) + v * std::sin(a0)) * radius;
				for (int i = 0; i <= kSeg; ++i)
				{
					const float a = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(kSeg);
					const glm::vec3 p = center + (u * std::cos(a) + v * std::sin(a)) * radius;
					line(ctx, prev, p, col, th);
					prev = p;
				}
			};
		for (auto e : reg.view<TransformComponent, RigidbodyComponent>())
		{
			const auto& rb = reg.get<RigidbodyComponent>(e);
			const glm::mat4& w = reg.get<TransformComponent>(e).worldMatrix;
			const bool sel = (e == selected);
			const float th = sel ? 2.0f : 1.0f;

			ImU32 col;
			if (rb.isTrigger) col = IM_COL32(90, 255, 130, 230);
			else if (rb.bodyType == BodyType::Static) col = IM_COL32(100, 170, 255, 210);
			else if (rb.bodyType == BodyType::Kinematic) col = IM_COL32(245, 225, 90, 230);
			else col = IM_COL32(255, 150, 70, 230);

			const WorldPose pose = decomposeWorld(w);
			const ColliderDimensions dim = resolveColliderDimensions(rb, pose.scale);
			const glm::mat3 rot = glm::mat3_cast(pose.rotation);
			const glm::vec3 right = rot[0], up = rot[1], fwd = rot[2];
			const glm::vec3 centerW = pose.position + rot * dim.center;

			switch (rb.shape)
			{
			case ColliderShape::Box:
			{
				const glm::vec3& he = dim.halfExtents;
				glm::vec3 p[8];
				for (int i = 0; i < 8; ++i)
				{
					p[i] = centerW
						+ right * ((i & 1) ? he.x : -he.x)
						+ up * ((i & 2) ? he.y : -he.y)
						+ fwd * ((i & 4) ? he.z : -he.z);
				} 
				for (int i = 0; i < 8; ++i)
				{
					for (int bit = 0; bit < 3; ++bit)
					{
						if (!(i & (1 << bit))) line(ctx, p[i], p[i | (1 << bit)], col, th);
					}
				}
				break;
			}
			case ColliderShape::Sphere:
			{
				const float r = dim.radius;
				circle(ctx, centerW, right, up, r, col, th);
				circle(ctx, centerW, right, fwd, r, col, th);
				circle(ctx, centerW, up, fwd, r, col, th);
				break;
			}
			case ColliderShape::Capsule:
			{
				const float r = dim.radius;
				const float halfH = dim.halfHeight;
				const glm::vec3 top = centerW + up * halfH, bottom = centerW - up * halfH;
				circle(ctx, top, right, fwd, r, col, th);
				circle(ctx, bottom, right, fwd, r, col, th);

				constexpr float kPi = glm::pi<float>();
				arc(top,	right,	up,		r, 0.0f, kPi, col, th);
				arc(top,	fwd,	up,		r, 0.0f, kPi, col, th);
				arc(bottom, right,	-up,	r, 0.0f, kPi, col, th);
				arc(bottom, fwd,	-up,	r, 0.0f, kPi, col, th);
				for (const glm::vec3& d : { right,-right,fwd,-fwd })
				{
					line(ctx, top + d * r, bottom + d * r, col, th);
				}
				break;
			}
			case ColliderShape::Cylinder:
			{
				const float r = dim.radius;
				const float halfH = dim.halfHeight;
				const glm::vec3 top = centerW + up * halfH, bottom = centerW - up * halfH;
				circle(ctx, top, right, fwd, r, col, th);
				circle(ctx, bottom, right, fwd, r, col, th);
				for (const glm::vec3& d : { right,-right,fwd,-fwd })
					line(ctx, top + d * r, bottom + d * r, col, th);
				break;
			}
			case ColliderShape::ConvexHull:
			case ColliderShape::Mesh:
			{
				if (!reg.all_of<MeshComponent>(e)) break;
				const auto& mc = reg.get<MeshComponent>(e);
				if (!mc.cachedMesh) break;
				const Bounds b = meshLocalBounds(*mc.cachedMesh);
				if (!b.valid()) break;
				glm::vec3 p[8];
				const glm::mat4 bodyMatrix = glm::translate(glm::mat4(1.0f), centerW)
					* glm::mat4(rot) * glm::scale(glm::mat4(1.0f), dim.scale);
				boundsCorners(b, bodyMatrix, p);
				for (int i = 0; i < 8; ++i)
					for (int bit = 0; bit < 3; ++bit)
						if (!(i & (1 << bit))) line(ctx, p[i], p[i | (1 << bit)], col, th);
				break;
			}
			case ColliderShape::HeightField:
				break; // Terrainに任せる
			}
		}
	}

	void drawHelpers(const Context& ctx, entt::entity selected)
	{
		using namespace FaluEngine;
		if (!ctx.scene) return;
		auto& reg = ctx.scene->registry();

		for (auto e : reg.view<TransformComponent, LightComponent>())
		{
			const glm::mat4& w = reg.get<TransformComponent>(e).worldMatrix;
			const auto& lc = reg.get<LightComponent>(e);
			drawLightIcon(ctx, glm::vec3(w[3]), lc, e == selected);
			if (e == selected) drawLightRange(ctx, w, lc);
		}
		for (auto e : reg.view<TransformComponent, CameraComponent>())
		{
			auto& t = reg.get<TransformComponent>(e);
			drawCameraIcon(ctx, glm::vec3(t.worldMatrix[3]), e == selected);
			if (e == selected) drawCameraFrustum(ctx, t, reg.get<CameraComponent>(e));
		}
		for (auto e : reg.view<TransformComponent, AudioSourceComponent>())
			drawAudioIcon(ctx, glm::vec3(reg.get<TransformComponent>(e).worldMatrix[3]), e == selected);
	}

}
