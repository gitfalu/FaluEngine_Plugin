#include "FaluEngine/Application.h"
#include "FaluEngine/InputManager.h"
#include "FaluEngine/ReplayRecorder.h"
#include "Logger.h"
#include "PathResolver.h"
#include "core/Events.h"
#include "core/Profiler.h"
#include "core/EditorStateManager.h"
#include "platform/Window.h"
#include "renderer/IRenderer.h"
#include "scene/SceneManager.h"
#include "physics/PhysicsSystem.h"
#include "script/ScriptEngine.h"
#include "asset/loaders/MeshLoader.h"
#include "asset/loaders/TextureLoader.h"
#include "asset/loaders/ShaderLoader.h"
#include "asset/loaders/MaterialLoader.h"
#include "asset/loaders/SpriteAsset.h"
#include "asset/loaders/AnimationClipAsset.h"
#include "audio/AudioEngine.h"

#ifdef _WIN32
    #include "platform/win32/Win32Platform.h"
    #include "renderer/dx11/DX11Renderer.h"
#endif // _WIN32

#include <chrono>
#include <algorithm>

namespace FaluEngine {
    Application* Application::s_instance = nullptr;

Application::Application(const AppConfig& config)
    : m_config(config)
{
    s_instance = this;
}

Application::~Application() = default;

//******************************************************
// ウィンドウ生成
//******************************************************
bool Application::initWindow() {
#ifdef _WIN32
    m_window = std::make_unique<Win32Window>();
#else
    LOG_ERROR("Unsupported platform");
    return false;
#endif

    Window::Desc desc;
    desc.title = m_config.title;
    desc.width = m_config.width;
    desc.height = m_config.height;
    desc.borderless = m_config.borderless;
    desc.resizable = m_config.resizable;
    desc.centered = m_config.centered;

    if (!m_window->create(desc))
    {
        LOG_ERROR("Failed to create window");
        return false;
    }

    m_window->setCloseCallback([this]() {
        EventBus::get().publish(WindowCloseEvent{});
        m_running = false;
    });

    m_window->setCloseRequestHandler([this]() { return onCloseRequested(); });

    m_window->setResizeCallback([this](uint32_t w, uint32_t h) {
        if (m_renderer) m_renderer->onResize(w, h);
        EventBus::get().publish(WindowResizeEvent{ w,h });
    });

    return true;
}

//**************************************************************
// レンダラー初期化
//**************************************************************
bool Application::initRenderer() {
#ifdef _WIN32
    m_renderer = std::make_unique<DX11Renderer>();
#else
    LOG_ERROR("Unsupported platform");
    return false;
#endif
    auto* renderer = static_cast<DX11Renderer*>(m_renderer.get());

    if (!m_renderer->init(m_window->getNativeHandle(), m_window->getWidth(),m_window->getHeight())) {
        LOG_ERROR("Failed to initialize renderer");
        return false;
    }
    setActiveRenderer(m_renderer.get());
    renderer->setVSync(m_config.vsync);

    HWND hwnd = static_cast<HWND>(m_window->getNativeHandle());
    if (!m_imguiLayer.init(hwnd, renderer->getDevice(), renderer->getContext())) {
        return false;
    }
    
    registerMeshLoader(renderer->getDevice());
    registerTextureLoader(renderer->getDevice(), renderer->getContext());
    registerShaderLoader(renderer->getDevice());
    registerMaterialLoader();
    registerSpriteLoaders();
    registerAnimationClipLoader();
    LOG_INFO("AssetManager loader registered");

    return true;
}

int Application::run() {
    Logger::init();
    PathResolver::Init();
    AudioEngine::get().init();
    LOG_INFO("FaluEngine starting — {} x {}", m_config.width, m_config.height);

    if (!initWindow()) return -1;
    if (!initRenderer()) return -1;
    if (!PhysicsSystem::get().init())
    {
        LOG_ERROR("Failed to initialize PhysicsSystem");
        return -1;
    }
    EventBus::get().subscribe<SceneChangeEvent>([](const SceneChangeEvent& e) {
        auto* scene = SceneManager::get().getActive();
        if (scene) ScriptEngine::get().registerBindings(*scene);
        });
    m_running = true;
    onInit();

    using Clock = std::chrono::steady_clock;
    using Duration = std::chrono::duration<float>;
    auto prev = Clock::now();
    auto* dxRenderer = static_cast<DX11Renderer*>(m_renderer.get());

    while (m_running) {

        Profiler::get().beginFrame();
        {
            FALU_PROFILE_SCOPE("Platform.Poll");
            InputManager::get().update();
            if (!m_window->pollEvents()) { m_running = false; break; }            
        }
        
        auto now = Clock::now();
        float dt = (std::min)(
            std::chrono::duration_cast<Duration>(now - prev).count(), 0.25f);
        prev = now;
        
        {
            FALU_PROFILE_SCOPE("Asset.Poll");
            AssetManager::get().poll();// Asset更新
        }
        {
            FALU_PROFILE_SCOPE("App.onUpdate");
            onUpdate(dt);//　フレーム更新
        }

        auto& stateManager = FaluEngine::EditorStateManager::get();
        if (!stateManager.isPaused())
        {
            FALU_PROFILE_SCOPE("Scene.Update");
            SceneManager::get().onUpdate(dt); // シーン更新
        }
        if(stateManager.isPaused())
        {
            if (m_scrubbing)
            {
                if (m_replayRecorder != nullptr)
                {
                    auto* activeScene = SceneManager::get().getActive();
                    m_replayRecorder->seekTo(*SceneManager::get().getActive(), m_scrubTargetFrame);
                    activeScene->sampleAnimationPoses();
                }
            }
        }
        else if (stateManager.isPlaying())
        {
            FALU_PROFILE_SCOPE("Replay.Capture");
            if(m_replayRecorder)
                m_replayRecorder->captureFrame(*SceneManager::get().getActive(), m_replayFrameNo++);
        }

        {
            FALU_PROFILE_SCOPE("Render.BeginFrame");
            m_renderer->beginFrame(); // 描画更新
        }
        {
            FALU_PROFILE_SCOPE("ImGui.Begin");
            m_imguiLayer.begin();
        }
        {
            FALU_PROFILE_SCOPE("Scene.Render");
            onRenderScene();
        }
        {
            FALU_PROFILE_SCOPE("App.onRender");
            onRender();
        }
        {
            FALU_PROFILE_SCOPE("ImGui.Render");
            GPUScope gpuImGui(dxRenderer->getGPUProfiler(), dxRenderer->getContext(), "ImGui");
            m_imguiLayer.end();
        }
        {
            FALU_PROFILE_SCOPE("Present(VSSync.GPU wait");
            m_renderer->endFrame();
        }
        Profiler::get().endFrame();
    }

    onShutdown();
    SceneManager::get().shutdown();
    PhysicsSystem::get().shutdown();
    m_imguiLayer.shutdown();

    setActiveRenderer(nullptr);
    m_renderer.reset();
    m_window.reset();

    ScriptEngine::get().shutdown();
    AudioEngine::get().shutdown();

    LOG_INFO("FaluEngine shutdown");
    return 0;
}

void Application::onRenderScene()
{
    SceneManager::get().onRender();
}

EventBus& Application::getEventBus() noexcept
{
    return EventBus::get();
}

SceneManager& Application::getSceneManager() noexcept
{
    return SceneManager::get();
}

glm::vec3 Application::getCameraPosition() const
{
    return m_renderer ? m_renderer->getCameraPosition() : glm::vec3(0.0f);
}

void Application::switchScene(const std::string& name)
{
    SceneManager::get().switchTo(name);
}

} // namespace FaluEngine
