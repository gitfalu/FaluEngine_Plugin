/*****************************************************************//**
 * \file   SceneDocument.h
 * \brief  編集中のシーンの保存状態と、シーンを失う操作をまとめて管理する
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <functional>
#include <string>

namespace Editor
{
	class SceneDocument
	{
	public:
		struct Hooks
		{
			std::function<void()> beforeSceneChange;
			std::function<void()> stopPlay;
			std::function<void()> quit;
		};

		void init(Hooks hooks) { m_hooks = std::move(hooks); }

		void requestNewScene() { request(Action::NewScene, {}); }
		void requestOpenByName(const std::string& name) { request(Action::OpenByName, name); }
		void requestOpenFile(const std::string& path) { request(Action::OpenFile, path); }
		void requestExit() { request(Action::Exit, {}); }
		/// @brief 名前からシーンを開く
		/// @param name 
		void openByName(const std::string& name);
		bool save();
		/// @brief 未保存の変更があるか
		/// @return 
		[[nodiscard]] bool hasUnsavedChanges() const;
		/// @brief 指定したスナップショットが最後に保存した内容と同じか確認
		/// @param snapshot 
		/// @return 
		[[nodiscard]] bool matchesSaved(const std::string& snapshot) const
		{
			return !m_savedSnapshot.empty() && snapshot == m_savedSnapshot;
		}

		void update();

	private:
		enum class Action { None, NewScene, OpenByName, OpenFile, Exit };

		void request(Action action, const std::string& target);
		void execute();
		void openFile(const std::string& path);
		void markSaved();
		void drawConfirmPopup();
		void drawNewScenePopup();

		Hooks m_hooks;
		Action m_pending = Action::None;
		std::string m_target;
		std::string m_savedSnapshot;

		bool m_confirming = false;
		bool m_saveFailed = false;
		bool m_openNamePopup = false;
		char m_nameBuf[128] = "NewScene";
		const char* m_nameError = nullptr;
	};
}
