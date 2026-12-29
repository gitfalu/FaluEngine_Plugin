#include "AssetManager.h"
#include "core/Logger.h"
#include "core/PathResolver.h"

namespace FaluEngine {


    AssetManager& AssetManager::get()
    {
        static AssetManager instance;
        return instance;
    }

    void AssetManager::poll()
    {
        m_watcher.poll();
        releaseChangedFailures();
    }

    AssetManager::FileStamps AssetManager::makeStamps(const std::string& key)
    {
        FileStamps stamps;
        for (std::size_t begin = 0; begin <= key.size();)
        {
            std::size_t end = key.find('|', begin);
            if (end == std::string::npos) end = key.size();

            const auto fullPath = PathResolver::resolve(key.substr(begin, end - begin));
            FileStamp stamp;
            std::error_code ec;
            const auto time = std::filesystem::last_write_time(fullPath, ec);
            if (!ec)
            {
                stamp.exists = true;
                stamp.time = time;
                const auto size = std::filesystem::file_size(fullPath, ec);
                if (!ec) stamp.size = size;
            }
            stamps.push_back(stamp);
            begin = end + 1;
        }
        return stamps;
    }

    std::shared_ptr<Asset> AssetManager::invokeLoader(const AssetLoaderFn& loader, const std::string& path)
    {
        try
        {
            return loader(path);
        }
        catch (const std::exception& e)
        {
            LOG_ERROR("AssetManager: loader exception '{}': {}", path, e.what());
            return nullptr;
        }
    }

    bool AssetManager::hasFailed(std::type_index type, const std::string& path) const
    {
        const auto it = m_failed.find(type);
        return it != m_failed.end() && it->second.count(path) != 0;
    }

    void AssetManager::releaseChangedFailures()
    {
        constexpr std::chrono::milliseconds kRetryCheckInterval{ 500 };
        const auto now = std::chrono::steady_clock::now();
        if (now - m_lastRetryCheck < kRetryCheckInterval) return;
        m_lastRetryCheck = now;

        for (auto& [type, failures] : m_failed)
        {
            std::erase_if(failures, [](const auto& failure) {
                return makeStamps(failure.first) != failure.second;
                });
        }
    }

void AssetManager::unload(const std::string& path) 
{
    // –¾Ž¦“I‚Èunload‚ÍŽ¸”s‹L˜^‚àÁ‚·
    for (auto& [type, failures] : m_failed) failures.erase(path);

    for (auto& [type, typeCache] : m_cache)
    {
        auto it = typeCache.find(path);
        if (it != typeCache.end()) { typeCache.erase(it); return; }
    }
}

void AssetManager::unloadAll() {
    m_failed.clear();
    LOG_INFO("All assets unloaded");
}

bool AssetManager::isLoaded(const std::string& path) const {
    for (auto& [type, typeCache] : m_cache)
    {
        if (typeCache.count(path)) return true;
    }
    return false;
}

} // namespace FaluEngine
