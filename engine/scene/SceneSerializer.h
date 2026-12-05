#pragma once
#include <string>
#include <unordered_map>
#include <entt/entt.hpp>
#include <nlohmann/json.hpp>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine
{
	class Scene;
	class Entity;

	class FALU_SCENE_API SceneSerializer
	{
	public:
		explicit SceneSerializer(Scene& scene) : m_scene(scene) {}

		/// @brief シリアライズ
		/// @param path 
		/// @return 
		bool serialize(const std::string& path) const;

		bool deserialize(const std::string& path);

		static nlohmann::json entityToJson(Scene& scene, entt::entity entity,
			std::unordered_map<entt::entity, uint32_t>& entityToId);

		static Entity entityFromJson(Scene& scene, const nlohmann::json& entityJson,
			std::unordered_map<uint32_t, entt::entity>& idMap, bool regenerateUuid);

		static void restoreHierarchy(Scene& scene, const nlohmann::json& entities,
			const std::unordered_map<uint32_t, entt::entity>& idMap);

	private:
		Scene& m_scene;

	};
}
