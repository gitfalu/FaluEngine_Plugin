#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Prefab.h"
#include "FaluEngine/PropJson.h"
#include "FaluEngine/Component.h"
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
#include "script/ScriptEngine.h"
#include "script/ScriptInstance.h"
#include "physics/PhysicsSystem.h"
#include "physics/RigidbodyComponent.h"
#include "simulation/SimulationSystem.h"
#include "audio/AudioEngine.h"
#include "audio/AudioClip.h"

namespace FaluEngine {

Scene::Scene(std::string name) : m_name(std::move(name)) {
    LOG_INFO("Scene created: '{}'", m_name);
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
    
    PhysicsSystem::get().step(deltaTime);
    PhysicsSystem::get().syncTransforms(*this);

    //==== メッシュ変形シミュレーション(水面など) =====
    updateSimulation(*this, deltaTime);

    //==== Audio update =====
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

    //==== Sprite Animation (2D / UI) =====
    updateSpriteAnimations(m_registry, deltaTime);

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

        auto clip = AnimationCache::get().getClip(
            mesh.meshPath, animator.currentClipName);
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

    // luaスクリプトによる更新処理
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

    // Native Script
    auto nativeView = m_registry.view<NativeScriptComponent>();
    for (auto& entity : nativeView)
    {
        auto& nsc = nativeView.get<NativeScriptComponent>(entity);
        if (!nsc.instance && nsc.factory)
        {
            nsc.instance = nsc.factory();
            if (nsc.instance) loadScriptFields(nsc, *nsc.instance);
        }
        if (!nsc.instance) continue;

        Entity e(entity, this);
        if (!nsc.initialize) { nsc.instance->onInit(e); nsc.initialize = true; }
        nsc.instance->onUpdate(e, deltaTime);
    }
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
    updateWorldMatrices();
    updateUILayout(renderer);
    collectLights(renderer, useOwnCamera);
    //-各種描画処理
    renderMeshes(renderer);
    renderSky(renderer);
    if (useOwnCamera)
    {
        updateUIInteraction();
        renderUI(renderer);
    }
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

void Scene::renderShadowPass(DX11Renderer* renderer)
{
    auto lightView = m_registry.view<LightComponent, TransformComponent>();
    for (auto entity : lightView)
    {
        auto& lc = lightView.get<LightComponent>(entity);
        auto& lt = lightView.get<TransformComponent>(entity);
        if (!lc.enable || lc.type != LightType::Directional) continue;
        if (!lc.castShadow) continue;

        glm::vec3 lightDir = glm::normalize(
            lt.rotation * glm::vec3(0.0f, 0.0f, 1.0f));
        glm::vec3 lightPos = -lightDir * 20.0f;

        glm::mat4 lView = glm::lookAtLH(
            lightPos, lightPos + lightDir, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 lProj = glm::orthoLH(
            -20.0f, 20.0f, -20.0f, 20.0f, 0.1f, 100.0f);

        renderer->beginShadowPass(lView, lProj);

        auto meshView = m_registry.view<MeshComponent, TransformComponent>();
        for (auto meshEntity : meshView)
        {
            auto& mesh = meshView.get<MeshComponent>(meshEntity);
            auto& transform = meshView.get<TransformComponent>(meshEntity);
            if (!mesh.visible || !mesh.cachedMesh) continue;

            bool skinned = mesh.cachedMesh->hasSkeleton;

            renderer->bindShadowVertexStage(skinned);

            if (skinned && m_registry.all_of<AnimatorComponent>(meshEntity))
            {
                auto& animator = m_registry.get<AnimatorComponent>(meshEntity);
                if (animator.boneMatrices.empty())
                {
                    animator.boneMatrices.assign(
                        mesh.cachedMesh->skeleton.bones.size(), glm::mat4(1.0f));
                }
                renderer->updateSkinningMatrices(animator.boneMatrices);
            }

            auto* vb = mesh.cachedMesh->vertexBuffer.Get();
            auto* ib = mesh.cachedMesh->indexBuffer.Get();
            UINT stride = skinned ? sizeof(SkinnedVertex) : sizeof(Vertex);
            UINT offset = 0;
                
            renderer->getContext()->IASetVertexBuffers(
                0, 1, &vb, &stride, &offset);
            renderer->setBoundVB(vb);

            if (renderer->getBoundIB() != ib)
            {
                renderer->getContext()->IASetIndexBuffer(
                    ib, DXGI_FORMAT_R32_UINT, 0);
                renderer->setBoundIB(ib);
            }
            for (const auto& sub : mesh.cachedMesh->subMeshes)
                renderer->drawShadowMesh(sub.indexOffset, sub.indexCount,
                    transform.worldMatrix);

        }
        renderer->endShadowPass();

        ShadowSettingsCB shadowSettings;
        shadowSettings.lightSpaceMatrix = glm::transpose(lProj * lView);
        shadowSettings.useShadow = 1;
        shadowSettings.useSoftShadow = lc.softShadow ? 1 : 0;
        shadowSettings.shadowBias = lc.shadowBias;
        shadowSettings.pcfRadius = lc.pcfRadius;
        renderer->updateShadowSettings(shadowSettings);

        break;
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

            float aspect =
                static_cast<float>(renderer->getWidth()) /
                static_cast<float>(renderer->getHeight());

            // カメラの情報に座標などの情報を更新
            glm::vec3 euler = t.getEulerDegrees();
            cam.camera.setPosition(t.position);
            cam.camera.setPitch(euler.x);
            cam.camera.setYaw(euler.y);
            
            if (std::abs(aspect - cam.camera.getAspectRatio()) > 0.001f) {
                cam.camera.setPerspective(
                    cam.camera.getFovDeg(), aspect,
                    cam.camera.getNearClip(), cam.camera.getFarClip());
            }

            renderShadowPass(renderer);
           
            renderer->setViewProjection(cam.camera.getView(), cam.camera.getProjection());
            lightCB.cameraPos = cam.camera.getPosition();
            break;
        }
    }
    else
    {
        renderShadowPass(renderer);

        glm::mat4 invView = glm::inverse(renderer->getView());
        lightCB.cameraPos = glm::vec3(invView[3]);
    }

    auto lightView = m_registry.view<LightComponent, TransformComponent>();
    for (auto entity : lightView)
    {
        if (lightCB.lightCount >= 16) break;
        auto& lc = lightView.get<LightComponent>(entity);
        auto& lt = lightView.get<TransformComponent>(entity);
        if (!lc.enable)continue;

        LightData& ld = lightCB.lights[lightCB.lightCount++];
        ld.position = { lt.position.x,lt.position.y,lt.position.z ,1.0f };
        ld.color = { lc.color.r,lc.color.g ,lc.color.b,lc.intensity };
        ld.type = static_cast<int>(lc.type);
        ld.range = lc.range;
        ld.spotInner = glm::radians(lc.spotInner);
        ld.spotOuter = glm::radians(lc.spotOuter);

        glm::vec3 forward = glm::normalize(lt.rotation * glm::vec3(0.0f, 0.0f, 1.0f));
        ld.direction = { forward.x,forward.y,forward.z,0.0f };
    }

    renderer->updateLights(lightCB);
}

void Scene::renderMeshes(DX11Renderer* renderer)
{
    //-パス内で不変のリソース(IBL/環境マップ/シャドウ)は描画ごとではなく一回だけバインド
    renderer->bindPBRFrameResources();

    // MeshComponent を持つエンティティをレンダラーへ送る
    auto meshView = m_registry.view<MeshComponent, TransformComponent>();
    for (auto entity : meshView)
    {
        auto& mesh = meshView.get<MeshComponent>(entity);
        auto& transform = meshView.get<TransformComponent>(entity);
        if (!mesh.visible)continue;
        if(!mesh.cachedMesh && mesh.meshPath.empty()) continue;

        if (!mesh.cachedMesh && !mesh.meshPath.empty())
            mesh.cachedMesh = AssetManager::get().load<MeshAsset>(mesh.meshPath);
        if (!mesh.cachedMesh || !mesh.cachedMesh->vertexBuffer || !mesh.cachedMesh->indexBuffer) continue;

        // Load Material
        if (!mesh.materialPath.empty() && !mesh.cachedMaterial)
            mesh.cachedMaterial = AssetManager::get().load<MaterialAsset>(mesh.materialPath);

        MaterialAsset* mat = (mesh.cachedMaterial && mesh.cachedMaterial->valid)
            ? mesh.cachedMaterial.get() : nullptr;

        if (mat)
        {
            if (!mat->albedoMapPath.empty() && !mat->cachedAlbedoMap)
                mat->cachedAlbedoMap = AssetManager::get().load<TextureAsset>(mat->albedoMapPath);
            if (!mat->metallicMapPath.empty() && !mat->cachedMetallicMap)
                mat->cachedMetallicMap = AssetManager::get().load<TextureAsset>(mat->metallicMapPath);
            if (!mat->normalMapPath.empty() && !mat->cachedNormalMap)
                mat->cachedNormalMap = AssetManager::get().load<TextureAsset>(mat->normalMapPath);
            if (!mat->aoMapPath.empty() && !mat->cachedAOMap)
                mat->cachedAOMap = AssetManager::get().load<TextureAsset>(mat->aoMapPath);
            if (!mat->emissiveMapPath.empty() && !mat->cachedEmissiveMap)
                mat->cachedEmissiveMap = AssetManager::get().load<TextureAsset>(mat->emissiveMapPath);

            if (!mat->vertexShaderPath.empty() && !mat->pixelShaderPath.empty() &&
                !mat->cachedShader)
            {
                std::string key = mat->vertexShaderPath + '|' + mat->pixelShaderPath;
                mat->cachedShader = AssetManager::get().load<ShaderAsset>(key);
            }
        }

        auto* vb = mesh.cachedMesh->vertexBuffer.Get();
        auto* ib = mesh.cachedMesh->indexBuffer.Get();
        if (renderer->getBoundVB() != vb) {
            UINT stride = mesh.cachedMesh->hasSkeleton ?
                sizeof(SkinnedVertex) : sizeof(Vertex), offset = 0;
            renderer->getContext()->IASetVertexBuffers(
                0, 1, &vb, &stride, &offset);
            renderer->setBoundVB(vb);
        }

        if (renderer->getBoundIB() != ib)
        {
            renderer->getContext()->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);
            renderer->setBoundIB(ib);
        }

        //-ボーンを持つメッシュは行列を一回だけ送る
        const bool skinnedMesh = mesh.cachedMesh->hasSkeleton;
        if (skinnedMesh)
        {
            if (m_registry.all_of<AnimatorComponent>(entity))
            {
                auto& animator = m_registry.get<AnimatorComponent>(entity);

                if (animator.boneMatrices.empty())
                {
                    animator.boneMatrices.assign(
                        mesh.cachedMesh->skeleton.bones.size(), glm::mat4(1.0f)
                    );
                }
                renderer->updateSkinningMatrices(animator.boneMatrices);
            }
            else
            {
                static thread_local std::vector<glm::mat4> identityMatrices;
                identityMatrices.assign(mesh.cachedMesh->skeleton.bones.size(), glm::mat4(1.0f));
                renderer->updateSkinningMatrices(identityMatrices);
            }
        }
        for (const auto& sub : mesh.cachedMesh->subMeshes)
        {
            if (skinnedMesh)
            {
                renderer->drawSkinnedSubMeshPBR(sub.indexOffset, sub.indexCount, transform.worldMatrix, mat);
            }
            else
            {
                renderer->drawSubMeshPBR(sub.indexOffset, sub.indexCount, transform.worldMatrix, mat);
            }
        }
    }
}

void Scene::renderSky(DX11Renderer* renderer)
{
    auto skyView = m_registry.view<SkySphereComponent>();
    for (auto entity : skyView)
    {
        auto& sky = skyView.get<SkySphereComponent>(entity);
        if (!sky.enabled) continue;

        if (!sky.texturePath.empty() && !sky.cachedTexture)
            sky.cachedTexture = AssetManager::get()
            .load<TextureAsset>(sky.texturePath);

        SkySettingsCB settings;
        settings.topColor = sky.topColor;
        settings.bottomColor = sky.bottomColor;
        settings.horizonColor = sky.horizonColor;
        settings.useTexture = (!sky.texturePath.empty() &&
            sky.cachedTexture) ? 1 : 0;
        settings.exposure = sky.exposure;

        renderer->drawSkySphere(
            renderer->getView(), renderer->getProjection(),
            settings,
            settings.useTexture ? sky.cachedTexture->srv.Get() : nullptr);

        if (!sky.environmentBaked)
        {
            renderer->generateEnvironmentMap(settings,
                settings.useTexture ? sky.cachedTexture->srv.Get() : nullptr);
            renderer->generateIrradianceMap();
            renderer->generatePrefilterMap();
            renderer->generateBRDFLUT();
            sky.environmentBaked = true;
        }

        break;
    }
}

void Scene::renderUI(DX11Renderer* renderer)
{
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
                finalColor = btn->isPressed ? btn->pressedColor : btn->isHovered ?
                    btn->hoveredColor : btn->normalColor;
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

    bool consumed = false;

    // 手前から順に判定する
    auto canvases = UILayout::collectCanvases(m_registry);
    std::vector<entt::entity> order;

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

            if(hit && mouseDown && !btn->isPressed)
            {
                btn->isPressed = true;
                consumed = true;
            }
            else if(btn->isPressed && mouseUp)
            {
                btn->isPressed = false;
                if(hit && m_registry.all_of<ScriptComponent>(entity))
                {
                    auto& sc = m_registry.get<ScriptComponent>(entity);
                    if (sc.instance)
                    {
                        Entity e(entity, this);
                        sc.instance->onClick(e);
                    }
                }
                if (hit && m_registry.all_of<NativeScriptComponent>(entity))
                {
                    auto& nsc = m_registry.get<NativeScriptComponent>(entity);
                    if (nsc.instance)
                    {
                        Entity e(entity, this);
                        nsc.instance->onClick(e);
                    }
                }
                consumed = true;
            }
            else if (hit)
            {
                consumed = true;
            }
        }
    }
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

        auto clip = AnimationCache::get().getClip(mesh.meshPath, animator.currentClipName);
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
