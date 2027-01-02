#include "InspectorPanel.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/Localization.h"
#include "FaluEngine/ComponentRegistry.h"
#include "ComponentFieldUI.h"
#include "ComponentActions.h"
#include "PropertyLayout.h"
#include "FaluEngine/Prefab.h"
#include "FaluEngine/PropJson.h"
#include "FaluEngine/NativeScriptRegistry.h"
#include "scene/SceneManager.h"
#include "asset/loaders/MaterialLoader.h"
#include "asset/loaders/AnimationCache.h"
#include "asset/loaders/MeshLoader.h"
#include "physics/RigidbodyComponent.h"
#include "terrain/TerrainComponent.h"
#include "terrain/TerrainFactory.h"
#include "tools/TerrainSculptTool.h"
#include "simulation/SimulationSystem.h"
#include "core/PathResolver.h"
#include "FaluEngine/UITypes.h"
#include "audio/AudioClip.h"
#include "audio/AudioEngine.h"
#include <imgui.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <filesystem>

namespace Editor
{
	void InspectorPanel::draw(FaluEngine::Scene* scene, entt::entity selected,ID3D11Device* device)
	{
		ImGui::Begin("Inspector");
		setFieldContext(scene);

		if (!scene || selected == entt::null)
		{
			ImGui::TextDisabled(TR("no entity selected"));
			ImGui::End();
			return;
		}

		if (Editor::TerrainSculptTool::get().enabled &&
			Editor::TerrainSculptTool::get().getTargetEntity() != selected)
		{
			Editor::TerrainSculptTool::get().clearTarget();
		}

		auto& tag = scene->registry().get<FaluEngine::TagComponent>(selected);
		char buf[256];
		strncpy_s(buf,tag.name.c_str(), sizeof(buf));
		if (ImGui::InputText("##Name", buf, sizeof(buf)))
			tag.name = buf;

		ImGui::SameLine();
		ImGui::TextDisabled("ID: %u", static_cast<uint32_t>(selected));

		char catbuf[128];
		strncpy_s(catbuf, tag.category.c_str(), sizeof(catbuf));
		Editor::PropertyLayout::label(TR("Category (Tag)"));
		if (ImGui::InputText("##Category", catbuf, sizeof(catbuf)))
			tag.category = catbuf;

		//===== 物理の衝突レイヤー
		{
			Editor::PropertyLayout::label(TR("Layer"));
			ImGui::SliderInt("##Layer", &tag.layer, 0, 31);
		}

		//== Prefab ===
		{
			FaluEngine::Entity prefabEntity(selected, scene);
			if (FaluEngine::Prefab::isInstanceRoot(prefabEntity))
			{
				ImGui::PushID("PrefabHeader");
				ImGui::TextColored(ImVec4(0.45f, 0.75f, 1.0f, 1.0f), "%s: %s", TR("Prefab"),
					FaluEngine::Prefab::getPath(prefabEntity).c_str());
				if (ImGui::Button(TR("Apply")))
					m_prefabRequest = { PrefabActions::Kind::Apply,selected,entt::null,{} };
				ImGui::SameLine();
				if (ImGui::Button(TR("Revert")))
					m_prefabRequest = { PrefabActions::Kind::Revert,selected,entt::null,{} };

				ImGui::SameLine();
				if (ImGui::Button(TR("Unpack")))
					m_prefabRequest = { PrefabActions::Kind::Unpack,selected,entt::null,{} };

				ImGui::PopID();
			}
			else if (auto owner = FaluEngine::Prefab::findOwningRoot(prefabEntity); owner.isValid())
			{
				ImGui::TextDisabled("%s: %s", TR("Part of prefab"), FaluEngine::Prefab::getPath(owner).c_str());
			}
		}

		ImGui::Separator();

		const float clearW = ImGui::GetFrameHeight();
		ImGui::SetNextItemWidth(-(clearW + ImGui::GetStyle().ItemInnerSpacing.x));
		if (ImGui::InputTextWithHint("##PropFilter", TR("Search properties..."),
			m_filter.InputBuf, sizeof(m_filter.InputBuf)))
			m_filter.Build();
		const bool filterActive = ImGui::IsItemActive();
		ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
		if (ImGui::Button("x##PropFilterClear", { clearW,0.0f }))
			m_filter.Clear();

		drawComponents(scene, selected, device);

		ImGui::Spacing();

		float buttonWidth = ImGui::GetContentRegionAvail().x;
		if (ImGui::Button(TR("Add Component"), { buttonWidth ,0 }))
			ImGui::OpenPopup("AddComponent");

		if (ImGui::BeginPopup("AddComponent"))
		{
			drawAddMenu(scene, selected);
			ImGui::EndPopup();
		}

		if (ImGui::IsAnyItemActive() && !filterActive)
			FaluEngine::SceneManager::get().markDirty();

		ImGui::End();
	}

	void InspectorPanel::drawComponents(FaluEngine::Scene* scene, entt::entity entity, ID3D11Device* device)
	{
		auto& reg = scene->registry();
		const bool filtering = m_filter.IsActive();
		bool anyShown = false;


		ImGui::PushID(filtering ? "filtered" : "all");
		for (const auto& d : FaluEngine::ComponentRegistry::get().all())
		{
			if (!d.showInInspector || !d.has(reg, entity)) continue;

			const bool nameMatched = !filtering || m_filter.PassFilter(d.displayName.c_str())
				|| m_filter.PassFilter(TR(d.displayName.c_str()));
			if (!nameMatched && !hasMatchingField(d, scene, entity)) continue;
			m_fieldFilter = nameMatched ? nullptr : &m_filter;

			if (d.typeId == typeOf<FaluEngine::TransformComponent>() &&
				reg.all_of<FaluEngine::RectTransformComponent>(entity))
			{
				ImGui::TextDisabled("UI element: Transform is not used. Edit 'RectTransform' below.");
				continue;
			}
			anyShown = true;

			ImGui::PushID(static_cast<int>(d.typeId));
			bool keepOpen = true;
			const bool opened = ImGui::CollapsingHeader(TR(d.displayName.c_str()),
				d.removable ? &keepOpen : nullptr, ImGuiTreeNodeFlags_DefaultOpen);
			if (drawComponentMenu(scene, entity, d)) keepOpen = false;

			if (!keepOpen)
			{
				if (canRemoveComponent(scene, entity, d.typeId, d.displayName.c_str()))
				{
					d.remove(reg, entity);
					FaluEngine::SceneManager::get().markDirty();
				}
			}
			else if (opened)
			{
				std::string meshBefore;
				if (auto* m = reg.try_get<FaluEngine::MeshComponent>(entity)) meshBefore = m->meshPath;
				if (drawComponentFields(d, d.getRaw(reg, entity),m_fieldFilter))
				{
					FaluEngine::SceneManager::get().markDirty();
					if (d.typeId == typeOf<FaluEngine::AnimatorComponent>())
						scene->sampleAnimationPoses();
				}

				if (d.typeId == typeOf<FaluEngine::MeshComponent>())
					addAnimatorIfNeeded(scene, entity, meshBefore);

				if (!m_fieldFilter || d.typeId == typeOf<FaluEngine::NativeScriptComponent>())
					drawComponentExtra(scene, entity, d.typeId, device);
			}
			ImGui::PopID();
		}
		ImGui::PopID();
		m_fieldFilter = nullptr;

		if (filtering && !anyShown)
			ImGui::TextDisabled("%s", TR("No matching property"));
	}

	bool InspectorPanel::hasMatchingField(const FaluEngine::ComponentDesc& desc,
		FaluEngine::Scene* scene, entt::entity entity) const
	{
		auto& reg = scene->registry();
		void* component = desc.getRaw(reg, entity);
		for (const auto& f : desc.fields)
		{
			if (f.attr.hidden || (f.visibleIf && !f.visibleIf(component))) continue;
			if (fieldMatches(m_filter, f)) return true;
		}

		if (desc.typeId == typeOf<FaluEngine::NativeScriptComponent>())
		{
			const auto& name = reg.get<FaluEngine::NativeScriptComponent>(entity).scriptName;
			if (name.empty()) return false;
			for (const auto& f : FaluEngine::NativeScriptRegistry::get().getFields(name))
				if (fieldMatches(m_filter, f)) return true;
		}
		return false;
	}

	bool InspectorPanel::drawComponentMenu(FaluEngine::Scene* scene,entt::entity entity,
		const FaluEngine::ComponentDesc& desc)
	{
		if (!ImGui::BeginPopupContextItem("##componentMenu")) return false;

		auto& reg = scene->registry();
		void* component = desc.getRaw(reg, entity);
		const bool hasFields = !desc.fields.empty();

		bool writable = hasFields;
		if (const auto* rb = reg.try_get<FaluEngine::RigidbodyComponent>(entity);
			rb && desc.typeId == typeOf<FaluEngine::RigidbodyComponent>())
			writable = writable && rb->shape != FaluEngine::ColliderShape::HeightField;

		bool changed = false;
		if (ImGui::MenuItem(TR("Reset Component"), nullptr, false, writable))
			changed = ComponentActions::applyValues(desc, component, ComponentActions::defaultValues(desc));
		if (ImGui::MenuItem(TR("Copy Values"), nullptr, false, hasFields))
			ComponentActions::copy(desc, component);
		if (ImGui::MenuItem(TR("Paste Values"), nullptr, false, writable && ComponentActions::canPaste(desc)))
			changed = ComponentActions::paste(desc, component);
		ImGui::Separator();
		const bool remove = ImGui::MenuItem(TR("Remove Component"), nullptr, false, desc.removable);

		if (changed)
		{
			FaluEngine::SceneManager::get().markDirty();
			if (desc.typeId == typeOf<FaluEngine::AnimatorComponent>())
				scene->sampleAnimationPoses();
		}
		ImGui::EndPopup();
		return remove;

	}

	void InspectorPanel::addAnimatorIfNeeded(FaluEngine::Scene* scene, entt::entity entity, const std::string& meshBefore)
	{
		auto& reg = scene->registry();
		const std::string path = reg.get<FaluEngine::MeshComponent>(entity).meshPath;
		if (path == meshBefore || path.empty() || reg.all_of<FaluEngine::AnimatorComponent>(entity)) return;

		auto& clips = FaluEngine::AnimationCache::get().getAnimations(path);
		if (clips.empty()) return;

		auto& animator = reg.emplace<FaluEngine::AnimatorComponent>(entity);
		animator.currentClipName = clips[0]->name.c_str();
		animator.playing = true;
		animator.loop = true;
	}

	void InspectorPanel::drawComponentExtra(FaluEngine::Scene* scene,entt::entity entity,entt::id_type type,ID3D11Device* device)
	{
		if (type == typeOf<FaluEngine::MeshComponent>()) drawMeshExtra(scene, entity);
		else if (type == typeOf<FaluEngine::RigidbodyComponent>()) drawRigidbodyExtra(scene, entity);
		else if (type == typeOf<FaluEngine::TerrainComponent>()) drawTerrainExtra(scene, entity, device);
		else if (type == typeOf<FaluEngine::RippleComponent>()) drawRippleExtra(scene, entity);
		else if (type == typeOf<FaluEngine::ClothComponent>()) drawClothExtra(scene, entity);
		else if (type == typeOf<FaluEngine::RiverFlowComponent>()) drawRiverExtra(scene, entity);
		else if (type == typeOf<FaluEngine::ScriptComponent>()) drawScriptExtra(scene, entity);
		else if (type == typeOf<FaluEngine::NativeScriptComponent>()) drawNativeScriptExtra(scene, entity);
		else if (type == typeOf<FaluEngine::LightComponent>()) drawLightExtra(scene, entity);
		else if (type == typeOf<FaluEngine::AudioSourceComponent>()) drawAudioExtra(scene, entity);
		else if (type == typeOf<FaluEngine::RectTransformComponent>()) drawRectTransformExtra(scene, entity);
		else if (type == typeOf<FaluEngine::SpriteAnimatorComponent>()) drawSpriteAnimatorExtra(scene, entity);
		else if (type == typeOf<FaluEngine::ButtonComponent>()) drawButtonExtra(scene, entity);
		else if (type == typeOf<FaluEngine::AnimatorComponent>()) drawAnimatorExtra(scene, entity);
	}

	void InspectorPanel::drawMeshExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& m = scene->registry().get<FaluEngine::MeshComponent>(entity);
		if (m.cachedMesh)
		{
			ImGui::Separator();
			ImGui::TextDisabled("Vertices: %zu Indices: %zu SubMeshes: %zu",
				m.cachedMesh->vertices.size(),
				m.cachedMesh->indices.size(),
				m.cachedMesh->subMeshes.size());
		}
		if (m.cachedMaterial && m.cachedMaterial->valid)
			drawMaterialEditor(m.cachedMaterial.get(), m.materialPath);
		drawMaterialSlots(scene, entity);
	}

	void InspectorPanel::drawMaterialSlots(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& m = scene->registry().get<FaluEngine::MeshComponent>(entity);
		if (!m.cachedMesh) return;

		const auto& names = m.cachedMesh->materialSlotNames;
		std::size_t count = names.size();

		const bool hasSlot0 = !m.slotMaterials.empty() && !m.slotMaterials[0].empty();
		if (count < 2 && !hasSlot0) return;
		count = (std::max<std::size_t>)(count, 1);

		ImGui::Separator();
		if (!ImGui::TreeNodeEx(TR("Material Slots"), ImGuiTreeNodeFlags_DefaultOpen)) return;
		ImGui::TextDisabled("%s", TR("Empty slots use 'Material (All Slots)'."));

		for (std::size_t i = 0; i < count; ++i)
		{
			ImGui::PushID(static_cast<int>(i));
			const std::string label = i < names.size() ? names[i] : "Material " + std::to_string(i);
			FaluEngine::AssetRef ref = i < m.slotMaterials.size() ? m.slotMaterials[i] : FaluEngine::AssetRef{};

			if (drawAssetRefField(label.c_str(), FaluEngine::AssetKind::Material, ref))
			{
				if (i >= m.slotMaterials.size()) m.slotMaterials.resize(i + 1);
				m.slotMaterials[i] = ref;
				FaluEngine::SceneManager::get().markDirty();
			}

			if (!ref.empty() && i < m.cachedSlotMaterials.size() && m.cachedSlotMaterials[i].path == ref.path)
			{
				const auto material = m.cachedSlotMaterials[i].material;
				if (material && material->valid && ImGui::TreeNode(TR("Edit Material")))
				{
					drawMaterialEditor(material.get(), ref.path);
					ImGui::TreePop();
				}
			}
			ImGui::PopID();
		}
		ImGui::TreePop();
	}

	void InspectorPanel::drawRigidbodyExtra(FaluEngine::Scene* scene,entt::entity entity)
	{
		auto& rb = scene->registry().get<FaluEngine::RigidbodyComponent>(entity);
		if (rb.shape == FaluEngine::ColliderShape::HeightField)
			ImGui::TextDisabled("%s", TR("Shape: HeightField (managed by Terrain)"));

		if(rb.shape == FaluEngine::ColliderShape::ConvexHull || rb.shape == FaluEngine::ColliderShape::Mesh)
		{
			const auto* mesh = scene->registry().try_get < FaluEngine::MeshComponent>(entity);
			if (!mesh || mesh->meshPath.empty())
				ImGui::TextColored({ 1.0f,0.6f,0.2f,1.0f }, "%s", TR("This shape needs a MeshComponent with a mesh."));
			if (rb.shape == FaluEngine::ColliderShape::Mesh && rb.bodyType == FaluEngine::BodyType::Dynamic)
				ImGui::TextColored({ 1.0f,0.6f,0.2f,1.0f }, "%s", TR("Mesh colliders cannot be Dynamic (will be a Static).Use Convex Hull."));
		}
		ImGui::TextDisabled(TR("Registered: %s"), rb.registered ? "Yes" : "No");
	}

	void InspectorPanel::drawTerrainExtra(FaluEngine::Scene* scene, entt::entity entity, ID3D11Device* device)
	{
		FaluEngine::Entity e(entity, scene);
		auto& terrain = scene->registry().get<FaluEngine::TerrainComponent>(entity);

		if (terrain.resolutionX != terrain.resolutionZ)
		{
			ImGui::TextColored({ 1.0f,0.6f,0.2f,1.0f },
				"HeightField requires a square grid. Will be clamped to %u on regenerate.",
				(std::min)(terrain.resolutionX, terrain.resolutionZ));
		}

		ImGui::Separator();

		ImGui::TextDisabled(TR("Sculpt (SceneView)"));

		bool sculptEnabled = Editor::TerrainSculptTool::get().enabled &&
			Editor::TerrainSculptTool::get().getTargetEntity() == entity;

		if (ImGui::Checkbox(TR("Sculpt Mode"), &sculptEnabled))
		{
			if (sculptEnabled)
			{
				Editor::TerrainSculptTool::get().setTarget(scene, entity);
				Editor::TerrainSculptTool::get().enabled = true;
			}
			else
			{
				Editor::TerrainSculptTool::get().clearTarget();
			}
		}

		if (sculptEnabled)
		{
			auto& tool = Editor::TerrainSculptTool::get();

			const char* brushModes[] = { "Raise","Lower","Flatten","Smooth" };
			int brushMode = static_cast<int>(tool.mode);
			Editor::PropertyLayout::label(TR("Brush Mode"));
			if (ImGui::Combo("##BrushMode", &brushMode, brushModes, 4))
			{
				tool.mode = static_cast<Editor::BrushMode>(brushMode);
			}

			Editor::PropertyLayout::label(TR("Brush Radius"));
			ImGui::DragFloat("##BrushRadius", &tool.radius, 0.1f, 0.1f, 500.0f);
			Editor::PropertyLayout::label(TR("Brush Strength"));
			ImGui::DragFloat("##BrushStrength", &tool.strength, 0.05f, 0.01f, 100.0f);

			ImGui::TextDisabled(TR("SceneView上でLMBドラッグで編集 / Shiftで反転(Raise/Lowerのみ)"));

			glm::vec3 hitPos;
			if (tool.getLastHit(hitPos))
			{
				ImGui::TextDisabled(TR("Cursor: (%.1f,%.1f,%.1f)"), hitPos.x, hitPos.y, hitPos.z);
			}
		}
		ImGui::Separator();

		if(terrain.dirty)
		{
			ImGui::TextColored({ 1.0f,0.8f,0.2f,1.0f }, "Parameters changed - not regenated yet.");
		}

		float buttonWidth = ImGui::GetContentRegionAvail().x;
		if (ImGui::Button(TR("Regenerate"), { buttonWidth,0 }))
		{
			FaluEngine::regenerateTerrain(*scene, e, device);
			FaluEngine::SceneManager::get().markDirty();
		}

		ImGui::TextDisabled(TR("Vertices: %u x %u"), terrain.vertexCountX(), terrain.vertexCountZ());
	}

	void InspectorPanel::drawRippleExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& r = scene->registry().get<FaluEngine::RippleComponent>(entity);
		if (ImGui::Button(TR("Drop at Center")))
		{
			glm::vec3 p = scene->registry().get<FaluEngine::TransformComponent>(entity).position;
			FaluEngine::addRippleImpulse(*scene, entity, p, -r.dropStrength * 2.0f, r.dropRadius * 1.5f);
		}
		ImGui::SameLine();
		if (ImGui::Button(TR("Reset")))
			FaluEngine::resetRipple(r);

		ImGui::Separator();
		ImGui::TextDisabled(TR("Verts: %u SubSteps: %d"), r.stats.vertexCount, r.stats.subSteps);
		ImGui::TextDisabled(TR("Step %.3f ms / Mesh %.3f ms / Avg %.3f ms"),
			r.stats.stepMs, r.stats.meshMs, r.stats.avgTotalMs);
	}

	void InspectorPanel::drawClothExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& c = scene->registry().get<FaluEngine::ClothComponent>(entity);
		if (ImGui::Button(TR("Reset Cloth")))
			FaluEngine::resetCloth(*scene, entity);

		ImGui::Separator();
		ImGui::TextDisabled(TR("Verts: %u"), c.stats.vertexCount);
		ImGui::TextDisabled(TR("Step %.3f ms / Mesh %.3f ms / Avg %.3f ms"),
			c.stats.stepMs, c.stats.meshMs, c.stats.avgTotalMs);
	}

	void InspectorPanel::drawRiverExtra(FaluEngine::Scene* scene,entt::entity entity)
	{
		auto& r = scene->registry().get<FaluEngine::RiverFlowComponent>(entity);
		auto& p = r.params;

		// 経路から情報と警告を計算
		if(r.path.valid())
		{
			const float seg = r.path.length() / static_cast<float>((std::max<uint32_t>)(p.lengthSegments, 1u));
			ImGui::TextDisabled(TR("Length %.1f m / %.2f m per segment"), r.path.length(), seg);
			if (p.waveLength < seg * 4.0f)
				ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "%s", TR("Wave Length is too short for the segment size(aliasing)"));
		}

		ImGui::Separator();
		ImGui::TextDisabled(TR("Verts: %u"), r.stats.vertexCount);
		ImGui::TextDisabled(TR("Step %.3f ms / Mesh %.3f ms / Avg %.3f ms"),
			r.stats.stepMs, r.stats.meshMs, r.stats.avgTotalMs);
	}

	void InspectorPanel::drawScriptExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& sc = scene->registry().get<FaluEngine::ScriptComponent>(entity);
		ImGui::TextDisabled(TR("Initialized: %s"), sc.instance ? "Yes" : "No");
	}

	void InspectorPanel::drawNativeScriptExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& nsc = scene->registry().get<FaluEngine::NativeScriptComponent>(entity);

		auto names = FaluEngine::NativeScriptRegistry::get().getRegisteredNames();
		std::string current = nsc.scriptName.empty() ? "(None)" : nsc.scriptName;

		Editor::PropertyLayout::label(TR("Script"));
		if (ImGui::BeginCombo("##NativeScript", current.c_str()))
		{
			for (auto& name : names)
			{
				bool isSelected = (name == nsc.scriptName);
				if (ImGui::Selectable(name.c_str(), isSelected))
				{
					nsc.bindByName(name);
					nsc.scriptFields.clear();
					nsc.instance = nullptr;
					nsc.initialize = false;
					FaluEngine::SceneManager::get().markDirty();
				}
			}
			ImGui::EndCombo();
		}

		// FALU_PROPの宣言変数を自動UI
		if (!nsc.scriptName.empty())
		{
			const auto& fields = FaluEngine::NativeScriptRegistry::get().getFields(nsc.scriptName);
			if (!fields.empty())
			{
				ImGui::Separator();
				if (nsc.instance)
				{
					drawFields(fields, static_cast<void*>(nsc.instance.get()),nullptr,m_fieldFilter);
				}
				else if (nsc.factory)
				{
					auto tmp = nsc.factory();
					if (tmp)
					{
						nlohmann::json defaults = nlohmann::json::object();
						FaluEngine::propsToJson(fields, static_cast<void*>(tmp.get()), defaults);

						FaluEngine::loadScriptFields(nsc, *tmp);
						if (drawFields(fields, static_cast<void*>(tmp.get()), &defaults, m_fieldFilter))
						{
							FaluEngine::storeScriptFields(nsc, *tmp);
							FaluEngine::SceneManager::get().markDirty();
						}
					}
				}
			}
		}
	}

	void InspectorPanel::drawLightExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& lc = scene->registry().get<FaluEngine::LightComponent>(entity);
		if (!lc.castShadow || !lc.enable || lc.type != FaluEngine::LightType::Directional) return;

		const entt::entity shadowLight = scene->findShadowLight();
		if (shadowLight == entt::null || shadowLight == entity) return;
		
		const auto* tag = scene->registry().try_get<FaluEngine::TagComponent>(shadowLight);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.3f, 1.0f));
		ImGui::TextWrapped(TR("Shadow is cast by '%s' (highest Intensity wins)"),
			tag ? tag->name.c_str() : "?");
		ImGui::PopStyleColor();
	}

	void InspectorPanel::drawAudioExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& src = scene->registry().get<FaluEngine::AudioSourceComponent>(entity);
		if (ImGui::Button(TR("Play (Preview)")))
			FaluEngine::AudioEngine::get().play(src.clipPath, src.volume, false);
	}

	void InspectorPanel::drawRectTransformExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& rt = scene->registry().get<FaluEngine::RectTransformComponent>(entity);
		ImGui::Separator();
		ImGui::TextDisabled(TR("Computed Position: (%.1f,%.1f)"), rt.computedPosition.x, rt.computedPosition.y);
		ImGui::TextDisabled(TR("Computed Size: (%.1f,%.1f)"), rt.computedSize.x, rt.computedSize.y);
	}

	void InspectorPanel::drawSpriteAnimatorExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		if (!scene->registry().all_of<FaluEngine::ImageComponent>(entity))
			ImGui::TextColored({ 1.0f,0.8f,0.2f,1.0f }, "Required an Image component");
	}

	void InspectorPanel::drawAnimatorExtra(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& reg = scene->registry();
		const auto* mesh = reg.try_get<FaluEngine::MeshComponent>(entity);
		if (!mesh || !mesh->cachedMesh || !mesh->cachedMesh->hasSkeleton) return;

		const auto& animator = reg.get<FaluEngine::AnimatorComponent>(entity);
		const auto clip = FaluEngine::AnimationCache::get().resolveClip(
			mesh->meshPath, animator.clipAsset.path, animator.currentClipName);
		if (!clip)
		{
			ImGui::TextColored({ 1.0f,0.4f,0.4f,1.0f }, "%s", TR("Animation clip not found"));
			return;
		}

		const auto& bones = mesh->cachedMesh->skeleton.bones;
		int matched = 0;
		for (const auto& bone : bones)
		{
			for (const auto& link : bone.chain)
			{
				if (clip->findChannel(link.nodeName)) { ++matched; break; }
			}
		}
		if (matched == 0)
			ImGui::TextColored({ 1.0f,0.8f,0.2f,1.0f }, "%s", TR("Bone names do not match this model"));
		else
			ImGui::TextDisabled("%s: %d / %d", TR("Animated bones"), matched, static_cast<int>(bones.size()));
	}

	void InspectorPanel::drawButtonExtra(FaluEngine::Scene* scene, entt::entity entity)
	{		
		auto& btn = scene->registry().get<FaluEngine::ButtonComponent>(entity);
		ImGui::Separator();
		ImGui::TextDisabled(TR("Hovered: %s"), btn.isHovered ? "true" : "false");
		ImGui::TextDisabled(TR("Pressed: %s"), btn.isPressed ? "true" : "false");
		ImGui::TextDisabled(TR("Focused: %s"), btn.isFocused ? "true" : "false");
	}

	void InspectorPanel::drawMaterialEditor(FaluEngine::MaterialAsset* material, const std::string& materialPath)
	{
		if (!material) return;

		ImGui::Separator();
		
		if (!ImGui::CollapsingHeader(TR("Material (PBR)"), ImGuiTreeNodeFlags_DefaultOpen)) return;

		bool changed = false;
		using Editor::PropertyLayout::label;

		auto textureRow = [&](const char* name, std::string& path, auto& cache)
			{
				FaluEngine::AssetRef ref(path);
				if (!drawAssetRefField(name, FaluEngine::AssetKind::Texture, ref)) return;
				path = ref.path;
				cache = nullptr;
				changed = true;
			};

		auto shaderRow = [&](const char* name, std::string& path)
			{
				ImGui::PushID(name);
				label(name);
				char buf[512];
				strncpy_s(buf, path.c_str(), sizeof(buf));
				std::string next = path;
				if (ImGui::InputText("##path", buf, sizeof(buf), ImGuiInputTextFlags_EnterReturnsTrue))
					next = buf;
				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
					{
						const char* dropped = static_cast<const char*>(payload->Data);
						if (std::filesystem::path(dropped).extension() == ".hlsl") next = dropped;
					}
					ImGui::EndDragDropTarget();
				}
				if (next != path)
				{
					path = next;
					material->cachedShader = nullptr;
					changed = true;
				}
				ImGui::PopID();
			};

		ImGui::PushID("Material");

		label(TR("Albedo Color"));
		changed |= ImGui::ColorEdit4("##Albedo", glm::value_ptr(material->albedoColor));
		textureRow(TR("Albedo Map"), material->albedoMapPath, material->cachedAlbedoMap);
		ImGui::Separator();

		label(TR("Metallic"));
		changed |= ImGui::SliderFloat("##Metallic", &material->metallic, 0.0f, 1.0f);
		label(TR("Roughness"));
		changed |= ImGui::SliderFloat("##Roughness", &material->roughness, 0.0f, 1.0f);
		textureRow(TR("Metallic/Roughness Map (R=Metal,G=Rough)"), material->metallicMapPath, material->cachedMetallicMap);
		textureRow(TR("Normal Map"), material->normalMapPath, material->cachedNormalMap);
		textureRow(TR("AO Map"), material->aoMapPath, material->cachedAOMap);
		ImGui::Separator();

		const char* modes[] = { "Opaque", "Cutoff","Blend" };
		int mode = static_cast<int>(material->alphaMode);
		label(TR("Alpha Mode"));
		if (ImGui::Combo("##AlphaMode", &mode, modes, IM_ARRAYSIZE(modes)))
		{
			material->alphaMode = static_cast<FaluEngine::AlphaMode>(mode);
			changed = true;
		}
		if (material->alphaMode == FaluEngine::AlphaMode::Cutout)
		{
			label(TR("Alpha Cutoff"));
			changed |= ImGui::SliderFloat("##AlphaCutoff", &material->alphaCutoff, 0.0f, 1.0f);
		}
		ImGui::Separator();

		label(TR("Emissive Color"));
		changed |= ImGui::ColorEdit3("##EmissiveColor", glm::value_ptr(material->emissiveColor));
		label(TR("Emissive Strength"));
		changed |= ImGui::DragFloat("##EmissiveStrength", &material->emissiveStrength,0.01f,0.0f,50.0f);
		textureRow(TR("Emissive Map"), material->emissiveMapPath, material->cachedEmissiveMap);
		ImGui::Separator();

		shaderRow(TR("Vertex Shader (optional)"), material->vertexShaderPath);
		shaderRow(TR("Pixel Shader (optional)"), material->pixelShaderPath);

		if (changed && !materialPath.empty())
			m_unsavedMaterials.insert(materialPath);

		ImGui::Spacing();
		if (ImGui::Button(TR("Save Material"), { -1,0 }) && !materialPath.empty())
		{
			if (FaluEngine::saveMaterial(materialPath, *material))
				m_unsavedMaterials.erase(materialPath);
		}
		
		if (m_unsavedMaterials.count(materialPath))
			ImGui::TextColored({ 1.0f,0.8f,0.3f,1.0f }, "%s", TR("Modified (not saved yet)"));

		ImGui::PopID();
	}
}
