/*****************************************************************//**
 * \file   SceneHistory.h
 * \brief  スナップショットの差分を積んでUndoRedoを行う
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <deque>
#include <functional>
#include <initializer_list>
#include <string>
#include <entt/entt.hpp>
#include "SceneDelta.h"

namespace FaluEngine { class Scene; }

namespace Editor
{
	class SceneHistory
	{
	public:
		using ChangedCallback = std::function<void(const std::string& snapshot)>;

		void init(ChangedCallback onChanged) { m_onChanged = std::move(onChanged); }
		/// @brief 履歴をすべて捨てる
		void reset();

		/// @brief 要求を受付適用をupdateで行えるようにする描画中の破棄を避ける
		void requestUndo() noexcept { m_request = -1; }
		void requestRedo() noexcept { m_request = 1; }
		/// @brief Undo/Redoが可能か
		/// @return 
		[[nodiscard]] bool canUndo() const noexcept { return !m_undo.empty(); }
		[[nodiscard]] bool canRedo() const noexcept { return !m_redo.empty(); }

		/// @brief Undo / Redo される操作の説明
		/// @return 
		[[nodiscard]] std::string undoDescription() const { return describe(m_undo); }
		[[nodiscard]] std::string redoDescription() const { return describe(m_redo); }
		/// @brief 自動判定できない操作名を操作した場所で補足する
		/// @param note 
		void annotate(std::string note) { m_note = std::move(note); }
		/// @brief 積んでいない変更を確定する
		/// @param scene 
		void flush(FaluEngine::Scene& scene);
		/// @brief 毎フレームすべてのパネルの描画後に呼び出しを行い、操作や変更を監視
		/// @param scene 
		/// @param editing 
		/// @param refs 
		void update(FaluEngine::Scene* scene, bool editing, std::initializer_list<entt::entity*> refs);

	private:
		/// @brief 操作の詳細内容
		struct Source
		{
			std::string window;
			std::string note;
			bool menu = false;
			bool gizmo = false;
			bool dragDrop = false;
			bool deleteKey = false;
		};

		struct Entry
		{
			std::vector<Change> changes;
			ChangeSummary summary;
			Source source;
			size_t bytes = 0;
		};

		void trackSource();
		void commit(FaluEngine::Scene& scene);
		void step(FaluEngine::Scene& scene, bool undo, std::initializer_list<entt::entity*> refs);
		void trim();
		[[nodiscard]] static std::string describe(const std::deque<Entry>& stack);

		static constexpr size_t kMaxSteps = 100;
		static constexpr size_t kMaxBytes = 32 * 1024 * 1024;

		static constexpr int kSettleFrames = 2;

		ChangedCallback m_onChanged;
		std::deque<Entry> m_undo;
		std::deque<Entry> m_redo;
		std::string m_current;
		nlohmann::json m_state;
		Source m_source;
		std::string m_lastWindow;
		std::string m_note;
		const FaluEngine::Scene* m_scene = nullptr;

		int m_request = 0;
		int m_idleFrames = 0;
		bool m_pendingCheck = false;
		bool m_needBaseline = true;
		bool m_notifyBaseline = false;
	};
}
