#include "ContentBrowserPanel.h"
#include "asset/loaders/SpriteAsset.h"
#include <FaluEngine/Localization.h>
#include "asset/loaders/AnimationCache.h"
#include "asset/loaders/AnimationClipAsset.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Prefab.h"
#include "FaluEngine/Component.h"
#include "scene/SceneManager.h"
#include "core/PathResolver.h"
#include "plugin/ScriptProjectGenerator.h"
#include "plugin/HotReloadManager.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>

namespace Editor{
	static void instantiatePrefabAsset(const ContentEntry& entry, FaluEngine::Scene* scene)
	{
		if (!scene) return;
		const std::string assetPath = FaluEngine::PathResolver::toAssetPath(entry.path);
		if (FaluEngine::Prefab::instantiate(*scene, assetPath).isValid())
			FaluEngine::SceneManager::get().markDirty();
	}

	static bool drawClipExtractMenu(const ContentEntry& entry)
	{
		if (entry.type != AssetType::Mesh || !ImGui::BeginPopupContextItem("##meshMenu")) return false;
		bool created = false;
		if (ImGui::MenuItem(TR("Extract Animation Clips")))
		{
			const int count = FaluEngine::extractAnimationClips(
				FaluEngine::PathResolver::toAssetPath(entry.path));
			if (count < 0) LOG_WARN("ContentBrowser: no animation in '{}'", entry.name);
			else LOG_INFO("ContentBrowser: {} animation clip(s) created from '{}'", count, entry.name);
			created = count > 0;
		}
		ImGui::EndPopup();
		return created;
	}

	static std::filesystem::path makeUniquePath(const std::filesystem::path& wanted)
	{
		std::error_code ec;
		if (!std::filesystem::exists(wanted, ec)) return wanted;

		const auto dir = wanted.parent_path();
		const auto stem = wanted.stem().native();
		const auto ext = wanted.extension().native();
		for (int i = 0; i < 10000; ++i)
		{
			std::filesystem::path candiate = dir / (stem + L" (" + std::to_wstring(i) + L")" + ext);
			if (!std::filesystem::exists(candiate, ec)) return candiate;
		}

		return wanted;
	}

	void ContentBrowserPanel::init(const std::filesystem::path& rootPath)
	{
		const std::string pathUtf8 = FaluEngine::PathResolver::toUtf8(rootPath);
		const auto fullPath = FaluEngine::PathResolver::resolve(pathUtf8);
		m_rootPath = fullPath;
		m_currentPath = m_rootPath;
		refresh();
	}

	bool ContentBrowserPanel::draw(FaluEngine::Scene* scene, entt::entity selected)
	{
		bool sceneChanged = false;
		ImGui::Begin("Content Browser");

		m_windowPos = ImGui::GetWindowPos();
		m_windowSize = ImGui::GetWindowSize();

		if (m_watcher.pollChangeed())
		{
			std::error_code ec;
			while (m_currentPath != m_rootPath && !std::filesystem::exists(m_currentPath, ec))
				m_currentPath = m_currentPath.parent_path();
			m_refreshRequested = true;
		}

		if (m_refreshRequested)
		{
			m_refreshRequested = false;
			refresh();
		}

		{
			std::vector<std::filesystem::path> crumbs;
			std::filesystem::path p = m_currentPath;
			while (true) {
				crumbs.push_back(p);
				if (p == m_rootPath) break;
				auto parent = p.parent_path();
				if (parent == p) break;
				p = parent;
			}
			std::reverse(crumbs.begin(), crumbs.end());

			for (size_t i = 0; i < crumbs.size(); ++i) {
				std::string label = (crumbs[i] == m_rootPath)
					? "assets"
					: FaluEngine::PathResolver::toUtf8(crumbs[i].filename());

				if (crumbs[i] == m_currentPath) {
					ImGui::TextColored({ 1.0f,1.0f,1.0f,1.0f }, "%s", label.c_str());
				}
				else {
					ImGui::PushStyleColor(ImGuiCol_Button, { 0.0f,0.0f,0.0f,0.0f });
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, { 0.3f,0.3f,0.3f,1.0f });
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, { 0.4f,0.4f,0.4f,1.0f });
					ImGui::PushStyleColor(ImGuiCol_Text, { 0.6f,0.8f,1.0f,1.0f });

					if (ImGui::SmallButton(label.c_str()))
						navigateTo(crumbs[i]);

					ImGui::PopStyleColor(4);
				}

				if (i < crumbs.size() - 1) {
					ImGui::SameLine(0, 2);
					ImGui::TextDisabled(">");
					ImGui::SameLine(0, 2);
				}
			}
		}

		ImGui::SameLine();

		if (ImGui::SmallButton(m_gridView ? "[Grid]" : "[List]"))
			m_gridView = !m_gridView;

		ImGui::SameLine();

		if (ImGui::SmallButton(TR("[Refresh]"))) refresh();


		if (m_gridView) {
			ImGui::SameLine();
			ImGui::SetNextItemWidth(80.0f);
			ImGui::SliderFloat("##IconSize", &m_iconSize, 48.0f, 128.0f, "%.0f");
		}

		ImGui::SameLine();

		ImGui::SetNextItemWidth(160.0f);
		ImGui::InputText("##Search", m_searchBuf, sizeof(m_searchBuf));
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip(TR("Search files"));

		ImGui::Separator();

		//==== 左右ペイン =======
		//-左ペイン：フォルダツリー
		ImGui::BeginChild("##FolderTree", { m_leftPaneWidth,0 }, true);
		drawFolderTree(m_rootPath);
		ImGui::EndChild();

		// リサイザー
		ImGui::SameLine();
		ImGui::PushStyleColor(ImGuiCol_Button, { 0.3f,0.3f,0.3f,1.0f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, { 0.5f,0.5f,0.5f,1.0f });
		ImGui::Button("##Resizer", { 4.0f,-1.0f });
		ImGui::PopStyleColor(2);
		if (ImGui::IsItemActive())
		{
			m_leftPaneWidth += ImGui::GetIO().MouseDelta.x;
			m_leftPaneWidth = std::clamp(m_leftPaneWidth,80.0f,400.0f);
		}

		//-右ペイン：ファイル一覧
		ImGui::SameLine();
		ImGui::BeginChild("FilePanel", { 0,0 }, false);
		sceneChanged = drawFilePanel(scene,selected);
		drawContextMenu();
		ImGui::EndChild();

		ImGui::End();

		if (m_hasPendingNavigate)
		{
			m_currentPath = m_pendingNavigate;
			refresh();
			m_hasPendingNavigate = false;
		}

		return sceneChanged;
	}

	void ContentBrowserPanel::onFileDropped(const std::vector<std::filesystem::path>& files, float screenX, float screenY)
	{
		const bool inside =
			screenX >= m_windowPos.x && screenX <= m_windowPos.x + m_windowSize.x &&
			screenY >= m_windowPos.y && screenY <= m_windowPos.y + m_windowSize.y;

		if (!inside)
		{
			LOG_WARN("ContentBrowser: drop the files onto the Content Browser to import them");
			return;
		}

		importFiles(files, m_currentPath);
	}

	void ContentBrowserPanel::importFiles(const std::vector<std::filesystem::path>& files, const std::filesystem::path& destDir)
	{
		namespace fs = std::filesystem;
		int ok = 0, failed = 0;

		for (const auto& src : files)
		{
			std::error_code ec;
			if (!fs::exists(src, ec)) { ++failed; continue; }

			const fs::path dst = makeUniquePath(destDir / src.filename());

			if (fs::is_directory(src, ec))
			{
				const auto rel = fs::relative(destDir, src, ec);
				if (!ec && !rel.empty() && *rel.begin() != fs::path(".."))
				{
					LOG_ERROR("ContentBrowser: cannot import a folder into itself: '{}'",
						FaluEngine::PathResolver::toUtf8(src));
					++failed;
					continue;
				}
				ec.clear();
				fs::copy(src, dst, fs::copy_options::recursive, ec);
			}
			else
			{
				fs::copy_file(src, dst, ec);
			}

			if (ec)
			{
				LOG_ERROR("ContentBrowser: import failed '{}':{}",
					FaluEngine::PathResolver::toUtf8(src), ec.message());
				++failed;
			}
			else
			{
				LOG_INFO("ContentBrowser: imported '{}'",
					FaluEngine::PathResolver::toUtf8(dst));
				++ok;
			}
		}

		if (ok > 0) m_refreshRequested = true;
		if (failed > 0) LOG_WARN("ContentBrowser: {} file(s) could not be imported",
			failed);
	}

	void ContentBrowserPanel::refresh()
	{
		m_entries.clear();

		if (!std::filesystem::exists(m_currentPath)) return;

		//-フォルダを先に、ファイルを後に並べる
		std::vector<ContentEntry> dirs, files;
		std::error_code ec;

		auto it = std::filesystem::directory_iterator(m_currentPath,ec);
		if (ec) {
			LOG_ERROR("ContentBrowser: failed to open directory '{}': {}",
				FaluEngine::PathResolver::toUtf8(m_currentPath), ec.message());
			return;
		}

		const std::filesystem::directory_iterator end;

		while(it != end)
		{		
			std::error_code entryEc;
			bool isDir = it->is_directory(entryEc);
			if (entryEc)
			{
				LOG_WARN("ContentBrowser: skipping inaccessible entry '{}': {}",
					FaluEngine::PathResolver::toUtf8(it->path()), entryEc.message());
			}
			else
			{
				ContentEntry ce;
				ce.path = it->path();
				ce.name = FaluEngine::PathResolver::toUtf8(it->path().filename());
				ce.isDirectory = isDir;
				ce.type = detectType(it->path());
				(ce.isDirectory ? dirs : files).push_back(ce);
			}

			it.increment(ec);
			if (ec)
			{
				LOG_WARN("ContentBrowser: stopped enumerationg '{}': '{}'",
					FaluEngine::PathResolver::toUtf8(m_currentPath), ec.message());
				break;
			}
		}

		//-アルファベット順にソート
		auto sortFn = [](const ContentEntry& a, const ContentEntry& b) {
			return a.name < b.name;
			};
		std::sort(dirs.begin(), dirs.end(), sortFn);
		std::sort(files.begin(), files.end(), sortFn);

		for (auto& d : dirs)m_entries.push_back(d);
		for (auto& f : files) m_entries.push_back(f);

	}

	void ContentBrowserPanel::drawFolderTree(const std::filesystem::path& path)
	{
		
		if (!std::filesystem::exists(path)) return;

		std::string name = (path == m_rootPath)
			? "assets" 
			: FaluEngine::PathResolver::toUtf8(path.filename());

		bool hasSubDirs = false;
		const std::filesystem::directory_iterator end;
		std::error_code ec;
		auto it = std::filesystem::directory_iterator(path, ec);
		while (!ec && it != end)
		{
			std::error_code entryEc;
			if (it->is_directory(entryEc) && !entryEc) { hasSubDirs = true; break; }
			it.increment(ec);
		}
		ImGuiTreeNodeFlags flags =
			ImGuiTreeNodeFlags_OpenOnArrow |
			ImGuiTreeNodeFlags_SpanAvailWidth;

		if (!hasSubDirs) flags |= ImGuiTreeNodeFlags_Leaf;
		if (path == m_currentPath)
			flags |= ImGuiTreeNodeFlags_Selected;
		if (path == m_rootPath)
			flags |= ImGuiTreeNodeFlags_DefaultOpen;
		
		ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f,0.8f,0.2f,1.0f });
		bool opened = ImGui::TreeNodeEx(
			FaluEngine::PathResolver::toUtf8(path).c_str(), flags, "%s", name.c_str());
		ImGui::PopStyleColor();

		if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
			navigateTo(path);

		if (opened)
		{
			std::vector<std::filesystem::path> subDirs;
			std::error_code ec;
			auto it = std::filesystem::directory_iterator(path, ec);

			while(!ec && it != end)
			{
				std::error_code entryEc;
				
				if (it->is_directory(entryEc) && !entryEc) {
					subDirs.push_back(it->path());
				}
				it.increment(ec);
			}
			std::sort(subDirs.begin(), subDirs.end());
			for (auto& sub : subDirs)
				drawFolderTree(sub);

			ImGui::TreePop();
		}
	}

	bool ContentBrowserPanel::drawFilePanel(FaluEngine::Scene* scene, entt::entity selected)
	{
		return m_gridView ?
			drawGridView(scene, selected) : 
			drawListView(scene, selected);
	}

	bool ContentBrowserPanel::drawGridView(FaluEngine::Scene* scene, entt::entity selected)
	{
		bool changed = false;
		float panelWidth = ImGui::GetContentRegionAvail().x;
		int columns = (std::max)(1,static_cast<int>(panelWidth / (m_iconSize + 16.0f)));

		if (ImGui::BeginTable("##Grid", columns))
		{
			for (auto& entry : m_entries)
			{
				ImGui::TableNextColumn();
				if (drawEntry(entry, scene, selected, true))
					changed = true;
			}
			ImGui::EndTable();
		}
		return changed;
	}

	bool ContentBrowserPanel::drawListView(FaluEngine::Scene* scene, entt::entity selected)
	{
		bool changed = false;
		for (auto& entry : m_entries)
		{
			if (drawEntry(entry, scene, selected, false))
				changed = true;
		}
		return changed;
	}

	bool ContentBrowserPanel::drawEntry(const ContentEntry& entry, FaluEngine::Scene* scene, entt::entity selected, bool isGrid)
	{
		bool sceneChanged = false;

		const std::string pathStr = 
			FaluEngine::PathResolver::toUtf8(entry.path);
		const char* icon = getTypeIcon(entry.type);
		ImVec4 color = getTypeColor(entry.type);

		if (m_searchBuf[0] != '\0') {
			std::string name = entry.name;
			std::string filter = m_searchBuf;
			std::transform(name.begin(), name.end(), name.begin(), ::tolower);
			std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
			if (name.find(filter) == std::string::npos) return false;
		}

		ImGui::PushID(pathStr.c_str());

		if (isGrid)
		{
			ImGui::BeginGroup();
			ImGui::PushStyleColor(ImGuiCol_Button, { 0.2f,0.2f,0.2f,1.0f });
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, { 0.35f,0.35f,0.35f,1.0f });
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, { 0.45f,0.45f,0.45f,1.0f });

			ImGui::PushStyleColor(ImGuiCol_Text, color);
			ImGui::Button(icon, { m_iconSize,m_iconSize });
			ImGui::PopStyleColor(4);

			if (drawClipExtractMenu(entry)) requestRefresh();

			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
			{
				if (entry.isDirectory)
					navigateTo(entry.path);
				else if (entry.type == AssetType::Scene)
				{
					m_openSceneRequest = FaluEngine::PathResolver::toAssetPath(entry.path);
				}
				else if (entry.type == AssetType::Prefab)
				{
					instantiatePrefabAsset(entry, scene);
				}
				else if (entry.type == AssetType::SpriteSheet)
					m_openSpriteRequest = FaluEngine::PathResolver::toAssetPath(entry.path);
				else
					applyToEntity(entry, scene, selected);
			}

			//-ドラッグ操作
			const std::string assetPath = FaluEngine::PathResolver::toAssetPath(entry.path);

			if (!entry.isDirectory && ImGui::BeginDragDropSource()) {
				ImGui::SetDragDropPayload("ASSET_PATH", 
					assetPath.c_str(),
					assetPath.size() + 1);
				m_draggedPath = pathStr;
				m_draggedType = entry.type;
				ImGui::TextColored(color, "%s %s", icon, entry.name.c_str());
				ImGui::EndDragDropSource();
			}

			std::string displayName = entry.name;
			if (displayName.size() > 10)
				displayName = displayName.substr(0, 9) + "..";
			ImGui::TextColored(color, "%s", displayName.c_str());
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", entry.name.c_str());

			ImGui::EndGroup();
		}
		else
		{
			//=== リスト表示 ======
			ImGui::TextColored(color, "%s", icon);
			ImGui::SameLine();

			bool selected_item = false;
			if (ImGui::Selectable(entry.name.c_str(), &selected_item,
				ImGuiSelectableFlags_AllowDoubleClick)) {
				if (ImGui::IsMouseDoubleClicked(0)) {
					if (entry.isDirectory)
						navigateTo(entry.path);
					else if (entry.type == AssetType::Scene)
					{
						m_openSceneRequest = FaluEngine::PathResolver::toAssetPath(entry.path);
					}
					else if (entry.type == AssetType::Prefab)
					{
						instantiatePrefabAsset(entry,scene);
					}
					else if (entry.type == AssetType::SpriteSheet)
					{
						m_openSpriteRequest = FaluEngine::PathResolver::toAssetPath(entry.path);
					}
					else
					{
						applyToEntity(entry, scene, selected);
					}
				}
			}
			if (drawClipExtractMenu(entry)) requestRefresh();

			const std::string assetPath = FaluEngine::PathResolver::toAssetPath(entry.path);

			if (!entry.isDirectory && ImGui::BeginDragDropSource()) {
				ImGui::SetDragDropPayload(
					"ASSET_PATH", 
					assetPath.c_str(),
					assetPath.size() + 1);
				m_draggedPath = pathStr;
				m_draggedType = entry.type;
				ImGui::TextColored(color, "%s %s", icon, entry.name.c_str());
				ImGui::EndDragDropSource();
			}

			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", pathStr.c_str());
		}
		ImGui::PopID();
		return sceneChanged;
	}

	void ContentBrowserPanel::navigateTo(const std::filesystem::path& path)
	{
		if (std::filesystem::exists(path) && std::filesystem::is_directory(path))
		{
			m_pendingNavigate = path;
			m_hasPendingNavigate = true;
		}
	}

	AssetType ContentBrowserPanel::detectType(const std::filesystem::path& path)
	{
		if (std::filesystem::is_directory(path))return AssetType::Folder;

		std::string ext = path.extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

		if (ext == ".obj" || ext == ".fbx" || ext == ".gltf" || ext == ".glb")
			return AssetType::Mesh;

		if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" ||
			ext == ".dds" || ext == ".tga" || ext == ".bmp") {
			// ファイル名に"normal" "norm" "nrm" が含まれれば NormalMap
			std::string stem = path.stem().string();
			std::transform(stem.begin(), stem.end(), stem.begin(), ::tolower);
			if (stem.find("normal") != std::string::npos ||
				stem.find("_norm") != std::string::npos ||
				stem.find("_nrm") != std::string::npos)
				return AssetType::NormalMap;
			return AssetType::Texture;
		}

		if (ext == ".hlsl") return AssetType::Shader;
		if (ext == ".scene")return AssetType::Scene;
		if (ext == ".lua")return AssetType::Script;
		if (ext == ".mat") return AssetType::Material;
		if (ext == ".h" || ext == ".hpp" || ext == ".cpp" || ext == ".hxx" || ext == ".inl" ||
			ext == ".cpp" || ext == ".cc" || ext == ".cxx")
			return AssetType::NativeScript;
		if (ext == ".fsprite") return AssetType::SpriteSheet;
		if (ext == ".fanim2d") return AssetType::SpriteClip;
		if (ext == ".prefab") return AssetType::Prefab;
		if (ext == ".fanim") return AssetType::AnimationClip;
		return AssetType::Unknown;
	}

	const char* ContentBrowserPanel::getTypeIcon(AssetType type)
	{
		switch (type)
		{
		case Editor::AssetType::Unknown:	return "[DIR]";
		case Editor::AssetType::Mesh:		return "[OBJ]";
		case Editor::AssetType::Texture:	return "[TEX]";
		case Editor::AssetType::NormalMap:	return "[NRM]";
		case Editor::AssetType::Shader:		return "[SHD]";
		case Editor::AssetType::Scene:		return "[SCN]";
		case Editor::AssetType::Script:		return "[LUA]";
		case Editor::AssetType::NativeScript: return "[C++]";
		case Editor::AssetType::SpriteSheet: return "[SPR]";
		case Editor::AssetType::SpriteClip: return "[ANM]";
		case Editor::AssetType::Prefab: return "[PFB]";
		case Editor::AssetType::AnimationClip: return "[CLP]";
		default: return "[   ]";
		}
	}

	ImVec4 ContentBrowserPanel::getTypeColor(AssetType type)
	{
		switch (type)
		{
		case Editor::AssetType::Unknown: return { 1.0f,0.8f,0.2f,1.0f };
		case Editor::AssetType::Mesh: return { 0.4f,0.8f,1.0f,1.0f };
		case Editor::AssetType::Texture: return { 0.6f,1.0f,0.4f,1.0f };
		case Editor::AssetType::NormalMap: return { 0.8f,0.6f,1.0f,1.0f };
		case Editor::AssetType::Shader: return { 1.0f,0.5f,0.2f,1.0f };
		case Editor::AssetType::Scene: return { 1.0f,1.0f,0.4f,1.0f };
		case Editor::AssetType::Script: return { 0.4f,1.0f,0.8f,1.0f };
		case Editor::AssetType::NativeScript: return { 0.5f,0.7f,1.0f,1.0f };
		case Editor::AssetType::SpriteSheet: return { 1.0f,0.6f,0.8f,1.0f };
		case Editor::AssetType::SpriteClip: return { 1.0f,0.8f,0.5f,1.0f };
		case Editor::AssetType::Prefab: return { 0.45f,0.75f,1.0f,1.0f };
		case Editor::AssetType::AnimationClip: return { 1.0f,0.65f,0.35f,1.0f };
		default: return { 0.7f,0.7f,0.7f,1.0f };
		}

	}
	void ContentBrowserPanel::applyToEntity(const ContentEntry& entry, FaluEngine::Scene* scene, entt::entity selected)
	{
		// C++スクリプトはダブルクリックで関連つけられたエディタ(VisualStudio)で開く
		if (entry.type == AssetType::NativeScript)
		{
			FaluEngine::ScriptProjectGenerator::openFile(entry.path);
			return;
		}

		if (!scene || selected == entt::null) return;
		if (!scene->registry().all_of<FaluEngine::MeshComponent>(selected)) return;

		auto& m = scene->registry().get<FaluEngine::MeshComponent>(selected);

		const std::string assetPath = FaluEngine::PathResolver::toAssetPath(entry.path);
		switch (entry.type)
		{
		case AssetType::Mesh:
		{
			m.meshPath = FaluEngine::PathResolver::toAssetPath(entry.path);
			m.cachedMesh = nullptr;

			// Animation月のモデルの場合Animatorを自動追加
			auto& clips = FaluEngine::AnimationCache::get().getAnimations(assetPath);
			if (!clips.empty())
			{
				FaluEngine::Entity e(selected, scene);
				if (!e.hasComponent<FaluEngine::AnimatorComponent>())
				{
					auto& animator = e.addComponent<FaluEngine::AnimatorComponent>();
					animator.currentClipName = clips[0]->name.c_str();
					animator.playing = true;
					animator.loop = true;
				}
			}
			break;
		}
		case AssetType::AnimationClip:
		{
			FaluEngine::Entity e(selected, scene);
			if (!e.hasComponent<FaluEngine::AnimatorComponent>())
				e.addComponent<FaluEngine::AnimatorComponent>();
			auto& animator = e.getComponent<FaluEngine::AnimatorComponent>();
			animator.clipAsset.path = assetPath;
			animator.playbackTime = 0.0f;
			FaluEngine::SceneManager::get().markDirty();
			break;
		}
		case AssetType::Texture:
			break;
		case AssetType::NormalMap:
			break;
		case AssetType::Material:
			m.materialPath = FaluEngine::PathResolver::toAssetPath(entry.path);
			m.cachedMaterial = nullptr;
			break;
		default: break;
		}
	}

	void ContentBrowserPanel::drawContextMenu()
	{
		auto& gen = FaluEngine::ScriptProjectGenerator::get();
		const bool hasGen = gen.isInitialized(); // C++ プロジェクト未初期化でも、アセット作成メニューは使えるように

		if (ImGui::BeginPopupContextWindow("##ContentContext", 
			ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
		{
			if (ImGui::BeginMenu("Create"))
			{
				if (hasGen && ImGui::MenuItem("C++ Script"))
				{
					m_openScriptPopup = true;
					m_newScriptName[0] = '\0';
					m_scriptError.clear();
				}
				if (ImGui::MenuItem("Sprite Sheet (.fsprite)"))
				{
					m_createAssetKind = 1;
					m_openAssetPopup = true;
					m_newAssetName[0] = '\0';
					m_assetError.clear();
				}
				if (ImGui::MenuItem("Sprite Clip (.fanim2d)"))
				{
					m_createAssetKind = 2;
					m_openAssetPopup = true;
					m_newAssetName[0] = '\0';
					m_assetError.clear();
				}
				ImGui::EndMenu();
			}
			if (hasGen) ImGui::Separator();
			if (hasGen && ImGui::MenuItem("Open C++ Project"))
			{
				gen.regenerate();
				if (!gen.openSolution())
					LOG_ERROR("ContentBrowser: failed to open C++ project");
			}
			if (hasGen && ImGui::MenuItem("Regenerate C++ Project"))
			{
				const auto r = gen.regenerate();
				if (r.changed) FaluEngine::HotReloadManager::get().requestRebuild();
			}
			ImGui::EndPopup();
		}

		if (m_openScriptPopup)
		{
			ImGui::OpenPopup("Create C++ Script");
			m_openScriptPopup = false;
		}

		if (ImGui::BeginPopupModal("Create C++ Script", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			ImGui::TextDisabled("%s", FaluEngine::PathResolver::toUtf8(m_currentPath).c_str());
			ImGui::SetNextItemWidth(300.0f);
			if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
			const bool enter = ImGui::InputText("##ScriptName", m_newScriptName, sizeof(m_newScriptName),
				ImGuiInputTextFlags_EnterReturnsTrue);

			if (!m_scriptError.empty())
				ImGui::TextColored({ 1.0f,0.4f,0.4f,1.0f }, "%s", m_scriptError.c_str());

			const bool create = ImGui::Button("Create", { 100.0f,0.0f }) || enter;
			ImGui::SameLine();
			if (ImGui::Button("Cancel", { 100.0f,0.0f })) ImGui::CloseCurrentPopup();

			if (create)
			{
				std::string err;
				if (gen.createNativeScript(m_currentPath, m_newScriptName, err))
				{
					refresh();
					// 新規スクリプトをすぐInspectorで選べるようにビルド＋リロードを走らせる
					FaluEngine::HotReloadManager::get().requestRebuild();
					ImGui::CloseCurrentPopup();
				}
				else
				{
					m_scriptError = err;
				}
			}
			ImGui::EndPopup();
		}

		//=== アセット作成 =====
		if (m_openAssetPopup)
		{
			ImGui::OpenPopup("Create Asset");
			m_openAssetPopup = false;
		}

		if (ImGui::BeginPopupModal("Create Asset", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			const char* ext = (m_createAssetKind == 1) ? ".fsprite" : ".fanim2d";
			ImGui::TextDisabled("%s", FaluEngine::PathResolver::toUtf8(m_currentPath).c_str());
			ImGui::SetNextItemWidth(260.0f);
			if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
			const bool enter = ImGui::InputText("##AssetName", m_newAssetName, sizeof(m_newAssetName),
				ImGuiInputTextFlags_EnterReturnsTrue);
			ImGui::SameLine();
			ImGui::TextDisabled("%s", ext);

			if (!m_assetError.empty())
				ImGui::TextColored({ 1.0f,0.4f,0.4f,1.0f }, "%s", m_assetError.c_str());

			const bool create = ImGui::Button("Create", { 100.0f,0.0f }) || enter;
			ImGui::SameLine();
			if (ImGui::Button("Cancel", { 100.0f,0.0f })) ImGui::CloseCurrentPopup();

			if (create)
			{
				const std::string name = m_newAssetName;
				if (name.empty() || name.find_first_of("\\/:*?\"<>|") != std::string::npos)
				{
					m_assetError = "Invalid file name.";
				}
				else
				{
					const auto path = m_currentPath / (name + ext);
					if (std::filesystem::exists(path))
					{
						m_assetError = "File already exists.";
					}
					else
					{
						const std::string assetPath = FaluEngine::PathResolver::toAssetPath(path);
						bool ok = false;
						if (m_createAssetKind == 1) { FaluEngine::SpriteSheetAsset s; ok = FaluEngine::saveSpriteSheet(s, assetPath); }
						else { FaluEngine::SpriteClipAsset c; ok = FaluEngine::saveSpriteClip(c, assetPath); }

						if (ok)
						{
							refresh();
							if (m_createAssetKind == 1) m_openSpriteRequest = assetPath; // 作成後そのままエディタで開く
							ImGui::CloseCurrentPopup();
						}
						else m_assetError = "Failed to create file.";
					}
				}
			}
			ImGui::EndPopup();
		}
	}
}
