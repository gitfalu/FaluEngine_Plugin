#include "SceneHistory.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/Localization.h"
#include "FaluEngine/Scene.h"
#include "core/logger.h"
#include "core/Profiler.h"
#include "physics/PhysicsSystem.h"
#include "scene/SceneSerializer.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <cstdint>
#include <utility>
#include <vector>

namespace Editor
{
	namespace
	{
		std::string capture(FaluEngine::Scene& scene)
		{
			FALU_PROFILE_SCOPE("Editor.History.Capture");
			try
			{
				return FaluEngine::SceneSerializer(scene).serializeToString();
			}
			catch (const std::exception& e)
			{
				LOG_ERROR("SceneHistory: snapshot failed: {}", e.what());
				return {};
			}
		}

		bool isInteractiong()
		{
			if (ImGui::IsAnyItemActive() || ImGuizmo::IsUsing()) return true;
			for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k)
				if(ImGui::IsKeyDown(static_cast<ImGuiKey>(k))) return true;
			return false;
		}

		uint64_t uuidOf(FaluEngine::Scene& scene, entt::entity e)
		{
			auto& reg = scene.registry();
			if (e == entt::null || !reg.valid(e)) return 0;
			const auto* id = reg.try_get<FaluEngine::IDComponent>(e);
			return id ? id->uuid : 0;
		}

		entt::entity findByUuid(FaluEngine::Scene& scene, uint64_t uuid)
		{
			if (uuid == 0) return entt::null;
			for (auto e : scene.registry().view<FaluEngine::IDComponent>())
				if (scene.registry().get<FaluEngine::IDComponent>(e).uuid == uuid) return e;
			return entt::null;
		}
	}

	void SceneHistory::reset()
	{
		m_undo.clear();
		m_redo.clear();
		m_current.clear();
		m_state = nullptr;
		m_source = {};
		m_note.clear();
		m_request = 0;
		m_idleFrames = 0;
		m_pendingCheck = false; 
		m_needBaseline = true;
		m_notifyBaseline = false;
	}

	void SceneHistory::flush(FaluEngine::Scene& scene)
	{
		if (m_scene == &scene && !m_needBaseline) commit(scene);
		m_pendingCheck = false;
	}

	void SceneHistory::update(FaluEngine::Scene* scene, bool editing, std::initializer_list<entt::entity*> refs)
	{
		if (!scene) { reset(); m_scene = nullptr; return; }
		if (scene != m_scene) { reset(); m_scene = scene; }

		if (!editing)
		{
			m_request = 0;
			m_pendingCheck = false;
			m_needBaseline = true;
			return;
		}

		if (m_needBaseline)
		{
			m_current = capture(*scene);
			m_state = toKeyedState(nlohmann::json::parse(m_current, nullptr, false));
			m_needBaseline = false;
			if (m_notifyBaseline && m_onChanged) m_onChanged(m_current);
			m_notifyBaseline = false;
		}

		if (const int request = std::exchange(m_request, 0))
		{
			if (ImGui::IsAnyMouseDown() || ImGuizmo::IsUsing()) return;

			commit(*scene);
			m_pendingCheck = false;
			step(*scene, request < 0, refs);
			return;
		}

		if (isInteractiong())
		{
			if (!m_pendingCheck) m_source = {};
			trackSource();
			m_pendingCheck = true;
			m_idleFrames = 0;
			return;
		}

		if (m_pendingCheck && ++m_idleFrames >= kSettleFrames)
		{
			commit(*scene);
			m_pendingCheck = false;
		}
	}

	void SceneHistory::trackSource()
	{
		if (ImGuiWindow* window = ImGui::GetCurrentContext()->NavWindow)
		{
			if (window->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_ChildMenu))
			{
				m_source.menu = true;
			}
			else
			{
				const std::string name = window->RootWindow->Name;
				m_lastWindow = name.substr(0, name.find("##"));
			}
		}

		m_source.window = m_lastWindow == "DockSpace" ? std::string{} : m_lastWindow;
		m_source.gizmo |= ImGuizmo::IsUsing();
		m_source.dragDrop |= ImGui::GetDragDropPayload() != nullptr;
		m_source.deleteKey |= ImGui::IsKeyDown(ImGuiKey_Delete);
	}

	void SceneHistory::commit(FaluEngine::Scene& scene)
	{
		std::string snapshot = capture(scene);
		if (snapshot.empty() || snapshot == m_current)
		{
			m_note.clear();
			return;
		}

		nlohmann::json next = toKeyedState(nlohmann::json::parse(snapshot, nullptr, false));
		Entry entry;
		entry.changes = diffState(m_state, next);
		if (!entry.changes.empty())
		{
			entry.summary = summarize(m_state, next, entry.changes);
			entry.source = std::move(m_source);
			entry.source.note = std::move(m_note);
			entry.bytes = estimateBytes(entry.changes);
			m_undo.push_back(std::move(entry));
			m_redo.clear();
			trim();
		}

		m_source = {};
		m_note.clear();
		m_state = std::move(next);
		m_current = std::move(snapshot);
		if (m_onChanged) m_onChanged(m_current);
	}

	void SceneHistory::step(FaluEngine::Scene& scene, bool undo, std::initializer_list<entt::entity*> refs)
	{
		auto& from = undo ? m_undo : m_redo;
		auto& to = undo ? m_redo : m_undo;
		if (from.empty()) return;

		nlohmann::json next = m_state;
		std::string text;
		try
		{
			applyChanges(next, from.back().changes, !undo);
			text = toSceneJson(next).dump();
		}
		catch (const nlohmann::json::exception& e)
		{
			LOG_ERROR("SceneHistory: failed to apply history: {}", e.what());
			return;
		}

		std::vector<uint64_t> uuids;
		for (auto* ref : refs) uuids.push_back(uuidOf(scene, *ref));

		if (!FaluEngine::SceneSerializer(scene).deserializeFromString(text))
			return;

		FaluEngine::PhysicsSystem::get().unregisterScene(scene);

		size_t i = 0;
		for (auto* ref : refs) *ref = findByUuid(scene, uuids[i++]);

		to.push_back(std::move(from.back()));
		from.pop_back();
		m_state = std::move(next);
		m_current = std::move(text);

		m_needBaseline = true;
		m_notifyBaseline = true;
	}

	void SceneHistory::trim()
	{
		size_t bytes = 0;
		for (const auto& entry : m_undo) bytes += entry.bytes;

		while (m_undo.size() > 1 && (m_undo.size() > kMaxBytes || bytes > kMaxBytes))
		{
			bytes -= m_undo.front().bytes;
			m_undo.pop_back();
		}
	}

	std::string SceneHistory::describe(const std::deque<Entry>& stack)
	{
		if (stack.empty()) return {};
		const Entry& entry = stack.back();
		const ChangeSummary& what = entry.summary;

		static constexpr const char* kActions[] =
			{ "Added", "Removed","Reparented","Renamed","Modified","Reordered" };
		std::string text = TR(kActions[static_cast<int>(what.action)]);
		if (!what.target.empty()) text += ": " + what.target;
		if (!what.field.empty()) text += ": " + what.field;
		if (what.others > 0) text += " (+" + std::to_string(what.others) + ")";

		const Source& how = entry.source;
		std::string via = how.window;
		auto add = [&via](const std::string& part)
			{
				if (!via.empty()) via += " / ";
				via += part;
			};
		if (how.menu) add(TR("Menu"));
		if (how.gizmo) add(TR("Gizmo"));
		if (how.dragDrop) add(TR("Drag and drop"));
		if (how.deleteKey) add(TR("Delete key"));
		if (!how.note.empty()) add(how.note);
		if (!via.empty()) text += " [" + via + "]";

		return text;
	}

}