#include "PrimitiveFactory.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Component.h"
#include "physics/RigidbodyComponent.h"

namespace FaluEngine
{
	Entity createPrimitiveEntity(Scene& scene, PrimitiveType type, bool withCollider)
	{
		Entity e = scene.createEntity(primitiveDisplayName(type));

		auto& mesh = e.addComponent<MeshComponent>();
		mesh.meshPath = builtinMeshPath(type);

		if (!withCollider) return e;

		auto& rb = e.addComponent<RigidbodyComponent>();
		rb.bodyType = BodyType::Static;
		switch (type)
		{
		case FaluEngine::PrimitiveType::Cube:
			rb.shape = ColliderShape::Box;
			rb.halfExtents = { 0.5f,0.5f,0.5f };
			break;
		case FaluEngine::PrimitiveType::Sphere:
			rb.shape = ColliderShape::Sphere;
			rb.radius = 0.5f;
			break;
		case FaluEngine::PrimitiveType::Capsule:
			rb.shape = ColliderShape::Capsule;
			rb.radius = 0.5f;
			rb.height = 2.0f;
			break;
		case FaluEngine::PrimitiveType::Cylinder:
			rb.shape = ColliderShape::Cylinder;
			rb.radius = 0.5f;
			rb.height = 2.0f;
			break;
		case FaluEngine::PrimitiveType::Plane:
			rb.shape = ColliderShape::Box;
			rb.halfExtents = { 5.0f,0.05f,5.0f };
			rb.center = { 0.0f,-0.05f,0.0f };
			break;
		}
		return e;
	}

	const char* primitiveDisplayName(PrimitiveType type)
	{
		switch (type)
		{
		case PrimitiveType::Cube: return "Cube";
		case PrimitiveType::Sphere: return "Sphere";
		case PrimitiveType::Capsule: return "Capsule";
		case PrimitiveType::Cylinder: return "Cylinder";
		case PrimitiveType::Plane: return "Plane";
		}
		return "Primitive";
	}
}
