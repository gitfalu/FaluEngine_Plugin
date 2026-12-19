#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "FaluEngine/Application.h"
#include "FaluEngine/GameConfig.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "plugin/PluginManager.h"
#include "scene/SceneManager.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include "FaluEngine/InputManager.h"
#include "FaluEngine/Camera.h"
#include "scene/CameraController.h"
#include "scene/SceneSerializer.h"
#include "renderer/dx11/DX11Renderer.h"
#include "asset/loaders/MeshLoader.h"
#include "physics/RigidbodyComponent.h"
#include "physics/PhysicsSystem.h"
#include "audio/AudioEngine.h"

#include <glm/gtc/matrix_transform.hpp>
#include <filesystem>
#ifdef ENGINE_DEBUG
#include <imgui.h>
#endif

/// @brief デフォルト起動シーン
static std::string g_startupScene = "assets/scenes/main.scene";

class GameScene : public FaluEngine::Scene {
public:
    GameScene() : Scene("GameScene") {}

    void onEnter() override {
        const auto scenePath = FaluEngine::PathResolver::resolve(g_startupScene);

        FaluEngine::SceneSerializer serializer(*this);

        bool loaded = std::filesystem::exists(scenePath) && 
            serializer.deserialize(g_startupScene);

        if (!loaded)
        {
            LOG_ERROR("Failed to loaded startup scene: '{}'.",
                g_startupScene);

            // fallback when SceneFile is not found / broken(continue startup to ready only camera)
            auto camEntity = createEntity("MainCamera");
            auto& camComp = camEntity.addComponent<FaluEngine::CameraComponent>();
            camComp.isPrimary = true;
            camComp.camera.setPosition({ 0.0f,0.0f,-3.0f });
        }

        FaluEngine::PhysicsSystem::get().registerScene(*this);

        FALU_ENGINE_LOG_INFO("GameScne entered ('{}') - {} entities", loaded ? scenePath.string() : "fallback", entityCount());
    }
};

static FaluEngine::AppConfig makeAppConfig(const FaluEngine::GameConfig& cfg)
{
    return FaluEngine::AppConfig{
        .title = FaluEngine::PathResolver::toWide(cfg.windowTitle),
        .width = cfg.width,
        .height = cfg.height,
        .vsync = cfg.vsync,
        .borderless = cfg.windowMode == FaluEngine::WindowMode::Borderless,
        .resizable = cfg.resizable,
        .centered = true,
    };
}

class RuntimeApp : public FaluEngine::Application {
public:
    explicit RuntimeApp(const FaluEngine::GameConfig& cfg) : Application(makeAppConfig(cfg)) {}

    void onInit() override {
#ifdef ENGINE_DEBUG
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(getImGuiLayer().getContext()));
#endif

        FaluEngine::AudioEngine::get().init();

        // GameCodeの取得
        std::string gameCodePath = FaluEngine::PathResolver::toUtf8(
            FaluEngine::PathResolver::resolve("modules/GameCode.dll"));
        if (FaluEngine::PluginManager::get().load(gameCodePath))
        {
            auto* plugin = FaluEngine::PluginManager::get().getPlugin(gameCodePath);
            if (plugin)
            {
                for (auto& [name, factory] : plugin->getScriptFactories())
                    FaluEngine::NativeScriptRegistry::get().registerScript(name, factory);
            }
            LOG_INFO("GameCode loaded at startup");
        }
        else
        {
            LOG_WARN("GameCode.dll not found or failed to load - native scripts will not be available");
        }

        getSceneManager().registerScene<GameScene>("game");
        getSceneManager().switchTo("game");


        auto* scene = getSceneManager().getActive();
        auto view = scene->registry()
            .view<FaluEngine::CameraComponent>();
        for (auto entity : view) {
            auto& c = view.get<FaluEngine::CameraComponent>(entity);

            m_cameraCtrl = std::make_unique<FaluEngine::CameraController>(c.camera);
            break;
        }

        LOG_INFO("FaluEngine Runtime started");
    }

    void onUpdate(float deltaTime) override
    {
        auto renderer = static_cast<FaluEngine::DX11Renderer*>(getRenderer());
        renderer->setUILocalMousePos(FaluEngine::InputManager::get().getMousePosition());

        m_fps = 1.0f / (deltaTime > 0.0f ? deltaTime : 1.0f);

        if (m_cameraCtrl) m_cameraCtrl->onUpdate(deltaTime);
    }

    void onRender() override
    {
#ifdef ENGINE_DEBUG
        ImGui::Begin("Debug");
        ImGui::Text("FPS: %.1f", m_fps);
        ImGui::Separator();
        ImGui::Text("Resolution: %d * %d", getConfig().width, getConfig().height);
        ImGui::End();
#endif

    }

    void onShutdown() override
    {
        LOG_INFO("FaluEngine Runtime shutdown");
#ifdef ENGINE_DEBUG
        // デバッグビルド時のみ描画
        ImGui::SetCurrentContext(nullptr);
#endif
    }

private:
    float m_fps = 0.0f;
    std::unique_ptr<FaluEngine::CameraController> m_cameraCtrl;
};

extern "C" __declspec(dllexport) int FaluRuntimeMain()
{
    FaluEngine::GameConfig config;
    config.windowTitle = "FaluEngnie";
    {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        const auto configPath = std::filesystem::path(exePath).parent_path() / FaluEngine::GameConfig::kFileName;
        if (std::filesystem::exists(configPath))
            FaluEngine::GameConfig::load(configPath, config);
    }
    g_startupScene = config.startupScene;

    RuntimeApp app(config);
    return app.run();
}
