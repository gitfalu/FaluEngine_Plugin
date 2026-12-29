#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include "PhysicsLayer.h"
#include "FaluEngine/Entity.h"
#include <memory>
#include <unordered_map>
#include <vector>
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine {

	class Scene;
	struct RigidbodyComponent;

	struct QueryOptions
	{
		uint32_t layerMask = 0xFFFFFFFFu; // レイヤーマスク
		bool includeTriggers = false; // トリガーを結果に含めるか 
		entt::entity ignore = entt::null; // ヒット除外エンティティ
	};

	struct FALU_SCENE_API RaycastHit
	{
		bool hit = false;
		entt::entity entity = entt::null;
		glm::vec3 point{};
		glm::vec3 normal{};
		float distance = 0.0f;
	};

	/// @brief シェイプキャストの結果
	using ShapeCastHit = RaycastHit;

	class FALU_SCENE_API PhysicsSystem
	{
	public:
		static PhysicsSystem& get();

		PhysicsSystem(const PhysicsSystem&) = delete;
		PhysicsSystem& operator=(const PhysicsSystem&) = delete;

		bool init(
			uint32_t maxBodies = 1024,
			uint32_t maxBodyPairs = 1024,
			uint32_t maxContactConstraints = 1024);

		void shutdown();

		void registerScene(Scene& scene);

		void unregisterScene(Scene& scene);

		void unregisterEntity(Entity& entity);

		/// @brief Rigidbodyが削除されたときにBodyを開放する
		/// @param registry 
		/// @param entity 
		static void onRigidbodyDestroyed(entt::registry& registry, entt::entity entity);

		/// @brief 未登録の物理オブジェクトを登録、設定が変わったBodyを作り直す
		/// @param scene 
		void registerPendingBodies(Scene& scene);

		/// @brief KinematicボディをワールドTransformへ追従させる
		/// @param scene 
		/// @param deltaTime 
		void syncKinematicBodies(Scene& scene, float deltaTime);

		void step(float deltaTime, int subSteps = 1);
		/// @brief Dynamicボディの結果をTransform
		/// @param scene へ書き戻す
		void syncTransforms(Scene& scene);
		/// @brief NativeScriptに接触イベントを飛ばす
		void dispatchContactEvents();
		/// @brief 登録済みBodyが一つでもあるか
		/// @return 
		[[nodiscard]] bool hasBodies() const noexcept { return !m_bodyOwners.empty(); }

		[[nodiscard]] JPH::PhysicsSystem* getWorld() noexcept { return m_physicsSystem.get(); }
		[[nodiscard]] JPH::BodyInterface& getBodyInterface() noexcept {
			return m_physicsSystem->GetBodyInterface();
		}

		//=== クエリ ======-
		/// @brief 
		/// @param origin 
		/// @param direction 
		/// @param maxDistance 
		/// @param options 
		/// @return 
		[[nodiscard]] RaycastHit raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
			const QueryOptions& options = {});
		/// @brief 
		/// @param center 
		/// @param radius 
		/// @param options 
		/// @return 
		[[nodiscard]] std::vector<entt::entity> overlapSphere(const glm::vec3& center, float radius,
			const QueryOptions& options = {});

		[[nodiscard]] std::vector<entt::entity> overlapBox(const glm::vec3& center, const glm::vec3& halfExtents,
			const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f), const QueryOptions& options = {});

		[[nodiscard]] ShapeCastHit sphereCast(const glm::vec3& origin, float radius, const glm::vec3& direction,
			float maxDistance, const QueryOptions& options = {});

		[[nodiscard]] ShapeCastHit boxCast(const glm::vec3& center, const glm::vec3& halfExtents,
			const glm::quat& rotation, const glm::vec3& direction, float maxDistance,
			const QueryOptions& options = {});

	private:
		PhysicsSystem();
		~PhysicsSystem();

		class ContactListenerImpl;

		struct BodyOwner
		{
			Scene* scene = nullptr;
			entt::entity entity = entt::null;
		};

		struct ContactPair
		{
			uint32_t idA = 0;
			uint32_t idB = 0;
			BodyOwner a;
			BodyOwner b;
			int subShapePairs = 0;
			bool trigger = false;
		};

		enum class ContactPhase { Enter, Stay, Exit };

		struct ContactData
		{
			glm::vec3 point{ 0.0f };
			glm::vec3 normalAToB{ 0.0f };
			float depth = 0.0f;
		};

		/// @brief 未登録のBodyを生成し、追加した数を返す
		/// @param scene 
		/// @param retryFailed 
		/// @return 
		int addBodies(Scene& scene, bool retryFailed);
		void removeBodyBookkeeping(uint32_t bodyKey);
		/// @brief Bodyを削除する
		/// @param rb 
		void destroyBody(RigidbodyComponent& rb);
		void fireContact(ContactPhase phase, const ContactPair& pair, const ContactData& data);
		static void invokeNative(ContactPhase phase, const BodyOwner& self, const BodyOwner& other,
			bool trigger, const glm::vec3& point, const glm::vec3& normalSelfToOther, float depth);

		[[nodiscard]] std::vector<entt::entity> overlapShape(const JPH::Shape* shape, const glm::vec3& position,
			const glm::quat& rotation, const QueryOptions& options);
		[[nodiscard]] ShapeCastHit castShape(const JPH::Shape* shape, const glm::vec3& position,
			const glm::quat& rotation, const glm::vec3& direction, float maxDistance, const QueryOptions& options);

	private:
		bool m_initialized = false;

		std::unique_ptr<JPH::TempAllocatorImpl> m_tempAllocator;
		std::unique_ptr<JPH::JobSystemThreadPool> m_jobSystem;
		std::unique_ptr<JPH::PhysicsSystem> m_physicsSystem;
		std::unique_ptr<ContactListenerImpl> m_contactListener;

		BPlayerInterfaceImpl m_bpLayerInterface;
		ObjectVsBroadPhaseLayerFilterImpl m_objVsBpFilter;
		ObjectLayerPairFilterImpl m_objLayerFiler;

		// BodyID
		std::unordered_map<uint32_t, BodyOwner> m_bodyOwners;
		std::unordered_map<uint64_t, ContactPair> m_activePairs;
	};
}
