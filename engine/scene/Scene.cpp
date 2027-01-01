#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Prefab.h"
#include "FaluEngine/PropJson.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/CameraPose.h"
#include "FaluEngine/Application.h"
#include "FaluEngine/InputManager.h"
#include "FaluEngine/ActionEventSystem.h"
#include "FaluEngine/SpriteAnimationSystem.h"
#include "UILayout.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include "asset/AssetManager.h"
#include "asset/loaders/MeshLoader.h"
#include "asset/loaders/AnimationCache.h"
#include "renderer/dx11/DX11Renderer.h"
#include "renderer/RenderQueue.h"
#include "script/ScriptEngine.h"
#include "script/ScriptInstance.h"
#include "physics/PhysicsSystem.h"
#include "physics/RigidbodyComponent.h"
#include "simulation/SimulationSystem.h"
#include "audio/AudioEngine.h"
#include "audio/AudioClip.h"
#include "core/Profiler.h"
#include "scene/PostProcessComponent.h"
#include "scene/EnvironmentLightingComponent.h"

#include <cmath>
#include <limits>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

#define FALU_RENDER_SCOPE(renderer,name) \
    FALU_PROFILE_SCOPE(name); \
    ::FaluEngine::GPUScope FALU_PROF_CAT(_faluGpu,__LINE__)( \
        (renderer)->getGPUProfiler(), (renderer)->getContext(),name)

namespace FaluEngine {

Scene::Scene(std::string name) : m_name(std::move(name)) {
    LOG_INFO("Scene created: '{}'", m_name);
    // どこから削除されてもしっかりBodyを解放されるようにする
    m_registry.on_destroy<RigidbodyComponent>().connect<&PhysicsSystem::onRigidbodyDestroyed>();
}
Scene::~Scene() {
    LOG_INFO("Scene destroyed: '{}'", m_name);
}

Entity Scene::createEntity(const std::string& name) {
    Entity e(m_registry.create(), this);
    //-デフォルトで適用するコンポーネント
    e.addComponent<TagComponent>(name);
    e.addComponent<TransformComponent>();
    e.addComponent<RelationshipComponent>();
    e.addComponent<IDComponent>().uuid = generateUUID();
    //-コンポーネントリストに登録
    m_rootOrder.push_back(e);
    LOG_TRACE("Entity created: '{}'", name);
    return e;
}

void Scene::destroyEntity(Entity entity) {
    if (!entity.isValid()) return;
    //-PhysicsSystemのレジストリから削除
    if (m_registry.all_of<RigidbodyComponent>(entity))
    {
        PhysicsSystem::get().unregisterEntity(entity);
    }
    //-スクリプトインスタンスを削除
    if (m_registry.all_of<ScriptComponent>(entity))
    {
        auto& sc = m_registry.get<ScriptComponent>(entity);
        if (sc.instance) sc.instance->onDestroy(entity);
    }
    if (m_registry.all_of<NativeScriptComponent>(entity))
    {
        auto& nsc = m_registry.get<NativeScriptComponent>(entity);
        if (nsc.instance) { Entity e(entity, this); nsc.instance->onDestroy(e); }
    }
    //-再生中の音声を停止する
    if (m_registry.all_of<AudioSourceComponent>(entity))
    {
        auto& src = m_registry.get<AudioSourceComponent>(entity);
        if (src.handle.voice)
            AudioEngine::get().stop(src.handle);
    }
    //-親子関係のあるEntityは再帰処理により削除する
    if (m_registry.all_of<RelationshipComponent>(entity))
    {
        entt::entity parentEntity = entt::null;
        {
            auto& rel = m_registry.get<RelationshipComponent>(entity);

            auto children = rel.children;
            parentEntity = rel.parent;
            for (auto child : children)
            {
                Entity childEntity(child, this);
                destroyEntity(childEntity);
            }
        }

        if (parentEntity != entt::null && m_registry.valid(parentEntity))
        {
            auto& parentRel = m_registry.get<RelationshipComponent>(parentEntity);
            auto& children = parentRel.children;
            children.erase(
                std::remove(
                    children.begin(),children.end(),
                    entity),children.end());
        }
    }

    if (entity.hasComponent<TagComponent>())
        LOG_TRACE("Entity destroyed: '{}'",
            entity.getComponent<TagComponent>().name);

    removeFromRootOrder(entity);

    m_registry.destroy(entity);
}

void Scene::onUpdate(float deltaTime) {
    
    FALU_PROFILE_BEGIN(profPhysics, "Physics");
    {
        auto& physics = PhysicsSystem::get();

        physics.registerPendingBodies(*this);
        const bool hasBodies = physics.hasBodies();
        if (hasBodies) physics.syncKinematicBodies(*this, deltaTime);
        physics.step(deltaTime);
        if (hasBodies)
        {
            physics.syncTransforms(*this);
            updateWorldMatrices();
            physics.dispatchContactEvents();
        }
    }
    FALU_PROFILE_END(profPhysics);

    //==== メッシュ変形シミュレーション(水面など) =====
    FALU_PROFILE_BEGIN(profSim, "simulation");
    updateSimulation(*this, deltaTime);
    FALU_PROFILE_END(profSim);

    //==== Audio update =====
    FALU_PROFILE_BEGIN(profAudio, "Audio");
    AudioEngine::get().update();

    auto audioView = m_registry.view<AudioSourceComponent>();
    for (auto& entity : audioView)
    {
        auto& src = audioView.get<AudioSourceComponent>(entity);
        if (src.playOnAwake && !src.hasStarted)
        {

            src.handle = AudioEngine::get().play(
                PathResolver::toUtf8(PathResolver::resolve(src.clipPath)), src.volume, src.loop
            );
            src.hasStarted = true;
        }
    }
    FALU_PROFILE_END(profAudio);

    //==== Sprite Animation (2D / UI) =====
    FALU_PROFILE_BEGIN(profSprite, "Animation.Sprite");
    updateSpriteAnimations(m_registry, deltaTime);
    FALU_PROFILE_END(profSprite);

    FALU_PROFILE_BEGIN(profSkel, "Animation.Skeletal");
    auto animView = m_registry.view<AnimatorComponent, MeshComponent>();
    bool anyAnimated = false;
    //-Animator更新
    for (auto entity : animView)
    {
        auto& animator = animView.get<AnimatorComponent>(entity);
        auto& mesh = animView.get<MeshComponent>(entity);

        if (!animator.playing || !mesh.cachedMesh ||
            !mesh.cachedMesh->hasSkeleton)
            continue;

        auto clip = AnimationCache::get().resolveClip(
            mesh.meshPath, animator.clipAsset.path,animator.currentClipName);
        if (!clip) 
            continue;

        const float prevTime = animator.playbackTime;
        animator.playbackTime += deltaTime * animator.playbackSpeed;
        bool wrapped = false;
        if (animator.playbackTime > clip->duration)
        {
            if (animator.loop)
            {
                animator.playbackTime = fmod(animator.playbackTime, clip->duration);
                wrapped = true;
            }
            else
            {
                animator.playbackTime = clip->duration;
            }
        }

        ActionEventSystem::tick(m_registry, entity, animator, mesh.meshPath,
            clip->duration, prevTime, wrapped, deltaTime);

        anyAnimated = true;
    }
    if (anyAnimated)
        sampleAnimationPoses();
    FALU_PROFILE_END(profSkel);

    // luaスクリプトによる更新処理
    FALU_PROFILE_BEGIN(proflua, "Script.lua");
    auto scriptView = m_registry.view<ScriptComponent>();
    for (auto entity : scriptView) {
        auto& sc = scriptView.get<ScriptComponent>(entity);
        if (sc.scriptPath.empty()) continue;

        Entity e(entity, this);

        if (!sc.instance) {
            sc.instance = std::make_unique<ScriptInstance>(
                ScriptEngine::get().getLua(), sc.scriptPath);
            sc.instance->onInit(e);
        }

        if (sc.instance && sc.instance->isValid()) {
            sc.instance->onUpdate(e,deltaTime);
        }
    }
    FALU_PROFILE_END(proflua);

    // Native Script
    FALU_PROFILE_BEGIN(profNative,"Script.Native");
    std::vector<entt::entity> nativeEntities;
    {
        auto nativeView = m_registry.view<NativeScriptComponent>();
        nativeEntities.assign(nativeView.begin(), nativeView.end());
    }

    for (const entt::entity entity : nativeEntities)
    {
        if (!m_registry.valid(entity) || !m_registry.all_of<NativeScriptComponent>(entity)) continue;
        auto& nsc = m_registry.get<NativeScriptComponent>(entity);

        if (!nsc.instance && nsc.factory)
        {
            nsc.instance = nsc.factory();
            nsc.initialize = false;
            if (nsc.instance) loadScriptFields(nsc, *nsc.instance);
        }
        if (!nsc.instance || nsc.initialize) continue;

        Entity e(entity, this);
        nsc.initialize = true;
        nsc.instance->onInit(e);
    }

    for(const entt::entity entity : nativeEntities)
    {
        if (!m_registry.valid(entity) || !m_registry.all_of<NativeScriptComponent>(entity)) continue;
        auto& nsc = m_registry.get<NativeScriptComponent>(entity);
        if (!nsc.instance || !nsc.initialize) continue;

        Entity e(entity, this);
        nsc.instance->onUpdate(e, deltaTime);
    }
    FALU_PROFILE_END(profNative);
}

static glm::vec3 lightForwardOf(entt::registry& reg, entt::entity e, const TransformComponent& t)
{
    if (reg.all_of<RelationshipComponent>(e))
        return glm::normalize(glm::vec3(t.worldMatrix * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)));
    return glm::normalize(t.rotation * glm::vec3(0.0f, 0.0f, 1.0f));
}

static glm::vec3 lightPositionOf(entt::registry& reg, entt::entity e, const TransformComponent& t)
{
    return reg.all_of<RelationshipComponent>(e) ? glm::vec3(t.worldMatrix[3]) : t.position;
}

static void computeWorldMatrix(entt::registry& registry, entt::entity entity,
    const glm::mat4& parentWorld)
{
    auto& transform = registry.get<TransformComponent>(entity);
    transform.worldMatrix = parentWorld * transform.getMatrix();

    if (registry.all_of<RelationshipComponent>(entity))
    {
        auto& rel = registry.get<RelationshipComponent>(entity);
        for (auto child : rel.children)
            computeWorldMatrix(registry, child, transform.worldMatrix);
    }
}

void Scene::onRender(bool useOwnCamera) {
    auto* renderer = static_cast<DX11Renderer*>(
        getActiveRenderer());
    if (!renderer) return;

    //-各種描画関連更新処理
    {
        FALU_PROFILE_SCOPE("Render.WorldMatrices");
        updateWorldMatrices();
    }
    {
        FALU_PROFILE_SCOPE("Render.UILayout");
        updateUILayout(renderer);
    }
    {
        FALU_PROFILE_SCOPE("Render.Lights");
        collectLights(renderer, useOwnCamera);
    }
    
    //-UI入力の更新をグラフと切り離す
    if (useOwnCamera) updateUIInteraction();

    //-各種描画処理
    RenderGraph& graph = renderer->renderGraph();
    graph.reset();

    const RGHandle shadowMap = graph.importResource("ShadowMap", false);
    const RGHandle sceneColor = graph.importResource("SceneColor", false);
    const RGHandle sceneDepth = graph.importResource("SceneDepth", false);
    graph.markOutput(sceneColor);

    const RGHandle environment = graph.importResource("Environment", true);

    const bool useHDR = renderer->preparePostProcess();
    const RGHandle sceneTarget = useHDR ? renderer->createSceneHDR() : sceneColor;

    graph.addPass("EnvironmentBake", [this, renderer] {
        SkySettingsCB settings;
        ID3D11ShaderResourceView* srv = nullptr;
        const bool hasSky = collectSky(settings, srv);
        renderer->updateEnvironment(hasSky ? &settings : nullptr, srv);
        }).write(environment);

    graph.addPass("Shadow", [this, renderer] {
        renderShadowPass(renderer, renderer->getView(), renderer->getProjection());
        }).write(shadowMap);

    graph.addPass("Opaque", [this, renderer, sceneTarget, useHDR] {
        if (useHDR) renderer->beginHDRScene(sceneTarget);
        renderMeshes(renderer, false);
        })
        .read(shadowMap).read(environment)
        .write(sceneTarget).write(sceneDepth);

    graph.addPass("Sky", [this, renderer] {
        renderSky(renderer);
        renderer->restoreMainRenderTarget();
        })
        .read(sceneDepth)
        .write(sceneTarget);

    graph.addPass("Transparent", [this, renderer] {renderMeshes(renderer, true); })
        .read(shadowMap).read(sceneDepth).read(environment)
        .write(sceneTarget);

    if (useHDR) addPostProcessPass(renderer, sceneTarget, sceneColor);

    if (useOwnCamera)
    {
        graph.addPass("UI", [this, renderer] {renderUI(renderer); })
            .write(sceneColor);
    }

    if (!graph.compile())
    {
        LOG_ERROR("RenderGraph: {}", graph.error());
        return;
    }
    renderer->executeRenderGraph();
}

Entity Scene::findEntityByName(const std::string& name)
{
    auto view = m_registry.view<TagComponent>();
    for (auto entity : view)
    {
        if (view.get<TagComponent>(entity).name == name)
        {
            return Entity(entity, this);
        }
    }

    return Entity();
}

Entity Scene::findEntityByUUID(uint64_t uuid)
{
    if (uuid == 0)return Entity();
    auto view = m_registry.view<IDComponent>();
    for (auto entity : view)
    {
        if (view.get<IDComponent>(entity).uuid == uuid) return Entity(entity, this);
    }

    return Entity();
}

Entity Scene::findEntity(const EntityRef& ref)
{
    return findEntityByUUID(ref.uuid);
}

void Scene::addToRootOrder(entt::entity e)
{
    if (std::find(m_rootOrder.begin(), m_rootOrder.end(), e) == m_rootOrder.end())
    {
        m_rootOrder.push_back(e);
    }
}

void Scene::removeFromRootOrder(entt::entity e)
{
    m_rootOrder.erase(std::remove(m_rootOrder.begin(), m_rootOrder.end(), e), m_rootOrder.end());
}


void Scene::updateWorldMatrices()
{
    auto relView = m_registry.view<RelationshipComponent, TransformComponent>();
    for (auto entity : relView)
    {
        auto& rel = relView.get<RelationshipComponent>(entity);
        if (rel.parent != entt::null) continue;
        
        auto& t = relView.get<TransformComponent>(entity);
        t.worldMatrix = t.getMatrix();
        
        for (auto child : rel.children)
            computeWorldMatrix(m_registry, child, t.worldMatrix);
    }
}

namespace
{
    struct DirShadowFit
    {
        glm::mat4 view;
        glm::mat4 proj;
        float texelWorld;
        float depthRange;
    };

    DirShadowFit fitDirectionShadow(
        const glm::mat4& camView, const glm::mat4& camProj,
        const glm::vec3& lightDir, float sliceNear,float sliceFar, uint32_t mapSize)
    {
        // NDCの8頂点をビュー空間へ戻す
        const glm::mat4 invProj = glm::inverse(camProj);
        const glm::mat4 invView = glm::inverse(camView);
        glm::vec3 nearC[4], farC[4];
        const glm::vec2 xy[4] = { {-1,-1},{1,-1},{1,1},{-1,1} };
        for (int i = 0; i < 4; ++i)
        {
            glm::vec4 n = invProj * glm::vec4(xy[i], 0.0f, 1.0f);
            glm::vec4 f = invProj * glm::vec4(xy[i], 1.0f, 1.0f);
            nearC[i] = glm::vec3(n) / n.w;
            farC[i] = glm::vec3(f) / f.w;
        }

        // 
        const float zNear = nearC[0].z;
        const float zFar = farC[0].z;
        const float range = (std::max)(zFar - zNear, 0.0001f);
        const float t0 = glm::clamp((sliceNear - zNear) / range, 0.0f, 1.0f);
        const float t1 = glm::clamp((sliceFar - zNear) / range, 0.0f, 1.0f);

        glm::vec3 corners[8];
        glm::vec3 center(0.0f);
        for (int i = 0; i < 4; ++i)
        {
            corners[i] = glm::vec3(invView * glm::vec4(
                glm::mix(nearC[i],farC[i],t0),1.0f));
            corners[i + 4] = glm::vec3(invView * glm::vec4(
                glm::mix(nearC[i], farC[i], t1), 1.0f));
        }
        for (const auto& c : corners) center += c;
        center /= 8.0f;

        float radius = 0.0f;
        for (const auto& c : corners) radius = (glm::max)(radius, glm::length(c - center));
        radius = std::ceil(radius * 16.0f) / 16.0f;

        constexpr float kCasterExtend = 50.0f;
        const float nearZ = 0.1f;
        const float farZ = nearZ + 2.0f * radius + kCasterExtend;

        const glm::vec3 up = (std::abs(lightDir.y) > 0.99f)
            ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);

        const glm::mat4 lRot = glm::lookAtLH(glm::vec3(0.0f), lightDir, up);
        const float texel = (2.0f * radius) / static_cast<float>(mapSize);
        const glm::vec3 centerLS = glm::vec3(lRot * glm::vec4(center, 1.0f));
        const glm::vec2 snapped = glm::floor(glm::vec2(centerLS) / texel) * texel;

        const glm::mat4 lView = glm::translate(glm::mat4(1.0f),
            glm::vec3(-snapped.x, -snapped.y, (radius + kCasterExtend) - centerLS.z)) * lRot;

        DirShadowFit fit;
        fit.view = lView;
        fit.proj = glm::orthoLH(-radius, radius, -radius, radius, nearZ, farZ);
        fit.texelWorld = texel;
        fit.depthRange = farZ - nearZ;
        return fit;
    }

    void computeCascadeSplits(const glm::mat4& camProj, float shadowDistance,
        int count, float (&splits)[ShadowMap::kMaxCascades + 1])
    {
        const glm::mat4 invProj = glm::inverse(camProj);
        const glm::vec4 n = invProj * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        const glm::vec4 f = invProj * glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
        const float zNear = n.z / n.w;
        const float zFar = (std::min)(f.z / f.w, (std::max)(zNear + 0.01f, shadowDistance));

        const float logNear = (std::min)((std::max)(zNear, 1.0f), zFar);
        constexpr float kLogWeight = 0.75f;

        splits[0] = zNear;
        for (int i = 1; i <= count; ++i)
        {
            const float p = static_cast<float>(i) / static_cast<float>(count);
            const float uniform = glm::mix(zNear, zFar, p);
            const float logarithmic = logNear * std::pow(zFar / logNear, p);
            splits[i] = glm::mix(uniform, logarithmic, kLogWeight);
        }

    }
}

entt::entity Scene::findShadowLight()
{
    entt::entity best = entt::null;
    float bestIntensity = -1.0f;

    auto visit = [&](auto& self, entt::entity e) -> void
        {
            if (!m_registry.valid(e)) return;

            const auto* lc = m_registry.try_get<LightComponent>(e);
            if (lc && lc->enable && lc->castShadow && lc->type == LightType::Directional
                && m_registry.all_of<TransformComponent>(e) && lc->intensity > bestIntensity)
            {
                best = e;
                bestIntensity = lc->intensity;
            }

            if (const auto* rel = m_registry.try_get<RelationshipComponent>(e))
            {
                for (auto child : rel->children)
                    self(self, child);
            }
        };

    for (auto root : m_rootOrder)
        visit(visit, root);

    return best;
}

void Scene::renderShadowPass(DX11Renderer* renderer,
    const glm::mat4& camView,const glm::mat4& camProj)
{
    FALU_RENDER_SCOPE(renderer, "Shadow");
    bool shadowFound = false;
    const entt::entity shadowLight = findShadowLight();
    auto lightView = m_registry.view<LightComponent, TransformComponent>();
    for (auto entity : lightView)
    {
        auto& lc = lightView.get<LightComponent>(entity);
        auto& lt = lightView.get<TransformComponent>(entity);
        if (entity != shadowLight) continue;

        glm::vec3 lightDir = lightForwardOf(m_registry, entity, lt);
        
        const uint32_t mapSize = renderer->getDirShadowMap()
            ? renderer->getDirShadowMap()->getSize() : 2048u;
        const int cascadeCount = glm::clamp(lc.shadowCascades, 1,
            static_cast<int>(ShadowMap::kMaxCascades));
        float splits[ShadowMap::kMaxCascades + 1] = {};
        computeCascadeSplits(camProj, lc.shadowDistance, cascadeCount, splits);

        ShadowSettingsCB shadowSettings;
        shadowSettings.cascadeCount = cascadeCount;

        {
            auto allocScope = renderer->frameAllocator().scope();
            auto meshView = m_registry.view<MeshComponent, TransformComponent>();
            RenderQueue queue(renderer->frameAllocator(), meshView.size_hint());
            for (auto meshEntity : meshView)
            {
                auto& mesh = meshView.get<MeshComponent>(meshEntity);
                auto& transform = meshView.get<TransformComponent>(meshEntity);
                if (!mesh.visible || !mesh.cachedMesh) continue;

                RenderItem item;
                item.mesh = mesh.cachedMesh.get();
                item.world = &transform.worldMatrix;
                item.entity = static_cast<uint32_t>(entt::to_integral(meshEntity));
                item.skinned = item.mesh->hasSkeleton;
                if (item.skinned)
                {
                    if (auto* animator = m_registry.try_get<AnimatorComponent>(meshEntity))
                    {
                        if (animator->boneMatrices.empty())
                            animator->boneMatrices.assign(
                                item.mesh->skeleton.bones.size(), glm::mat4(1.0f));
                        item.bones = animator->boneMatrices.data();
                        item.boneCount = static_cast<uint32_t>(animator->boneMatrices.size());
                    }
                }
                queue.push(item);
            }
            queue.sort(RenderQueue::SortMode::DepthOnly);
            
            for (int i = 0; i < cascadeCount; ++i)
            {
                const DirShadowFit fit = fitDirectionShadow(
                    camView, camProj, lightDir, splits[i], splits[i + 1], mapSize);

                renderer->beginShadowPass(static_cast<uint32_t>(i), fit.view, fit.proj);
                renderer->drawShadowQueue(queue);
                renderer->endShadowPass();

                shadowSettings.lightSpaceMatrix[i] = glm::transpose(fit.proj * fit.view);
                shadowSettings.cascadeTexelWorld[i] = fit.texelWorld;
                shadowSettings.cascadeDepthRange[i] = fit.depthRange;
            }
        }

        shadowSettings.useShadow = 1;
        shadowSettings.useSoftShadow = lc.softShadow ? 1 : 0;
        shadowSettings.shadowBias = lc.shadowBias;
        shadowSettings.pcfRadius = lc.pcfRadius;
        shadowSettings.shadowMapSize = static_cast<float>(mapSize);
        shadowSettings.shadowNormalBias = lc.shadowNormalBias;
        renderer->updateShadowSettings(shadowSettings);

        shadowFound = true;
        break;
    }

    if (!shadowFound)
    {
        ShadowSettingsCB off;
        off.useShadow = 0;
        renderer->updateShadowSettings(off);
    }
}

void Scene::collectLights(DX11Renderer* renderer, bool useOwnCamera)
{
    LightCB lightCB;
    lightCB.lightCount = 0;

    if (useOwnCamera)
    {
        auto camView = m_registry.view<CameraComponent,TransformComponent>();
        for (auto entity : camView)
        {
            auto& cam = camView.get<CameraComponent>(entity);
            if (!cam.isPrimary) continue;
            auto& t = camView.get<TransformComponent>(entity);
            // ウィンドウではなく描画先の比率を使用する
            const float aspect =
                static_cast<float>(renderer->getActiveWidth()) /
                static_cast<float>(renderer->getActiveHeight());

            // カメラの情報に座標などの情報を更新,ワールド空間のトランスフォームを仕様
            applyTransformToCamera(cam.camera, t);

            if (std::abs(aspect - cam.camera.getAspectRatio()) > 0.001f) {
                cam.camera.setPerspective(
                    cam.camera.getFovDeg(), aspect,
                    cam.camera.getNearClip(), cam.camera.getFarClip());
            }

            renderer->setViewProjection(cam.camera.getView(), cam.camera.getProjection());
            lightCB.cameraPos = cam.camera.getPosition();
            break;
        }
    }
    else
    {
        glm::mat4 invView = glm::inverse(renderer->getView());
        lightCB.cameraPos = glm::vec3(invView[3]);
    }

    const entt::entity shadowLight = findShadowLight();
    auto lightView = m_registry.view<LightComponent, TransformComponent>();
    for (auto entity : lightView)
    {
        if (lightCB.lightCount >= 16) break;
        auto& lc = lightView.get<LightComponent>(entity);
        auto& lt = lightView.get<TransformComponent>(entity);
        if (!lc.enable)continue;

        if (entity == shadowLight)
            lightCB.shadowLightIndex = lightCB.lightCount;

        LightData& ld = lightCB.lights[lightCB.lightCount++];
        const glm::vec3 wpos = lightPositionOf(m_registry, entity, lt);
        ld.position = { wpos.x,wpos.y,wpos.z ,1.0f };
        ld.color = { lc.color.r,lc.color.g ,lc.color.b,lc.intensity };
        ld.type = static_cast<int>(lc.type);
        ld.range = lc.range;
        ld.spotInner = glm::radians(lc.spotInner);
        ld.spotOuter = glm::radians(lc.spotOuter);

        glm::vec3 forward = lightForwardOf(m_registry, entity, lt);
        ld.direction = { forward.x,forward.y,forward.z,0.0f };
    }

    // 環境光の設定
    for (auto e : m_registry.view<EnvironmentLightingComponent>())
    {
        const auto& env = m_registry.get<EnvironmentLightingComponent>(e);
        if (!env.enabled) continue;

        const glm::vec3 ambient = env.ambientColor.get() * env.ambientIntensity.get();
        lightCB.ambientColor = glm::vec4(ambient, 1.0f);
        lightCB.iblDiffuseIntensity = env.iblDiffuse;
        lightCB.iblSpecularIntensity = env.iblSpecular;

        if (!useOwnCamera) lightCB.lightingView = env.sceneViewMode;
        break;
    }

    renderer->updateLights(lightCB);
}

namespace
{
    void prepareMaterial(MaterialAsset& mat)
    {
        if (!mat.albedoMapPath.empty() && !mat.cachedAlbedoMap)
            mat.cachedAlbedoMap = AssetManager::get().load<ColorTextureAsset>(mat.albedoMapPath);
        if (!mat.metallicMapPath.empty() && !mat.cachedMetallicMap)
            mat.cachedMetallicMap = AssetManager::get().load<TextureAsset>(mat.metallicMapPath);
        if (!mat.normalMapPath.empty() && !mat.cachedNormalMap)
            mat.cachedNormalMap = AssetManager::get().load<TextureAsset>(mat.normalMapPath);
        if (!mat.aoMapPath.empty() && !mat.cachedAOMap)
            mat.cachedAOMap = AssetManager::get().load<TextureAsset>(mat.aoMapPath);
        if (!mat.emissiveMapPath.empty() && !mat.cachedEmissiveMap)
            mat.cachedEmissiveMap = AssetManager::get().load<ColorTextureAsset>(mat.emissiveMapPath);

        if (!mat.vertexShaderPath.empty() && !mat.pixelShaderPath.empty() && !mat.cachedShader)
        {
            const std::string key = mat.vertexShaderPath + '|' + mat.pixelShaderPath;
            mat.cachedShader = AssetManager::get().load<ShaderAsset>(key);
        }
    }

    MaterialAsset* resolveSlotMaterial(MeshComponent& mesh, uint32_t slot)
    {
        const std::string* path = &mesh.materialPath;
        std::shared_ptr<MaterialAsset>* cache = &mesh.cachedMaterial;

        if (slot < mesh.slotMaterials.size() && !mesh.slotMaterials[slot].empty())
        {
            if (slot >= mesh.cachedSlotMaterials.size())
                mesh.cachedSlotMaterials.resize(slot + 1);
            auto& entry = mesh.cachedSlotMaterials[slot];
            path = &mesh.slotMaterials[slot].path;
            if (entry.path != *path)
            {
                entry.path = *path;
                entry.material = nullptr;
            }
            cache = &entry.material;
        }

        if (!path->empty() && !*cache)
            *cache = AssetManager::get().load<MaterialAsset>(*path);
        if (!*cache || !(*cache)->valid) return nullptr;

        prepareMaterial(**cache);
        return cache->get();
    }
}

void Scene::renderMeshes(DX11Renderer* renderer, bool transparentPass)
{
    FALU_RENDER_SCOPE(renderer, transparentPass ? "Meshes(Transparent)" : "Meshes");
    //-パス内で不変のリソース(IBL/環境マップ/シャドウ)は描画ごとではなく一回だけバインド
    renderer->bindPBRFrameResources();

    renderer->setBoundVB(nullptr);
    renderer->setBoundIB(nullptr);

    // カメラ位置
    const glm::vec3 camPos = glm::vec3(glm::inverse(renderer->getView())[3]);

    auto allocScope = renderer->frameAllocator().scope();
    auto meshView = m_registry.view<MeshComponent, TransformComponent>();

    std::size_t itemCapacity = 0;
    for (auto entity : meshView)
    {
        auto& mesh = meshView.get<MeshComponent>(entity);

        if (!mesh.visible) continue;
        if (!mesh.cachedMesh && !mesh.meshPath.empty())
            mesh.cachedMesh = AssetManager::get().load<MeshAsset>(mesh.meshPath);
        if (mesh.cachedMesh) itemCapacity += mesh.cachedMesh->subMeshes.size();
    }
    RenderQueue queue(renderer->frameAllocator(), itemCapacity);
    for(auto entity : meshView)
    {
        auto& mesh = meshView.get<MeshComponent>(entity);
        auto& transform = meshView.get<TransformComponent>(entity);
        if (!mesh.visible) continue;
        if (!mesh.cachedMesh || !mesh.cachedMesh->vertexBuffer || !mesh.cachedMesh->indexBuffer) continue;

        RenderItem item;
        item.mesh = mesh.cachedMesh.get();
        item.world = &transform.worldMatrix;
        item.entity = static_cast<uint32_t>(entt::to_integral(entity));
        item.skinned = item.mesh->hasSkeleton;
        item.distSq = glm::dot(
            glm::vec3(transform.worldMatrix[3]) - camPos,
            glm::vec3(transform.worldMatrix[3]) - camPos);
        if(item.skinned)
        {
            if(auto* animator = m_registry.try_get<AnimatorComponent>(entity))
            {
                if (animator->boneMatrices.empty())
                    animator->boneMatrices.assign(
                        item.mesh->skeleton.bones.size(), glm::mat4(1.0f));
                item.bones = animator->boneMatrices.data();
                item.boneCount = static_cast<uint32_t>(animator->boneMatrices.size());
            }
        }
        const auto& subMeshes = item.mesh->subMeshes;
        for(uint32_t s = 0;s < static_cast<uint32_t>(subMeshes.size()); ++s)
        {
            MaterialAsset* mat = resolveSlotMaterial(mesh, subMeshes[s].materialSlot);
            item.material = mat;
            item.subMesh = s;
            switch (mat ? mat->alphaMode : AlphaMode::Opaque)
            {
            case AlphaMode::Cutout: item.pass = RenderPassType::AlphaTest; break;
            case AlphaMode::Blend: item.pass = RenderPassType::Transparent; break;
            default: item.pass = RenderPassType::Opaque; break;
            }
            // 不透明系と半透明を別の呼び出しで描画
            if ((item.pass == RenderPassType::Transparent) != transparentPass) continue;
            queue.push(item);
        }
    }
    queue.sort(RenderQueue::SortMode::Main);
    renderer->drawRenderQueue(queue);
}

bool Scene::collectSky(SkySettingsCB& outSettings, ID3D11ShaderResourceView*& outSRV)
{
    auto skyView = m_registry.view<SkySphereComponent>();
    for (auto entity : skyView)
    {
        auto& sky = skyView.get<SkySphereComponent>(entity);
        if (!sky.enabled) continue;

        if (!sky.texturePath.empty() && !sky.cachedTexture)
            sky.cachedTexture = AssetManager::get()
            .load<TextureAsset>(sky.texturePath);

        outSettings.topColor = sky.topColor;
        outSettings.bottomColor = sky.bottomColor;
        outSettings.horizonColor = sky.horizonColor;
        outSettings.useTexture = (!sky.texturePath.empty() &&
            sky.cachedTexture) ? 1 : 0;
        outSettings.exposure = sky.exposure;
        outSRV = outSettings.useTexture ? sky.cachedTexture->srv.Get() : nullptr;
        return true;
    }
    return false;
}

void Scene::renderSky(DX11Renderer* renderer)
{
    FALU_RENDER_SCOPE(renderer, "Sky");
    SkySettingsCB settings;
    ID3D11ShaderResourceView* srv = nullptr;
    if (!collectSky(settings, srv)) return;
    renderer->drawSkySphere(renderer->getView(), renderer->getProjection(), settings, srv);
}

void Scene::addPostProcessPass(DX11Renderer* renderer,RGHandle sceneHDR, RGHandle sceneColor)
{
    const PostProcessComponent* pp = nullptr;
    for (auto e : m_registry.view<PostProcessComponent>())
    {
        const auto& c = m_registry.get<PostProcessComponent>(e);
        if (c.enabled) { pp = &c; break; }
    }
    PostProcessParams params;
    if (!pp)
    {
        params.bloom = false;
        params.fxaa = false;
        params.contrast = 1.0f;
        params.saturation = 1.0f;
        params.vignetteIntensity = 0.0f;
        renderer->addPostProcessPass(sceneHDR, sceneColor, params);
        return;
    }

    params.bloom = pp->bloom;
    params.bloomThreshold = pp->bloomThreshold;
    params.bloomIntensity = pp->bloomIntensity;
    params.fxaa = pp->fxaa;
    params.exposure = pp->exposure;
    params.contrast = pp->contrast;
    params.saturation = pp->saturation;
    params.vignetteIntensity = pp->vignetteIntensity;
    params.vignetteSmoothness = pp->vignetteSmoothness;
    renderer->addPostProcessPass(sceneHDR, sceneColor, params);
}

void Scene::renderUI(DX11Renderer* renderer)
{
    FALU_RENDER_SCOPE(renderer, "UI");
    // CanvasをSorrOrder昇順に配下を階層順に描画。後ろほど手前
    const auto canvases = UILayout::collectCanvases(m_registry);
    if (canvases.empty()) return;

    std::vector<entt::entity> order;
    for (auto canvasEntity : canvases)
    {
        const auto& canvas = m_registry.get<CanvasComponent>(canvasEntity);
        if (canvas.computedSize.x <= 0.0f || canvas.computedSize.y <= 0.0f) continue;
        
        order.clear();
        UILayout::collectDrawOrder(m_registry, canvasEntity, order);

        // レイアウト空間をそのまま画面にマップする。拡縮は射影で行う
        renderer->beginUIPass(canvas.computedSize);

        for(auto entity : order)
        {
            auto* img = m_registry.try_get<ImageComponent>(entity);
            if (!img || !img->visible) continue;
            auto& rt = m_registry.get<RectTransformComponent>(entity);
            
            if (!img->texturePath.empty() && !img->cachedTexture)
            {
                img->cachedTexture = AssetManager::get().load<TextureAsset>(img->texturePath);
            }
            glm::vec4 finalColor = img->color;
            // Button所有時
            if (auto* btn = m_registry.try_get<ButtonComponent>(entity))
            {
                finalColor = (btn->isPressed || btn->isSubmitting) ? btn->pressedColor :
                    (btn->isHovered || btn->isFocused) ? btn->hoveredColor : btn->normalColor;
            }

            // UIのコンポーネントを参照し位置やテクスチャを適用してドローコール
            renderer->drawUIQuad(
                rt.computedPosition, rt.computedSize, rt.computedRotation,
                finalColor,
                (img->cachedTexture && img->cachedTexture->srv) ? img->cachedTexture->srv.Get() : nullptr,
                img->uvRect,img->pointFilter
            );
        }
        renderer->endUIPass();
    }
}

void Scene::updateUILayout(DX11Renderer* renderer)
{
    const glm::vec2 screenSize = {
        static_cast<float>(renderer->getActiveWidth()),
        static_cast<float>(renderer->getActiveHeight())
    };

    for (auto canvasEntity : UILayout::collectCanvases(m_registry))
        UILayout::layoutCanvas(m_registry, canvasEntity, screenSize);
}

void Scene::updateUIInteraction()
{
    auto* renderer = static_cast<DX11Renderer*>(getActiveRenderer());
    if (!renderer)return;
    
    const glm::vec2 activeSize = { static_cast<float>(renderer->getActiveWidth()),
                                    static_cast<float>(renderer->getActiveHeight()) };

    const glm::vec2 localPos = renderer->getUILocalMousePos();
    // ビュー中心原点・Y上向きの実ピクセル座標
    glm::vec2 viewMouse = localPos - activeSize * 0.5f;
    viewMouse.y = -viewMouse.y;

    const bool insideView = localPos.x >= 0.0f && localPos.x <= activeSize.x &&
        localPos.y >= 0.0f && localPos.y <= activeSize.y;

    auto& im = InputManager::get();
    const bool mouseDown = im.isMouseButtonDown(MouseButton::Left);
    const bool mouseUp = im.isMouseButtonReleased(MouseButton::Left);
    const bool mouseMoved = glm::length(im.getMouseDelta()) > 0.5f;

    auto fireClick = [&](entt::entity entity)
        {
            if (auto* sc = m_registry.try_get<ScriptComponent>(entity); sc && sc->instance)
            {
                Entity e(entity, this);
                sc->instance->onClick(e);
            }
            if (auto* nsc = m_registry.try_get<NativeScriptComponent>(entity); nsc && nsc->instance)
            {
                Entity e(entity, this);
                nsc->instance->onClick(e);
            }
        };

    // 手前から順に判定する
    auto canvases = UILayout::collectCanvases(m_registry);
    std::vector<entt::entity> order;

    struct NavItem { entt::entity entity; glm::vec2 center; };
    std::vector<NavItem> navItems;
    for (auto canvasEntity : canvases)
    {
        const float scale = (std::max)(m_registry.get<CanvasComponent>(canvasEntity).scaleFactor, 0.0001f);
        order.clear();
        UILayout::collectDrawOrder(m_registry, canvasEntity, order);
        for (auto entity : order)
        {
            auto* btn = m_registry.try_get<ButtonComponent>(entity);
            if (!btn || !btn->interactable || !btn->focusable) continue;
            const auto& rt = m_registry.get<RectTransformComponent>(entity);
            navItems.push_back({ entity,rt.computedPosition * scale });
        }
    }

    auto findNav = [&](entt::entity e) -> int
        {
            for (size_t i = 0; i < navItems.size(); ++i)
                if (navItems[i].entity == e) return static_cast<int>(i);
            return -1;
        };

    if (m_uiFocus != entt::null && findNav(m_uiFocus) < 0) m_uiFocus = entt::null;

    const UINavInput nav = im.pollUINavInput();
    const bool anyNavKey = nav.dirX != 0 || nav.dirY != 0 || nav.next || nav.prev || nav.submitPressed;

    if (!navItems.empty() && anyNavKey)
    {
        int cur = findNav(m_uiFocus);
        if (cur < 0)
        {
            cur = 0;
            for (size_t i = 0; i < navItems.size(); ++i)
                if (m_registry.get<ButtonComponent>(navItems[i].entity).defaultFocus) { cur = static_cast<int>(i); break; }
            m_uiFocus = navItems[cur].entity;
        }
        else
        {
            const int count = static_cast<int>(navItems.size());
            int next = cur;
            if (nav.next) next = (cur + 1) % count;
            else if (nav.prev) next = (cur + count - 1) % count;
            else if (nav.dirX != 0 || nav.dirY != 0)
            {
                const glm::vec2 d = glm::normalize(
                    glm::vec2(static_cast<float>(nav.dirX), static_cast<float>(nav.dirY)));
                float best = (std::numeric_limits<float>::max)();
                for (int i = 0; i < count; ++i)
                {
                    if (i == cur) continue;
                    const glm::vec2 delta = navItems[i].center - navItems[cur].center;
                    const float along = glm::dot(delta, d);
                    if (along <= 1.0f) continue;
                    const float perp = std::abs(delta.x * d.y - delta.y * d.x);
                    const float score = along + 2.0f * perp;
                    if (score < best) { best = score; next = i; }
                }
            }
            m_uiFocus = navItems[next].entity;

            if (nav.submitPressed)
            {
                if(auto* btn = m_registry.try_get<ButtonComponent>(m_uiFocus); btn && btn->interactable)
                    fireClick(m_uiFocus);
            }
        }
    }

    for (auto entity : m_registry.view<ButtonComponent>())
        m_registry.get<ButtonComponent>(entity).isSubmitting = nav.submitDown && entity == m_uiFocus;

    // マウス
    bool consumed = false;
    bool mouseOverAny = false;

    for (auto cit = canvases.rbegin(); cit != canvases.rend(); ++cit)
    {
        const auto& canvas = m_registry.get<CanvasComponent>(*cit);
        const float scale = canvas.scaleFactor > 0.0f ? canvas.scaleFactor : 1.0f;
        const glm::vec2 mousePos = viewMouse / scale; // レイアウト空間へ変換

        order.clear();
        UILayout::collectDrawOrder(m_registry, *cit, order);

        for (auto it = order.rbegin(); it != order.rend(); ++it)
        {
            const auto entity = *it;
            auto* btn = m_registry.try_get<ButtonComponent>(entity);
            if (!btn) continue;
            auto& rt = m_registry.get<RectTransformComponent>(entity);

            if (!btn->interactable) { btn->isHovered = btn->isPressed = false; continue; }

            const bool hit = insideView && !consumed && UILayout::hitTest(rt, mousePos);

            btn->isHovered = hit;

            if (hit)
            {
                mouseOverAny = true;
                if (mouseMoved && btn->focusable) m_uiFocus = entity;
            }

            if(hit && mouseDown && !btn->isPressed)
            {
                btn->isPressed = true;
                consumed = true;
            }
            else if(btn->isPressed && mouseUp)
            {
                btn->isPressed = false;
                if (hit) fireClick(entity);
                consumed = true;
            }
            else if (hit)
            {
                consumed = true;
            }
        }
    }

    if (mouseMoved && !mouseOverAny) m_uiFocus = entt::null;

    for (auto entity : m_registry.view<ButtonComponent>())
        m_registry.get<ButtonComponent>(entity).isFocused = (entity == m_uiFocus);
}

//===== Prefab =======

void Scene::reorderRoot(entt::entity e, size_t index)
{
    auto it = std::find(m_rootOrder.begin(), m_rootOrder.end(), e);
    if (it == m_rootOrder.end())return;
    m_rootOrder.erase(it);
    m_rootOrder.insert(m_rootOrder.begin() + (std::min)(index, m_rootOrder.size()), e);
}


Entity Scene::instantiatePrefab(const std::string& assetPath)
{
    return Prefab::instantiate(*this,assetPath);
}

Entity Scene::instantiatePrefab(const std::string& assetPath, Entity parent)
{
    return Prefab::instantiate(*this, assetPath, parent);
}


Entity Scene::instantiatePrefab(const AssetRef& prefab)
{
    return prefab.empty() ? Entity() : Prefab::instantiate(*this,prefab.path);
}

Entity Scene::instantiatePrefab(const AssetRef& prefab, Entity parent)
{
    return prefab.empty() ? Entity() : Prefab::instantiate(*this,prefab.path,parent);
}

//=======================

void Scene::sampleAnimationPoses()
{
    auto animView = m_registry.view<AnimatorComponent, MeshComponent>();
    for (auto entity : animView)
    {
        auto& animator = animView.get<AnimatorComponent>(entity);
        auto& mesh = animView.get<MeshComponent>(entity);
        if (!mesh.cachedMesh || !mesh.cachedMesh->hasSkeleton) continue;

        auto clip = AnimationCache::get().resolveClip(
            mesh.meshPath, animator.clipAsset.path, animator.currentClipName);
        if (!clip) continue;

        auto& skeleton = mesh.cachedMesh->skeleton;
        std::vector<glm::mat4> globalTransforms(skeleton.bones.size(), glm::mat4(1.0f));

        std::function<void(int, const glm::mat4&)> computeBone =
        [&](int boneIndex, const glm::mat4& parentGlobal)
        {
            const Bone& bone = skeleton.bones[boneIndex];
            glm::mat4 localTransform = glm::mat4(1.0f);
            for (const auto& link : bone.chain)
            {
                if (auto* channel = clip->findChannel(link.nodeName))
                {
                    localTransform = localTransform * channel->sample(animator.playbackTime);
                }
                else
                {
                    localTransform = localTransform * link.staticTransform;
                }
            }
            glm::mat4 globalTransform = parentGlobal * localTransform;
            globalTransforms[boneIndex] = globalTransform;
            for (size_t i = 0; i < skeleton.bones.size(); ++i)
            {
                if (skeleton.bones[i].parentIndex == boneIndex)
                {
                    computeBone(static_cast<int>(i), globalTransform);
                }
            }
        };

        for (size_t i = 0; i < skeleton.bones.size(); ++i)
        {
            if (skeleton.bones[i].parentIndex == -1)
            {
                computeBone(static_cast<int>(i), glm::mat4(1.0f));
            }
        }

        animator.boneMatrices.resize(skeleton.bones.size());
        for (size_t i = 0; i < skeleton.bones.size(); ++i)
        {
            animator.boneMatrices[i] = mesh.cachedMesh->globalInverseTransform *
                globalTransforms[i] * skeleton.bones[i].offsetMatrix;
        }
    }
}

} // namespace FaluEngine
