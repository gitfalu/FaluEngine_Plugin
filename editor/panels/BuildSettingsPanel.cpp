#include "BuildSettingsPanel.h"
#include "../build/PlatformUtil.h"
#include "FaluEngine/Localization.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Editor
{
	namespace fs = std::filesystem;
	using FaluEngine::GameConfig;
	using FaluEngine::WindowMode;

	namespace
	{
		struct Resolution { int w, h; const char* label; };
		constexpr Resolution kPresets[] = {
			{1280,720,"1280 x 720 (HD)" },
			{ 1600, 900,  "1600 x 900" },
			{ 1920, 1080, "1920 x 1080 (Full HD)" },
			{ 2560, 1440, "2560 x 1440 (WQHD)" },
			{ 3840, 2160, "3840 x 2160 (4K)" },
		};

		bool inputString(const char* label, std::string& value, const char* hint = nullptr)
		{
			char buf[512];
			std::strncpy(buf, value.c_str(), sizeof(buf) - 1);
			buf[sizeof(buf) - 1] = '\0';
			const bool changed = hint ? ImGui::InputTextWithHint(label, hint, buf, sizeof(buf))
				: ImGui::InputText(label, buf, sizeof(buf));
			if (changed) value = buf;
			return changed;
		}

		fs::path rootDir() { return FaluEngine::PathResolver::getRoot(); }
	}

	void BuildSettingsPanel::requestBuild(bool runAfter)
	{
		m_open = true;
		ensureLoaded();
		startBuild(runAfter);
	}

	void BuildSettingsPanel::draw(const std::function<bool()>& isSceneDirty)
	{
		pollResult();
		if (!m_open) return;

		ImGui::SetNextWindowSize(ImVec2(560.0f, 680.0f), ImGuiCond_FirstUseEver);
		if (!ImGui::Begin(TR("Build Settings"), &m_open))
		{
			ImGui::End();
			return;
		}
		ensureLoaded();

		auto& g = m_settings.game;
		const bool building = m_pipeline.isRunning();
		bool changed = false;

		if (building) ImGui::BeginDisabled();

		if (ImGui::CollapsingHeader(TR("Product"), ImGuiTreeNodeFlags_DefaultOpen))
		{
			changed |= inputString(TR("Pruduct Name"), g.productName);
			ImGui::SameLine(); ImGui::TextDisabled("(.exe)");
			changed |= inputString(TR("Window Title"), g.windowTitle);
		}

		//==== Display =====
		if (ImGui::CollapsingHeader(TR("Display"), ImGuiTreeNodeFlags_DefaultOpen))
		{
			const char* modes[] = { TR("Windowed"),TR("Borderless Fullscreen") };
			int mode = static_cast<int>(g.windowMode);
			if (ImGui::Combo(TR("Window Mode"), &mode, modes, 2))
			{
				g.windowMode = static_cast<WindowMode>(mode);
				changed = true;
			}

			const bool borderless = g.windowMode == WindowMode::Borderless;
			if (borderless)
			{
				ImGui::TextDisabled("%s", TR("Resolutoin follows the monitor in borderless mode."));
				ImGui::BeginDisabled();
			}

			// プリセット
			int preset = -1;
			for (int i = 0; i < static_cast<int>(std::size(kPresets)); ++i)
				if (static_cast<int>(g.width) == kPresets[i].w && static_cast<int>(g.height) == kPresets[i].h)
					preset = i;
			const char* preview = preset >= 0 ? kPresets[preset].label : TR("Custom");
			if (ImGui::BeginCombo(TR("Resolution"), preview))
			{
				for (int i = 0; i < static_cast<int>(std::size(kPresets)); ++i)
				{
					if (ImGui::Selectable(kPresets[i].label, preset == i))
					{
						g.width = static_cast<uint32_t>(kPresets[i].w);
						g.height = static_cast<uint32_t>(kPresets[i].h);
						changed = true;
					}
				}
				ImGui::EndCombo();
			}
			int size[2] = { static_cast<int>(g.width),static_cast<int>(g.height) };
			if (ImGui::InputInt2(TR("Width x Height"), size))
			{
				g.width = static_cast<uint32_t>(std::clamp(size[0], 320, 16384));
				g.height = static_cast<uint32_t>(std::clamp(size[1], 320, 16384));
				changed = true;
			}
			changed |= ImGui::Checkbox(TR("Resizable Window"), &g.resizable);
			if (borderless) ImGui::EndDisabled();

			changed |= ImGui::Checkbox(TR("VSync"), &g.vsync);
		}

		//===== Scenes =====
		if (ImGui::CollapsingHeader(TR("Scenes"), ImGuiTreeNodeFlags_DefaultOpen))
		{
			if (ImGui::SmallButton(TR("Refresh"))) refreshScenes();
			ImGui::SameLine();
			ImGui::TextDisabled("%s", TR("[x] include in build / (o) startup scene"));

			if (m_scenes.empty())
			{
				ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "%s", TR("No scenes found in assets/scenes. Save a scene first."));
			}
			ImGui::BeginChild("##scenes", ImVec2(0, 130.0f), true);
			for (size_t i = 0; i < m_scenes.size(); ++i)
			{
				const std::string& path = m_scenes[i];
				ImGui::PushID(static_cast<int>(i));
				const bool isStartup = path == g.startupScene;
				bool included = isSceneIncluded(path);

				if (isStartup) ImGui::BeginDisabled();
				if (ImGui::Checkbox("##inc", &included)) {
					setSceneIncluded(path, included); changed = true;
				}
				if (isStartup) ImGui::EndDisabled();

				ImGui::SameLine();
				if (ImGui::RadioButton(path.c_str(), isStartup))
				{
					g.startupScene = path;
					setSceneIncluded(path, true);
					changed = true;
				}
				ImGui::PopID();
			}
			ImGui::EndChild();
		}

		//=== Output =====
		if (ImGui::CollapsingHeader(TR("Output"), ImGuiTreeNodeFlags_DefaultOpen))
		{
			changed |= inputString(TR("Output Folder"), m_settings.outputDir, TR("(default: Builds/<Product Name>)"));
			ImGui::SameLine();
			if (ImGui::Button(TR("Browse...")))
			{
				if (auto picked = pickFolder(L"Select output folder", m_settings.resolvedOutputDir(rootDir())))
				{
					const auto u8 = picked->generic_u8string();
					m_settings.outputDir.assign(u8.begin(), u8.end());
					changed = true;
				}
			}
			const auto resolved = m_settings.resolvedOutputDir(rootDir()).generic_u8string();
			ImGui::TextDisabled("-> %s", std::string(resolved.begin(), resolved.end()).c_str());

			changed |= ImGui::Checkbox(TR("Clean Output Folder"), &m_settings.cleanOutput);
			ImGui::SameLine(); ImGui::TextDisabled("%s", TR("only folder created by a previous build)"));
			changed |= ImGui::Checkbox(TR("Include Debug Symbols (.pdb)"), &m_settings.includePdb);
		}

		if (building) ImGui::EndDisabled();

		if (changed) save();

		ImGui::Separator();

		//==== Actions ======
		if (isSceneDirty && isSceneDirty())
		{
			ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "%s",
				TR("The current scene has unsaved changes. The build uses the saved scene files."));
		}

		if (building)
		{
			ImGui::ProgressBar(m_pipeline.progress(), ImVec2(-1.0f, 0.0f), m_pipeline.status().c_str());
			if (ImGui::Button(TR("Cancel"))) m_pipeline.cancel();
		}
		else
		{
			if (ImGui::Button(TR("Build"), ImVec2(120.0f, 0.0f))) startBuild(false);
			ImGui::SameLine();
			if (ImGui::Button(TR("Build And Run"), ImVec2(140.0f, 0.0f))) startBuild(true);
		}

		//=== Result ====
		if (m_hasReport && !building)
		{
			ImGui::Separator();
			if (m_report.success)
			{
				const double mb = static_cast<double>(m_report.byteCount) / (1024.0 * 1024.0);
				ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f), "%s", TR("Build succeeded"));
				ImGui::Text("%llu files, %.1f MB, %.1f s",
					static_cast<unsigned long long>(m_report.fileCount), mb, m_report.seconds);
				if (ImGui::Button(TR("Open Folder"))) openInExplorer(m_report.outputDir);
				ImGui::SameLine();
				if (ImGui::Button(TR("Run"))) launchExecutable(m_report.exePath);
			}
			else if (m_report.cancelled)
			{
				ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "%s", TR("Build cencelled"));
			}
			else
			{
				ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", TR("Build failed"));
				ImGui::TextWrapped("%s", m_report.error.c_str());
			}
			for (const auto& w : m_report.warnings)
			{
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.85f, 0.3f, 1.0f));
				ImGui::TextWrapped("! %s", w.c_str());
				ImGui::PopStyleColor();
			}
		}
		ImGui::End();
	}

	void BuildSettingsPanel::ensureLoaded()
	{
		if (m_loaded) return;
		m_loaded = true;
		m_settings.load(rootDir());
		refreshScenes();
	}

	void BuildSettingsPanel::refreshScenes()
	{
		m_scenes.clear();
		const fs::path sceneDir = FaluEngine::PathResolver::getAssetRoot() / "scenes";
		std::error_code ec;
		if (fs::exists(sceneDir, ec))
		{
			for (fs::recursive_directory_iterator it(sceneDir, fs::directory_options::skip_permission_denied, ec), end;
				!ec && it != end; it.increment(ec))
			{
				if (!it->is_regular_file(ec) || it->path().extension() != ".scene") continue;
				const fs::path rel = it->path().lexically_relative(rootDir());
				const auto u8 = rel.generic_u8string();
				m_scenes.emplace_back(u8.begin(), u8.end());
			}
		}
		std::sort(m_scenes.begin(), m_scenes.end());

		auto& g = m_settings.game;
		const bool startupExists = std::find(m_scenes.begin(), m_scenes.end(), 
			g.startupScene) != m_scenes.end();
		if (!startupExists && !m_scenes.empty())
		{
			auto main = std::find(m_scenes.begin(), m_scenes.end(),
				"assets/scenes/main.scene");
			g.startupScene = main != m_scenes.end() ? *main : m_scenes.front();
		}

	}

	void BuildSettingsPanel::startBuild(bool runAfter)
	{
		if (m_pipeline.isRunning()) return;
		save();
		m_hasReport = false;
		m_runAfterThisBuild = runAfter;
		m_pipeline.start(m_settings, rootDir(), [](const std::string& msg) {
			LOG_INFO("[Build] {}", msg);
			});
	}

	void BuildSettingsPanel::pollResult()
	{
		BuildReport rep;
		if (!m_pipeline.takeReport(rep)) return;
		m_report = std::move(rep);
		m_hasReport = true;

		if (m_report.success)
		{
			LOG_INFO("[Build] Succeeded: {}", FaluEngine::PathResolver::toUtf8(m_report.outputDir));
			if(m_runAfterThisBuild && !launchExecutable(m_report.exePath))
				LOG_ERROR("[Build] Failed to launch {}", FaluEngine::PathResolver::toUtf8(m_report.exePath));
		}
		m_runAfterThisBuild = false;
	}

	bool BuildSettingsPanel::isSceneIncluded(const std::string& path) const
	{
		const auto& g = m_settings.game;
		return path == g.startupScene || std::find(g.scenes.begin(), g.scenes.end(), path) != g.scenes.end();
	}

	void BuildSettingsPanel::setSceneIncluded(const std::string& path, bool included)
	{
		auto& list = m_settings.game.scenes;
		auto it = std::find(list.begin(), list.end(), path);
		if (included && it == list.end()) list.push_back(path);
		if (!included && it != list.end()) list.erase(it);
	}

	void BuildSettingsPanel::save()
	{
		if (!m_settings.save(rootDir()))
			LOG_WARN("Build Settings: failed to save ProjectSettings.");
	}
}
