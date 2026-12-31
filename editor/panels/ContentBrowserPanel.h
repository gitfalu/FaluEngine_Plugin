#pragma once
#include <imgui.h>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include <entt/entt.hpp>
#include "../DirectoryWatcher.h"

namespace FaluEngine
{
	class Scene;
}

namespace Editor {

	enum class AssetType {
		Unknown,
		Mesh, // .obj,.fbx,.gltf
		Texture, // .png,.jpg,.dds,.tga 
		NormalMap, // normal
		Shader, // .hlsl 
		Scene, // .scene
		Script, // .lua
		Folder, 
		Material,// .mat
		NativeScript, // .h/.hpp/.cpp
		SpriteSheet, // .fsprite
		SpriteClip, // .fanim2d
		Prefab, // .prefab
		AnimationClip, // .fanim
	};

	struct ContentEntry {
		std::filesystem::path path;
		std::string name;
		AssetType type = AssetType::Unknown;
		bool isDirectory = false;
	};

	class ContentBrowserPanel {
	public:
		void init(const std::filesystem::path& rootPath);
		bool draw(FaluEngine::Scene* scene, entt::entity selected);

		[[nodiscard]] const std::string& getDraggedPath() const noexcept { return m_draggedPath; }
		[[nodiscard]] AssetType getDraggedAssetType() const noexcept { return m_draggedType; }
		void clearDragged() { m_draggedPath.clear(); }

		/// @brief 次のフレームでフォルダの内容を読み直す
		void requestRefresh() noexcept { m_refreshRequested = true; }

		/// @brief エクスプローラーからパネル内へのD&Dでフォルダ内部へコピーする
		/// @param files 
		/// @param screenX 
		/// @param screenY 
		void onFileDropped(const std::vector<std::filesystem::path>& files, float screenX, float screenY);

		/// @brief ファイル/フォルダを指定フォルダへコピーして取り込む
		/// @param files 
		/// @param destDir 
		void importFiles(const std::vector<std::filesystem::path>& files, const std::filesystem::path& destDir);

		/// @brief ダブルクリックされた.fspriteのアセットパスを取り出す(無ければ空)。取り出すと消える
		/// @return 
		[[nodiscard]] std::string takeSpriteEditorRequest() { return std::move(std::exchange(m_openSpriteRequest, {})); }

		/// @brief ダブルクリックによって選択された.sceneファイルのパスチェックを行う、ミスすればからのパスを取得
		/// @return パスチェックは呼び出し元に委託するためアセットのフルパスかからのパス
		[[nodiscard]] std::string takeOpenSceneRequest() { return std::exchange(m_openSceneRequest, {}); }
	private:
		//= 左ペイン：フォルダツリー
		void drawFolderTree(const std::filesystem::path& path);

		//= 右ペイン：フォルダツリー
		bool drawFilePanel(FaluEngine::Scene* scene, entt::entity selected);
		bool drawGridView(FaluEngine::Scene* scene, entt::entity selected);
		bool drawListView(FaluEngine::Scene* scene, entt::entity selected);
		bool drawEntry(const ContentEntry& entry,
			FaluEngine::Scene* scene, entt::entity selected,
			bool isGrid);

		// 右クリックメニュー
		void drawContextMenu();

		void refresh();
		void navigateTo(const std::filesystem::path& path);
		AssetType detectType(const std::filesystem::path& path);
		const char* getTypeIcon(AssetType type);
		ImVec4 getTypeColor(AssetType type);

		void applyToEntity(const ContentEntry& entry,
			FaluEngine::Scene* scene, entt::entity selected);

	private:
		std::filesystem::path m_rootPath;
		std::filesystem::path m_currentPath;
		std::vector<ContentEntry> m_entries;

		bool m_gridView = true;
		float m_iconSize = 80.0f;

		std::string m_draggedPath;
		AssetType m_draggedType = AssetType::Unknown;

		char m_searchBuf[256] = {};

		float m_leftPaneWidth = 180.0f;

		// フォルダ内容の自動同期
		DirectoryWatcher m_watcher;
		// D&D判定範囲矩形
		ImVec2 m_windowPos = { 0.0f,0.0f };
		ImVec2 m_windowSize = { 0.0f,0.0f };

		std::filesystem::path m_pendingNavigate;
		bool m_hasPendingNavigate = false;
		bool m_refreshRequested = false;

		// C++ スクリプト作成ダイアログ
		bool m_openScriptPopup = false;
		char m_newScriptName[128] = {};
		std::string m_scriptError;

		// アセット作成(.fsprite/.fanim2d)
		int m_createAssetKind = 0;
		bool m_openAssetPopup = false;
		char m_newAssetName[128] = {};
		std::string m_assetError;
		std::string m_openSpriteRequest;
		std::string m_openSceneRequest;
	};
}
