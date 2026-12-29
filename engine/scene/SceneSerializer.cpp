#include "SceneSerializer.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/Application.h"
#include "FaluEngine/ComponentRegistry.h"
#include "terrain/TerrainFactory.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include <algorithm>
#include "renderer/dx11/DX11Renderer.h"

#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>

using json = nlohmann::json;

namespace FaluEngine
{	
	bool SceneSerializer::serialize(const std::string& path) const
	{
		// ファイルを開く前に文字列化する
		json root;
		std::string text;
		try
		{
			root = buildJson();
			text = root.dump(4);
		}
		catch (const json::exception& e)
		{
			LOG_ERROR("SceneSerializer: failed to serialize '{}': {}", path, e.what());
			return false;
		}

		const auto fullPath = PathResolver::resolve(path);
		std::error_code ec;
		std::filesystem::create_directories(fullPath.parent_path(), ec);

		auto tempPath = fullPath;
		tempPath += ".tmp";
		std::ofstream file(tempPath);
		if (!file.is_open())
		{
			LOG_ERROR("SceneSerializer: failed to open '{}' for writing", path);
			return false;
		}

		file << text;
		file.close();

		if (!file.fail())
			std::filesystem::rename(tempPath, fullPath, ec);
		if (file.fail() || ec)
		{
			LOG_ERROR("SceneSerializer: failed to write '{}'", path);
			std::filesystem::remove(tempPath, ec);
			return false;
		}
		
		LOG_INFO("SceneSerializer: saved '{}' ({} entities)", path, root["entities"].size());

		return true;
	}	
		
	bool SceneSerializer::deserialize(const std::string& path)
	{
		auto fullPath = PathResolver::resolve(path);
		if (!std::filesystem::exists(fullPath))
		{
			LOG_ERROR("SceneSerializer: file not found '{}'", path);
			return false;
		}

		std::ifstream file(fullPath);
		if (!file.is_open()) {
			LOG_ERROR("SceneSerializer: failed to open '{}'", path);
			return false;
		}

		json root;
		try {
			file >> root;
		}
		catch (const json::exception& e) {
			LOG_ERROR("SceneSerializer: JSON perse error: {}", e.what());
			return false;
		}

		return applyJson(root, path);
	}

	std::string SceneSerializer::serializeToString() const
	{
		return buildJson().dump();
	}

	bool SceneSerializer::deserializeFromString(const std::string& jsonText)
	{
		json root = json::parse(jsonText, nullptr, false);
		if(root.is_discarded())
		{
			LOG_ERROR("SceneSerializer: JSON parse error (in-memory snapshot)");
			return false;
		}

		return applyJson(root, "<memory>");
	}

	nlohmann::json SceneSerializer::entityToJson(Scene& scene, entt::entity entity, std::unordered_map<entt::entity, uint32_t>& entityToId)
	{
		json entityJson;
		auto& tag = scene.registry().get<TagComponent>(entity);
		entityJson["name"] = tag.name;
		entityJson["category"] = tag.category;
		entityJson["layer"] = tag.layer;
		entityJson["id"] = entityToId[entity];

		if (scene.registry().all_of<IDComponent>(entity))
			entityJson["uuid"] = scene.registry().get<IDComponent>(entity).uuid;

		// コンポーネントはすべてレジストリ管理
		// 水面のみ別で保存処理
		ComponentRegistry::get().serializeEntity(scene.registry(), entity, entityJson);

		// RelationshipComponent
		if (scene.registry().all_of<RelationshipComponent>(entity))
		{
			auto& rel = scene.registry().get<RelationshipComponent>(entity);
			if (rel.parent != entt::null && entityToId.count(rel.parent))
			{
				entityJson["parent"] = entityToId[rel.parent];
			}
		}

		return entityJson;
	}
	Entity SceneSerializer::entityFromJson(Scene& scene, const nlohmann::json& entityJson, std::unordered_map<uint32_t, entt::entity>& idMap, bool regenerateUuid)
	{
		std::string name = entityJson.value("name", "Entity");
		Entity entity = scene.createEntity(name);
		uint32_t savedId = entityJson.value("id", 0u);
		idMap[savedId] = static_cast<entt::entity>(entity);

		auto& tagComp = entity.getComponent<TagComponent>();
		tagComp.category = entityJson.value("category", "Untagged");
		tagComp.layer = std::clamp(entityJson.value("layer", 0), 0, 31);

		if (!regenerateUuid && entityJson.contains("uuid"))
			entity.getComponent<IDComponent>().uuid = entityJson["uuid"].get<uint64_t>();

		// RippleComponentのみ別で読み込み処理
		ComponentRegistry::get().deserializeEntity(scene, static_cast<entt::entity>(entity), entityJson);

		return entity;
	}
	void SceneSerializer::restoreHierarchy(Scene& scene, const nlohmann::json& entities, const std::unordered_map<uint32_t, entt::entity>& idMap)
	{
		for (const auto& entityJson : entities)
		{
			if (!entityJson.contains("parent")) continue;

			const uint32_t savedId = entityJson.value("id", 0u);
			const uint32_t savedParentId = entityJson.value("parent", 0u);

			auto itChild = idMap.find(savedId);
			auto itParent = idMap.find(savedParentId);
			if (itChild == idMap.end() || itParent == idMap.end()) continue;

			Entity child(itChild->second, &scene);
			Entity parent(itParent->second, &scene);
			child.setParent(parent);
		}
	}
	nlohmann::json SceneSerializer::buildJson() const
	{
		json root;
		root["scene"] = m_scene.getName();
		root["version"] = "1.0";
		root["entities"] = json::array();

		std::vector<entt::entity> orderedEntities;
		std::function<void(entt::entity)> visit = [&](entt::entity e) {
			orderedEntities.push_back(e);
			if (m_scene.registry().all_of<RelationshipComponent>(e))
			{
				auto& rel = m_scene.registry().get<RelationshipComponent>(e);
				for (auto& child : rel.children)
					visit(child);
			}
			};
		for (auto rootOrd : m_scene.getRootOrder())
		{
			visit(rootOrd);
		}

		std::unordered_map<entt::entity, uint32_t> entityToId;
		uint32_t idCounter = 0;
		for (auto entity : orderedEntities)
			entityToId[entity] = idCounter++;

		for (auto entity : orderedEntities)
		{
			root["entities"].push_back(entityToJson(m_scene, entity, entityToId));
		}

		return root;
	}
	bool SceneSerializer::applyJson(const nlohmann::json& root, const std::string& label)
	{
		const auto entitiesIt = root.find("entities");
		if (entitiesIt == root.end() || !entitiesIt->is_array())
		{
			LOG_ERROR("SceneSerializer: '{}' has no entity list", label);
			return false;
		}

		std::vector<entt::entity> toDestroy;
		{
			auto existing = m_scene.registry().view<TagComponent>();
			toDestroy.reserve(existing.size());
			for (auto entity : existing)
				toDestroy.push_back(entity);
		}

		for (auto entity : toDestroy)
		{
			if (!m_scene.registry().valid(entity)) continue;
			Entity e(entity, &m_scene);
			m_scene.destroyEntity(e);
		}

		m_scene.clearRootOrder();

		std::unordered_map<uint32_t, entt::entity> idMap;
		// restoration
		for (const auto& entityJson : root["entities"])
		{
			entityFromJson(m_scene, entityJson, idMap,/*regenerateUuid*/ false);
		}
		// 親子関係の復元
		restoreHierarchy(m_scene, root["entities"], idMap);
		if (auto* renderer = static_cast<DX11Renderer*>(getActiveRenderer()))
		{
			rebuildAllPendingTerrains(m_scene, renderer->getDevice());
		}

		LOG_INFO("SceneSerializer: loaded '{}' ({} entities)",
			label, root["entities"].size());
		return true;
	}
}
