#include "FaluEngine/PropJson.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/NativeScriptRegistry.h"
#include "core/Logger.h"
#include <nlohmann/json.hpp>

namespace FaluEngine
{
	using json = nlohmann::json;

	static float jf(const json& j, const char* k, float def)
	{
		auto it = j.find(k);
		return (it != j.end() && it->is_number()) ? it->get<float>() : def;
	}

	static json elementToJson(const FieldDesc& f, void* p)
	{
		switch (f.type)
		{
		case FieldType::Bool: return *static_cast<bool*>(p);
		case FieldType::Int: return *static_cast<int*>(p);
		case FieldType::UInt:return *static_cast<uint32_t*>(p);
		case FieldType::Float: return *static_cast<float*>(p);
		case FieldType::String: return *static_cast<std::string*>(p);
		case FieldType::Vec2: {
			auto& v = *static_cast<glm::vec2*>(p); return { {"x",v.x},{"y",v.y} };
		}
		case FieldType::Vec3: {
			auto& v = *static_cast<glm::vec3*>(p); return { {"x",v.x},{"y",v.y},{"z",v.z} };
		}
		case FieldType::Vec4: {
			auto& v = *static_cast<glm::vec4*>(p); return { {"x",v.x},{"y",v.y},{"z",v.z},{"w",v.w}};
		}
		case FieldType::Struct: {
			json o = json::object(); propsToJson(f.children, p, o); return o;
		}	
		}
		return nullptr;
	}

	static void elementFromJson(const FieldDesc& f, void* p, const json& v)
	{
		switch (f.type)
		{
		case FieldType::Bool: if (v.is_boolean()) *static_cast<bool*>(p) = v.get<bool>(); break;
		case FieldType::Int: if (v.is_number()) *static_cast<int*>(p) = v.get<int>(); break;
		case FieldType::UInt: if (v.is_number()) *static_cast<uint32_t*>(p) = v.get<uint32_t>(); break;
		case FieldType::Float: if (v.is_number()) *static_cast<float*>(p) = v.get<float>(); break;
		case FieldType::String: if (v.is_string()) *static_cast<std::string*>(p) = v.get<std::string>(); break;
		case FieldType::Vec2: if (v.is_object()) {
			auto& o = *static_cast<glm::vec2*>(p); o.x = jf(v, "x", o.x); o.y = jf(v, "y", o.y);
		} break;
		case FieldType::Vec3: if (v.is_object()) {
			auto& o = *static_cast<glm::vec3*>(p); o.x = jf(v, "x", o.x); o.y = jf(v, "y", o.y); o.z = jf(v, "z", o.z);
		} break;
		case FieldType::Vec4: if (v.is_object()) {
			auto& o = *static_cast<glm::vec4*>(p); o.x = jf(v, "x", o.x); o.y = jf(v, "y", o.y); o.z = jf(v, "z", o.z); o.w = jf(v, "w", o.w);
		} break;
		case FieldType::Struct: if (v.is_object()) propsFromJson(f.children, p, v); break;
		}
	}

	void propsToJson(const std::vector<FieldDesc>& fields, void* base, nlohmann::json& out)
	{
		if (!out.is_object()) out = json::object();
		for (auto& f : fields)
		{
			void* p = fieldPtr(f, base);
			if (!f.isArray) { out[f.name] = elementToJson(f, p); continue; }
			json arr = json::array();
			for (uint32_t i = 0; i < f.count; ++i)
				arr.push_back(elementToJson(f, static_cast<char*>(p) + i * f.stride));
			out[f.name] = std::move(arr);
		}
	}

	void propsFromJson(const std::vector<FieldDesc>& fields, void* base, const nlohmann::json& in)
	{
		if (!in.is_object()) return;
		for (auto& f : fields)
		{
			auto it = in.find(f.name);
			if (it == in.end()) continue;
			void* p = fieldPtr(f, base);
			if (!f.isArray) { elementFromJson(f, p, *it); continue; }
			if (!it->is_array()) continue;
			for (uint32_t i = 0; i < f.count && i < it->size(); ++i)
				elementFromJson(f, static_cast<char*>(p) + i * f.stride, (*it)[i]);
		}
	}

	void loadScriptFields(const NativeScriptComponent& nsc, NativeScript& script)
	{
		if (nsc.scriptFields.empty() || nsc.scriptName.empty()) return;
		const auto& fields = NativeScriptRegistry::get().getFields(nsc.scriptName);
		if (fields.empty()) return;
		auto j = json::parse(nsc.scriptFields, nullptr,/*allow_exceptions*/ false);
		if (j.is_discarded()) { LOG_WARN("NativeScript '{}': 保存されたフィールド値を読めませんでした", nsc.scriptName); return; }
		propsFromJson(fields, &script, j);
	}
	
	void storeScriptFields(NativeScriptComponent& nsc, NativeScript& script)
	{
		const auto& fields = NativeScriptRegistry::get().getFields(nsc.scriptName);
		if (fields.empty()) { nsc.scriptFields.clear(); return; }
		json j = json::object();
		propsToJson(fields, &script, j);
		nsc.scriptFields = j.dump();

		return void();
	}
}
