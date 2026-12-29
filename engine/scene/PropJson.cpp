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

	template<int N>
	static void readVec(const json& v, float* o)
	{
		static const char* keys[4] = { "x","y","z","w" };
		if (v.is_array())
		{
			for (int i = 0; i < N && i < static_cast<int>(v.size()); ++i)
				if (v[i].is_number()) o[i] = v[i].get<float>();
		}
		else if (v.is_object())
		{
			for (int i = 0; i < N; ++i) o[i] = jf(v, keys[i], o[i]);
		}
	}

	/// @brief 登録したい情報をJsonにする
	/// @param f 
	/// @param p 
	/// @return 
	static json elementToJson(const FieldDesc& f, void* p)
	{
		switch (f.type)
		{
		case FieldType::Bool:		return *static_cast<bool*>(p);
		case FieldType::Int:		return *static_cast<int*>(p);
		case FieldType::UInt:		return *static_cast<uint32_t*>(p);
		case FieldType::Float:		return *static_cast<float*>(p);
		case FieldType::String:		return *static_cast<std::string*>(p);
		case FieldType::Asset:		return static_cast<AssetRef*>(p)->path;
		case FieldType::Entity:		return static_cast<EntityRef*>(p)->uuid;
		case FieldType::Vec2: {
			auto& v = *static_cast<glm::vec2*>(p); 
			return json::array({ v.x,v.y });
		}
		case FieldType::Vec3: {
			auto& v = *static_cast<glm::vec3*>(p); 
			return json::array({v.x,v.y,v.z});
		}
		case FieldType::Vec4: {
			auto& v = *static_cast<glm::vec4*>(p); 
			return json::array({ v.x,v.y,v.z,v.w});
		}
		case FieldType::Struct: {
			json o = json::object(); propsToJson(f.children, p, o); return o;
		}	
		}
		return nullptr;
	}

	/// @brief キーがない型の整合性を保つための関数
	/// @param f 
	/// @param p 
	/// @param v 
	static void elementFromJson(const FieldDesc& f, void* p, const json& v)
	{
		switch (f.type)
		{
		case FieldType::Bool:	if (v.is_boolean())	*static_cast<bool*>(p) = v.get<bool>(); break;
		case FieldType::Int:	if (v.is_number())	*static_cast<int*>(p) = v.get<int>(); break;
		case FieldType::UInt:	if (v.is_number())	*static_cast<uint32_t*>(p) = v.get<uint32_t>(); break;
		case FieldType::Float:	if (v.is_number())	*static_cast<float*>(p) = v.get<float>(); break;
		case FieldType::String: if (v.is_string())	*static_cast<std::string*>(p) = v.get<std::string>(); break;
		case FieldType::Asset:	if (v.is_string()) static_cast<AssetRef*>(p)->path = v.get<std::string>(); break;
		case FieldType::Entity:	if (v.is_number_integer()) static_cast<EntityRef*>(p)->uuid = v.get<uint64_t>(); break;
		case FieldType::Vec2:	readVec<2>(v, &static_cast<glm::vec2*>(p)->x); break;
		case FieldType::Vec3:	readVec<3>(v, &static_cast<glm::vec3*>(p)->x); break;
		case FieldType::Vec4:	readVec<4>(v, &static_cast<glm::vec4*>(p)->x); break;
		case FieldType::Struct: if (v.is_object()) propsFromJson(f.children, p, v); break;
		}
	}

	void propsToJson(const std::vector<FieldDesc>& fields, void* base, nlohmann::json& out)
	{
		if (!out.is_object()) out = json::object();
		for (auto& f : fields)
		{
			if (f.getter)
			{
				alignas(16) unsigned char buf[kPropertyBufferSize] = {};
				f.getter(base, buf);
				out[f.name] = elementToJson(f, buf);
				continue;
			}

			void* p = fieldPtr(f, base);
			if (f.isVector)
			{
				json arr = json::array();
				const size_t n = f.vecSize(p);
				for (size_t i = 0; i < n; ++i) arr.push_back(elementToJson(f, f.vecAt(p, i)));
				out[f.name] = std::move(arr);
			}
			else if (f.isArray)
			{
				json arr = json::array();
				for (uint32_t i = 0; i < f.count; ++i)
					arr.push_back(elementToJson(f, static_cast<char*>(p) + i * f.stride));
				out[f.name] = std::move(arr);
			}
			else if (f.type == FieldType::Struct && f.attr.flatten)
				propsToJson(f.children, p, out);
			else
				out[f.name] = elementToJson(f, p);
		}
	}

	void propsFromJson(const std::vector<FieldDesc>& fields, void* base, const nlohmann::json& in)
	{
		if (!in.is_object()) return;
		for (auto& f : fields)
		{
			if (f.getter)
			{
				auto it = in.find(f.name);
				if (it == in.end()) continue;
				alignas(16) unsigned char buf[kPropertyBufferSize] = {};
				f.getter(base, buf);
				elementFromJson(f, buf, *it);
				f.setter(base, buf);
				continue;
			}

			void* p = fieldPtr(f, base);
			if (f.type == FieldType::Struct && f.attr.flatten && !f.isArray)
			{
				propsFromJson(f.children, p, in);
				continue;
			}

			auto it = in.find(f.name);
			if (it == in.end()) continue;
			if (f.isVector)
			{
				if (!it->is_array()) continue;
				f.vecResize(p, 0);
				for (size_t i = 0; i < it->size(); ++i)
				{
					f.vecResize(p, i + 1);
					elementFromJson(f, f.vecAt(p, i), (*it)[i]);
				}
			}
			else if (f.isArray)
			{
				if (!it->is_array()) continue;
				for (uint32_t i = 0; i < f.count && i < it->size(); ++i)
					elementFromJson(f, static_cast<char*>(p) + i * f.stride, (*it)[i]);
			}
			else
				elementFromJson(f, p, *it);
		}
	}

	void remapEntityRefs(const std::vector<FieldDesc>& fields, void* base, const std::unordered_map<uint64_t, uint64_t>& uuidMap)
	{
		for (auto& f : fields)
		{
			if (f.getter || (f.type != FieldType::Entity && f.type != FieldType::Struct)) continue;
			void* p = fieldPtr(f, base);
			auto remapOne = [&](void* elem)
				{
					if (f.type == FieldType::Entity)
					{
						auto& ref = *static_cast<EntityRef*>(elem);
						if (auto it = uuidMap.find(ref.uuid); it != uuidMap.end()) ref.uuid = it->second;
					}
					else
					{
						remapEntityRefs(f.children, elem, uuidMap);
					}
				};
			if (f.isVector)
			{
				const size_t n = f.vecSize(p);
				for (size_t i = 0; i < n; ++i) remapOne(f.vecAt(p, i));
			}
			else if (f.isArray)
			{
				for (uint32_t i = 0; i < f.count; ++i) remapOne(static_cast<char*>(p) + i * f.stride);
			}
			else remapOne(p);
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
