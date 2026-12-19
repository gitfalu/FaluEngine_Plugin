/*****************************************************************//**
 * \file   PrimitiveMeshBuilder.h
 * \brief  矩形3Dの頂点データを生成
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <glm/glm.hpp>
#include <cstdint>
#include <string>
#include <vector>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	/// @brief ジオメトリの形状の種類
	enum class PrimitiveType
	{
		Cube,
		Sphere,
		Capsule,
		Cylinder,
		Plane,
	};
	/// @brief ジオメトリの頂点情報
	struct PrimitiveVertex
	{
		glm::vec3 position{ 0.0f };
		glm::vec2 uv{ 0.0f };
		glm::vec3 normal{ 0.0f,1.0f,0.0f };
		glm::vec3 tangent{ 1.0f,0.0f,0.0f };
		glm::vec3 bitangent{ 0.0f,0.0f,1.0f };
	};
	/// @brief メッシュを形成する頂点情報とインデックス情報
	struct PrimitiveMeshData
	{
		std::vector<PrimitiveVertex> vertices;
		std::vector<uint32_t> indices;
	};

	/// @brief プリミティブジオメトリを生成する
	/// @param type 
	/// @return 
	FALU_GRAPHICS_API PrimitiveMeshData buildPrimitiveMesh(PrimitiveType type);

	/// @brief アセットパスなどの接頭辞
	inline constexpr const char* kBuiltinMeshPrefix = "builtin://";

	/// @brief パスの形式が問題無いかを確認する
	/// @param path 
	/// @return 
	FALU_GRAPHICS_API bool isBuiltinMeshPath(const std::string& path);

	/// @brief ジオメトリのパスを形状から取得する
	/// @param type 
	/// @return 
	FALU_GRAPHICS_API std::string builtinMeshPath(PrimitiveType type);

	/// @brief パスから形状を推測する。未知の形状であればfalseを返す
	/// @param path 
	/// @param outType 
	/// @return 
	FALU_GRAPHICS_API bool parseBuiltinMeshPath(const std::string& path, PrimitiveType& outType);

}
