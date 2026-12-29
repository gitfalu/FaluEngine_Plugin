/*****************************************************************//**
 * \file   ComponentRegistry.h
 * \brief  コンポーネント登録を一元化するためのヘッダ
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <entt/entt.hpp>
#include <nlohmann/json_fwd.hpp>
#include <glm/glm.hpp>
#include <FaluEngine/EngineExport.h>
#include <FaluEngine/Prop.h>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

namespace FaluEngine
{
	class Scene;

	struct RequiredComponent
	{
		entt::id_type typeId = 0;
		std::function<void(Scene&, entt::entity)> ensure;
	};

	struct ComponentDesc
	{
		std::string key;
		std::string displayName;
		std::string category;
		std::string menuName;
		int order = 1000;
		bool removable = true;
		bool showInInspector = true;
		entt::id_type typeId = 0;
		void* owner = nullptr;
		std::vector<FieldDesc> fields;
		std::vector<RequiredComponent> required;

		std::function<bool(entt::registry&, entt::entity)> has;
		std::function<void* (entt::registry&, entt::entity)> getRaw;
		std::function<void* (entt::registry&, entt::entity)> emplaceDefault;

		std::function<void(entt::registry&, entt::entity)> remove;
		std::function<void(Scene&, entt::entity)> addFromMenu;
		bool showInMenu = true; // AddComponentメニューに表示するか否か

		std::function<void(void*, nlohmann::json&)> extraToJson;
		std::function<void(void*, const nlohmann::json&)> extraFromJson;

		std::function<void(Scene&, entt::entity)> onLoaded;
	};

	class FALU_SCENE_API ComponentRegistry
	{
	public:

		static ComponentRegistry& get();

		void registerComponent(ComponentDesc desc);
		void unregisterByOwner(void* owner);

		const std::vector<ComponentDesc>& all() const { return m_descs; }
		const ComponentDesc* findByKey(const std::string& key) const;
		const ComponentDesc* findByType(entt::id_type typeId) const;

		void serializeEntity(entt::registry& reg, entt::entity e, nlohmann::json& entityJson) const;

		void deserializeEntity(Scene& scene, entt::entity e, const nlohmann::json& entityJson) const;

		void addComponent(Scene& scene, entt::entity e, const ComponentDesc& d) const;

		void ensureRequirements(Scene& scene, entt::entity e, const ComponentDesc& d) const;

		void ensureOne(Scene& scene, entt::entity e, entt::id_type typeId,
			const std::function<void(entt::registry&, entt::entity)>& emplaceFn) const;

		const ComponentDesc* findDependent(entt::registry& reg, entt::entity e, entt::id_type typeId) const;

		void toJson(const ComponentDesc& d, void* comp, nlohmann::json& out) const;
		void fromJson(const ComponentDesc& d, void* comp, const nlohmann::json& in)const;
	private:
		std::vector<ComponentDesc> m_descs;
	};

	template<typename T>
	class ComponentBuilder
	{
	public:
		ComponentBuilder(const char* key, const char* displayName, const char* category, void* owner = nullptr)
		{
			m_desc.key = key;
			m_desc.displayName = displayName;
			m_desc.category = category;
			m_desc.owner = owner;
			m_desc.typeId = entt::type_hash<T>::value();
			m_desc.has = [](entt::registry& r, entt::entity e) {
				return r.all_of<T>(e);
				};
			m_desc.getRaw = [](entt::registry& r, entt::entity e) -> void* {
				return r.try_get<T>(e);
				};
			m_desc.emplaceDefault = [](entt::registry& r, entt::entity e)->void* {
				return &r.emplace_or_replace<T>(e);
				};
			m_desc.remove = [](entt::registry& r, entt::entity e) {
				r.remove<T>(e);
				};
		}

		ComponentBuilder& extraJson(std::function<void(T&, nlohmann::json&)> to,
			std::function<void(T&, const nlohmann::json&)> from)
		{
			m_desc.extraToJson = [to](void* c, nlohmann::json& j) {to(*static_cast<T*>(c), j); };
			m_desc.extraFromJson = [from](void* c, const nlohmann::json& j) { from(*static_cast<T*>(c),j); };
			return *this;
		}

		/// @brief AddComponentメニューに出さないようにする
		/// @return 
		ComponentBuilder& hideFromMenu() { m_desc.showInMenu = false; return *this; }

		template<typename... Req>
		ComponentBuilder& requireComponents()
		{
			(m_desc.required.push_back({ entt::type_hash<Req>::value(),
				[](Scene& scnee,entt::entity e) {ensureOne<Req>(scnee,e); } }), ...);
			return *this;
		}

		ComponentBuilder& order(int o) { m_desc.order = o; return *this; }
		ComponentBuilder& menuName(const char* n) { m_desc.menuName = n; return *this; }
		ComponentBuilder& notRemovable() { m_desc.removable = false; return *this; }
		ComponentBuilder& hideFromInspector() { m_desc.showInInspector = false; return *this; }

		template<typename C ,typename M>
		FieldDesc& field(const char* name, M C::* member, const FieldAttr& attr = {}, const char* label = "")
		{
			static_assert(std::is_base_of_v<C, T>, "T のメンバではありません");
			T probe{};
			FieldDesc d;
			d.name = name;
			d.label = label;
			d.attr = attr;
			d.offset = reinterpret_cast<const char*>(&(probe.*member)) - reinterpret_cast<const char*>(&probe);
			if constexpr (std::is_enum_v<M>)
			{
				static_assert(sizeof(M) == sizeof(int), "enum は int サイズのみ対応");
				d.type = FieldType::Int;
			}
			else d.type = detail::fieldTypeOf<M>();
			m_desc.fields.push_back(std::move(d));
			return m_desc.fields.back();
		}

		template<typename V,typename Get,typename Set>
		FieldDesc& property(const char* name, Get get, Set set, const FieldAttr& attr = {}, const char* label = "")
		{
			static_assert(std::is_trivially_copyable_v<V> && sizeof(V) <= kPropertyBufferSize, "未対応の型");
			FieldDesc d;
			d.name = name;
			d.label = label;
			d.attr = attr;
			d.type = detail::fieldTypeOf<V>();
			d.getter = [get](void* c, void* out) { *static_cast<V*>(out) = get(*static_cast<T*>(c)); };
			d.setter = [set](void* c, const void* in) { set(*static_cast<T*>(c), *static_cast<const V*>(in)); };
			m_desc.fields.push_back(std::move(d));
			return m_desc.fields.back();
		}

		ComponentBuilder& onAdd(std::function<void(Scene&, entt::entity)>f)
		{
			m_desc.addFromMenu = std::move(f); return *this;
		}

		ComponentBuilder& onLoaded(std::function<void(Scene&, entt::entity)>f)
		{
			m_desc.onLoaded = std::move(f); return *this;
		}

		ComponentDesc& desc() { return m_desc; }
	private:
		template<typename R>
		static void ensureOne(Scene& scene, entt::entity e);

		ComponentDesc m_desc;
	};

	template<typename T>
	template<typename R>
	void ComponentBuilder<T>::ensureOne(Scene& scene, entt::entity e)
	{
		ComponentRegistry::get().ensureOne(scene, e, entt::type_hash<R>::value(),
			[](entt::registry& reg, entt::entity ent) {if (!reg.all_of<R>(ent)) reg.emplace<R>(ent); });
	}

	template<typename T>
	struct ComponentRegistrar
	{
		ComponentRegistrar(const char* key, const char* displayName, const char* category,
			const std::function<void(ComponentBuilder<T>&)> setup = {}, void* owner = nullptr)
		{
			ComponentBuilder<T> b(key, displayName, category, owner);
			b.desc().fields = collectProps<T>();
			if (setup) setup(b);
			ComponentRegistry::get().registerComponent(std::move(b.desc()));
		}
	};
}

#define FALU_REGISTER_COMPONENT(Type,Key,Display,Category, ...) \
	static ::FaluEngine::ComponentRegistrar<Type> s_falu_register_##Type(Key, Display, Category, ##__VA_ARGS__)
