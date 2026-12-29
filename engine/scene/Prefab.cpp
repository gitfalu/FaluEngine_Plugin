#include "FaluEngine/Prefab.h"
#include "FaluEngine/ComponentRegistry.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/Application.h"
#include "FaluEngine/NativeScriptRegistry.h"
#include "FaluEngine/PropJson.h"
#include "SceneSerializer.h"
#include "terrain/TerrainFactory.h"
#include "renderer/IRenderer.h"
#include "renderer/dx11/DX11Renderer.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <unordered_map>

namespace FaluEngine
{
	using json = nlohmann::json;
	namespace fs = std::filesystem;

	FALU_REGISTER_COMPONENT(PrefabInstanceComponent, "prefabInstance", "Prefab Instance", "Internal",
		[](ComponentBuilder<PrefabInstanceComponent>& b) { b.hideFromMenu(); b.hideFromInspector(); });

	namespace
	{
		/// @brief シーン保存時の親子関係と同様にRootを先頭に子孫を親->子の順で集める
		/// @param scene 
		/// @param e 
		/// @param out 
		void collectSubtree(Scene& scene, entt::entity e, std::vector<entt::entity>& out)
		{
			out.push_back(e);
			if (auto* rel = scene.registry().try_get<RelationshipComponent>(e))
			{
				const auto children = rel->children;
				for (auto c : children) collectSubtree(scene, c, out);
			}
		}

		bool writePrefabFile(Scene& scene, entt::entity	root, const std::string& assetPath)
		{
			std::vector<entt::entity> ordered;
			collectSubtree(scene, root, ordered);

			std::unordered_map<entt::entity, uint32_t> ids;
			uint32_t counter = 0;
			for (auto e : ordered) ids[e] = counter++;

			json entities = json::array();
			for (auto e : ordered)
				entities.push_back(SceneSerializer::entityToJson(scene, e, ids));

			// ルート自身はインスタンス内で自己参照になるため書かない
			entities[0].erase("prefabInstance");

			json doc;
			doc["prefab"] = "1.0";
			doc["name"] = scene.registry().get<TagComponent>(root).name;
			doc["entities"] = std::move(entities);

			const fs::path full = PathResolver::resolve(assetPath);
			std::error_code ec;
			fs::create_directories(full.parent_path(), ec);
			std::ofstream file(full, std::ios::binary | std::ios::trunc);
			if (!file.is_open())
			{
				LOG_ERROR("Prefab: failed to open '{}' for writing", assetPath);
				return false;
			}

			file << doc.dump(4);
			LOG_INFO("Prefab: saved '{}' ({} entities)", assetPath, ordered.size());
			return true;
		}

		bool readPrefabFile(const std::string& assetPath, json& doc)
		{
			const fs::path full = PathResolver::resolve(assetPath);
			std::ifstream file(full, std::ios::binary);
			if (!file.is_open())
			{
				LOG_ERROR("Prefab: file not found '{}'", assetPath);
				return false;
			}

			doc = json::parse(file, nullptr,/*allow_exceptions*/ false);
			if (doc.is_discarded() || !doc.is_object() || !doc.contains("entities") ||
				!doc["entities"].is_array() || doc["entities"].empty())
			{
				LOG_ERROR("Prefab: invalid prefab file '{}'", assetPath);
				return false;
			}
			return true;
		}

		void remapInstanceRefs(Scene& scene, const std::vector<Entity>& created,
			const std::unordered_map<uint64_t, uint64_t>& uuidMap)
		{
			if (uuidMap.empty()) return;
			auto& reg = scene.registry();
			for (const Entity& ent : created)
			{
				const entt::entity e = ent;
				for (auto& d : ComponentRegistry::get().all())
				{
					if (d.fields.empty() | !d.has(reg, e)) continue;
					remapEntityRefs(d.fields, d.getRaw(reg, e), uuidMap);
				}

				auto* nsc = reg.try_get<NativeScriptComponent>(e);
				if (nsc && !nsc->scriptFields.empty() && nsc->factory)
				{
					const auto& fields = NativeScriptRegistry::get().getFields(nsc->scriptName);
					if (fields.empty())continue;
					auto tmp = nsc->factory();
					if (!tmp) continue;
					loadScriptFields(*nsc, *tmp);
					remapEntityRefs(fields, static_cast<void*>(tmp.get()), uuidMap);
					storeScriptFields(*nsc, *tmp);
				}
			}
		}

		size_t siblingIndex(Scene & scene, entt::entity e)
		{
			auto& reg = scene.registry();
			const auto* rel = reg.try_get<RelationshipComponent>(e);
			if (rel && rel->parent != entt::null && reg.valid(rel->parent))
			{
				const auto& siblings = reg.get<RelationshipComponent>(rel->parent).children;
				return static_cast<size_t>(std::find(siblings.begin(), siblings.end(), e) - siblings.begin());
			}
			const auto& roots = scene.getRootOrder();
			return static_cast<size_t>(std::find(roots.begin(), roots.end(), e) - roots.begin());
		}


		void setSiblingIndex(Scene& scene, entt::entity e, size_t index)
		{
			auto& reg = scene.registry();
			const auto* rel = reg.try_get<RelationshipComponent>(e);
			if (rel && rel->parent != entt::null && reg.valid(rel->parent))
			{
				auto& siblings = reg.get<RelationshipComponent>(rel->parent).children;
				auto it = std::find(siblings.begin(), siblings.end(), e);
				if (it == siblings.end()) return;
				siblings.erase(it);
				siblings.insert(siblings.begin() + (std::min)(index, siblings.size()), e);
			}
			else
			{
				scene.reorderRoot(e, index);
			}
		}
	}

	bool Prefab::createFromEntity(Scene& scene, Entity root, const std::string& assetPath)
	{
		if (!root.isValid())return false;
		if (!writePrefabFile(scene, root, assetPath)) return false;
		scene.registry().emplace_or_replace<PrefabInstanceComponent>(static_cast<entt::entity>(root)).prefabPath = assetPath;
		return true;
	}

	Entity Prefab::instantiate(Scene& scene, const std::string& assetPath, Entity parent)
	{
		json doc;
		if (!readPrefabFile(assetPath, doc)) return Entity{};
		const json& entities = doc["entities"];

		std::unordered_map<uint32_t, entt::entity> idMap;
		std::vector<Entity> created;
		created.reserve(entities.size());
		for (const auto& ej : entities)
			created.push_back(SceneSerializer::entityFromJson(scene, ej, idMap,/*regenerateUuid*/ true));
		SceneSerializer::restoreHierarchy(scene, entities, idMap);

		{
			std::unordered_map<uint64_t, uint64_t> uuidMap;
			for (size_t i = 0; i < entities.size() && i < created.size(); ++i)
			{
				const uint64_t oldUuid = entities[i].value("uuid", static_cast<uint64_t>(0));
				if (oldUuid != 0 && created[i].hasComponent<IDComponent>())
					uuidMap[oldUuid] = created[i].getComponent<IDComponent>().uuid;
			}
			remapInstanceRefs(scene, created, uuidMap);
		}

		if (created.empty() || !created.front().isValid())
		{
			LOG_ERROR("Prefab: failed to instantiate '{}'", assetPath);
			return Entity{};
		}

		Entity root = created.front();
		if (parent.isValid()) root.setParent(parent);
		scene.registry().emplace_or_replace<PrefabInstanceComponent>(static_cast<entt::entity>(root)).prefabPath = assetPath;

		if (auto* renderer = static_cast<DX11Renderer*>(getActiveRenderer()))
			rebuildAllPendingTerrains(scene, renderer->getDevice());

		return root;
	}

	Entity Prefab::instantiate(Scene& scene, const std::string& assetPath)
	{
		return instantiate(scene, assetPath, Entity{});
	}

	bool Prefab::apply(Scene& scene, Entity instanceRoot)
	{
		if (!isInstanceRoot(instanceRoot)) return false;
		return writePrefabFile(scene,instanceRoot,getPath(instanceRoot));
	}

	Entity Prefab::revert(Scene& scene, Entity instanceRoot)
	{
		if (!isInstanceRoot(instanceRoot)) return Entity{};
		auto& reg = scene.registry();
		const entt::entity old = instanceRoot;
		const std::string path = getPath(instanceRoot);

		const Entity parent = instanceRoot.getParent();
		const size_t index = siblingIndex(scene, old);
		const TagComponent oldTag = reg.get<TagComponent>(old);
		const TransformComponent oldT = reg.get<TransformComponent>(old);

		Entity fresh = instantiate(scene, path, parent);
		if (!fresh.isValid()) return Entity{};

		auto& t = reg.get<TransformComponent>(static_cast<entt::entity>(fresh));
		t.position = oldT.position;
		t.rotation = oldT.rotation;
		t.rotationEulerHint = oldT.rotationEulerHint;
		t.scale = oldT.scale;
		auto& tag = reg.get<TagComponent>(static_cast<entt::entity>(fresh));
		tag.name = oldTag.name;
		tag.category = oldTag.category;

		setSiblingIndex(scene, fresh, index);
		scene.destroyEntity(Entity(old, &scene));
		return fresh;
	}

	void Prefab::unpack(Scene& scene, Entity instanceRoot)
	{
		if (!instanceRoot.isValid()) return;
		scene.registry().remove<PrefabInstanceComponent>(static_cast<entt::entity>(instanceRoot));
	}

	int Prefab::refreshInstances(Scene& scene, const std::string& assetPath, entt::entity except)
	{
		auto lower = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), ::tolower); return s; };
		const std::string& key = lower(assetPath);

		std::vector<entt::entity> targets;
		for (auto e : scene.registry().view<PrefabInstanceComponent>())
		{
			if (e == except) continue;
			if (lower(scene.registry().get<PrefabInstanceComponent>(e).prefabPath.get()) == key)
				targets.push_back(e);
		}
		int count = 0;
		for (auto e : targets)
		{
			if (!scene.registry().valid(e)) continue;
			if (revert(scene, Entity(e, &scene)).isValid()) ++count;
		}

		return count;
	}

	bool Prefab::isInstanceRoot(Entity e)
	{
		return e.isValid() && e.hasComponent<PrefabInstanceComponent>();
	}

	std::string Prefab::getPath(Entity e)
	{
		if (!isInstanceRoot(e)) return {};
		return e.getComponent<PrefabInstanceComponent>().prefabPath.get();
	}

	Entity Prefab::findOwningRoot(Entity e)
	{
		while (e.isValid())
		{
			if (e.hasComponent<PrefabInstanceComponent>()) return e;
			e = e.getParent();
		}
		return Entity{};
	}

	std::string Prefab::makeUniqueAssetPath(const std::string& name)
	{
		// ファイル名に使えない文字を置き換える
		std::string clean;
		for (unsigned char c : name)
		{
			static const std::string kInvalid = "<>:\"/\\|?*";
			clean += (c < 0x20 || kInvalid.find(static_cast<char>(c)) != std::string::npos) ? '_' : static_cast<char>(c);
		}
		while (!clean.empty() && (clean.back() == ' ' || clean.back() == '.')) clean.pop_back();
		if (clean.empty()) clean = "Prefab";

		auto make = [&](int n) {
			return std::string(kDirectory) + "/" + clean + (n == 0 ? "" : "_" + std::to_string(n)) + kExtension;
			};
		for (int n = 0; n < 1000; ++n)
		{
			std::error_code ec;
			if (!fs::exists(PathResolver::resolve(make(n)), ec)) return make(n);
		}
		return make(10000);
	}

	std::vector<std::string> Prefab::listPrefabs()
	{
		std::vector<std::string> result;
		const fs::path dir = PathResolver::resolve(kDirectory);
		std::error_code ec;
		if (!fs::exists(dir, ec)) return result;
		for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
			!ec && it != end; it.increment(ec))
		{
			if (it->is_regular_file(ec) && it->path().extension() == kExtension)
				result.push_back(PathResolver::toAssetPath(it->path()));
		}
		std::sort(result.begin(), result.end());
		return result;
	}

}


