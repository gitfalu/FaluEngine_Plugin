#pragma once
#include <string>
#include <unordered_map>
#include <memory>
#include <functional>
#include <typeindex>
#include <vector>
#include <cstdint>
#include <chrono>
#include <filesystem>
#include "core/Logger.h"
#include "core/FileWatcher.h"
#include <FaluEngine/EngineExport.h>

namespace FaluEngine {

// アセットの基底クラス
struct FALU_CORE_API Asset {
    virtual ~Asset() = default;
    std::string path;
    bool loaded = false;
};

struct AssetHandle
{
    std::string assetPath;
};

using AssetLoaderFn = std::function<std::shared_ptr<Asset>(const std::string&)>;

// 型安全なアセットキャッシュ。
// ローダーを差し替えられるよう、ロード処理は各 Loader クラスに委譲する。
class FALU_CORE_API AssetManager {
public:
    static AssetManager& get();

    template<typename T>
    void registerLoader(std::function<std::shared_ptr<T>(const std::string&)> loaderFn) {
        auto key = std::type_index(typeid(T));
        m_loaders[key] = [fn = std::move(loaderFn)](const std::string& path)
            ->std::shared_ptr<Asset> {
            return fn(path);
            };
    }

    template<typename T>
    std::shared_ptr<T> load(const std::string& path) {
        if (path.empty()) return nullptr;

        const auto key = std::type_index(typeid(T));
        auto& typeCache = m_cache[key];
        auto it = typeCache.find(path);
        if (it != typeCache.end()) 
            return std::static_pointer_cast<T>(it->second); 
        // 失敗済みは対象ファイルが変化するまで再試行しない
        if (hasFailed(key, path)) return nullptr;

        auto loaderIt = m_loaders.find(key);
        if(loaderIt == m_loaders.end()) {
            LOG_ERROR("AssetManager : load asset failed {}", path.c_str());
            return nullptr;
        }
        // 読み込み中の書き換えを取りこぼさないように状態はロード前に記録する
        auto stamps = makeStamps(path);
        auto asset = invokeLoader(loaderIt->second, path);
        if (!asset) 
        {
            LOG_ERROR("AssetManager : load failed '{}' (ファイルが更新されるまで再試行しません)", path);
            m_failed[key][path] = std::move(stamps);
            return nullptr;
        }
        asset->path = path;
        asset->loaded = true;
        typeCache[path] = asset;

        watchForReload<T>(path);

        return std::static_pointer_cast<T>(asset);
    }

    void unload(const std::string& path);
    void unloadAll();
    void poll();

    [[nodiscard]] bool isLoaded(const std::string& path) const;
    [[nodiscard]] std::size_t getCacheSize() const noexcept {
        std::size_t total = 0;
        for (auto& [type, typeCache] : m_cache) total += typeCache.size();
        return total;
    }

private:
    AssetManager()  = default;
    ~AssetManager() = default;

    struct FileStamp
    {
        bool exists = false;
        std::filesystem::file_time_type time{};
        std::uintmax_t size = 0;
        bool operator==(const FileStamp&) const = default;
    };
    using FileStamps = std::vector<FileStamp>;
    /// @brief キーが指すファイルの現在の状態を取得
    /// @param key 
    /// @return 
    static FileStamps makeStamps(const std::string& key);
    /// @brief 
    /// @param loader 
    /// @param path 
    /// @return 
    static std::shared_ptr<Asset> invokeLoader(const AssetLoaderFn& loader, const std::string& path);
    [[nodiscard]] bool hasFailed(std::type_index type, const std::string& path) const;
    /// @brief 対象ファイルの失敗記録を消し次のloadで再度読み込ませる
    void releaseChangedFailures();

    template<typename T>
    void watchForReload(const std::string& path)
    {
        m_watcher.watch(path, [this, path]() {
            auto key = std::type_index(typeid(T));
            auto loaderIt = m_loaders.find(key);
            if (loaderIt == m_loaders.end()) return;

            // unload済みのアセットは再ロードしない
            auto& typeCache = m_cache[key];
            auto it = typeCache.find(path);
            if (it == typeCache.end()) return;

            auto reloaded = invokeLoader(loaderIt->second, path);
            if (!reloaded) return;

            // ローダーはpath/loadedを設定しないため、上書き前に補う
            reloaded->path = it->second->path;
            reloaded->loaded = true;
            *std::static_pointer_cast<T>(it->second) = *std::static_pointer_cast<T>(reloaded);
            }, typeid(T).name());
    }

private:
    std::unordered_map<std::type_index,
        std::unordered_map<std::string, std::shared_ptr<Asset>>> m_cache; // 型ごとに分離
    std::unordered_map<std::type_index, AssetLoaderFn> m_loaders;
    FileWatcher m_watcher; // ホットリロード用

    std::unordered_map<std::type_index,
        std::unordered_map<std::string, FileStamps>> m_failed;
    std::chrono::steady_clock::time_point m_lastRetryCheck{};
};

} // namespace FaluEngine
