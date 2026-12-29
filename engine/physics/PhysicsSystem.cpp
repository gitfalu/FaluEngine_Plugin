#include "PhysicsSystem.h"
#include "RigidbodyComponent.h"
#include "ColliderGeometry.h"
#include "core/Logger.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/CollisionInfo.h"
#include "asset/AssetManager.h"
#include "asset/loaders/MeshLoader.h"

#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>

#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/TransformedShape.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <mutex>
#include <unordered_map>

namespace FaluEngine
{
	static JPH::Vec3 toJPH(const glm::vec3& v) { return { v.x,v.y,v.z }; }
	static JPH::Quat toJPH(const glm::quat& q) { return { q.x,q.y,q.z,q.w }; }
	static glm::vec3 toGLM(const JPH::Vec3& v) { return { v.GetX(),v.GetY(),v.GetZ()}; }
	static glm::quat toGLM(const JPH::Quat& q) { return { q.GetW(),q.GetX(),q.GetY(),q.GetZ() }; }

	CollisionMatrix& CollisionMatrix::get()
	{
		static CollisionMatrix instance;
		return instance;
	}

	namespace
	{
		glm::mat4 composeWorld(const glm::vec3& pos, const glm::quat& rot, const glm::vec3& scale)
		{
			return glm::translate(glm::mat4(1.0f), pos) * glm::mat4_cast(rot) * glm::scale(glm::mat4(1.0f), scale);
		}

		uint64_t makePairKey(uint32_t a, uint32_t b)
		{
			if (a > b) std::swap(a, b);
			return (static_cast<uint64_t>(a) << 32) | b;
		}

		std::shared_ptr<MeshAsset> getColliderMesh(entt::registry& reg, entt::entity e)
		{
			if (!reg.all_of<MeshComponent>(e)) return nullptr;
			auto& mc = reg.get<MeshComponent>(e);
			if (!mc.cachedMesh && !mc.meshPath.empty())
				mc.cachedMesh = AssetManager::get().load<MeshAsset>(mc.meshPath);
			return mc.cachedMesh;
		}

		template<typename Fn>
		void forEachMeshPosition(const MeshAsset& mesh, Fn&& fn)
		{
			if (!mesh.vertices.empty()) { for (const auto& v : mesh.vertices) fn(v.position); }
			else { for (const auto& v : mesh.skinnedVertices) fn(v.position); }
		}

		JPH::RefConst<JPH::Shape> createColliderShape(entt::registry& reg, entt::entity entity,
			const RigidbodyComponent& rb, const glm::vec3& worldScale)
		{
			const ColliderDimensions dim = resolveColliderDimensions(rb, worldScale);
			const glm::vec3& s = dim.scale;

			JPH::RefConst<JPH::Shape> shape;
			switch (rb.shape)
			{
			case ColliderShape::Box:
			{
				const glm::vec3 he = dim.halfExtents;
				const float minExtent = (std::min)({ he.x,he.y,he.z });
				const float convexRadius = (std::min)(minExtent * 0.1f, 0.05f);
				shape = new JPH::BoxShape(toJPH(he), convexRadius);
				break;
			}
			case ColliderShape::Sphere:
				shape = new JPH::SphereShape(dim.radius);
				break;
			case ColliderShape::Capsule:
			{
				shape = new JPH::CapsuleShape(dim.halfHeight, dim.radius);
				break;
			}
			case ColliderShape::Cylinder:
			{
				const float r = dim.radius;
				const float halfH = dim.halfHeight;
				const float convexRadius = (std::min)(0.05f, 0.5f * (std::min)(r, halfH));
				shape = new JPH::CylinderShape(halfH, r, convexRadius);
				break;
			}
			case ColliderShape::ConvexHull:
			{
				auto mesh = getColliderMesh(reg, entity);
				if (!mesh)
				{
					LOG_WARN("PhysicsSystem: ConvexHull collider needs a MeshComponent with a valid mesh. Skipping entity.");
					return nullptr;
				}
				constexpr size_t kMaxHullPoints = 2048;
				const size_t total = !mesh->vertices.empty() ? mesh->vertices.size() : mesh->skinnedVertices.size();
				const size_t stride = (std::max<size_t>)(1, (total + kMaxHullPoints - 1) / kMaxHullPoints);
				JPH::Array<JPH::Vec3> points;
				size_t i = 0;
				forEachMeshPosition(*mesh, [&](const glm::vec3& p) {
					if ((i++ % stride) == 0) points.push_back(toJPH(p * s));
					});
				if (points.size() < 4)
				{
					LOG_WARN("PhysicsSystem: ConvexHull collider needs at least 4 vertices.Skipping entity.");
					return nullptr;
				}
				JPH::ConvexHullShapeSettings hull(points);
				JPH::Shape::ShapeResult result = hull.Create();
				if (!result.IsValid())
				{
					LOG_WARN("PhysicsSystem: failed to create ConvexHullShape ({})",
						result.GetError().c_str());
					return nullptr;
				}
				shape = result.Get();
				break;
			}
			case ColliderShape::Mesh:
			{
				auto mesh = getColliderMesh(reg, entity);
				if (!mesh || mesh->indices.size() < 3)
				{
					LOG_WARN("PhysicsSystem: Mesh collider needs a MeshComponent with a valid mesh. Skipping entity.");
					return nullptr;
				}
				JPH::VertexList vertices;
				forEachMeshPosition(*mesh, [&](const glm::vec3& p) {
					const glm::vec3 q = p * s;
					vertices.push_back(JPH::Float3(q.x, q.y, q.z));
					});
				JPH::IndexedTriangleList triangles;
				triangles.reserve(mesh->indices.size() / 3);
				for (size_t i = 0; i + 2 < mesh->indices.size(); i += 3)
					triangles.push_back(JPH::IndexedTriangle(
						mesh->indices[i], mesh->indices[i + 1], mesh->indices[i + 2], 0));

				JPH::MeshShapeSettings meshSettings(vertices, triangles);
				JPH::Shape::ShapeResult result = meshSettings.Create();
				if (!result.IsValid())
				{
					LOG_WARN("PhysicsSystem: failed to create MeshShape ({})",
						result.GetError().c_str());
					return nullptr;
				}
				shape = result.Get();
				break;
			}
			case ColliderShape::HeightField:
			{
				if (!rb.heightFieldData || rb.heightFieldSamples < 2)
				{
					LOG_WARN("PhysicsSystem: HeightFiled collider is missing sample data. Skipping entity");
					return nullptr;
				}

				JPH::HeightFieldShapeSettings hfSettings(
					rb.heightFieldData,
					toJPH(rb.heightFieldOffset),
					toJPH(rb.heightFieldScale),
					rb.heightFieldSamples
				);

				JPH::Shape::ShapeResult result = hfSettings.Create();
				if (!result.IsValid())
				{
					LOG_WARN("PhysicsSystem: failed to create HeightFieldShape ({})",
						result.GetError().c_str());
					return nullptr;
				}
				return result.Get();
			}
			}

			if (!shape) return nullptr;
			// コライダーの中心オフセット
			if (glm::dot(rb.center, rb.center) > 1e-10f)
				shape = new JPH::RotatedTranslatedShape(toJPH(dim.center),
					JPH::Quat::sIdentity(), shape);

			return shape;
		}

		/// @brief レイヤーマスクよるオブジェクトの絞り込み
		class MaskObjectLayerFilter final : public JPH::ObjectLayerFilter
		{
		public:
			explicit MaskObjectLayerFilter(uint32_t mask) : m_mask(mask) {}
			bool ShouldCollide(JPH::ObjectLayer layer) const override
			{
				return ((m_mask >> Layers::userOf(layer)) & 1u) != 0;
			}

		private:
			uint32_t m_mask;
		};

		/// @brief トリガー除外/指定ボディ除外
		class QueryBodyFilter final : public JPH::BodyFilter
		{
		public:
			QueryBodyFilter(bool includeTriggers,uint32_t ignoreKey) 
				: m_includeTriggers(includeTriggers),m_ignoreKey(ignoreKey){}
			bool ShouldCollide(const JPH::BodyID& id) const override
			{
				return m_ignoreKey == 0xFFFFFFFFu || id.GetIndexAndSequenceNumber() != m_ignoreKey;
			}
			bool ShouldCollideLocked(const JPH::Body& body) const override
			{
				return	m_includeTriggers || !body.IsSensor();
			}

		private:
			bool m_includeTriggers;
			uint32_t m_ignoreKey;
		};
	}

	//========= 接触イベント =============
	namespace
	{
		struct RawContact
		{
			enum class Type : uint8_t { Added, Persisted, Removed } type = Type::Added;
			JPH::BodyID a;
			JPH::BodyID b;
			glm::vec3 point{ 0.0f };
			glm::vec3 normalAToB{ 0.0f };
			float depth = 0.0f;
			bool sensor = false;
		};
	}

	class PhysicsSystem::ContactListenerImpl final : public JPH::ContactListener
	{
	public:
		void OnContactAdded(const JPH::Body& b1, const JPH::Body& b2,
			const JPH::ContactManifold& manifold, JPH::ContactSettings&) override
		{
			push(RawContact::Type::Added, b1, b2, manifold);
		}

		void OnContactPersisted(const JPH::Body& b1, const JPH::Body& b2,
			const JPH::ContactManifold& manifold, JPH::ContactSettings&) override
		{
			push(RawContact::Type::Persisted, b1, b2, manifold);
		}

		void OnContactRemoved(const JPH::SubShapeIDPair& pair) override
		{
			RawContact ev;
			ev.type = RawContact::Type::Removed;
			ev.a = pair.GetBody1ID();
			ev.b = pair.GetBody2ID();
			std::lock_guard<std::mutex> lock(m_mutex);
			m_events.push_back(ev);
		}

		void drain(std::vector<RawContact>& out)
		{
			std::lock_guard<std::mutex> locK(m_mutex);
			out.swap(m_events);
			m_events.clear();
		}

		void clear()
		{
			std::lock_guard<std::mutex> locK(m_mutex);
			m_events.clear();
		}
	private:
		void push(RawContact::Type type, const JPH::Body& b1, const JPH::Body& b2,
			const JPH::ContactManifold& manifold)
		{
			RawContact ev;
			ev.type = type;
			ev.a = b1.GetID();
			ev.b = b2.GetID();
			ev.sensor = b1.IsSensor() || b2.IsSensor();
			ev.normalAToB = toGLM(manifold.mWorldSpaceNormal);
			ev.depth = manifold.mPenetrationDepth;
			if (!manifold.mRelativeContactPointsOn1.empty())
				ev.point = toGLM(JPH::Vec3(manifold.GetWorldSpaceContactPointOn1(0)));
			std::lock_guard<std::mutex> lock(m_mutex);
			m_events.push_back(ev);
		}

		std::mutex m_mutex;
		std::vector<RawContact> m_events;
	};

	PhysicsSystem::PhysicsSystem() = default;
	PhysicsSystem::~PhysicsSystem() { shutdown(); }

	PhysicsSystem& PhysicsSystem::get()
	{
		static PhysicsSystem instance;
		return instance;
	}

	bool PhysicsSystem::init(uint32_t maxBodies, uint32_t maxBodyPairs, uint32_t maxContactConstraints)
	{
		if (m_initialized) {
			LOG_WARN("PhysicsSystem::init() called tewice,ignoring.");
			return true;
		}

		JPH::RegisterDefaultAllocator();
		JPH::Factory::sInstance = new JPH::Factory();
		JPH::RegisterTypes();

		m_tempAllocator = std::make_unique<JPH::TempAllocatorImpl>(10 * 1024 * 1024);
		m_jobSystem = std::make_unique<JPH::JobSystemThreadPool>(
			JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 2
		);
		m_physicsSystem = std::make_unique<JPH::PhysicsSystem>();
		m_physicsSystem->Init(
			maxBodies, 0, maxBodyPairs, maxContactConstraints,
			m_bpLayerInterface, m_objVsBpFilter, m_objLayerFiler
		);

		m_physicsSystem->SetGravity(JPH::Vec3(0.0f, -9.8f, 0.0f));

		m_contactListener = std::make_unique<ContactListenerImpl>();
		m_physicsSystem->SetContactListener(m_contactListener.get());

		m_initialized = true;
		LOG_INFO("PhysicsSystem (Jolt) initialized");

		return true;
	}

	void PhysicsSystem::shutdown()
	{
		if (!m_initialized) return;

		m_physicsSystem.reset();
		m_contactListener.reset();
		m_jobSystem.reset();
		m_tempAllocator.reset();
		m_bodyOwners.clear();
		m_activePairs.clear();

		JPH::UnregisterTypes();
		delete JPH::Factory::sInstance;
		JPH::Factory::sInstance = nullptr;

		m_initialized = false;
		LOG_INFO("PhysicsSystem shutdown");
	}

	void PhysicsSystem::registerScene(Scene& scene)
	{
		if (!m_initialized) return;

		if (addBodies(scene, true) > 0)
			m_physicsSystem->OptimizeBroadPhase();
	}

	void PhysicsSystem::registerPendingBodies(Scene& scene)
	{
		if (!m_initialized) return;

		addBodies(scene, false);
	}

	int PhysicsSystem::addBodies(Scene& scene,bool retryFailed)
	{
		int added = 0;
		bool worldMatricesFresh = false;

		auto& bodyInterface = m_physicsSystem->GetBodyInterface();
		auto& reg = scene.registry();
		auto view = reg.view<RigidbodyComponent, TransformComponent>();

		for (auto entity : view)
		{
			auto& rb = view.get<RigidbodyComponent>(entity);
			auto& transform = view.get<TransformComponent>(entity);

			const bool changed = rb.settings() != rb.appliedSettings;
			if (rb.registered && (retryFailed || !changed)) continue;

			if(!retryFailed && ((rb.registerFailed && !changed) ||
				(rb.shape == ColliderShape::HeightField && !rb.heightFieldData))) continue;

			bool keepVelocity = false;
			JPH::Vec3 linearVelocity = JPH::Vec3::sZero();
			JPH::Vec3 angularVelocity = JPH::Vec3::sZero();
			if (rb.registered)
			{
				if (rb.appliedSettings.bodyTyoe != BodyType::Static)
				{
					bodyInterface.GetLinearAndAngularVelocity(rb.bodyID, linearVelocity, angularVelocity);
					keepVelocity = true;
				}
				destroyBody(rb);
			}

			if (!worldMatricesFresh)
			{
				scene.updateWorldMatrices();
				worldMatricesFresh = true;
			}

			const WorldPose world = decomposeWorld(transform.worldMatrix);

			JPH::RefConst<JPH::Shape> shape = createColliderShape(reg, entity, rb, world.scale);
			if (!shape)
			{
				rb.registerFailed = true;
				rb.appliedSettings = rb.settings();
				continue;
			}
			// 地形は常にstaticの状態
			if (rb.shape == ColliderShape::HeightField)
			{
				rb.bodyType = BodyType::Static;
			}
			else if (rb.shape == ColliderShape::Mesh && rb.bodyType == BodyType::Dynamic)
			{
				LOG_WARN("PhysicsSystem: Mesh collider cannot be Dynamic. Using Static. (use Convexhull for dynamic bodies)");
				rb.bodyType = BodyType::Static;
			}

			const int useLayer = reg.all_of<TagComponent>(entity) ? reg.get<TagComponent>(entity).layer : 0;

			JPH::EMotionType motionType;
			bool moving;
			switch (rb.bodyType)
			{
			case BodyType::Static:
				motionType = JPH::EMotionType::Static;
				moving = false;
				break;
			case BodyType::Kinematic:
				motionType = JPH::EMotionType::Kinematic;
				moving = true;
				break;
			default:
				motionType = JPH::EMotionType::Dynamic;
				moving = true;
				break;
			}

			JPH::BodyCreationSettings settings(
				shape,
				toJPH(world.position),
				toJPH(world.rotation),
				motionType,
				Layers::make(static_cast<uint32_t>(useLayer), moving)
			);

			settings.mRestitution = rb.restitution;
			settings.mFriction = rb.friction;
			if (!rb.useGravity)
				settings.mGravityFactor = 0.0f;
			if (rb.bodyType == BodyType::Dynamic)
			{
				settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
				settings.mMassPropertiesOverride.mMass = (std::max)(rb.mass, 0.001f);
			}
			if (rb.isTrigger)
			{
				settings.mIsSensor = true;
				settings.mCollideKinematicVsNonDynamic = true;
			}
			settings.mUserData =
				static_cast<uint64_t>(
					static_cast<uint32_t>(entity));

			const JPH::BodyID bodyID = bodyInterface.CreateAndAddBody(settings, JPH::EActivation::Activate);
			if (bodyID.IsInvalid())
			{
				LOG_WARN("PhysicsSystem: failed to create body (maxBodies reached?)");
				rb.registerFailed = true;
				rb.appliedSettings = rb.settings();
				continue;
			}
			rb.bodyID = bodyID;
			rb.registered = true;
			rb.registerFailed = false;
			rb.appliedSettings = rb.settings();
			++added;

			if (keepVelocity && rb.bodyType != BodyType::Static)
				bodyInterface.SetLinearAndAngularVelocity(bodyID, linearVelocity, angularVelocity);

			m_bodyOwners[rb.bodyID.GetIndexAndSequenceNumber()] = BodyOwner{ &scene,entity };

			LOG_TRACE("PhysicsSystem: registered body for entity");
		}

		return added;
	}

	void PhysicsSystem::removeBodyBookkeeping(uint32_t bodyKey)
	{
		m_bodyOwners.erase(bodyKey);
		for (auto it = m_activePairs.begin(); it != m_activePairs.end();)
		{
			if (it->second.idA == bodyKey || it->second.idB == bodyKey) it = m_activePairs.erase(it);
			else ++it;
		}
	}

	void PhysicsSystem::destroyBody(RigidbodyComponent& rb)
	{
		auto& bodyInterface = m_physicsSystem->GetBodyInterface();

		JPH::AABox bounds = bodyInterface.GetTransformedShape(rb.bodyID).GetWorldSpaceBounds();
		bounds.ExpandBy(JPH::Vec3::sReplicate(0.1f));

		removeBodyBookkeeping(rb.bodyID.GetIndexAndSequenceNumber());
		bodyInterface.RemoveBody(rb.bodyID);
		bodyInterface.DestroyBody(rb.bodyID);
		rb.registered = false;

		bodyInterface.ActivateBodiesInAABox(bounds, JPH::BroadPhaseLayerFilter(), JPH::ObjectLayerFilter());
	}

	void PhysicsSystem::onRigidbodyDestroyed(entt::registry& registry, entt::entity entity)
	{
		auto& physics = get();
		if (!physics.m_initialized) return;

		auto& rb = registry.get<RigidbodyComponent>(entity);
		if (rb.registered) physics.destroyBody(rb);
	}

	void PhysicsSystem::unregisterScene(Scene& scene)
	{
		if (!m_initialized) return;

		auto view = scene.registry().view<RigidbodyComponent>();

		for(auto entity : view)
		{ 
			auto& rb = view.get<RigidbodyComponent>(entity);
			if (rb.registered) destroyBody(rb);
		}
		// 残っている未処理イベントは破棄
		if (m_contactListener) m_contactListener->clear();
	}

	void PhysicsSystem::unregisterEntity(Entity& entity)
	{
		if (!m_initialized) return;

		auto& rb = entity.getComponent<RigidbodyComponent>();
		if (rb.registered) destroyBody(rb);
	}

	void PhysicsSystem::syncKinematicBodies(Scene& scene, float deltaTime)
	{
		if (!m_initialized) return;

		auto& bodyInterface = m_physicsSystem->GetBodyInterface();
		auto view = scene.registry().view<RigidbodyComponent, TransformComponent>();

		bool worldMatricesFresh = false;
		for (auto entity : view)
		{
			auto& rb = view.get<RigidbodyComponent>(entity);
			if (!rb.registered || rb.bodyType != BodyType::Kinematic) continue;

			if (!worldMatricesFresh)
			{
				scene.updateWorldMatrices();
				worldMatricesFresh = true;
			}

			const WorldPose world = decomposeWorld(view.get<TransformComponent>(entity).worldMatrix);
			if (deltaTime > 0.0f)
				bodyInterface.MoveKinematic(rb.bodyID, toJPH(world.position), toJPH(world.rotation), deltaTime);
			else
				bodyInterface.SetPositionAndRotation(rb.bodyID, toJPH(world.position), toJPH(world.rotation), JPH::EActivation::DontActivate);
		}
	}

	void PhysicsSystem::step(float deltaTime, int subSteps)
	{
		if (!m_initialized) return;
		m_physicsSystem->Update(deltaTime, subSteps, m_tempAllocator.get(), m_jobSystem.get());
	}

	void PhysicsSystem::syncTransforms(Scene& scene)
	{
		if (!m_initialized) return;

		auto& bodyInterfase = m_physicsSystem->GetBodyInterface();
		auto& reg = scene.registry();
		auto view = reg.view<RigidbodyComponent, TransformComponent>();

		for (auto entity : view)
		{
			auto& rb = view.get<RigidbodyComponent>(entity);
			auto& transform = view.get<TransformComponent>(entity);

			if (!rb.registered || rb.bodyType == BodyType::Static || rb.bodyType == BodyType::Kinematic) continue;

			const glm::vec3 bodyPos = toGLM(bodyInterfase.GetPosition(rb.bodyID));
			const glm::quat bodyRot = toGLM(bodyInterfase.GetRotation(rb.bodyID));

			// 親がいる場合、物理結果をローカルへ変換
			if (reg.all_of<RelationshipComponent>(entity))
			{
				const entt::entity parent = reg.get<RelationshipComponent>(entity).parent;
				if (parent != entt::null && reg.valid(parent) && reg.all_of<TransformComponent>(parent))
				{
					const glm::mat4 parentworld = reg.get<TransformComponent>(parent).worldMatrix;
					const WorldPose current = decomposeWorld(transform.worldMatrix);
					const glm::mat4 bodyWorld = composeWorld(bodyPos, bodyRot, current.scale);
					const WorldPose local = decomposeWorld(glm::inverse(parentworld) * bodyWorld);
					transform.position = local.position;
					transform.setRotationQuat(local.rotation);
					continue;
				}
			}

			transform.position = bodyPos;
			transform.setRotationQuat(bodyRot);
		}
	}

	//============= 接触イベント分配 ==============
	void PhysicsSystem::invokeNative(ContactPhase phase, const BodyOwner& self, const BodyOwner& other,
		bool trigger, const glm::vec3& point, const glm::vec3& normalSelfToOther, float depth)
	{
		if (!self.scene || !other.scene) return;
		auto& reg = self.scene->registry();
		if (!reg.valid(self.entity) || !reg.all_of<NativeScriptComponent>(self.entity)) return;
		if (!other.scene->registry().valid(other.entity)) return;

		auto& nsc = reg.get<NativeScriptComponent>(self.entity);
		if (!nsc.instance || !nsc.initialize) return;

		CollisionInfo info;
		info.other = Entity(other.entity, other.scene);
		info.point = point;
		info.normal = -normalSelfToOther;
		info.penetrationDepth = depth;
		info.isTrigger = trigger;

		Entity selfEntity(self.entity, self.scene);
		NativeScript* script = nsc.instance.get();
		switch (phase)
		{
		case FaluEngine::PhysicsSystem::ContactPhase::Enter:
			trigger ? script->onTriggerEnter(selfEntity, info) : script->onCollisionEnter(selfEntity, info);
			break;
		case FaluEngine::PhysicsSystem::ContactPhase::Stay:
			trigger ? script->onTriggerStay(selfEntity, info) : script->onCollisionStay(selfEntity, info);
			break;
		case FaluEngine::PhysicsSystem::ContactPhase::Exit:
			trigger ? script->onTriggerExit(selfEntity, info) : script->onCollisionExit(selfEntity, info);
			break;
		default:
			break;
		}
	}


	void PhysicsSystem::fireContact(ContactPhase phase, const ContactPair& pair, const ContactData& data)
	{
		invokeNative(phase, pair.a, pair.b, pair.trigger, data.point, data.normalAToB, data.depth);
		invokeNative(phase, pair.b, pair.a, pair.trigger, data.point, -data.normalAToB, data.depth);
	}

	void PhysicsSystem::dispatchContactEvents()
	{
		if (!m_initialized || !m_contactListener) return;

		std::vector<RawContact> events;
		m_contactListener->drain(events);
		if (events.empty()) return;

		std::unordered_set<uint64_t> stayedThisCall;

		for (const RawContact& ev : events)
		{
			const uint32_t idA = ev.a.GetIndexAndSequenceNumber();
			const uint32_t idB = ev.b.GetIndexAndSequenceNumber();
			const uint64_t key = makePairKey(idA, idB);

			if (ev.type == RawContact::Type::Removed)
			{
				auto it = m_activePairs.find(key);
				if (it == m_activePairs.end()) continue;
				if (--it->second.subShapePairs > 0) continue;

				const ContactPair pair = it->second;
				m_activePairs.erase(it);
				fireContact(ContactPhase::Exit, pair, ContactData{});
				continue;
			}

			ContactData data;
			data.point = ev.point;
			data.depth = ev.depth;

			auto it = m_activePairs.find(key);
			if (it == m_activePairs.end())
			{
				const auto oa = m_bodyOwners.find(idA);
				const auto ob = m_bodyOwners.find(idB);
				if (oa == m_bodyOwners.end() || ob == m_bodyOwners.end()) continue;

				ContactPair pair;
				pair.idA = idA;
				pair.idB = idB;
				pair.a = oa->second;
				pair.b = ob->second;
				pair.trigger = ev.sensor;
				pair.subShapePairs = 1;
				it = m_activePairs.emplace(key, pair).first;

				data.normalAToB = ev.normalAToB;
				const ContactPair copy = it->second;
				fireContact(ContactPhase::Enter, copy, data);
				continue;
			}

			ContactPair& pair = it->second;

			data.normalAToB = (pair.idA == idA) ? ev.normalAToB : -ev.normalAToB;

			if (ev.type == RawContact::Type::Added)
			{
				++pair.subShapePairs;
			}
			else if (stayedThisCall.insert(key).second)
			{
				const ContactPair copy = pair;
				fireContact(ContactPhase::Stay, copy, data);
			}
		}
	}

	RaycastHit PhysicsSystem::raycast(const glm::vec3& origin, const glm::vec3& direction, 
		float maxDistance,const QueryOptions& options)
	{
		RaycastHit result;
		if (!m_physicsSystem) return result;
		if (glm::dot(direction, direction) < 1e-12f || maxDistance <= 0.0f) return result;

		const glm::vec3 dir = glm::normalize(direction);
		const JPH::Vec3 jOrigin = toJPH(origin);
		const JPH::Vec3 jDir = toJPH(dir) * maxDistance;

		JPH::RRayCast ray{ jOrigin,jDir };
		JPH::RayCastResult hit;

		uint32_t ignoreKey = 0xFFFFFFFFu;
		if (options.ignore != entt::null)
		{
			for(const auto& [key,owner] : m_bodyOwners)
				if (owner.entity == options.ignore) { ignoreKey = key; break; }
		}
		MaskObjectLayerFilter layerFilter(options.layerMask);
		QueryBodyFilter bodyFilter(options.includeTriggers, ignoreKey);

		const auto& query = m_physicsSystem->GetNarrowPhaseQuery();
		if (!query.CastRay(ray, hit,JPH::BroadPhaseLayerFilter(),layerFilter,bodyFilter)) return result;

		result.hit = true;
		result.distance = hit.mFraction * maxDistance;
		result.point = origin + dir * result.distance;

		JPH::BodyLockRead lock(m_physicsSystem->GetBodyLockInterface(), hit.mBodyID);
		if (lock.Succeeded())
		{
			const JPH::Body& body = lock.GetBody();
			result.normal = toGLM(body.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, jOrigin + jDir * hit.mFraction));
			result.entity = static_cast<entt::entity>(static_cast<uint32_t>(body.GetUserData()));
		}

		return result;
	}

	std::vector<entt::entity> PhysicsSystem::overlapSphere(const glm::vec3& center, float radius, const QueryOptions& options)
	{
		if (radius <= 0.0f) return {};
		JPH::RefConst<JPH::Shape> shape = new JPH::SphereShape(radius);
		return overlapShape(shape, center, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), options);
	}

	std::vector<entt::entity> PhysicsSystem::overlapBox(const glm::vec3& center, const glm::vec3& halfExtents, const glm::quat& rotation, const QueryOptions& options)
	{
		const glm::vec3 he = (glm::max)(glm::abs(halfExtents), glm::vec3(0.005f));
		const float convexRadius = (std::min)({ he.x,he.y,he.z }) * 0.1f;
		JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(toJPH(he), (std::min)(convexRadius, 0.05f));
		return overlapShape(shape,center,rotation,options);
	}

	ShapeCastHit PhysicsSystem::sphereCast(const glm::vec3& origin, float radius, const glm::vec3& direction, float maxDistance, const QueryOptions& options)
	{
		if (radius <= 0.0f) return {};
		JPH::RefConst<JPH::Shape> shape = new JPH::SphereShape(radius);
		return castShape(shape, origin, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), direction, maxDistance, options);
		return ShapeCastHit();
	}

	ShapeCastHit PhysicsSystem::boxCast(const glm::vec3& center, const glm::vec3& halfExtents, const glm::quat& rotation, const glm::vec3& direction, float maxDistance, const QueryOptions& options)
	{
		const glm::vec3 he = (glm::max)(glm::abs(halfExtents), glm::vec3(0.005f));
		const float convexRadius = (std::min)({ he.x,he.y,he.z }) * 0.1f;
		JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(toJPH(he), (std::min)(convexRadius, 0.05f));
		return castShape(shape, center, rotation, direction, maxDistance, options);
	}

	std::vector<entt::entity> PhysicsSystem::overlapShape(const JPH::Shape* shape, const glm::vec3& position, const glm::quat& rotation, const QueryOptions& options)
	{
		std::vector<entt::entity> result;
		if (!m_physicsSystem || !shape) return result;

		uint32_t ignoreKey = 0xFFFFFFFFu;
		if (options.ignore != entt::null)
		{
			for(const auto& [key,owner] : m_bodyOwners)
				if (owner.entity == options.ignore) { ignoreKey = key; break; }
		}

		MaskObjectLayerFilter layerFilter(options.layerMask);
		QueryBodyFilter bodyFilter(options.includeTriggers, ignoreKey);

		JPH::CollideShapeSettings settings;
		JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
		m_physicsSystem->GetNarrowPhaseQuery().CollideShape(
			shape, JPH::Vec3::sReplicate(1.0f),
			JPH::RMat44::sRotationTranslation(toJPH(rotation), toJPH(position)),
			settings, JPH::RVec3::sZero(), collector,
			JPH::BroadPhaseLayerFilter(), layerFilter, bodyFilter
		);

		// 同じボディの複数サブシェイプ・複数接触点は１回にまとめる
		std::unordered_set<uint32_t> seen;
		for (const auto& hit : collector.mHits)
		{
			const uint32_t key = hit.mBodyID2.GetIndexAndSequenceNumber();
			if (!seen.insert(key).second) continue;
			const auto it = m_bodyOwners.find(key);
			if (it != m_bodyOwners.end()) result.push_back(it->second.entity);
		}

		return result;
	}

	ShapeCastHit PhysicsSystem::castShape(const JPH::Shape* shape, const glm::vec3& position, const glm::quat& rotation, const glm::vec3& direction, float maxDistance, const QueryOptions& options)
	{
		ShapeCastHit result;
		if (!m_physicsSystem || !shape) return result;
		if (glm::dot(direction, direction) < 1e-12f || maxDistance <= 0.0f) return result;

		const glm::vec3 dir = glm::normalize(direction);

		uint32_t ignoreKey = 0xFFFFFFFFu;
		if (options.ignore != entt::null)
		{
			for (const auto& [key, owner] : m_bodyOwners)
				if (owner.entity == options.ignore) { ignoreKey = key; break; }
		}

		MaskObjectLayerFilter layerFilter(options.layerMask);
		QueryBodyFilter bodyFilter(options.includeTriggers, ignoreKey);

		const JPH::RShapeCast shapeCast = JPH::RShapeCast::sFromWorldTransform(
			shape, JPH::Vec3::sReplicate(1.0f),
			JPH::RMat44::sRotationTranslation(toJPH(rotation), toJPH(position)),
			toJPH(dir) * maxDistance
		);

		JPH::ShapeCastSettings settings;
		JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
		m_physicsSystem->GetNarrowPhaseQuery().CastShape(
			shapeCast, settings, JPH::RVec3::sZero(), collector,
			JPH::BroadPhaseLayerFilter(), layerFilter, bodyFilter
		);

		if (!collector.HadHit()) return result;

		const auto& hit = collector.mHit;
		result.hit = true;
		result.distance = hit.mFraction * maxDistance;
		result.point = toGLM(JPH::Vec3(hit.mContactPointOn2));
		// 
		const JPH::Vec3 axis = hit.mPenetrationAxis;
		result.normal = axis.LengthSq() > 1e-12f ? toGLM(-axis.Normalized()) : -dir;

		const auto it = m_bodyOwners.find(hit.mBodyID2.GetIndexAndSequenceNumber());
		if (it != m_bodyOwners.end()) result.entity = it->second.entity;
		return result;
	}


}
