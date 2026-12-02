#include "FaluEngine/NativeScriptRegistry.h"

namespace FaluEngine
{
	NativeScriptRegistry& NativeScriptRegistry::get()
	{
		static NativeScriptRegistry instance;
		return instance;
	}

	const std::vector<FieldDesc>& NativeScriptRegistry::getFields(const std::string& name)
	{
		static const std::vector<FieldDesc> kEmpty;
		if (auto it = m_fieldCache.find(name); it != m_fieldCache.end()) return it->second;

		auto f = m_factories.find(name);
		if (f == m_factories.end()) return kEmpty;

		std::vector<FieldDesc> fields;
		{
			PropCollector collector;
			std::unique_ptr<NativeScript> proto = f->second();
			if (proto) fields = collector.finish(static_cast<NativeScript*>(proto.get()));
		}
		return m_fieldCache.emplace(name, std::move(fields)).first->second;
	}
}
