#include "PluginManager.h"
#include "core/Logger.h"

namespace FaluEngine {

    namespace
    {
#ifdef _WIN32
        std::wstring utf8ToWide(const std::string& value) 
        {
            if (value.empty())
                return {};

            const int length = MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS,
                value.data(), static_cast<int>(value.size()),
                nullptr, 0);

            if (length <= 0)
                return {};

            std::wstring result(static_cast<size_t>(length), L'\0');
            if (MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS,
                value.data(), static_cast<int>(value.size()),
                result.data(), length) <= 0)
                return{};

            return result;
        }
#endif // _WIN32

    }

    PluginManager& PluginManager::get()
    {
        static PluginManager instance;
        return instance;
    }

bool PluginManager::load(const std::string& dllPath) {
#ifdef _WIN32
    const std::wstring widePath = utf8ToWide(dllPath);
    if (widePath.empty())
    {
        LOG_ERROR("Plugin DLL path is not valid UTF-8: {}", dllPath);
        return false;
    }

    DllHandle handle = LoadLibraryW(widePath.c_str());
#else
    DllHandle handle = dlopen(dllPath.c_str(), RTLD_LAZY);
#endif
    if (!handle) {
#ifdef _WIN32
        LOG_ERROR("Failed to load plugin DLL: {} Win32 error : {})",
            dllPath,GetLastError());
#else
        LOG_ERROR("Failed to load plugin DLL: {}", dllPath);
#endif // _WIN32

        return false;
    }

#ifdef _WIN32
    auto create  = reinterpret_cast<CreatePluginFn> (GetProcAddress(handle, "createPlugin"));
    auto destroy = reinterpret_cast<DestroyPluginFn>(GetProcAddress(handle, "destroyPlugin"));
#else
    auto create  = reinterpret_cast<CreatePluginFn> (dlsym(handle, "createPlugin"));
    auto destroy = reinterpret_cast<DestroyPluginFn>(dlsym(handle, "destroyPlugin"));
#endif

    if (!create || !destroy) {
        LOG_ERROR("Plugin {} missing createPlugin/destroyPlugin exports", dllPath);
#ifdef _WIN32
        FreeLibrary(handle);
#else
        dlclose(handle);
#endif
        return false;
    }

    IPlugin* plugin = create();
    if (!plugin)
    {
        LOG_ERROR("Plugin {}::createPlugin() returned nullptr", dllPath);
#ifdef _WIN32
        FreeLibrary(handle);
#else
        dlclose(handle);
#endif
        return false;
    }

    if (!plugin->onLoad()) {
        LOG_ERROR("Plugin {}::onLoad() failed", dllPath);
        destroy(plugin);
#ifdef _WIN32
        FreeLibrary(handle);
#else
        dlclose(handle);
#endif
        return false;
    }

    m_plugins[dllPath] = { handle, plugin, destroy };
    LOG_INFO("Plugin loaded: {} v{}", plugin->getName(), plugin->getVersion());
    return true;
}

void PluginManager::unload(const std::string& dllPath) {
    auto it = m_plugins.find(dllPath);
    if (it == m_plugins.end()) return;

    auto& e = it->second;
    e.plugin->onUnload();
    e.destroy(e.plugin);
#ifdef _WIN32
    FreeLibrary(e.handle);
#else
    dlclose(e.handle);
#endif
    LOG_INFO("Plugin unloaded: {}", dllPath);
    m_plugins.erase(it);
}

void PluginManager::unloadAll() {
    // コピーしてから削除（イテレータ無効化対策）
    std::vector<std::string> keys;
    keys.reserve(m_plugins.size());
    for (auto& [k, _] : m_plugins) keys.push_back(k);
    for (auto& k : keys) unload(k);
}

void PluginManager::updateAll(float deltaTime) {
    for (auto& [_, e] : m_plugins)
        e.plugin->onUpdate(deltaTime);
}

IPlugin* PluginManager::getPlugin(const std::string& dllPath) const {
    auto it = m_plugins.find(dllPath);
    return it != m_plugins.end() ? it->second.plugin : nullptr;
}

} // namespace FaluEngine
