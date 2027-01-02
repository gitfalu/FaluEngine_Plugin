#include "ComponentFieldUI.h"
#include "ComponentActions.h"
#include "PropertyLayout.h"
#include "FaluEngine/PropJson.h"
#include "FaluEngine/ComponentRegistry.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/Entity.h"
#include "core/PathResolver.h"
#include "asset/loaders/PrimitiveMeshBuilder.h"
#include "FaluEngine/Localization.h"
#include "scene/SceneManager.h"
#include "core/Logger.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <functional>
#include <vector>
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

	//======= アセット/Entity参照欄
	static Scene* g_fieldScene = nullptr;

	static const char* assetKindName(AssetKind k)
	{
		switch (k)
		{
		case FaluEngine::AssetKind::Mesh: return "Mesh";
		case FaluEngine::AssetKind::Texture: return "Texture";
		case FaluEngine::AssetKind::Material: return "Material";
		case FaluEngine::AssetKind::Prefab: return "Prefab";
		case FaluEngine::AssetKind::Scene: return "Scene";
		case FaluEngine::AssetKind::Audio: return "Audio";
		case FaluEngine::AssetKind::Script: return "Script";
		case FaluEngine::AssetKind::Sprite: return "Sprite";
		case FaluEngine::AssetKind::SpriteClip: return "SpriteClip";
		case FaluEngine::AssetKind::AnimationClip: return "AnimationClip";
		default: return "Asset";
		}
	}

	struct RefRowResult { bool openPicker = false; bool cleared = false; };

	static RefRowResult drawRefRow(const std::string& shown, const std::string& tooltip, bool warn,
		const char* payloadType, const std::function<bool(const ImGuiPayload*)>& acceptable,
		const std::function<void(const ImGuiPayload*)>& onDrop, bool canClear)
	{
		RefRowResult r;
		const ImGuiStyle& st = ImGui::GetStyle();
		const float clearW = ImGui::GetFrameHeight();
		const float fieldW = (std::max)(ImGui::CalcItemWidth() - clearW - st.ItemInnerSpacing.x, 20.0f);

		if (warn) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.7f, 0.2f, 1.0f));
		if (ImGui::Button((shown + "##field").c_str(), ImVec2(fieldW, 0.0f))) r.openPicker = true;
		if (warn) ImGui::PopStyleColor();
		const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
		if (!tooltip.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tooltip.c_str());

		if (ImGui::BeginDragDropTarget())
		{
			const ImGuiDragDropFlags flags = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
			if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(payloadType, flags))
			{
				if (acceptable && acceptable(pl))
				{
					ImGui::GetWindowDrawList()->AddRect(rmin, rmax, IM_COL32(120, 200, 255, 255), 2.0f, 0, 2.0f);
					if (pl->IsDelivery()) onDrop(pl);
				}
			}
			ImGui::EndDragDropTarget();
		}

		ImGui::SameLine(0.0f, st.ItemInnerSpacing.x);
		if (!canClear) ImGui::BeginDisabled();
		if (ImGui::Button("x##Clear", ImVec2(clearW, 0.0f))) r.cleared = true;
		if (!canClear) ImGui::EndDisabled();
		return r;
	}

	static std::string tolower(std::string s)
	{
		for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return s;
	}

	static std::vector<std::string> scanAssets(AssetKind kind)
	{
		std::vector<std::string> out;
		std::error_code ec;
		const std::filesystem::path root = PathResolver::getAssetRoot();
		if (!std::filesystem::exists(root, ec))return out;
		for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
			!ec && it != end; it.increment(ec))
		{
			if (!it->is_regular_file(ec)) continue;
			const std::string assetPath = PathResolver::toAssetPath(it->path());
			if (assetKindMatches(kind, assetPath)) out.push_back(assetPath);
		}
		std::sort(out.begin(), out.end());
		return out;
	}

	static bool isMissingAsset(const std::string& path)
	{
		if (path.empty() || isBuiltinMeshPath(path)) return false;
		std::error_code ec;
		return !std::filesystem::exists(PathResolver::resolve(path), ec);
	}

	static bool drawAssetField(const char* label, AssetKind kind, AssetRef& ref)
	{
		bool changed = false;
		ImGui::PushID(label);

		const bool has = !ref.path.empty();
		const std::string shown = has ? std::filesystem::path(ref.path).filename().string()
			: std::string(TR("(None)")) + " (" + assetKindName(kind) + ")";

		const bool missing = isMissingAsset(ref.path);
		auto r = drawRefRow(shown, missing ? "File not found: " + ref.path : ref.path,missing, "ASSET_PATH",
			[&](const ImGuiPayload* pl) {return assetKindMatches(kind, static_cast<const char*>(pl->Data)); },
			[&](const ImGuiPayload* pl) {ref.path = PathResolver::normalizeAssetPath(static_cast<const char*>(pl->Data)); changed = true; },
			has);
		if (r.cleared) { ref.path.clear(); changed = true; }

		static std::vector<std::string> s_assets;
		static char s_filter[128] = {};
		if (r.openPicker)
		{
			s_assets = scanAssets(kind);
			// 組み込みプリミティブはファイルが無いので一覧に足す
			if (kind == AssetKind::Mesh)
			{
				for (PrimitiveType t : {PrimitiveType::Cube, PrimitiveType::Sphere, PrimitiveType::Capsule,
					PrimitiveType::Cylinder, PrimitiveType::Plane})
					s_assets.push_back(builtinMeshPath(t));
			}

			s_filter[0] = '\0';
			ImGui::OpenPopup("##assetPicker");
		}
		if (ImGui::BeginPopup("##assetPicker"))
		{
			if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
			ImGui::SetNextItemWidth(260.0f);
			ImGui::InputTextWithHint("##filter", TR("Search..."), s_filter, sizeof(s_filter));
			ImGui::Separator();
			ImGui::BeginChild("##list", ImVec2(300.0f, 220.0f));
			const std::string needle = tolower(s_filter);
			for (const auto& path : s_assets)
			{
				if (!needle.empty() && tolower(path).find(needle) == std::string::npos)continue;
				if (ImGui::Selectable(path.c_str(), path == ref.path))
				{
					ref.path = path;
					changed = true;
					ImGui::CloseCurrentPopup();
				}
			}
			ImGui::EndChild();
			ImGui::EndPopup();
		}

		ImGui::PopID();
		return changed;
	}

	static bool drawEntityField(const char* label, EntityRef& ref)
	{
		bool changed = false;
		ImGui::PushID(label);

		Scene* scene = g_fieldScene;
		std::string shown;
		bool missing = false;
		if (!ref.isSet()) shown = std::string(TR("(None)")) + " (Entity)";
		else if (scene)
		{
			Entity e = scene->findEntityByUUID(ref.uuid);
			if (e.isValid()) shown = scene->registry().get<TagComponent>(static_cast<entt::entity>(e)).name;
			else { shown = TR("(Missing"); missing = true; }
		}
		else shown = "(Entity)";

		auto r = drawRefRow(shown, ref.isSet() ? "uuid: " + std::to_string(ref.uuid) : std::string(), missing, "ENTITY_DRAG",
			[&](const ImGuiPayload* pl) {
				if (!scene || pl->DataSize != sizeof(entt::entity)) return false;
				const entt::entity e = *static_cast<const entt::entity*>(pl->Data);
				return scene->registry().valid(e) && scene->registry().all_of<IDComponent>(e);
			},
			[&](const ImGuiPayload* pl) {
				const entt::entity e = *static_cast<const entt::entity*>(pl->Data);
				ref.uuid = scene->registry().get<IDComponent>(e).uuid;
				changed = true;
			},
			ref.isSet());
		if (r.cleared) { ref.uuid = 0; changed = true; }

		static char s_filter[128] = {};
		if (r.openPicker && scene)
		{
			s_filter[0] = '\0';
			ImGui::OpenPopup("##entityPicker");
		}
		if (scene && ImGui::BeginPopup("##entityPicker"))
		{
			if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
			ImGui::SetNextItemWidth(260.0f);
			ImGui::InputTextWithHint("##filter", TR("Search..."), s_filter, sizeof(s_filter));
			ImGui::Separator();
			ImGui::BeginChild("##list", ImVec2(300.0f, 220.0f));
			const std::string needle = tolower(s_filter);
			auto view = scene->registry().view<TagComponent, IDComponent>();
			for (auto e : view)
			{
				const std::string& name = view.get<TagComponent>(e).name;
				if (!needle.empty() && tolower(name).find(needle) == std::string::npos) continue;
				const uint64_t uuid = view.get<IDComponent>(e).uuid;
				ImGui::PushID(static_cast<int>(e));
				if (ImGui::Selectable(name.c_str(), uuid == ref.uuid))
				{
					ref.uuid = uuid;
					changed = true;
					ImGui::CloseCurrentPopup();
				}
				ImGui::PopID();
			}
			ImGui::EndChild();
			ImGui::EndPopup();
		}
		ImGui::PopID();
		return changed;
	}

	static bool drawEnumField(const char* label, const std::vector<EnumOption>& options, int& value)
	{
		const char* current = "-";
		for (const auto& o : options)
			if (o.value == value) current = o.label;

		bool changed = false;
		if (ImGui::BeginCombo(label, current))
		{
			for (const auto& o : options)
			{
				if (ImGui::Selectable(o.label, o.value == value) && o.value != value)
				{
					value = o.value;
					changed = true;
				}
			}
			ImGui::EndCombo();
		}

		return changed;
	}

	static bool drawOneField(const FieldDesc& f, void* p, bool modified = false, float trailing = 0.0f)
	{
		bool changed = false;
		const FieldAttr& a = f.attr;
		const bool ranged = a.min < a.max;
		const std::string label = f.label.empty() ? prettify(f.name) : f.label;
		const char* lbl = TR(label.c_str());
		const float lo = ranged ? a.min : 0.0f;
		const float hi = ranged ? a.max : 0.0f;

		PropertyLayout::label(lbl, a.tooltip ? TR(a.tooltip) : nullptr, modified, trailing);
		if (a.readOnly) ImGui::BeginDisabled();
		switch (f.type)
		{
		case FieldType::Bool:
			changed |= ImGui::Checkbox("##v", static_cast<bool*>(p));
			break;
		case FieldType::Int:
			if (!f.options.empty()) { changed |= drawEnumField("##v", f.options, *static_cast<int*>(p)); break; }
			if (a.slider && ranged) { changed |= ImGui::SliderInt("##v", static_cast<int*>(p), (int)a.min, (int)a.max); break; }
			if (a.items) { changed |= ImGui::Combo("##v", static_cast<int*>(p), a.items); break; }
			changed |= ImGui::DragInt("##v", static_cast<int*>(p), a.speed > 0 ? a.speed : 1.0f,
				ranged ? (int)a.min : 0, ranged ? (int)a.max : 0);
			break;
		case FieldType::UInt:
		{
			int v = static_cast<int>(*static_cast<uint32_t*>(p));
			if (ImGui::DragInt("##v", &v, a.speed > 0 ? a.speed : 1.0f,
				ranged ? (int)a.min : 0, ranged ? (int)a.max : 0))
			{
				*static_cast<uint32_t*>(p) = static_cast<uint32_t>((std::max)(v, 0));
				changed = true;
			}
			break;
		}
		case FieldType::Float:
			if (a.slider && ranged)
				changed |= ImGui::SliderFloat("##v", static_cast<float*>(p), a.min, a.max, a.format ? a.format : "%.3f");
			else
				changed |= ImGui::DragFloat("##v", static_cast<float*>(p),
					a.speed > 0 ? a.speed : (ranged ? (a.max - a.min) / 200.0f : 0.01f),
					a.min, ranged ? a.max : 0.0f, a.format ? a.format : "%.3f");
			break;
		case FieldType::Vec2:
			changed |= ImGui::DragFloat2("##v", static_cast<float*>(p), a.speed > 0 ? a.speed : 0.01f, lo, hi);
			break;
		case FieldType::Vec3:
			changed |= a.color ? ImGui::ColorEdit3("##v", static_cast<float*>(p))
				: ImGui::DragFloat3("##v", static_cast<float*>(p), a.speed > 0 ? a.speed : 0.01f, lo, hi);
			break;
		case FieldType::Vec4:
			changed |= a.color ? ImGui::ColorEdit4("##v", static_cast<float*>(p))
				: ImGui::DragFloat4("##v", static_cast<float*>(p), a.speed > 0 ? a.speed : 0.01f, lo, hi);
			break;
		case FieldType::Asset:
			changed |= drawAssetField("##v", a.assetKind, *static_cast<AssetRef*>(p));
			break;
		case FieldType::Entity:
			changed |= drawEntityField("##v", *static_cast<EntityRef*>(p));
			break;
		case FieldType::String:
		{
			auto& str = *static_cast<std::string*>(p);
			// アセットの種類が指定された文字列は参照ランにする
			if (a.assetKind != AssetKind::Any)
			{
				AssetRef ref(str);
				if (drawAssetField("##v", a.assetKind, ref)) { str = ref.path; changed = true; }
				break;
			}
			char buf[512];
			strncpy_s(buf, str.c_str(), sizeof(buf));
			if (ImGui::InputText("##v", buf, sizeof(buf))) { str = buf; changed = true; }
			break;
		}
		}

		if (a.readOnly) ImGui::EndDisabled();
		if (a.tooltip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", a.tooltip);
		return changed;
	}

	static bool drawField(const FieldDesc& f, void* p,bool modified = false);

	static bool drawChildren(const FieldDesc& f, void* p) { return drawFields(f.children, p); }

#if defined(IMGUI_VERSION_NUM) && IMGUI_VERSION_NUM >= 18970
	static constexpr ImGuiTreeNodeFlags kTreeAllowOverlap = ImGuiTreeNodeFlags_AllowOverlap;
#else
	static constexpr ImGuiTreeNodeFlags kTreeAllowOverlap = ImGuiTreeNodeFlags_AllowItemOverlap;
#endif

	namespace
	{
		struct ListDragPayload { ImGuiID list; int index; };
	}

	static bool drawListField(const FieldDesc& f, void* p)
	{
		bool changed = false;
		const std::string label = prettify(f.name);
		const ImGuiStyle& st = ImGui::GetStyle();
		const float frameH = ImGui::GetFrameHeight();
		const bool isRef = (f.type == FieldType::Asset || f.type == FieldType::Entity);
		const std::size_t n = f.vecSize(p);
		const std::size_t minCount = f.attr.minCount;

		auto acceptAppend = [&](const ImVec2& rmin, const ImVec2& rmax)
			{
				if (!isRef || !ImGui::BeginDragDropTarget()) return;
				const ImGuiDragDropFlags flags = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
				if (f.type == FieldType::Asset)
				{
					if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("ASSET_PATH", flags))
					{
						const char* path = static_cast<const char*>(pl->Data);
						if (assetKindMatches(f.attr.assetKind, path))
						{
							ImGui::GetWindowDrawList()->AddRect(rmin, rmax, IM_COL32(120, 200, 255, 255), 2.0f, 0, 2.0f);
							if (pl->IsDelivery())
							{
								f.vecAddDefault(p);
								static_cast<AssetRef*>(f.vecAt(p, f.vecSize(p) - 1))->path = path;
								changed = true;
							}
						}
					}
				}
				else if (g_fieldScene)
				{
					if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("ENTITY_DRAG", flags))
					{
						const entt::entity e = pl->DataSize == sizeof(entt::entity) ? *static_cast<const entt::entity*>(pl->Data) : entt::null;
						auto& reg = g_fieldScene->registry();
						if (e != entt::null && reg.valid(e) && reg.all_of<IDComponent>(e))
						{
							ImGui::GetWindowDrawList()->AddRect(rmin, rmax, IM_COL32(120, 200, 255, 255), 2.0f, 0, 2.0f);
							if (pl->IsDelivery())
							{
								f.vecAddDefault(p);
								static_cast<EntityRef*>(f.vecAt(p, f.vecSize(p) - 1))->uuid = reg.get<IDComponent>(e).uuid;
								changed = true;
							}
						}
					}
				}
				ImGui::EndDragDropTarget();
			};

		//==== 見出し＋要素数 ======
		// IDをアドレスではなく名前で作成する
		ImGui::PushID(f.name.c_str());
		const ImGuiID listId = ImGui::GetID("##list");
		const bool open = ImGui::TreeNodeEx(TR(label.c_str()), ImGuiTreeNodeFlags_DefaultOpen | kTreeAllowOverlap);
		acceptAppend(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

		const float sizeW = 56.0f;
		ImGui::SameLine(ImGui::GetContentRegionMax().x - sizeW);
		int sz = static_cast<int>(n);
		ImGui::SetNextItemWidth(sizeW);
		if (ImGui::InputInt("##size", &sz, 0,0,ImGuiInputTextFlags_EnterReturnsTrue))
		{
			const std::size_t target = static_cast<std::size_t>(std::clamp<int>(sz,static_cast<int>(minCount), 4096));
			if (target > n)
			{
				for (std::size_t i = n; i < target; ++i)
				{
					if (isRef || n == 0) f.vecAddDefault(p); else f.vecResize(p, i + 1);
				}
			}
			else if (target < n) f.vecResize(p, target);
			changed = true;
		}

		if (open)
		{
			const std::size_t count = f.vecSize(p);
			int removeAt = -1, moveFrom = -1, moveTo = -1;
			const float gripW = frameH, removeW = frameH;

			for (std::size_t i = 0; i < count; ++i)
			{
				void* elem = f.vecAt(p, i);
				ImGui::PushID(static_cast<int>(i));

				ImGui::Button("::##grip", ImVec2(gripW, 0.0f));
				if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
				{
					ListDragPayload drag{ listId,static_cast<int>(i) };
					ImGui::SetDragDropPayload("FALU_LIST_ELEM", &drag, sizeof(drag));
					ImGui::Text("%s [%d]", label.c_str(), static_cast<int>(i));
					ImGui::EndDragDropSource();
				}
				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("FALU_LIST_ELEM"))
					{
						const ListDragPayload drag = *static_cast<const ListDragPayload*>(pl->Data);
						if (drag.list == listId) { moveFrom = drag.index; moveTo = static_cast<int>(i); }
					}
					ImGui::EndDragDropTarget();
				}
				ImGui::SameLine(0.0f, st.ItemInnerSpacing.x);

				// 要素本体の表示
				const std::string idx = "[" + std::to_string(i) + "]";
				if (f.type == FieldType::Struct)
				{
					const bool elemOpen = ImGui::TreeNodeEx(idx.c_str(), ImGuiTreeNodeFlags_DefaultOpen | kTreeAllowOverlap);
					ImGui::SameLine(ImGui::GetContentRegionMax().x - removeW);
					if (ImGui::Button("-##remove", ImVec2(removeW, 0.0f))) removeAt = static_cast<int>(i);
					if (elemOpen)
					{
						changed |= drawChildren(f, elem);
						ImGui::TreePop();
					}
				}
				else
				{
					FieldDesc e = f;
					e.name = idx; e.isArray = false; e.isVector = false;
					changed |= drawOneField(e, elem, false, removeW + st.ItemInnerSpacing.x);
					ImGui::SameLine(0.0f, st.ItemInnerSpacing.x);
					if (ImGui::Button("-##remove", ImVec2(removeW, 0.0f))) removeAt = static_cast<int>(i);
				}
				ImGui::PopID();
			}

			//==== ドロップ追加 ====
			const float btnW = frameH;
			const float spacing = st.ItemInnerSpacing.x;
			if (isRef)
			{
				const float zoneW = (std::max)(ImGui::GetContentRegionAvail().x - btnW * 2.0f, 40.0f);
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
				ImGui::Button(TR("Drop here to add"), ImVec2(zoneW, 0.0f));
				ImGui::PopStyleColor();;
				acceptAppend(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
				ImGui::SameLine(0.0f, spacing);
			}
			else
			{
				ImGui::SameLine(ImGui::GetContentRegionMax().x - btnW * 2.0f - spacing);
			}
			if (ImGui::Button("+##add", ImVec2(btnW, 0.0f)))
			{
				if (isRef || count == 0) f.vecAddDefault(p); else f.vecResize(p, count + 1);
				changed = true;
			}
			ImGui::SameLine(0.0f, spacing);
			if (count <= minCount) ImGui::BeginDisabled();
			if (ImGui::Button("-##pop", ImVec2(btnW, 0.0f)) && count > minCount) { f.vecErase(p, count - 1); changed = true; }
			if (count <= minCount) ImGui::EndDisabled();

			if (moveFrom >= 0 && moveTo >= 0 && moveFrom != moveTo)
			{
				f.vecMove(p, static_cast<std::size_t>(moveFrom), static_cast<std::size_t>(moveTo));
				changed = true;
			}
			else if (removeAt >= 0 && f.vecSize(p) > minCount)
			{
				f.vecErase(p, static_cast<std::size_t>(removeAt));
				changed = true;
			}
			ImGui::TreePop();
		}
		ImGui::PopID();
		PropertyLayout::takeContextRequest();
		return changed;
	}

	static bool drawField(const FieldDesc& f, void* p, bool modified)
	{
		if (f.isVector) return drawListField(f, p);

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
		return drawOneField(f, p, modified);
	}

	bool drawAssetRefField(const char* label, AssetKind kind, AssetRef& ref)
	{
		ImGui::PushID(label);
		PropertyLayout::label(label);
		const bool changed = drawAssetField("##v", kind, ref);
		ImGui::PopID();
		return changed;
	}
	
	void setFieldContext(FaluEngine::Scene* scene)
	{
		g_fieldScene = scene;
	}

	bool fieldMatches(const ImGuiTextFilter& filter, const FaluEngine::FieldDesc& f)
	{
		const std::string label = f.label.empty() ? prettify(f.name) : f.label;
		return filter.PassFilter(label.c_str()) || filter.PassFilter(TR(label.c_str()))
			|| filter.PassFilter(f.name.c_str());
	}

	bool drawFields(const std::vector<FaluEngine::FieldDesc>& fields, void* base,
		const nlohmann::json* defaults, const ImGuiTextFilter* filter)
	{
		bool changed = false;
		const char* openGroup = nullptr;
		bool groupOpen = false;

		auto sameGroup = [](const char* x, const char* y)
			{
				if (!x || !y) return x == y;
				return std::strcmp(x, y) == 0;
			};

		nlohmann::json current = nlohmann::json::object();
		if (defaults) propsToJson(fields, base, current);

		for (auto& f : fields)
		{
			if (f.attr.hidden) continue;
			if (f.visibleIf && !f.visibleIf(base)) continue;
			if (filter && !fieldMatches(*filter, f)) continue;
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
			bool edited = false;
			const bool modified = defaults && !f.attr.readOnly && defaults->contains(f.name)
				&& current[f.name] != (*defaults)[f.name];
			PropertyLayout::takeContextRequest();
			if (f.getter)
			{
				alignas(16) unsigned char buf[kPropertyBufferSize] = {};
				f.getter(base, buf);
				edited = drawField(f, buf, modified);
				if (edited) f.setter(base, buf);
			}
			else edited = drawField(f, fieldPtr(f, base), modified);

			if (edited && f.onChanged) f.onChanged(base);

			if (PropertyLayout::takeContextRequest() && defaults) ImGui::OpenPopup("##fieldMenu");
			if (ImGui::BeginPopup("##fieldMenu"))
			{
				if(ImGui::MenuItem(TR("Reset to default"),nullptr,false,modified)
					&& ComponentActions::applyField(f,base,*defaults))
					edited = true;
				ImGui::EndPopup();
			}
			ImGui::PopID();
			changed |= edited;
		}
		if (openGroup && groupOpen) ImGui::TreePop();

		return changed;
	}

	bool drawComponentFields(const FaluEngine::ComponentDesc& desc, void* component,
		const ImGuiTextFilter* filter)
	{
		if (desc.fields.empty()) return false;
		const nlohmann::json defaults = ComponentActions::defaultValues(desc);
		return drawFields(desc.fields, component, &defaults, filter);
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

	namespace
	{
		struct AddMenuEntry
		{
			std::string category;
			std::string name;
			bool added = false; // 追加済みなら表示しない
			std::function<void()> add;
		};
	}

	void drawAddMenu(FaluEngine::Scene* scene, entt::entity entity)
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
		
		std::vector<AddMenuEntry> entries;
		for (auto& d : ComponentRegistry::get().all())
		{
			if (!d.showInMenu) continue;
			entries.push_back({ d.category,d.menuName.empty() ? d.displayName : d.menuName,d.has(reg,entity),
				[scene,entity,&d]() {ComponentRegistry::get().addComponent(*scene,entity,d); } });
		}

		auto lower = [](std::string s) 
			{ 
				for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
				return s;
			};
		const std::string q = lower(search);

		auto matches = [&](const std::string& text)
			{
				return lower(text).find(q) != std::string::npos ||
					lower(TR(text.c_str())).find(q) != std::string::npos;
			};

		auto item = [](const AddMenuEntry& e)
			{
				if (!ImGui::MenuItem(TR(e.name.c_str()))) return false;
				e.add();
				SceneManager::get().markDirty();
				return true;
			};

		if (!q.empty())
		{
			bool found = false;
			for (auto& e : entries)
			{
				if (e.added || !(matches(e.name) || matches(e.category))) continue;
				found = true;
				if (item(e)) break;
				
			}
			if (!found) ImGui::TextDisabled("%s", TR("No matching component"));
			return;
		}
		// 追加できる項目があるカテゴリだけを出す
		std::vector<std::string> cats;
		
		for (auto& e : entries)
			if (!e.added && std::find(cats.begin(), cats.end(), e.category) == cats.end())
				cats.push_back(e.category);

		for (auto& cat : cats)
		{
			if (!ImGui::BeginMenu(TR(cat.c_str()))) continue;
			for (auto& e : entries)
			{
				if (e.added || e.category != cat) continue;
				if (item(e)) break;
			}
			ImGui::EndMenu();
		}
	}

}
