#include "ComponentFieldUI.h"
#include "FaluEngine/ComponentRegistry.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Localization.h"
#include "scene/SceneManager.h"
#include "core/Logger.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

namespace Editor
{
	using namespace FaluEngine;

	static std::string prettify(const std::string& s)
	{
		std::string out;
		for (size_t i = 0; i < s.size(); ++i)
		{
			char c = s[i];
			if (i == 0) { out += (char)std::toupper((unsigned char)c); continue; }
			if (std::isupper((unsigned char)c)) out += ' ';
			out += c;
		}
		return out;
	}

	static bool drawOneField(const FieldDesc& f, void* p)
	{
		bool changed = false;
		const FieldAttr& a = f.attr;
		const bool ranged = a.min < a.max;
		const std::string label = prettify(f.name);
		const char* lbl = TR(label.c_str());

		if (a.readOnly) ImGui::BeginDisabled();
		switch (f.type)
		{
		case FieldType::Bool:
			changed |= ImGui::Checkbox(lbl, static_cast<bool*>(p));
			break;
		case FieldType::Int:
			if (a.items) { changed |= ImGui::Combo(lbl, static_cast<int*>(p), a.items); break; }
			changed |= ImGui::DragInt(lbl, static_cast<int*>(p), a.speed > 0 ? a.speed : 1.0f,
				ranged ? (int)a.min : 0, ranged ? (int)a.max : 0);
			break;
		case FieldType::UInt:
		{
			int v = static_cast<int>(*static_cast<uint32_t*>(p));
			if (ImGui::DragInt(lbl, &v, a.speed > 0 ? a.speed : 1.0f,
				ranged ? (int)a.min : 0, ranged ? (int)a.max : 0))
			{
				*static_cast<uint32_t*>(p) = static_cast<uint32_t>(std::max(v, 0));
				changed = true;
			}
			break;
		}
		case FieldType::Float:
			changed |= ImGui::DragFloat(lbl, static_cast<float*>(p),
				a.speed > 0 ? a.speed : (ranged ? (a.max - a.min) / 200.0f : 0.01f),
				a.min, ranged ? a.max : 0.0f);
			break;
		case FieldType::Vec2:
			changed |= ImGui::DragFloat2(lbl, static_cast<float*>(p), a.speed > 0 ? a.speed : 0.01f);
			break;
		case FieldType::Vec3:
			changed |= a.color ? ImGui::ColorEdit3(lbl, static_cast<float*>(p))
				: ImGui::DragFloat3(lbl, static_cast<float*>(p), a.speed > 0 ? a.speed : 0.01f);
			break;
		case FieldType::Vec4:
			changed |= a.color ? ImGui::ColorEdit4(lbl, static_cast<float*>(p))
				: ImGui::DragFloat4(lbl, static_cast<float*>(p), a.speed > 0 ? a.speed : 0.01f);
			break;
		case FieldType::String:
		{
			auto& str = *static_cast<std::string*>(p);
			char buf[512];
			strncpy_s(buf, str.c_str(), sizeof(buf));
			if (ImGui::InputText(lbl, buf, sizeof(buf))) { str = buf; changed = true; }
			break;
		}
		}

		if (a.readOnly) ImGui::EndDisabled();
		if (a.tooltip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", a.tooltip);
		return changed;
	}

	static bool drawField(const FieldDesc& f, void* p);

	static bool drawChildren(const FieldDesc& f, void* p) { return drawFields(f.children, p); }

	static bool drawField(const FieldDesc& f, void* p)
	{
		bool changed = false;
		const std::string label = prettify(f.name);

		if (f.isArray)
		{
			if (ImGui::TreeNodeEx(TR(label.c_str()), ImGuiTreeNodeFlags_DefaultOpen))
			{
				const std::size_t n = f.isVector ? f.vecSize(p) : f.count;
				for (std::size_t i = 0; i < n; ++i)
				{
					void* elem = f.isVector ? f.vecAt(p,i) : static_cast<char*>(p) + i * f.stride;
					ImGui::PushID(static_cast<int>(i));
					const std::string idx = "[" + std::to_string(i) + "]";
					if (f.type == FieldType::Struct)
					{
						if (ImGui::TreeNodeEx(idx.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
						{
							changed |= drawChildren(f, elem);
							ImGui::TreePop();
						}
					}
					else
					{
						FieldDesc e = f;
						e.name = idx; e.isArray = false; e.isVector = false;
						changed |= drawOneField(e, elem);
					}
					ImGui::PopID();
				}
				if (f.isVector)
				{
					if (ImGui::Button(TR("Add"))) { f.vecResize(p, n + 1); changed = true; }
					ImGui::SameLine();
					if (ImGui::Button(TR("Remove Last")) && n > (std::max<std::size_t>)(f.attr.minCount, 0))
					{
						f.vecResize(p, n - 1);
						changed = true;
					}
				}
				ImGui::TreePop();
			}
			return changed;
		}

		if (f.type == FieldType::Struct)
		{
			if (f.attr.flatten) return drawChildren(f, p);
			if (ImGui::TreeNodeEx(TR(label.c_str()), ImGuiTreeNodeFlags_DefaultOpen))
			{
				changed |= drawChildren(f, p);
				ImGui::TreePop();
			}
			return changed;
		}
		return drawOneField(f, p);
	}

	
	bool drawFields(const std::vector<FaluEngine::FieldDesc>& fields, void* base)
	{
		bool changed = false;
		const char* openGroup = nullptr;
		bool groupOpen = false;

		auto sameGroup = [](const char* x, const char* y)
			{
				if (!x || !y) return x == y;
				return std::strcmp(x, y) == 0;
			};

		for (auto& f : fields)
		{
			if (f.attr.hidden) continue;
			if (!sameGroup(f.attr.group, openGroup))
			{
				if (openGroup && groupOpen) ImGui::TreePop();
				openGroup = f.attr.group;
				groupOpen = false;
				if (openGroup)
					groupOpen = ImGui::TreeNodeEx(TR(openGroup), ImGuiTreeNodeFlags_DefaultOpen);
			}
			if (openGroup && !groupOpen) continue;

			ImGui::PushID(f.name.c_str());
			changed |= drawField(f, fieldPtr(f, base));
			ImGui::PopID();
		}
		if (openGroup && groupOpen) ImGui::TreePop();

		return changed;
	}

	bool drawComponentFields(const FaluEngine::ComponentDesc& desc, void* component)
	{
		return drawFields(desc.fields, component);
	}

	bool canRemoveComponent(FaluEngine::Scene* scene, entt::entity entity, entt::id_type typeId, const char* label)
	{
		if (auto* dep = ComponentRegistry::get().findDependent(scene->registry(), entity, typeId))
		{
			LOG_WARN("{} は {} に必要なため削除できません(先に {} を削除してください)", label, dep->displayName, dep->displayName);
			return false;
		}
		return true;
	}

	void drawRegistryComponents(FaluEngine::Scene* scene, entt::entity entity, const std::function<bool(entt::id_type)>& skip)
	{
		auto& reg = scene->registry();
		for (auto& d : ComponentRegistry::get().all())
		{
			if (skip && skip(d.typeId)) continue;
			if (!d.has(reg, entity)) continue;

			ImGui::PushID(static_cast<int>(d.typeId));
			bool keepOpen = true;
			const bool opened = ImGui::CollapsingHeader(TR(d.displayName.c_str()), &keepOpen,
				ImGuiTreeNodeFlags_DefaultOpen);
			if (!keepOpen)
			{
				if (canRemoveComponent(scene, entity, d.typeId, d.displayName.c_str()))
				{
					d.remove(reg, entity);
					SceneManager::get().markDirty();
				}
			}
			else if (opened)
			{
				if (drawComponentFields(d, d.getRaw(reg, entity)))
					SceneManager::get().markDirty();
			}
			ImGui::PopID();
		}
	}

	void drawRegistryAddMenu(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& reg = scene->registry();
		static char search[64] = {};
		if (ImGui::IsWindowAppearing())
		{
			search[0] = '\0';
			ImGui::SetKeyboardFocusHere();
		}
		ImGui::SetNextItemWidth(220.0f);
		ImGui::InputTextWithHint("##CompSearch", TR("Search component..."), search, sizeof(search));
		
		auto lower = [](std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; };
		const std::string q = lower(search);

		auto add = [&](const ComponentDesc& d)
			{
				ComponentRegistry::get().addComponent(*scene, entity, d);
				SceneManager::get().markDirty();
				ImGui::CloseCurrentPopup();
			};

		if (!q.empty())
		{
			for (auto& d : ComponentRegistry::get().all())
			{
				if (d.showInMenu || d.has(reg, entity)) continue;
				if (lower(d.displayName).find(q) == std::string::npos &&
					lower(d.category).find(q) == std::string::npos) continue;
				if (ImGui::MenuItem(TR(d.displayName.c_str()))) { add(d); break; }
			}
			return;
		}

		std::vector<std::string> cats;
		for (auto& d : ComponentRegistry::get().all())
			if (std::find(cats.begin(), cats.end(), d.category) == cats.end()) cats.push_back(d.category);

		for (auto& cat : cats)
		{
			if (!ImGui::BeginMenu(TR(cat.c_str()))) continue;
			for (auto& d : ComponentRegistry::get().all())
			{
				if (!d.showInMenu || d.category != cat || d.has(reg, entity)) continue;
				if (ImGui::MenuItem(TR(d.displayName.c_str()))) { add(d); break; }
			}
			ImGui::EndMenu();
		}
	}

}
