#include "FaluEngine/ComponentRegistry.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/PropJson.h"
#include "core/Logger.h"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace FaluEngine
{
	using json = nlohmann::json;

	ComponentRegistry& ComponentRegistry::get()
	{
		static ComponentRegistry s_instance;
		return s_instance;
	}

	void ComponentRegistry::registerComponent(ComponentDesc desc)
	{
		for (auto& d : m_descs)
		{
			if (d.typeId == desc.typeId || d.key == desc.key)
			{
				LOG_WARN("ComponentRegistry: '{}' は登録済みのため上書きします", desc.key);
				d = std::move(desc);
				return;
			}
		}
		// 静的初期化の順序はファイル間で不安定なのでorderで並びを固定
		const auto pos = std::upper_bound(m_descs.begin(), m_descs.end(), desc.order,
			[](int order, const ComponentDesc& d) { return order < d.order; });
		m_descs.insert(pos, std::move(desc));
	}

	void ComponentRegistry::unregisterByOwner(void* owner)
	{
		if (!owner) return;
		m_descs.erase(std::remove_if(m_descs.begin(), m_descs.end(),
			[owner](const ComponentDesc& d) {return d.owner == owner; }), m_descs.end());
	}

	const ComponentDesc* ComponentRegistry::findByKey(const std::string& key) const
	{
		for (auto& d : m_descs) if (d.key == key) return &d;
		return nullptr;
	}

	const ComponentDesc* ComponentRegistry::findByType(entt::id_type typeId) const
	{
		for (auto& d : m_descs) if (d.typeId == typeId) return &d;
		return nullptr;
	}

	void ComponentRegistry::serializeEntity(entt::registry& reg, entt::entity e, nlohmann::json& entityJson) const
	{
		for (auto& d : m_descs)
		{
			if (!d.has(reg, e)) continue;
			toJson(d, d.getRaw(reg, e), entityJson[d.key]);
		}

	}

	void ComponentRegistry::deserializeEntity(Scene& scene, entt::entity e, const nlohmann::json& entityJson) const
	{
		auto& reg = scene.registry();
		for (auto& d : m_descs)
		{
			auto it = entityJson.find(d.key);
			if (it == entityJson.end() || !it->is_object()) continue;
			void* comp = d.emplaceDefault(reg, e);
			fromJson(d, comp, *it);
			if (d.onLoaded) d.onLoaded(scene, e);
		}
	}

	void ComponentRegistry::addComponent(Scene& scene, entt::entity e, const ComponentDesc& d) const
	{
		auto& reg = scene.registry();
		if (d.has(reg, e)) return;
		ensureRequirements(scene, e, d);
		if (d.addFromMenu)d.addFromMenu(scene, e);
		else d.emplaceDefault(reg, e);
	}

	void ComponentRegistry::ensureRequirements(Scene& scene, entt::entity e, const ComponentDesc& d) const
	{
		for (auto& r : d.required)
			if (r.ensure) r.ensure(scene, e);
	}

	void ComponentRegistry::ensureOne(Scene& scene, entt::entity e, entt::id_type typeId, const std::function<void(entt::registry&, entt::entity)>& emplaceFn) const
	{
		auto& reg = scene.registry();
		if (auto* d = findByType(typeId))
		{
			if (!d->has(reg, e)) addComponent(scene, e, *d);
		}
		else
		{
			emplaceFn(reg, e);
		}
	}

	const ComponentDesc* ComponentRegistry::findDependent(entt::registry& reg, entt::entity e, entt::id_type typeId) const
	{
		for (auto& d : m_descs)
		{
			if (d.typeId == typeId || !d.has(reg, e))continue;
			for (auto& r : d.required)
				if (r.typeId == typeId) return &d;
		}
		return nullptr;
	}

	void ComponentRegistry::toJson(const ComponentDesc& d, void* comp, nlohmann::json& out) const
	{
		out = json::object();
		propsToJson(d.fields, comp, out);
		if (d.extraToJson) d.extraToJson(comp, out);
	}

	void ComponentRegistry::fromJson(const ComponentDesc& d, void* comp, const nlohmann::json& in) const
	{
		propsFromJson(d.fields, comp, in);
		if (d.extraFromJson) d.extraFromJson(comp, in);
	}
}
