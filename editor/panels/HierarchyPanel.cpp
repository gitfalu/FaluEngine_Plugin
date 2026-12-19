#include "HierarchyPanel.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/Prefab.h"
#include <filesystem>
#include <FaluEngine/Localization.h>
#include "scene/SceneManager.h"
#include "scene/PrimitiveFactory.h"
#include <imgui.h>

namespace Editor
{
	void HierarchyPanel::draw(FaluEngine::Scene* scene)
	{
		ImGui::Begin("Hierarchy");

		if (!scene)
		{
			ImGui::TextDisabled("No active scene");
			ImGui::End();
			return;
		}

		ImGui::TextColored({ 0.4f,0.8f,1.0f,1.0f }, "%s", scene->getName().c_str());
		ImGui::Separator();

		ImGui::SetNextItemWidth(-1);
		ImGui::InputTextWithHint("##CategoryFilter", "Filter by category...",
			m_categoryFilter, sizeof(m_categoryFilter));
		ImGui::Separator();

		if (ImGui::BeginPopupContextWindow("HierarchyContext"))
		{
			if (ImGui::MenuItem(TR("Create Empty Entity")))
			{
				scene->createEntity("New Entity");
				FaluEngine::SceneManager::get().markDirty();
			}

			if (ImGui::BeginMenu(TR("3D Object")))
			{
				constexpr FaluEngine::PrimitiveType kTypes[] = {
					FaluEngine::PrimitiveType::Cube,FaluEngine::PrimitiveType::Sphere,
					FaluEngine::PrimitiveType::Capsule,FaluEngine::PrimitiveType::Cylinder,
					FaluEngine::PrimitiveType::Plane
				};
				for (auto type : kTypes)
				{
					if (ImGui::MenuItem(FaluEngine::primitiveDisplayName(type)))
					{
						FaluEngine::createPrimitiveEntity(*scene, type, true);
						FaluEngine::SceneManager::get().markDirty();
					}
				}
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu(TR("Instantiate Prefab")))
			{
				const auto prefabs = FaluEngine::Prefab::listPrefabs();
				if (prefabs.empty()) ImGui::TextDisabled("%s", TR("NO Prefabs in assets/prefabs"));
				for (const auto& path : prefabs)
				{
					const std::string label = std::filesystem::path(path).stem().string();
					if (ImGui::MenuItem(label.c_str()))
					{
						m_pendingPrefab = { PrefabActions::Kind::Instantiate,entt::null,entt::null,path };
					}
				}
				ImGui::EndMenu();
			}

			ImGui::EndPopup();
		}
		
		for (auto entity : scene->getRootOrder())
		{
			if (m_categoryFilter[0] != '\0')
			{
				auto& tag = scene->registry().get<FaluEngine::TagComponent>(entity);
				std::string cat = tag.category;
				std::string filter = m_categoryFilter;
				std::transform(cat.begin(), cat.end(), cat.begin(), ::tolower);
				std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
				if (cat.find(filter) == std::string::npos) continue;
			}
			drawEntityNode(scene, entity);
		}

		if (ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered())
		{
			m_selected = entt::null;
		}

		// ドラッグ＆ドロップによる親子化解除
		ImVec2 remaining = ImGui::GetContentRegionAvail();
		if (remaining.y < 10.0f) remaining.y = 10.0f;
		ImGui::InvisibleButton("##HierarchyDrop", remaining);

		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* payload =
				ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
			{
				entt::entity dragged =
					*static_cast<const entt::entity*>(payload->Data);
				FaluEngine::Entity e(dragged, scene);
				e.removeParent();
				FaluEngine::SceneManager::get().markDirty();
			}
			// ContentBrouwserからPrefabをドロップして生成する
			if (const ImGuiPayload* assetPayload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
			{
				const std::string path = static_cast<const char*>(assetPayload->Data);
				if (PrefabActions::isPrefabPath(path))
					m_pendingPrefab = { PrefabActions::Kind::Instantiate,entt::null,entt::null,path };
			}
			ImGui::EndDragDropTarget();
		}
		// ツリーの描画が終わってからPrefab操作を実行
		if (m_pendingPrefab.kind != PrefabActions::Kind::None)
		{
			const PrefabActions::Request req = std::move(m_pendingPrefab);
			m_pendingPrefab = {};
			m_selected = PrefabActions::execute(*scene, req, m_selected);
		}

		ImGui::End();
	}

	void HierarchyPanel::drawEntityNode(FaluEngine::Scene* scene, entt::entity entity)
	{
		auto& tag = scene->registry().get<FaluEngine::TagComponent>(entity);
		auto& rel = scene->registry().get<FaluEngine::RelationshipComponent>(entity);

		bool hasChildren = !rel.children.empty();

		ImGuiTreeNodeFlags flags =
			ImGuiTreeNodeFlags_OpenOnArrow |
			ImGuiTreeNodeFlags_SpanAvailWidth;

		if (!hasChildren)
			flags |= ImGuiTreeNodeFlags_Leaf;

		if (m_selected == entity)
			flags |= ImGuiTreeNodeFlags_Selected;

		// Prefabのインスタンスのルートは青色で表示
		const bool isPrefabRoot = scene->registry().all_of<FaluEngine::PrefabInstanceComponent>(entity);
		if (isPrefabRoot) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.45f, 0.75f, 1.0f, 1.0f));

		bool opened = ImGui::TreeNodeEx(
			reinterpret_cast<void*>(static_cast<uint64_t>(entity)),
			flags,"%s",tag.name.c_str());
		if (isPrefabRoot) ImGui::PopStyleColor();

		if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
			m_selected = entity;

		// ドラッグソース
		if (ImGui::BeginDragDropSource())
		{
			ImGui::SetDragDropPayload("ENTITY_DRAG", &entity, sizeof(entt::entity));
			ImGui::Text("Move: %s", tag.name.c_str());
			ImGui::EndDragDropSource();
		}

		// ドロップターゲット
		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* payload =
				ImGui::AcceptDragDropPayload("ENTITY_DRAG"))
			{
				entt::entity dragged = *static_cast<const entt::entity*>(payload->Data);

				// 自分自身は無視
				if (dragged != entity && !isDescendantOf(scene,dragged,entity))
				{
					FaluEngine::Entity child(dragged, scene);
					FaluEngine::Entity parent(entity, scene);
					child.setParent(parent);
					FaluEngine::SceneManager::get().markDirty();
				}
			}
			// ContentBrowserからPrefabをドロップすると、このEntityの子として生成する
			if (const ImGuiPayload* assetPayload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
			{
				const std::string path = static_cast<const char*>(assetPayload->Data);
				if (PrefabActions::isPrefabPath(path))
					m_pendingPrefab = { PrefabActions::Kind::Instantiate,entt::null,entity,path };
			}

			ImGui::EndDragDropTarget();
		}

		
		// 右クリックメニュー
		if (ImGui::BeginPopupContextItem())
		{
			if (ImGui::MenuItem(TR("Create Child Entity")))
			{
				auto child = scene->createEntity("New Entity");
				child.setParent(FaluEngine::Entity(entity, scene));
			}

			FaluEngine::Entity e(entity, scene);
			if (e.hasParent())
			{
				if (ImGui::MenuItem(TR("Unparent")))
				{
					e.removeParent();
					FaluEngine::SceneManager::get().markDirty();
				}
			}

			//=== Prefab ======
			ImGui::Separator();
			if (isPrefabRoot)
			{
				if (ImGui::MenuItem(TR("Apply to Prefab")))
					m_pendingPrefab = { PrefabActions::Kind::Apply,entity,entt::null,{} };
				if (ImGui::MenuItem(TR("Revert to Prefab")))
					m_pendingPrefab = { PrefabActions::Kind::Revert,entity,entt::null,{} };
				if (ImGui::MenuItem(TR("Unpack to Prefab")))
					m_pendingPrefab = { PrefabActions::Kind::Unpack,entity,entt::null,{} };
			}
			else if (ImGui::MenuItem(TR("Create Prefab")))
			{
				m_pendingPrefab = { PrefabActions::Kind::Create,entity,entt::null,{} };
			}

			ImGui::Separator();
			if (ImGui::MenuItem(TR("Delete Entity")))
			{
				FaluEngine::Entity e(entity, scene);
				scene->destroyEntity(e);
				FaluEngine::SceneManager::get().markDirty();
				if (m_selected == entity) m_selected = entt::null;
			}
			ImGui::EndPopup();
		}

		if (opened)
		{
			for (auto child : rel.children)
				drawEntityNode(scene, child);
			ImGui::TreePop();
		}
	}

	bool HierarchyPanel::isDescendantOf(FaluEngine::Scene* scene, entt::entity ancestor, entt::entity node)
	{
		auto& reg = scene->registry();
		entt::entity current = node;
		while (current != entt::null && reg.all_of<FaluEngine::RelationshipComponent>(current))
		{
			auto& rel = reg.get<FaluEngine::RelationshipComponent>(current);
			if (rel.parent == ancestor) return true;
			current = rel.parent;
		}
		return false;
	}
}
