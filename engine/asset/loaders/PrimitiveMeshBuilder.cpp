#include "PrimitiveMeshBuilder.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace FaluEngine
{
	namespace
	{
		constexpr float kPi = glm::pi<float>();

		void fixWinding(PrimitiveMeshData& m)
		{
			for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
			{
				const auto& a = m.vertices[m.indices[i]];
				const auto& b = m.vertices[m.indices[i + 1]];
				const auto& c = m.vertices[m.indices[i + 2]];
				const glm::vec3 faceN = glm::cross(b.position - a.position, c.position - a.position);
				const glm::vec3 refN = a.normal + b.normal + c.normal;
				if (glm::dot(faceN, refN) < 0.0f) std::swap(m.indices[i + 1], m.indices[i + 2]);
			}
		}

		void addQuad(PrimitiveMeshData& m, uint32_t base)
		{
			const uint32_t idx[6] = { base,base + 1,base + 2,base,base + 2,base + 3 };
			m.indices.insert(m.indices.end(), idx, idx + 6);
		}

		void addFace(PrimitiveMeshData& m, const glm::vec3& center, const glm::vec3& uAxis,
			const glm::vec3& vAxis, const glm::vec3& normal, float halfU, float halfV)
		{
			const uint32_t base = static_cast<uint32_t>(m.vertices.size());
			const glm::vec3 t = glm::normalize(uAxis);
			const glm::vec3 b = glm::cross(normal, t);
			const glm::vec2 uvs[4] = { { 0,1},{0,0},{1,0},{1,1} };
			const glm::vec2 sign[4] = { {-1,-1},{-1,1},{1,1},{1,-1} };
			for (int i = 0; i < 4; ++i)
			{
				PrimitiveVertex v;
				v.position = center + uAxis * (sign[i].x * halfU) + vAxis * (sign[i].y * halfV);
				v.uv = uvs[i];
				v.normal = normal;
				v.tangent = t;
				v.bitangent = b;
				m.vertices.push_back(v);
			}
			addQuad(m, base);
		}

		void removeDegenerate(PrimitiveMeshData& m)
		{
			std::vector<uint32_t> kept;
			kept.reserve(m.indices.size());
			for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
			{
				const glm::vec3& a = m.vertices[m.indices[i]].position;
				const glm::vec3& b = m.vertices[m.indices[i + 1]].position;
				const glm::vec3& c = m.vertices[m.indices[i + 2]].position;
				if (glm::dot(glm::cross(b - a, c - a), glm::cross(b - a, c - a)) < 1e-12f) continue;
				kept.insert(kept.end(), m.indices.begin() + i, m.indices.begin() + i + 3);
			}
			m.indices.swap(kept);
		}

		PrimitiveMeshData buildCube()
		{
			PrimitiveMeshData m;
			const float h = 0.5f;
			addFace(m, { 0, 0, h }, { 1,0, 0 }, { 0,1, 0 }, {  0, 0, 1 }, h, h);
			addFace(m, { 0, 0,-h }, {-1,0, 0 }, { 0,1, 0 }, {  0, 0,-1 }, h, h);
			addFace(m, { h, 0, 0 }, { 0,0,-1 }, { 0,1, 0 }, {  1, 0, 0 }, h, h);
			addFace(m, {-h, 0, 0 }, { 0,0,-1 }, { 0,1, 0 }, { -1, 0, 0 }, h, h);
			addFace(m, { 0, h, 0 }, { 1,0, 0 }, { 0,0, 1 }, {  0, 1, 0 }, h, h);
			addFace(m, { 0,-h, 0 }, { 1,0, 0 }, { 0,0,-1 }, {  0,-1, 0 }, h, h);
			fixWinding(m);
			return m;
		}

		PrimitiveMeshData buildPlane()
		{
			PrimitiveMeshData m;
			addFace(m, { 0, 0, 0 }, { 1,0, 0 }, { 0,0,1 }, {  0,1, 0 }, 5.0f, 5.0f);
			fixWinding(m);
			return m;
		}

		struct Ring { float radius; float y; glm::vec2 nxz_ny; float v; };

		void addRingStrip(PrimitiveMeshData& m, const std::vector<Ring>& rings, int segments)
		{
			const uint32_t base = static_cast<uint32_t>(m.vertices.size());
			for (const auto& ring : rings)
			{
				for (int s = 0; s <= segments; ++s)
				{
					const float u = static_cast<float>(s) / static_cast<float>(segments);
					const float a = u * 2.0f * kPi;
					const float c = std::cos(a), sn = std::sin(a);
					PrimitiveVertex v;
					v.position = { c * ring.radius,ring.y , sn * ring.radius };
					v.uv = { u,ring.v };
					v.normal = glm::normalize(glm::vec3(c * ring.nxz_ny.x, ring.nxz_ny.y, sn * ring.nxz_ny.x));
					v.tangent = { -sn,0.0f,c };
					v.bitangent = glm::cross(v.normal, v.tangent);
					m.vertices.push_back(v);
				}
			}

			const uint32_t stride = static_cast<uint32_t>(segments + 1);
			for (size_t r = 0; r + 1 < rings.size(); ++r)
			{
				for (int s = 0; s < segments; ++s)
				{
					const uint32_t i0 = base + static_cast<uint32_t>(r) * stride + s;
					const uint32_t i1 = i0 + 1;
					const uint32_t i2 = i0 + stride;
					const uint32_t i3 = i2 + 1;
					// 
					const uint32_t idx[6] = { i0,i2,i1,i1,i2,i3 };
					m.indices.insert(m.indices.end(), idx, idx + 6);
				}
			}
		}

		void addDisc(PrimitiveMeshData& m, float y, float radius, int segments, float normalY)
		{
			const uint32_t center = static_cast<uint32_t>(m.vertices.size());
			PrimitiveVertex c;
			c.position = { 0.0f,y,0.0f };
			c.uv = { 0.5f,0.5f };
			c.normal = { 0.0f,normalY,0.0f };
			c.tangent = { 1.0f,0.0f,0.0f };
			c.bitangent = glm::cross(c.normal, c.tangent);
			m.vertices.push_back(c);
			for (int s = 0; s <= segments; ++s)
			{
				const float a = static_cast<float>(s) / static_cast<float>(segments) * 2.0f * kPi;
				PrimitiveVertex v = c;
				v.position = { std::cos(a) * radius,y ,std::sin(a) * radius };
				v.uv = { 0.5f + std::cos(a) * 0.5f,0.5f + std::sin(a) * 0.5f };
				m.vertices.push_back(v);
			}
			for (int s = 0; s < segments; ++s)
			{
				const uint32_t idx[3] = { center,center + 1 + s,center + 2 + s };
				m.indices.insert(m.indices.end(), idx, idx + 3);
			}
		}

		PrimitiveMeshData buildSphere()
		{
			PrimitiveMeshData m;
			const int segments = 32, rings = 16;
			const float radius = 0.5f;
			std::vector<Ring> r;
			for (int i = 0; i <= rings; ++i)
			{
				const float t = static_cast<float>(i) / static_cast<float>(rings);
				const float phi = t * kPi;
				r.push_back({ std::sin(phi) * radius,std::cos(phi) * radius, { std::sin(phi),std::cos(phi)},t });
			}
			addRingStrip(m, r, segments);
			fixWinding(m);
			removeDegenerate(m);
			return m;
		}

		PrimitiveMeshData buildCylinder()
		{
			PrimitiveMeshData m;
			const int segments = 32;
			const float radius = 0.5f, halfH = 1.0f;

			addRingStrip(m, { {radius,halfH,{1.0f,0.0f},0.0f},{radius,-halfH,{1.0f,0.0f},1.0f} }, segments);

			addDisc(m, halfH, radius, segments, 1.0f);
			addDisc(m, -halfH, radius, segments, -1.0f);
			fixWinding(m);
			return m;
		}

		PrimitiveMeshData buildCapsule()
		{
			PrimitiveMeshData m;
			const int segments = 32, capRings = 8;
			const float radius = 0.5f;
			const float halfCylinder = 0.5f;
			std::vector<Ring> r;
			const float total = 2.0f * (halfCylinder + radius);
			auto vOf = [&](float y) { return (halfCylinder + radius - y) / total; };
			for (int i = 0; i <= capRings; ++i)
			{
				const float phi = (static_cast<float>(i) / capRings) * (kPi * 0.5f);
				const float y = halfCylinder + std::cos(phi) * radius;
				r.push_back({ std::sin(phi) * radius, y, {std::sin(phi),std::cos(phi)},vOf(y) });
			}
			for (int i = 0; i <= capRings; ++i)
			{
				const float phi = (1.0f + static_cast<float>(i) / capRings) * (kPi * 0.5f);
				const float y = -halfCylinder + std::cos(phi) * radius;
				r.push_back({ std::sin(phi) * radius, y,{std::sin(phi),std::cos(phi)},vOf(y) });
			}

			addRingStrip(m, r, segments);
			fixWinding(m);
			removeDegenerate(m);
			return m;
		}
	}

	PrimitiveMeshData buildPrimitiveMesh(PrimitiveType type)
	{
		switch (type)
		{
		case FaluEngine::PrimitiveType::Cube: return buildCube();
		case FaluEngine::PrimitiveType::Sphere: return buildSphere();
		case FaluEngine::PrimitiveType::Capsule: return buildCapsule();
		case FaluEngine::PrimitiveType::Cylinder: return buildCylinder();
		case FaluEngine::PrimitiveType::Plane: return buildPlane();
		}
		return {};
	}

	bool isBuiltinMeshPath(const std::string& path)
	{
		const std::string prefix = kBuiltinMeshPrefix;
		return path.size() > prefix.size() && path.compare(0,prefix.size(),prefix) == 0;
	}

	std::string builtinMeshPath(PrimitiveType type)
	{
		const char* name = "cube";
		switch (type)
		{
		case FaluEngine::PrimitiveType::Cube: name = "cube"; break;
		case FaluEngine::PrimitiveType::Sphere: name = "sphere"; break;
		case FaluEngine::PrimitiveType::Capsule: name = "capsule"; break;
		case FaluEngine::PrimitiveType::Cylinder: name = "cylinder"; break;
		case FaluEngine::PrimitiveType::Plane: name = "plane"; break;
		}
		return std::string(kBuiltinMeshPrefix) + name;
	}

	bool parseBuiltinMeshPath(const std::string& path, PrimitiveType& outType)
	{
		if (!isBuiltinMeshPath(path)) return false;
		const std::string name = path.substr(std::char_traits<char>::length(kBuiltinMeshPrefix));
		if (name == "cube") { outType = PrimitiveType::Cube; return true; }
		if (name == "sphere") { outType = PrimitiveType::Sphere; return true; }
		if (name == "capsule") { outType = PrimitiveType::Capsule; return true; }
		if (name == "cylinder") { outType = PrimitiveType::Cylinder; return true; }
		if (name == "plane") { outType = PrimitiveType::Plane; return true; }
		return false;
	}
}
