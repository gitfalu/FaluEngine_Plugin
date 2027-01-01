/*****************************************************************//**
 * \file   RenderQueue.h
 * \brief  描画順を制御する
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <glm/glm.hpp>
#include "core/Memory/FrameAllocator.h"
#include "asset/loaders/MeshLoader.h"
#include "asset/loaders/MaterialLoader.h"

namespace FaluEngine
{
	enum class RenderPassType : uint8_t
	{
		Opaque = 0, // 不透明
		AlphaTest, // カットアウト
		Transparent, // 半透明
		UI, // 予約
		Count, // 
	};

	struct RenderItem
	{
		MeshAsset* mesh = nullptr;
		MaterialAsset* material = nullptr; // 使用するマテリアル。デフォルトでも設定されるためnullptrも可
		const glm::mat4* world = nullptr; // ワールドマトリクス
		const glm::mat4* bones = nullptr; // スキンメッシュ時のボーンの行列
		uint32_t boneCount = 0; // スキンメッシュ時のボーンの数
		uint32_t entity = 0; // エンティティをintで保存
		uint32_t userData = 0; // パス固有の付加情報
		uint32_t subMesh = 0;
		float distSq = 0.0f; // カメラからの距離の２乗
		RenderPassType pass = RenderPassType::Opaque;
		bool skinned = false;
	};

	class RenderQueue
	{
	public:
		enum class SortMode
		{
			Main, // パス順
			DepthOnly, // 影/FocusMap用
		};

		RenderQueue(FrameAllocator& alloc, std::size_t capacity)
			: m_items(capacity ? alloc.allocateArray<RenderItem>(capacity) : nullptr)
			, m_capacity(capacity) {}

		bool push(const RenderItem& item) noexcept
		{
			if (m_count >= m_capacity) return false;
			m_items[m_count++] = item;
			return true;
		}

		void sort(SortMode mode)
		{
			if (m_count < 2) return;
			if (mode == SortMode::DepthOnly)
				std::sort(m_items, m_items + m_count, lessDepthOnly);
			else
				std::sort(m_items, m_items + m_count, lessMain);
		}

		[[nodiscard]] static std::size_t batchLength(const RenderItem* first, const RenderItem* last, SortMode mode) noexcept
		{
			if (first->skinned) return 1;
			if (mode == SortMode::Main && first->pass == RenderPassType::Transparent) return 1;
			const RenderItem* p = first + 1;
			for (; p < last; ++p)
			{
				if (p->skinned || p->mesh != first->mesh) break;
				if (mode == SortMode::Main && 
					(p->material != first->material || p->pass != first->pass || p->subMesh != first->subMesh)) break;
			}
			return static_cast<std::size_t>(p - first);
		}

		[[nodiscard]] const RenderItem* begin() const noexcept { return m_items; }
		[[nodiscard]] const RenderItem* end() const noexcept { return m_items + m_count; }
		[[nodiscard]] std::size_t size() const noexcept { return m_count; }
		[[nodiscard]] bool empty() const noexcept { return m_count == 0; }

	private:
		static const void* shaderOf(const RenderItem& i) noexcept
		{
			return i.material ? static_cast<const void*>(i.material->cachedShader.get()) : nullptr;
		}

		static bool lessDepthOnly(const RenderItem& a, const RenderItem& b) noexcept
		{
			if (a.skinned != b.skinned) return !a.skinned;
			if (a.mesh != b.mesh) return std::less<const MeshAsset*>()(a.mesh, b.mesh);
			return a.entity < b.entity;
		}

		static bool lessMain(const RenderItem& a, const RenderItem& b) noexcept
		{
			if (a.pass != b.pass) return a.pass < b.pass;
			if (a.pass == RenderPassType::Transparent)
			{
				if (a.distSq != b.distSq) return a.distSq > b.distSq; // 奥から手前
				if(a.entity != b.entity) return a.entity < b.entity;
				return a.subMesh < b.subMesh;
			}

			if (a.skinned != b.skinned) return !a.skinned;
			const void* sa = shaderOf(a); const void* sb = shaderOf(b);
			if (sa != sb) return std::less<const void*>()(sa, sb);
			if(a.material != b.material) return std::less<const MaterialAsset*>()(a.material, b.material);
			if (a.mesh != b.mesh) return std::less<const MeshAsset*>()(a.mesh, b.mesh);
			if (a.subMesh != b.subMesh) return a.subMesh < b.subMesh;
			if (a.distSq != b.distSq) return a.distSq < b.distSq;
			return a.entity < b.entity;
		}

		RenderItem* m_items;
		std::size_t m_capacity;
		std::size_t m_count = 0;


	};
}
