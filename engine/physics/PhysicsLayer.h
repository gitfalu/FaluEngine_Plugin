#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <FaluEngine/EngineExport.h>
#include <cstdint>

namespace FaluEngine
{
	/// @brief ユーザーが使えるレイヤーの個数
	inline constexpr uint32_t kMaxUserLayers = 32;

	/// @brief オブジェクトレイヤー(衝突判定のグループ分け)
	namespace Layers {
		static constexpr JPH::ObjectLayer NUM_LAYER = kMaxUserLayers * 2;

		constexpr JPH::ObjectLayer make(uint32_t userLayer, bool moving) noexcept
		{
			return static_cast<JPH::ObjectLayer>(((userLayer & (kMaxUserLayers - 1)) << 1) | (moving ? 1u : 0u));
		}
		constexpr uint32_t userOf(JPH::ObjectLayer l) noexcept { return static_cast<uint32_t>(l) >> 1; }
		constexpr bool isMoving(JPH::ObjectLayer l) noexcept { return (l & 1u) != 0; }
	}


	namespace BroadPhaseLayers {
		static constexpr JPH::BroadPhaseLayer NON_MOVING(0);
		static constexpr JPH::BroadPhaseLayer MOVING(1);
		static constexpr JPH::uint NUM_LAYERS = 2;
	}

	class FALU_SCENE_API CollisionMatrix
	{
	public:
		static CollisionMatrix& get();

		[[nodiscard]] bool canCollide(uint32_t a, uint32_t b) const noexcept
		{
			return ((m_masks[a & (kMaxUserLayers - 1)] >> (b & (kMaxUserLayers - 1))) & 1u) != 0;
		}

		void setCollision(uint32_t a, uint32_t b, bool collide) noexcept
		{
			a &= (kMaxUserLayers - 1);
			b &= (kMaxUserLayers - 1);
			if (collide) { m_masks[a] |= (1u << b); m_masks[b] |= (1u << a); }
			else { m_masks[a] &= ~(1u << b); m_masks[b] &= ~(1u << a); }
		}

		[[nodiscard]] uint32_t getMask(uint32_t layer) const noexcept { return m_masks[layer & (kMaxUserLayers - 1)]; }

		void reset() noexcept { for (auto& m : m_masks) m = 0xFFFFFFFFu; }

	private:
		CollisionMatrix() { reset(); }
		uint32_t m_masks[kMaxUserLayers];
	};

	class FALU_SCENE_API ObjectLayerPairFilterImpl : public JPH::ObjectLayerPairFilter
	{
	public:
		bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override
		{
			if (!Layers::isMoving(a) && !Layers::isMoving(b)) return false;
			return CollisionMatrix::get().canCollide(Layers::userOf(a), Layers::userOf(b));
		}
	};

	class FALU_SCENE_API BPlayerInterfaceImpl : public JPH::BroadPhaseLayerInterface
	{
	public:
		JPH::uint GetNumBroadPhaseLayers() const override
		{
			return BroadPhaseLayers::NUM_LAYERS;
		}

		JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override
		{
			return Layers::isMoving(layer) ? BroadPhaseLayers::MOVING : BroadPhaseLayers::NON_MOVING;
		}

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
		const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override
		{
			switch ((JPH::BroadPhaseLayer::Type)layer) 
			{
			case (JPH::BroadPhaseLayer::Type)BroadPhaseLayers::NON_MOVING:
				return "NON_MOVING";
			case (JPH::BroadPhaseLayer::Type)BroadPhaseLayers::MOVING:
				return "MOVING";
			default:
				return "INVALID";
			}
		}
#endif
	};

	class FALU_SCENE_API ObjectVsBroadPhaseLayerFilterImpl : public JPH::ObjectVsBroadPhaseLayerFilter
	{
	public:
		bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer bpLayer) const override
		{
			return Layers::isMoving(layer) ? true : (bpLayer == BroadPhaseLayers::MOVING);
		}
	};
}
