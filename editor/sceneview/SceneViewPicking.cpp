#include "SceneViewPicking.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Component.h"
#include "asset/loaders/MeshLoader.h"
#include <glm/gtc/matrix_inverse.hpp>

namespace Editor
{
	using namespace SceneViewMath;

	namespace
	{
		struct MeshPosition
		{
			const FaluEngine::Vertex* v = nullptr;
			const FaluEngine::SkinnedVertex* sv = nullptr;
			size_t count = 0;
			[[nodiscard]] glm::vec3 at(size_t i) const { return v ? v[i].position : sv[i].position; }
		};

		MeshPosition positionOf(const FaluEngine::MeshAsset& m)
		{
			MeshPosition p;
			if (!m.vertices.empty()) { p.v = m.vertices.data(); p.count = m.vertices.size(); }
			else if (!m.skinnedVertices.empty()) { p.sv = m.skinnedVertices.data(); p.count = m.skinnedVertices.size(); }
			return p;
		}

		/// @brief 見えないオブジェクトのクリック判定範囲
		/// @param t 
		/// @return 
		float iconPickRadius(float t) { return (std::max)(0.3f, t * 0.03f); }
	}


	Bounds meshLocalBounds(const FaluEngine::MeshAsset& mesh)
	{
		Bounds b;
		const MeshPosition p = positionOf(mesh);
		for (size_t i = 0; i < p.count; ++i) b.expand(p.at(i));
		return b;
	}

	PickHit pickEntity(FaluEngine::Scene& scene, const SceneViewMath::Ray& ray)
	{
		using namespace FaluEngine;
		PickHit best;
		auto& reg = scene.registry();

		// メッシュをローカル空間のAABBで絞ってから三角形で判定
		auto meshes = reg.view<TransformComponent, MeshComponent>();
		for (auto e : meshes)
		{
			const auto& mc = meshes.get<MeshComponent>(e);
			if (!mc.visible || !mc.cachedMesh) continue;
			const MeshAsset& mesh = *mc.cachedMesh;
			const MeshPosition pos = positionOf(mesh);
			if (pos.count == 0 || mesh.indices.size() < 3) continue;

			const glm::mat4& world = meshes.get<TransformComponent>(e).worldMatrix;
			const Ray local = toLocal(ray, glm::inverse(world));

			const Bounds b = meshLocalBounds(mesh);
			float tBox;
			if (!b.valid() || !rayAABB(local, b.min, b.max, tBox) || tBox > best.distance) continue;

			float tMesh = best.distance;
			bool hit = false;
			const auto& idx = mesh.indices;
			for (size_t i = 0; i + 2 < idx.size(); i += 3)
			{
				if (idx[i] >= pos.count || idx[i + 1] >= pos.count || idx[i + 2] >= pos.count) continue;
				float t;
				if (rayTriangle(local, pos.at(idx[i]), pos.at(idx[i + 1]), pos.at(idx[i + 2]), t) && t < tMesh)
				{
					tMesh = t;
					hit = true;
				}
			}
			if (hit) { best.entity = e; best.distance = tMesh; }
		}

		// 見えないオブジェクトはアイコンの近くを調べて選択対象にする
		auto testIcon = [&](entt::entity e)
			{
				if (!reg.all_of<TransformComponent>(e)) return;
				const glm::vec3 p = glm::vec3(reg.get<TransformComponent>(e).worldMatrix[3]);
				float dist, t;
				if (!pointRayDistance(ray, p, dist, t)) return;
				if (dist < iconPickRadius(t) && t < best.distance) { best.entity = e; best.distance = t; }
			};
		for (auto e : reg.view<LightComponent>()) testIcon(e);
		for (auto e : reg.view<CameraComponent>()) testIcon(e);
		for (auto e : reg.view<AudioSourceComponent>()) testIcon(e);

		return best;
	}

}
