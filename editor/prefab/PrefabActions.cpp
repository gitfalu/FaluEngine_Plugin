#include "PrefabActions.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Prefab.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Component.h"
#include "scene/SceneManager.h"
#include <algorithm>

namespace Editor::PrefabActions
{
	namespace
	{
		bool g_assetsChanged = false;
	}


	entt::entity execute(FaluEngine::Scene& scene, const Request& request, entt::entity currentSelection)
	{
		using FaluEngine::Entity;
		using FaluEngine::Prefab;
		auto& mgr = FaluEngine::SceneManager::get();
		auto valid = [&](entt::entity e) {
			return e != entt::null &&
				scene.registry().valid(e); };

		switch (request.kind)
		{
		case Kind::Create:
		{
			if (!valid(request.entity)) break;
			Entity root(request.entity, &scene);
			const std::string name = scene.registry().get<FaluEngine::TagComponent>(request.entity).name;
			const std::string path = Prefab::makeUniqueAssetPath(name);
			if (Prefab::createFromEntity(scene, root, path))
			{
				g_assetsChanged = true;
				mgr.markDirty();
				LOG_INFO("Prefab created: {}", path);
			}
			break;
		}
		case Kind::Apply:
		{
			if (!valid(request.entity)) break;
			Entity root(request.entity, &scene);
			const std::string path = Prefab::getPath(root);
			if (Prefab::apply(scene, root))
			{
				const int updated = Prefab::refreshInstances(scene, path, request.entity);
				g_assetsChanged = true;
				mgr.markDirty();
				LOG_INFO("Prefab applied: {} ({} other instance(s) updated)", path, updated);
			}
			break;
		}
		case Kind::Revert:
		{
			if (!valid(request.entity)) break;
			Entity fresh = Prefab::revert(scene, Entity(request.entity, &scene));
			if (fresh.isValid())
			{
				mgr.markDirty();
				return (currentSelection == request.entity) ? static_cast<entt::entity>(fresh)
					: currentSelection;
			}
			LOG_WARN("Prefab revert failed (prefab file missing or invalid)");
			break;
		}
		case Kind::Unpack:
		{
			if (!valid(request.entity)) break;
			Prefab::unpack(scene, Entity(request.entity, &scene));
			mgr.markDirty();
			break;
		}
		case Kind::Instantiate:
		{
			Entity parent = valid(request.entity) ? Entity(request.parent, &scene) : Entity{};
			Entity e = Prefab::instantiate(scene, request.assetPath, parent);
			if (e.isValid())
			{
				mgr.markDirty();
				return static_cast<entt::entity>(e);
			}
			break;
		}
		case Kind::None: break;
		}
		return currentSelection;
	}

	bool consumeAssetsChanged()
	{
		const bool v = g_assetsChanged;
		g_assetsChanged = false;
		return v;
	}

	bool isPrefabPath(const std::string& assetPath)
	{
		const std::string ext = FaluEngine::Prefab::kExtension;
		if (assetPath.size() < ext.size()) return false;
		return std::equal(ext.rbegin(), ext.rend(), assetPath.rbegin(),
			[](char a, char b) {
				return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
	}

}
