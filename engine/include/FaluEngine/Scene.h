#pragma once
#include <entt/entt.hpp>
#include <string>
#include <functional>
#include <glm/glm.hpp>
#include <FaluEngine/EngineExport.h>
#include <FaluEngine/Prop.h>

struct ID3D11ShaderResourceView;

namespace FaluEngine {
    struct RGHandle;

    class DX11Renderer;
    class Entity;

    class FALU_SCENE_API Scene {
    public:
        explicit Scene(std::string name = "Untitled");
        ~Scene();

        [[nodiscard]] Entity createEntity(const std::string& name = "Entity");
        void destroyEntity(Entity entity);

        // 指定コンポーネントを持つ全エンティティに関数を適用する
        template<typename... Components,typename Func>
        void each(Func&& func) {
            auto view = m_registry.view<Components...>();
            for (auto entityHandle : view) {
                Entity e(entityHandle, this);
                func(e, view.template get<Components>(entityHandle)...);
            }
        }

        virtual void onEnter() {}
        virtual void onExit() {}
        void onUpdate(float deltaTime);
        void onRender(bool useOwnCamera = true);

        [[nodiscard]] const std::string& getName() const noexcept { return m_name; }
        [[nodiscard]] entt::registry& registry() noexcept { return m_registry; }
        [[nodiscard]] uint32_t entityCount() const noexcept {
            return static_cast<uint32_t>(m_registry.storage<entt::entity>()->size());
        }
        [[nodiscard]] Entity findEntityByName(const std::string& name);

        /// @brief UUIDからエンティティを探す
        /// @param uuid 
        /// @return 
        [[nodiscard]] Entity findEntityByUUID(uint64_t uuid);
        /// @brief エンティティをInspectorで設定した参照から探す
        /// @param ref 
        /// @return 
        [[nodiscard]] Entity findEntity(const EntityRef& ref);

        //===== UUID管理 ======
        const std::vector<entt::entity>& getRootOrder() const noexcept { return m_rootOrder; }
        void addToRootOrder(entt::entity e);
        void removeFromRootOrder(entt::entity e);
        void clearRootOrder() { m_rootOrder.clear(); }
        
        /// @brief ルートの並び順の中で指定のエンティティを指定の順番に移動する
        /// @param e 
        /// @param index 
        void reorderRoot(entt::entity e, size_t index);

        //===== Prefab ======
        /// @brief プレハブデータから階層を生成してルートエンティティを返す
        /// @param assetPath 
        /// @return 
        Entity instantiatePrefab(const std::string& assetPath);
        Entity instantiatePrefab(const std::string& assetPath, Entity parent);

        Entity instantiatePrefab(const AssetRef& prefab);
        Entity instantiatePrefab(const AssetRef& prefab, Entity parent);

        /// @brief 影を落とすライトを返す
        /// @return 
        [[nodiscard]] entt::entity findShadowLight();

        void sampleAnimationPoses();

        /// @brief 親子関係を反映して全エンティティのTransformコンポーネントのワールドマトリクスを更新
        void updateWorldMatrices();
    private:
        void renderShadowPass(class DX11Renderer* renderer,
            const glm::mat4& camView,const glm::mat4& camProj);
        void collectLights(class DX11Renderer* renderer, bool useOwnCamera);
        
        void renderMeshes(class DX11Renderer* renderer,bool transparentPass = false);
        
        void renderSky(class DX11Renderer* renderer);
        /// @brief 有効な空の描画設定を収集する
        /// @param outSettings 
        /// @param outSRV 
        /// @return 
        bool collectSky(struct SkySettingsCB& outSettings, struct ID3D11ShaderResourceView*& outSRV);
        void addPostProcessPass(class DX11Renderer* renderer, struct RGHandle sceneHDR, struct RGHandle sceneColor);
        void renderUI(class DX11Renderer* renderer);
        void updateUILayout(DX11Renderer* renderer);
        void updateUIInteraction();
    private:
        std::string    m_name;
        entt::registry m_registry;
        std::vector<entt::entity> m_rootOrder;
        entt::entity m_uiFocus = entt::null;
    };

} // namespace FaluEngine
