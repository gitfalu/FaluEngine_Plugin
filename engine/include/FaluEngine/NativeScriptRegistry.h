#pragma once
#include <string>
#include <unordered_map>
#include <functional>
#include <memory>
#include <vector>
#include <FaluEngine/EngineExport.h>
#include "NativeScript.h"
#include "Prop.h"

namespace FaluEngine
{
	class FALU_CORE_API NativeScriptRegistry
	{
	public:
		using FactoryFn = std::function<std::unique_ptr<NativeScript>()>;

		static NativeScriptRegistry& get();
		

		void registerScript(const std::string& name, FactoryFn factory)
		{
			m_factories[name] = std::move(factory);
			m_fieldCache.erase(name);
		}

		std::unique_ptr<NativeScript> create(const std::string& name)
		{
			auto it = m_factories.find(name);
			return it != m_factories.end() ? it->second() : nullptr;
		}

		std::vector<std::string> getRegisteredNames() const
		{
			std::vector<std::string> names;
			names.reserve(m_factories.size());
			for (auto& [name, fn] : m_factories) names.push_back(name);
			return names;
		}

		[[nodiscard]] std::vector < std::pair < std::string, FactoryFn>> exportAll() const
		{
			std::vector<std::pair<std::string, FactoryFn>> result;
			result.reserve(m_factories.size());
			for (auto& [name, fn] : m_factories)
				result.emplace_back(name, fn);
			return result;
		}

		void clear() { m_factories.clear(); m_fieldCache.clear(); }

		/// @brief スクリプト内のFALU_PROPの一覧を取得
		/// @param name 
		/// @return 
		const std::vector<FieldDesc>& getFields(const std::string& name);
	private:
		std::unordered_map<std::string, FactoryFn> m_factories;
		std::unordered_map<std::string, std::vector<FieldDesc>> m_fieldCache;
	};


	#define REGISTER_NATIVE_SCRIPT(TypeName) \
		namespace { \
			struct TypeName##Registrar { \
				TypeName##Registrar() { \
					FaluEngine::NativeScriptRegistry::get().registerScript( \
						#TypeName, []() { return std::make_unique<TypeName>(); }); \
				}\
			}; \
			static TypeName##Registrar g_##TypeName##_registrar; \
		}
}
