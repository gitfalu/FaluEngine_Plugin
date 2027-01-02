#include "ComponentActions.h"
#include "FaluEngine/PropJson.h"
#include <string>

namespace Editor::ComponentActions
{
	using namespace FaluEngine;
	using json = nlohmann::json;

	namespace
	{
		struct Clipboard { std::string key; json values; };
		Clipboard s_clipboard;
	}

	json defaultValues(const FaluEngine::ComponentDesc& desc)
	{
		entt::registry scratch;
		const entt::entity e = scratch.create();
		void* component = desc.emplaceDefault(scratch, e);
		return currentValues(desc, component);
	}

	json currentValues(const FaluEngine::ComponentDesc& desc, void* component)
	{
		json out = json::object();
		propsToJson(desc.fields, component, out);
		return out;
	}

	bool applyField(const FaluEngine::FieldDesc& field, void* base, const nlohmann::json& values)
	{
		const auto it = values.find(field.name);
		if (it == values.end()) return false;

		const std::vector<FieldDesc> one{ field };
		json before = json::object();
		propsToJson(one, base, before);
		if (before[field.name] == *it) return false;

		propsFromJson(one, base, values);
		if (field.onChanged) field.onChanged(base);
		return true;
	}

	bool applyValues(const FaluEngine::ComponentDesc& desc, void* component, const nlohmann::json& values)
	{
		bool changed = false;

		for (const auto& f : desc.fields)
		{
			if (f.attr.hidden || f.attr.readOnly) continue;
			if (f.visibleIf && !f.visibleIf(component)) continue;
			changed |= applyField(f, component, values);
		}
		return changed;
	}

	void copy(const FaluEngine::ComponentDesc& desc, void* component)
	{
		s_clipboard = { desc.key,currentValues(desc,component) };
	}

	bool canPaste(const FaluEngine::ComponentDesc& desc)
	{
		return s_clipboard.key == desc.key;
	}

	bool paste(const FaluEngine::ComponentDesc& desc, void* component)
	{
		return canPaste(desc) && applyValues(desc, component, s_clipboard.values);
	}

}
