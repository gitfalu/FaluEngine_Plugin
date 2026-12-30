#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "FaluEngine/Application.h"
#include "FaluEngine/ReplayRecorder.h"
#include "FaluEngine/InputManager.h"
#include "FaluEngine/Localization.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/Camera.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include "core/EditorStateManager.h"
#include "core/Events.h"
#include "scene/CameraController.h"
#include "scene/SceneSerializer.h"
#include "physics/PhysicsSystem.h"
#include "physics/RigidbodyComponent.h"
#include "renderer/dx11/DX11Renderer.h"
#include "panels/HierarchyPanel.h"
#include "panels/InspectorPanel.h"
#include "panels/SceneViewPanel.h"
#include "panels/ContentBrowserPanel.h"
#include "panels/GameViewPanel.h"
#include "panels/LLMDebugPanel.h"
#include "panels/LogPanel.h"
#include "panels/BuildSettingsPanel.h"
#include "panels/AnimationEventPanel.h"
#include "panels/SpriteEditorPanel.h"
#include "panels/UILayoutPanel.h"
#include "panels/FocusAnalysisPanel.h"
#include "panels/ProfilerPanel.h"
#include "core/Profiler.h"
#include "EditorSettings.h"
#include "SceneDocument.h"
#include "history/SceneHistory.h"
#include "EditorLocalization.h"
#include "platform/Window.h"
#include "plugin/PluginManager.h"
#include "plugin/HotReloadManager.h"
#include "plugin/ScriptProjectGenerator.h"
#include "tools/TerrainSculptTool.h"
#include <imgui.h>
#include <ImGuizmo.h>

class EditorScene : public FaluEngine::Scene
{
public:
    EditorScene() : Scene("EditorScene") {}

    void onEnter() override
    {
        auto cam = createEntity("Camera");
        auto& camComp = cam.addComponent<FaluEngine::CameraComponent>();
        camComp.isPrimary = true;
        camComp.camera.setPosition({ 0.0f,3.0f,-5.0f });

        // Ground
        auto ground = createEntity("Ground");
        auto& gTransform = ground.getComponent<FaluEngine::TransformComponent>();
        gTransform.position = { 0.0f,-1.0f,0.0f };
        auto& gMesh = ground.addComponent<FaluEngine::MeshComponent>();
        gMesh.meshPath = "assets/meshes/plane.obj";
        auto& gRb = ground.addComponent<FaluEngine::RigidbodyComponent>();
        gRb.bodyType = FaluEngine::BodyType::Static;
        gRb.halfExtents = { 10.0f,0.1f,10.0f };

        // Box
        auto box = createEntity("Box");
        auto& bTransform = box.getComponent<FaluEngine::TransformComponent>();
        bTransform.position = { 0.0f,3.0f,0.0f };
        auto& bMesh = box.addComponent<FaluEngine::MeshComponent>();
        bMesh.meshPath = "assets/meshes/box.obj";
        auto& bRb = box.addComponent<FaluEngine::RigidbodyComponent>();
        bRb.bodyType = FaluEngine::BodyType::Dynamic;
        bRb.halfExtents = { 0.5f,0.5f,0.5f };

        auto light = createEntity("DirectionalLight");
        light.getComponent<FaluEngine::TransformComponent>().position = { 0.0f,5.0f,0.0f };
        auto& lc = light.addComponent<FaluEngine::LightComponent>();
        lc.type = FaluEngine::LightType::Directional;
        lc.color = { 1.0f,1.0f,0.0f };
        lc.intensity = 1.0f;
        lc.castShadow = true;
        lc.softShadow = true;

        auto sky = createEntity("Sky");
        auto& skyComp = sky.addComponent<FaluEngine::SkySphereComponent>();
        skyComp.topColor = { 0.1f,0.3f,0.8f,1.0f };
        skyComp.horizonColor = { 0.6f,0.75f,0.9f,1.0f };
        skyComp.bottomColor = { 0.2f,0.15f,0.1f,1.0f };

        auto character = createEntity("Character");
        auto& cMesh = character.addComponent<FaluEngine::MeshComponent>();
        cMesh.meshPath = "assets/meshes/Laughing.fbx";

        auto& animator = character.addComponent<FaluEngine::AnimatorComponent>();
        animator.currentClipName = "mixamo.com";
        animator.playing = true;
        animator.loop = true;

        auto canvas = createEntity("Canvas");
        canvas.addComponent<FaluEngine::CanvasComponent>();

        auto panel = createEntity("Panel");
        auto& panelRT = panel.addComponent<FaluEngine::RectTransformComponent>();
        panelRT.sizeDelta = { 300.0f,100.0f };
        auto& panelImg = panel.addComponent<FaluEngine::ImageComponent>();
        panelImg.color = { 1.0f,0.0f,0.0f,0.8f };

        panel.setParent(canvas);

        FaluEngine::PhysicsSystem::get().registerScene(*this);
        FALU_ENGINE_LOG_INFO("EditorScene entered - {} entities", entityCount());
    }

private:

};

class EditorApp : public FaluEngine::Application {
public:
    EditorApp() : Application({ .title = L"FaluEngine Editor", .width = 1280, .height = 720 }) {}
    void onInit()                  override 
    {
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(getImGuiLayer().getContext()));

        Editor::EditorSettings::get().load();
        Editor::initLocalization();

        getSceneManager().scanSceneFolder(
            std::filesystem::path(
                FaluEngine::PathResolver::getAssetRoot() / "scenes"));

        m_document.init({
            [this]() {
                m_hierarchy.clearSelected();
                m_history.reset();
            },
            [this]() {
                m_scrubbing = false;
                if (auto* s = getSceneManager().getActive())
                    FaluEngine::EditorStateManager::get().stop(*s);
            },
            [this]() { quit(); }
            });

        m_history.init([this](const std::string& snapshot) {
            if (m_document.matchesSaved(snapshot)) getSceneManager().clearDirty();
            else getSceneManager().markDirty();
            });

        auto names = getSceneManager().getSceneNames();
        if (names.empty()) {
            getSceneManager().registerScene<EditorScene>("EditorScene");
            getSceneManager().switchTo("EditorScene");
            m_document.save();
        }
        else
        {
            m_document.openByName(names[0]);
        }

        getSceneManager().setUpdateGate([]() {
            return FaluEngine::EditorStateManager::get().isPlaying();
            });

        m_editorCamera.setPerspective(60.0f, 16.0f / 9.0f, 0.1f, 1000.0f);
        m_editorCamera.setPosition({ 0.0f,3.0f,-5.0f });
        m_cameraCtrl = std::make_unique<FaluEngine::CameraController>(m_editorCamera);
        m_replayRecorder = std::make_unique<FaluEngine::ReplayRecorder>();

        FaluEngine::EventBus::get().subscribe<FaluEngine::FilesDroppedEvent>(
            [this](const FaluEngine::FilesDroppedEvent& e) {
                m_contentBrowser.onFileDropped(e.paths, e.screenX, e.screenY);
            });

        m_contentBrowser.init(
            FaluEngine::PathResolver::getAssetRoot());

        FaluEngine::EditorStateManager::get().setOnBeforeStop([this]() {
            m_hierarchy.clearSelected();
            });

        FaluEngine::EventBus::get().subscribe<FaluEngine::MouseButtonPressedEvent>(
            [this](const FaluEngine::MouseButtonPressedEvent& e) {
                if (m_cameraCtrl && m_sceneView.isFocused())
                    m_cameraCtrl->onMouseButtonDown(
                        static_cast<int>(e.button));
            });

        FaluEngine::EventBus::get().subscribe<FaluEngine::MouseButtonReleasedEvent>(
            [this](const FaluEngine::MouseButtonReleasedEvent& e) {
                if (m_cameraCtrl && m_sceneView.isFocused())
                    m_cameraCtrl->onMouseButtonUp(
                        static_cast<int>(e.button));
            });

        FaluEngine::EventBus::get().subscribe<FaluEngine::MouseScrolledEvent>(
            [this](const FaluEngine::MouseScrolledEvent& e) {
                if (m_cameraCtrl && m_sceneView.isFocused())
                    m_cameraCtrl->onMouseScroll(e.offsetY);
            });

        {
            using FaluEngine::HotReloadManager;
            using FaluEngine::ScriptProjectGenerator;
            using FaluEngine::PathResolver;

            // C++スクリプトプロジェクト：Assets内の.h/.cppを探してGameProject/GameCode.slnを生成
            {
                ScriptProjectGenerator::Config pg;
                pg.scriptRoot = PathResolver::getAssetRoot();
                pg.projectDir = PathResolver::getRoot() / "GameProject";
                pg.sdkDir = PathResolver::getRoot() / "sdk";
                pg.outputDir = PathResolver::getRoot() / "modules";
                pg.templateDir = PathResolver::getAssetRoot() / "templates";
                ScriptProjectGenerator::get().init(pg);
                const auto result = ScriptProjectGenerator::get().regenerate();
                if (!result.ok)
                    LOG_ERROR("ScriptProject: initial generation failed: {}",
                        result.error);
            }

            HotReloadManager::Config cfg;
            cfg.buildConfig = FALU_BUILD_CONFIG;
            cfg.target = "GameCode";
            cfg.msbuildExe = ScriptProjectGenerator::findMSBuild();
            cfg.projectFile = ScriptProjectGenerator::get().projectPath();
            cfg.syncProject = []() {
                const auto result = ScriptProjectGenerator::get().regenerate();
                return HotReloadManager::Config::SyncResult{
                    result.ok,
                    result.changed,
                    result.error
                };};
            cfg.sourceDirs = { PathResolver::getAssetRoot() };
            cfg.dllPath = FaluEngine::PathResolver::resolve("modules/GameCode.dll");
            cfg.shaderSourceDir = FALU_SHADER_SRC_DIR;
            cfg.shaderRuntimeDir = FaluEngine::PathResolver::getAssetRoot() / "shaders";

            HotReloadManager::get().setHooks({
                [this]() {
                    m_hierarchy.clearSelected();
                    auto* scene = getSceneManager().getActive();
                    if (!scene) return;
                    auto view = scene->registry().view<FaluEngine::NativeScriptComponent>();
                    for (auto entity : view)
                    {
                        auto& nsc = view.get<FaluEngine::NativeScriptComponent>(entity);
                        if (nsc.instance)
                        {
                            FaluEngine::Entity e(entity, scene);
                            nsc.instance->onDestroy(e);
                            nsc.instance.reset();
                        }
                        nsc.initialize = false;
                        nsc.factory = nullptr;
                    }
                },
                // new DLL registry bind
                [this]() {
                    auto* scene = getSceneManager().getActive();
                    if (!scene) return;
                    auto view = scene->registry().view<FaluEngine::NativeScriptComponent>();
                    for (auto entity : view)
                    {
                        auto& nsc = view.get<FaluEngine::NativeScriptComponent>(entity);
                        if (!nsc.scriptName.empty())
                            nsc.bindByName(nsc.scriptName);
                    }
                }
                });
            HotReloadManager::get().init(cfg);

            // FocusAnalysisPanel の初期化
            auto* r = static_cast<FaluEngine::DX11Renderer*>(getRenderer());
            m_focusPanel.init(r->getDevice(), r->getContext());

            FaluEngine::EventBus::get().subscribe<FaluEngine::WindowFocusEvent>(
                [](const FaluEngine::WindowFocusEvent& e)
                {
                    if (e.focused) FaluEngine::HotReloadManager::get().onEditorFocused();
                });
        }

        LOG_INFO("FaluEngine Editor started");
    }
    void onUpdate(float deltaTime) override 
    { 
        {
            auto& hr = FaluEngine::HotReloadManager::get();
            hr.update(FaluEngine::EditorStateManager::get().isEditing());
            if (hr.consumeShaderReloadRequest())
                static_cast<FaluEngine::DX11Renderer*>(getRenderer())->reloadShaders();
        }

        m_fps = 1.0f / (deltaTime > 0.0f ? deltaTime : 1.0f);

        if (m_cameraCtrl)
        {
            if (m_sceneView.isFocused()) m_cameraCtrl->onUpdate(deltaTime);
            else m_cameraCtrl->resetMouseState();
        }

        // F key focus
        auto& input = FaluEngine::InputManager::get();
        if (input.isKeyPressed(FaluEngine::Key::F) &&
            m_sceneView.isFocused() &&
            m_hierarchy.getSelected() != entt::null)
        {
            auto* scene = getSceneManager().getActive();
            if (scene && scene->registry().valid(m_hierarchy.getSelected()) &&
                scene->registry().all_of<FaluEngine::TransformComponent>(
                    m_hierarchy.getSelected())) {
                auto& t = scene->registry().get<FaluEngine::TransformComponent>(
                    m_hierarchy.getSelected());
                if (m_cameraCtrl)
                    m_cameraCtrl->focusOn(t.worldMatrix[3]);
            }
        }

        // Ctrl+S
        if (input.isKeyDown(FaluEngine::Key::Control) &&
            input.isKeyPressed(FaluEngine::Key::S) &&
            FaluEngine::EditorStateManager::get().isEditing())
        {
            m_requestSave = true;
        }

        // Gizmo Shortcut
        if (m_sceneView.isFocused() && !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !ImGui::GetIO().WantTextInput)
        {
            if (input.isKeyPressed(FaluEngine::Key::W)) m_sceneView.setMode(Editor::GizmoMode::Translate);
            if (input.isKeyPressed(FaluEngine::Key::E)) m_sceneView.setMode(Editor::GizmoMode::Rotate);
            if (input.isKeyPressed(FaluEngine::Key::R)) m_sceneView.setMode(Editor::GizmoMode::Scale);
        }
    }

    /// @brief SceneView/GameViewが専用の描画先へ描くため、バックバッファには描かない
    void onRenderScene() override {}

    void onRender() override 
    {
        // コンテキストが不整合にならないように毎フレーム現在のコンテキストを設定
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(getImGuiLayer().getContext()));

        auto* renderer = static_cast<FaluEngine::DX11Renderer*>(getRenderer());
        auto* scene = getSceneManager().getActive();

        std::wstring title = FaluEngine::PathResolver::toWide("FaluEngine Editor");
        if (scene)
        {
            title += L" - " + FaluEngine::PathResolver::fromUtf8(scene->getName()).wstring();
            if (getSceneManager().isDirty()) title += L" *";
        }
        if (title != m_lastWindowTitle)
        {
            m_window->setTitle(title);
            m_lastWindowTitle = std::move(title);
        }

        handleHistoryShortcuts();

        if (ImGui::BeginMainMenuBar())
        {
            if (ImGui::BeginMenu(TR("File")))
            {
                //====== Script Reload ======
                if (ImGui::MenuItem(TR("Reload Scripts"),nullptr,false,!FaluEngine::HotReloadManager::get().isBusy()))
                {
                    FaluEngine::HotReloadManager::get().requestRebuild();
                }

                if (ImGui::MenuItem(TR("New"),nullptr,false,
                    FaluEngine::EditorStateManager::get().isEditing()))
                {
                    m_document.requestNewScene();
                }

                ImGui::Separator();

                if (ImGui::MenuItem(TR("Save Scene"), "Ctrl + S",false,
                    FaluEngine::EditorStateManager::get().isEditing()))
                {
                    m_requestSave = true;
                }

                ImGui::Separator();
                //=== Build =====
                if (ImGui::MenuItem(TR("Build Settings...")))
                {
                    m_buildPanel.open();
                }
                if (ImGui::MenuItem(TR("Build And Run"), nullptr, false, !m_buildPanel.isBuilding()))
                {
                    m_buildPanel.requestBuild(true);
                }

                ImGui::Separator();
                if (ImGui::MenuItem(TR("Exit"))) m_document.requestExit();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu(TR("Edit")))
            {
                const bool editing = FaluEngine::EditorStateManager::get().isEditing();

                const std::string undoLabel = std::string(TR("Undo")) + " " + m_history.undoDescription() + "###undo";
                const std::string redoLabel = std::string(TR("Redo")) + " " + m_history.redoDescription() + "###redo";
                if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl + Z", false, editing && m_history.canUndo()))
                    m_history.requestUndo();
                if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl + Y", false, editing && m_history.canRedo()))
                    m_history.requestRedo();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu(TR("Scene"))) {
                if (ImGui::MenuItem(TR("Create Entity")) && scene)
                {
                    scene->createEntity("New Entity");
                    getSceneManager().markDirty();
                }

                ImGui::Separator();
                ImGui::TextDisabled(TR("Switch Scene"));

                for (auto& name : getSceneManager().getSceneNames()) {
                    bool isActive = scene && scene->getName() == name;
                    const bool canSwitch = !isActive && FaluEngine::EditorStateManager::get().isEditing();
                    if (ImGui::MenuItem(name.c_str(), nullptr, isActive, canSwitch))
                        m_document.requestOpenByName(name);
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu(TR("Language")))
            {
                using FaluEngine::Loc::Language;
                const Language current = FaluEngine::Loc::getLanguage();
                if (ImGui::MenuItem("English", nullptr, current == Language::English) && current != Language::English)
                    Editor::setLanguage(Language::English);
                if (ImGui::MenuItem("日本語", nullptr, current == Language::Japanese) && current != Language::Japanese)
                    Editor::setLanguage(Language::Japanese);
                ImGui::EndMenu();
            }

            {
                auto& stateManager = FaluEngine::EditorStateManager::get();
                bool isEditing = stateManager.isEditing();
                bool isPlaying = stateManager.isPlaying();
                bool isPaused = stateManager.isPaused();

                if (m_frameForward)
                {
                    stateManager.pause();
                    m_frameForward = false;
                    m_scrubbing = false;
                }

                ImGui::SameLine();

                float center = ImGui::GetWindowSize().x * 0.5f;
                ImGui::SetCursorPosX(center);
                
                if (isEditing)
                {
                    if (ImGui::Button(TR("Play")))
                    {
                        auto* activeScene = getSceneManager().getActive();
                        if (activeScene)
                        {
                            m_history.flush(*activeScene);
                            stateManager.play(*activeScene);
                            if (m_replayRecorder)
                            {
                                m_replayRecorder->reset();
                            }
                            m_replayFrameNo = 0;
                            m_scrubbing = false;
                        }
                    }
                }
                else
                {
                    ImGui::BeginDisabled(true);
                    ImGui::Button(TR("Play"));
                    ImGui::EndDisabled();
                }

                ImGui::SameLine();

                if (isPlaying)
                {
                    if (ImGui::Button(TR("Pause")))
                    {
                        stateManager.pause();
                        if (m_replayRecorder)
                        {
                            m_scrubbing = true;
                            m_scrubTargetFrame = m_replayRecorder->latestFrame();
                        }
                    }
                }
                else if (isPaused)
                {
                    if (ImGui::Button(TR("Resume")))
                    {
                        auto* activeScene = getSceneManager().getActive();
                        if (m_replayRecorder && activeScene)
                        {
                            m_replayRecorder->commitSeek(*activeScene, m_scrubTargetFrame);
                            m_replayFrameNo = m_scrubTargetFrame + 1;
                        }
                        stateManager.resume();
                        m_scrubbing = false;
                    }
                }
                else
                {
                    ImGui::BeginDisabled(true);
                    ImGui::Button(TR("Pause"));
                    ImGui::EndDisabled();
                }

                ImGui::SameLine();

                if (!isEditing)
                {
                    if (ImGui::Button(TR("Stop")))
                    {
                        m_scrubbing = false;
                        auto* activeScene = getSceneManager().getActive();
                        if (activeScene) stateManager.stop(*activeScene);
                    }
                }
                else
                {
                    ImGui::BeginDisabled(true);
                    ImGui::Button(TR("Stop"));
                    ImGui::EndDisabled();
                }

                ImGui::SameLine();
                ImGui::TextColored(
                    isPlaying ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) :
                    isPaused ? ImVec4(1.0f, 1.0f, 0.4f, 1.0f) :
                    ImVec4(0.7f, 0.7f, 0.7f, 1.0f),
                    " [%s]", isPlaying ? "PLAYING" : isPaused ? "PAUSED" : "EDITING"
                );

                if (isPaused && m_replayRecorder && !m_replayRecorder->empty())
                {
                    uint64_t lo = m_replayRecorder->oldestFrame();
                    uint64_t hi = m_replayRecorder->latestFrame();


                    ImGui::SameLine();
                    if (m_scrubTargetFrame > lo)
                    {
                        if (ImGui::Button("<"))
                        {
                            auto* activeScene = getSceneManager().getActive();
                            if (m_replayRecorder && activeScene)
                            {
                                m_scrubbing = true;
                                m_scrubTargetFrame = m_scrubTargetFrame - 1;
                            }
                        }
                    }
                    else
                    {
                        ImGui::BeginDisabled(true);
                        ImGui::Button("<");
                        ImGui::EndDisabled();
                    }

                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(240.0f);
                    int frame = static_cast<int>(m_scrubTargetFrame);
                    if (ImGui::SliderInt(TR("Replay"), &frame, static_cast<int>(lo), static_cast<int>(hi)))
                    {
                        m_scrubbing = true;
                        m_scrubTargetFrame = static_cast<uint64_t>(frame);
                    }

                    ImGui::SameLine();
                    if (ImGui::Button(">"))
                    {
                        auto* activeScene = getSceneManager().getActive();
                        if (m_replayRecorder && activeScene && m_scrubTargetFrame < m_replayRecorder->latestFrame())
                        {
                            m_scrubbing = true;
                            m_scrubTargetFrame++;
                        }
                    }

                    ImGui::SameLine();
                    if (ImGui::Button(">|"))
                    {
                        auto* activeScene = getSceneManager().getActive();
                        if (m_replayRecorder && activeScene)
                        {
                            stateManager.resume();
                            m_frameForward = true;
                            m_scrubbing = true;
                            m_scrubTargetFrame = m_replayRecorder->latestFrame() + 1;
                        }
                    }

                }
            }
            {
                const auto status = FaluEngine::HotReloadManager::get().statusText();
                if (!status.empty())
                {
                    ImGui::SameLine();
                    ImGui::TextDisabled("| %s", status.c_str());
                }
            }

            ImGui::EndMainMenuBar();
        }

        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);

        ImGuiWindowFlags dockFlags =
            ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoBringToFrontOnFocus |
            ImGuiWindowFlags_NoNavFocus;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0.0f,0.0f });
        ImGui::Begin("DockSpace", nullptr, dockFlags);
        ImGui::PopStyleVar();

        ImGuiID dockId = ImGui::GetID("MainDockSpace");
        ImGui::DockSpace(dockId, { 0.0f,0.0f });
        ImGui::End();
        // Hierarchy Render
        m_hierarchy.draw(scene);
        // Inspector Render
        m_inspector.draw(scene, m_hierarchy.getSelected(),renderer->getDevice());

        // InspectorのPrefabボタン
        if (auto prefabReq = m_inspector.takePrefabRequest(); scene && prefabReq.kind != Editor::PrefabActions::Kind::None)
            m_hierarchy.setSelected(Editor::PrefabActions::execute(*scene, prefabReq, m_hierarchy.getSelected()));
        if (Editor::PrefabActions::consumeAssetsChanged())
            m_contentBrowser.requestRefresh();

        m_sceneView.beginFrame();

        if (m_cameraCtrl)
        {
            m_cameraCtrl->setViewRect(
                m_sceneView.getImagePosX(),
                m_sceneView.getImagePosY(),
                m_sceneView.getWidth(),
                m_sceneView.getHeight()
            );
        }

        if (renderer && scene)
        {// SceneRender
            uint32_t w = static_cast<uint32_t>(m_sceneView.getWidth());
            uint32_t h = static_cast<uint32_t>(m_sceneView.getHeight());
            if (w < 1) w = 1;
            if (h < 1) h = 1;

            float aspect = static_cast<float>(w) / static_cast<float>(h);
            m_editorCamera.setPerspective(
                m_editorCamera.getFovDeg(), aspect,
                m_editorCamera.getNearClip(), m_editorCamera.getFarClip());

            // Profile項目設定
            FALU_PROFILE_SCOPE("Editor.SceneView.Render");

            renderer->beginOffscreen(w, h);
            renderer->setViewProjection(
                m_editorCamera.getView(), m_editorCamera.getProjection());
            scene->onRender(false);

            // グリッドを3D空間に描画
            if (m_sceneView.isGridVisible())
            {
                FaluEngine::GPUScope gridScope(renderer->getGPUProfiler(), renderer->getContext(), "Grid");
                renderer->drawGrid();
            }

            renderer->endOffscreen();
        }
        // SceneViewRender
        m_sceneView.drawImage(renderer);
        // Grid
        m_sceneView.drawOverlays(scene, m_hierarchy.getSelected(),renderer);
        m_sceneView.drawGizmo(
            scene, m_hierarchy.getSelected(),renderer);
        // オブジェクトのマウスピック
        m_sceneView.handlePicking(scene, renderer);
        {
            entt::entity picked = entt::null;
            if (m_sceneView.takePick(picked))
            {
                if (picked == entt::null) m_hierarchy.clearSelected();
                else m_hierarchy.setSelected(picked);
            }
        }

        // sculpt
        if (m_sceneView.isFocused() && !ImGuizmo::IsUsing())
        {
            ImVec2 mousePos = ImGui::GetMousePos();
            float localX = mousePos.x - m_sceneView.getImagePosX();
            float localY = mousePos.y - m_sceneView.getImagePosY();

            Editor::TerrainSculptTool::get().update(
                renderer, renderer->getDevice(),
                localX, localY,
                m_sceneView.getWidth(), m_sceneView.getHeight(),
                ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyAlt,
                ImGui::GetIO().KeyShift,
                ImGui::GetIO().DeltaTime
            );
        }
        m_sceneView.drawTerrainBrush(renderer);

        if (m_cameraCtrl && m_sceneView.isFocused() && m_cameraCtrl->isRightHeld())
        {
            char text[64];
            std::snprintf(text, sizeof(text), "%s: %.1f", TR("Camera Speed"),m_cameraCtrl->moveSpeed);

            const ImVec2 pos(m_sceneView.getImagePosX() + 8.0f, m_sceneView.getImagePosY() + 8.0f);
            const ImVec2 size = ImGui::CalcTextSize(text);
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->AddRectFilled(
                ImVec2(pos.x - 4.0f, pos.y - 2.0f),
                ImVec2(pos.x + size.x + 4.0f, pos.y + size.y + 2.0f),
                IM_COL32(0, 0, 0, 160), 3.0f
            );
            drawList->AddText(pos, IM_COL32_WHITE, text);
        }

        m_sceneView.endFrame();

        // GameView
        m_gameView.beginFrame();

        if (renderer && scene)
        {
            uint32_t gw = static_cast<uint32_t>(m_gameView.getWidth());
            uint32_t gh = static_cast<uint32_t>(m_gameView.getHeight());

            if (gw < 1) gw = 1;
            if (gh < 1) gh = 1;

            // ゲーム内UIのキー操作を再生中且つ入力中でない間に限定する
            FaluEngine::InputManager::get().setUIInputEnabled(
                FaluEngine::EditorStateManager::get().isPlaying() && !ImGui::GetIO().WantTextInput);

            renderer->setUILocalMousePos(m_gameView.getLocalMousePos());
            {
                FALU_PROFILE_SCOPE("Editor.GameView.Render");
                renderer->beginGameOffscreen(gw, gh);
                scene->onRender();
                renderer->endGameOffscreen();
            }
            {
                FALU_PROFILE_SCOPE("Editor.FocusAnalysis");
                m_focusPanel.analyzeIfNeeded(renderer, scene, gw, gh);
            }
        }
        m_gameView.drawImage(renderer);
        m_focusPanel.draw(scene);
        
        if (m_contentBrowser.draw(scene, m_hierarchy.getSelected()))
            m_hierarchy.clearSelected();
        if (auto req = m_contentBrowser.takeOpenSceneRequest(); !req.empty())
            m_document.requestOpenFile(req);

        m_llmDebugPanel.draw(
            m_replayRecorder.get(),
            scene,
            FaluEngine::EditorStateManager::get().isPaused(),
            m_scrubTargetFrame,
            renderer ? renderer->getDevice() : nullptr,
            renderer ? renderer->getContext() : nullptr,
            renderer ? renderer->getGameRenderTexture() : nullptr
        );
        //==== LogPanel ====
        m_logPanel.draw();

        //==== BuildSettingsPanel ===
        m_buildPanel.draw([this]() { return getSceneManager().isDirty(); });

        //==== AnimationEvent ====
        m_animEventPanel.draw(scene, m_hierarchy.getSelected());

        //==== SpriteEditor ====
        if (auto req = m_contentBrowser.takeSpriteEditorRequest(); !req.empty())
            m_spriteEditorPanel.open(req);
        m_spriteEditorPanel.draw();

        //==== UI Layout =====
        {
            entt::entity uiSelected = m_hierarchy.getSelected();
            m_uiLayoutPanel.draw(scene, uiSelected);
            if (uiSelected != m_hierarchy.getSelected()) m_hierarchy.setSelected(uiSelected);
        }

        ImGui::Begin("Stats");
        ImGui::Text("FPS: %.1f (%.3f ms)", m_fps, 1000.0f / (m_fps > 0 ? m_fps : 1));
        if (scene)
        {
            ImGui::Text(TR("Entities: %u"), scene->entityCount());
            ImGui::Text(TR("Scene: %s"), scene->getName().c_str());
        }
        if(renderer)
            ImGui::Text("GPU: %s", renderer->getAdapterName().c_str());
        ImGui::Checkbox(TR("Profiler"), &m_showProfiler);
        ImGui::End();

        m_profilerPanel.draw(&m_showProfiler);
        // すべてのパネル操作の後に更新をはさむ
        updateHistory(scene);

        if (m_requestSave)
        {
            m_requestSave = false;
            m_document.save();
        }
        m_document.update();
    }
    bool onCloseRequested() override 
    {
        HWND hwnd = static_cast<HWND>(m_window->getNativeHandle());
        if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);

        m_document.requestExit();
        return false;
    }

    void onShutdown() override 
    {
        FaluEngine::HotReloadManager::get().shutdown();
        LOG_INFO("FaluEngine Editor shutdown");

        ImGui::SetCurrentContext(nullptr);
    }
private:
    void handleHistoryShortcuts()
    {
        const ImGuiIO& io = ImGui::GetIO();

        if (!FaluEngine::EditorStateManager::get().isEditing() || !io.KeyCtrl || io.WantTextInput ||
            m_spriteEditorPanel.isFocused() ||
            ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
            return;

        if (ImGui::IsKeyPressed(ImGuiKey_Z))
        {
            if (io.KeyShift) m_history.requestRedo();
            else m_history.requestUndo();
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_Y))
        {
            m_history.requestRedo();
        }
    }

    void updateHistory(FaluEngine::Scene* scene)
    {
        auto& sculpt = Editor::TerrainSculptTool::get();
        const entt::entity oldSelected = m_hierarchy.getSelected();
        const entt::entity oldSculpt = sculpt.getTargetEntity();
        entt::entity selected = oldSelected;
        entt::entity sculptTarget = oldSculpt;

        m_history.update(scene, FaluEngine::EditorStateManager::get().isEditing(),
            { &selected,&sculptTarget });

        if (selected != oldSelected) m_hierarchy.setSelected(selected);
        if (sculptTarget != oldSculpt) sculpt.setTarget(scene, sculptTarget);
    }

private:
    std::wstring m_lastWindowTitle;

private:
    float m_fps = 0.0f;
    std::unique_ptr<FaluEngine::CameraController> m_cameraCtrl;
    Editor::HierarchyPanel m_hierarchy;
    Editor::InspectorPanel m_inspector;
    Editor::SceneViewPanel m_sceneView;
    Editor::ContentBrowserPanel m_contentBrowser;
    Editor::GameViewPanel m_gameView;
    Editor::LLMDebugPanel m_llmDebugPanel;
    Editor::LogPanel m_logPanel;
    Editor::BuildSettingsPanel m_buildPanel;
    Editor::AnimationEventPanel m_animEventPanel;
    Editor::SpriteEditorPanel m_spriteEditorPanel;
    Editor::UILayoutPanel m_uiLayoutPanel;
    Editor::FocusAnalysisPanel m_focusPanel;
    Editor::ProfilerPanel m_profilerPanel;
    Editor::SceneDocument m_document;
    Editor::SceneHistory m_history;
    bool m_showProfiler = true;
    FaluEngine::Camera m_editorCamera;

    bool m_requestSave = false;
    bool m_frameForward = false;

};

extern "C" __declspec(dllexport) int FaluEditorMain()
{
    // リークチェック
#if defined(_DEBUG)
#include <crtdbg.h>
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    EditorApp editor;
    return editor.run();
}
