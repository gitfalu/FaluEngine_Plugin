#include "SceneDocument.h"
#include "FaluEngine/Localization.h"
#include "FaluEngine/Scene.h"
#include "core/EditorStateManager.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include "scene/SceneManager.h"
#include "scene/SceneSerializer.h"
#include <imgui.h>
#include <algorithm>
#include <filesystem>

namespace Editor
{
	namespace
	{
		std::string takeSnapshot()
		{
			auto* scene = FaluEngine::SceneManager::get().getActive();

			if (!scene) return {};
			try
			{
				return FaluEngine::SceneSerializer(*scene).serializeToString();
			}
			catch (const std::exception& e)
			{
				LOG_ERROR("SceneDocument: snapshot failed: {}", e.what());
				return {};
			}
		}
	}

	bool SceneDocument::hasUnsavedChanges() const
	{
		if (!FaluEngine::SceneManager::get().getActive()) return false;

		const std::string current = takeSnapshot();

		return current.empty() || current != m_savedSnapshot;
	}

	void SceneDocument::markSaved()
	{
		m_savedSnapshot = takeSnapshot();
		FaluEngine::SceneManager::get().clearDirty();
	}

	bool SceneDocument::save()
	{
		auto& mgr = FaluEngine::SceneManager::get();
		auto* scene = mgr.getActive();
		if (!scene) return false;

		std::string path = mgr.getScenePath(scene->getName());
		if (path.empty())
			path = "assets/scenes/" + scene->getName() + ".scene";

		if (!FaluEngine::SceneSerializer(*scene).serialize(path))
			return false;

		mgr.setScenePath(scene->getName(), path);
		markSaved();
		return true;
	}

	void SceneDocument::openByName(const std::string& name)
	{
		auto& mgr = FaluEngine::SceneManager::get();
		if (m_hooks.beforeSceneChange) m_hooks.beforeSceneChange();

		mgr.switchTo(name);
		auto* scene = mgr.getActive();
		if (!scene || scene->getName() != name) return;

		const std::string path = mgr.getScenePath(name);
		if (path.empty())
		{
			m_savedSnapshot.clear();
			mgr.markDirty();
			return;
		}

		FaluEngine::SceneSerializer(*scene).deserialize(path);
		markSaved();
	}

	void SceneDocument::openFile(const std::string& path)
	{
		if (m_hooks.beforeSceneChange) m_hooks.beforeSceneChange();
		FaluEngine::SceneManager::get().loadSceneFromFile(path);
		markSaved();
	}

	void SceneDocument::request(Action action, const std::string& target)
	{
		if (action != Action::Exit && !FaluEngine::EditorStateManager::get().isEditing())
		{
			LOG_WARN("SceneDocument: stop playing before changing scenes");
			return;
		}
		m_pending = action;
		m_target = target;
	}

	void SceneDocument::execute()
	{
		const Action action = m_pending;
		const std::string target = std::move(m_target);
		m_pending = Action::None;
		m_target.clear();
		m_confirming = false;
		m_saveFailed = false;

		switch (action)
		{
		case Action::NewScene:
			m_openNamePopup = true;
			m_nameError = nullptr;
			break;
		case Action::OpenByName: openByName(target); break;
		case Action::OpenFile: openFile(target); break;
		case Action::Exit: if (m_hooks.quit) m_hooks.quit(); break;
		default: break;
		}
	}

	void SceneDocument::update()
	{
		if (m_pending != Action::None && !m_confirming)
		{
			if (!FaluEngine::EditorStateManager::get().isEditing() && m_hooks.stopPlay)
				m_hooks.stopPlay();

			if (hasUnsavedChanges()) m_confirming = true;
			else execute();
		}

		drawConfirmPopup();
		drawNewScenePopup();
	}

	void SceneDocument::drawConfirmPopup()
	{
		if (!m_confirming) return;

		const char* title = TR("Unsaved Changes");
		if (!ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
		if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

		ImGui::TextUnformatted(TR("You have unsaved changes. Save before continuing?"));
		if (m_saveFailed)
			ImGui::TextColored({ 1.0f,0.4f,0.4f,1.0f }, "%s", TR("Failed to save. See the log."));

		if (ImGui::Button(TR("Save & Continue")))
		{
			if (save()) { ImGui::CloseCurrentPopup(); execute(); }
			else m_saveFailed = true;
		}
		ImGui::SameLine();
		if (ImGui::Button(TR("Discard")))
		{
			ImGui::CloseCurrentPopup();
			execute();
		}
		ImGui::SameLine();
		if (ImGui::Button(TR("Cancel")))
		{
			m_pending = Action::None;
			m_confirming = false;
			m_saveFailed = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void SceneDocument::drawNewScenePopup()
	{
		if (m_openNamePopup)
		{
			ImGui::OpenPopup("NewSceneName");
			m_openNamePopup = false;
		}
		if (!ImGui::BeginPopup("NewSceneName")) return;

		ImGui::InputText(TR("Scene Name"), m_nameBuf, sizeof(m_nameBuf));
		if (m_nameError)
			ImGui::TextColored({ 1.0f,0.4f,0.4f,1.0f }, "%s", TR(m_nameError));

		if (ImGui::Button(TR("Craete")))
		{
			auto& mgr = FaluEngine::SceneManager::get();
			const std::string name = m_nameBuf;
			const auto names = mgr.getSceneNames();
			std::error_code ec;

			if (name.empty())
				m_nameError = "Error a scene name.";
			else if (std::find(names.begin(), names.end(), name) != names.end() ||
				std::filesystem::exists(
					FaluEngine::PathResolver::resolve("assets/scenes/" + name + ".scene"), ec))
				m_nameError = "A scene with this name already exists.";
			else
			{
				if (m_hooks.beforeSceneChange) m_hooks.beforeSceneChange();
				mgr.createNewScene(name);
				m_savedSnapshot.clear();
				mgr.markDirty();
				ImGui::CloseCurrentPopup();
			}
		}
		ImGui::SameLine();
		if (ImGui::Button(TR("Cancel")))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
}
