#pragma once
#define SOL_ALL_SAFETIES_ON 1
#include <sol/sol.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <string>
#include <memory>
#include <vector>
#include <functional>
#include "FaluEngine/NativeScript.h"
#include "FaluEngine/Prop.h"
#include "FaluEngine/NativeScriptRegistry.h"
#include "FaluEngine/UITypes.h"
#include "FaluEngine/Camera.h"
#include "FaluEngine/LightTypes.h"
#include "FaluEngine/AudioTypes.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/CollisionInfo.h"
#include <random>
#include <limits>
#include <cmath>

namespace FaluEngine {
    struct MeshAsset;
    struct MaterialAsset;
    struct TextureAsset;
    struct SpriteSheetAsset;
    struct SpriteClipAsset;
    struct ScriptInstance;


//=== 親子関係 =========================================
struct RelationshipComponent {
    entt::entity parent = entt::null;
    std::vector<entt::entity> children;
};

//==== UUID ======
struct IDComponent
{
    uint64_t uuid = 0;
};

inline uint64_t generateUUID()
{
    static std::random_device rd;
    static std::mt19937_64 gen(rd());
    static std::uniform_int_distribution<uint64_t> dist;
    return dist(gen);
}

// ── 名前タグ ──────────────────────────────────────────────────────────────
struct TagComponent {
    std::string name;
    std::string category = "Untagged";
    int layer = 0; // 0..31の物理衝突レイヤー
    explicit TagComponent(std::string n = "Entity") : name(std::move(n)) {}
};

// ── トランスフォーム ───────────────────────────────────────────────────────
struct TransformComponent {
    glm::vec3 position = { 0.f, 0.f, 0.f };
    glm::quat rotation = glm::identity<glm::quat>();
    glm::vec3 rotationEulerHint{ 0.0f };
    glm::vec3 scale    = { 1.f, 1.f, 1.f };

    [[nodiscard]] glm::mat4 getMatrix() const {
        glm::mat4 t = glm::translate(glm::mat4(1.0f), position);
        glm::mat4 r = glm::mat4_cast(rotation);
        glm::mat4 s = glm::scale(glm::mat4(1.0f), scale);
        return t * r * s;
    }

    glm::mat4 worldMatrix = glm::mat4(1.0f);

    // 便利メソッド
    void setRotationEuler(const glm::vec3& eularDeg) {
        rotationEulerHint = eularDeg;
        rotation = glm::quat(glm::radians(eularDeg));
    }

    void setRotationQuat(const glm::quat& q)
    {
        rotation = q;
        // 
        rotationEulerHint = quatToEulerClosest(q, rotationEulerHint);
    }

    //==== 回転同期 ======
    static glm::quat eulerToQuat(const glm::vec3& deg) 
    {
        return glm::quat(glm::radians(deg));
    }

    static glm::vec3 quatToEulerClosest(const glm::quat& q, const glm::vec3& prevDeg)
    {
        const glm::vec3 e = glm::degrees(glm::eulerAngles(q));
        const glm::vec3 cands[2] = { e,glm::vec3(e.x + 180.0f,180.0f - e.y,e.z + 180.0f) };
        glm::vec3 best = e;
        float bestDist = (std::numeric_limits<float>::max)();
        for (glm::vec3 c : cands)
        {
            for (int i = 0; i < 3; ++i)
                c[i] -= 360.0f * std::round((c[i] - prevDeg[i]) / 360.0f);
            const glm::vec3 d = c - prevDeg;
            const float dist = glm::dot(d, d);
            if (dist < bestDist) { bestDist = dist; best = c; }
        }
        return best;
    }

    [[nodiscard]] bool isEulerHintInSync() const
    {
        return std::abs(glm::dot(eulerToQuat(rotationEulerHint), rotation)) > 0.999999f;
    }

    void syncEulerHint()
    {
        if (!isEulerHintInSync())
            rotationEulerHint = quatToEulerClosest(rotation, rotationEulerHint);
    }

    [[nodiscard]] glm::vec3 getEulerDegrees()
    {
        syncEulerHint();
        return rotationEulerHint;
    }
};

// ── メッシュ参照 ───────────────────────────────────────────────────────────
struct MeshComponent {
    struct SlotCache
    {
        std::string path; // マテリアルを読み込んだ際のパス
        std::shared_ptr<MaterialAsset> material;
    };

    std::string meshPath;   // AssetManager に渡すパス
    std::string materialPath; // 個別指定がないスロットすべてに使用
    std::vector<AssetRef> slotMaterials; // スロット番号ごとの個別指定
    bool visible = true;

    std::shared_ptr<MeshAsset> cachedMesh;
    std::shared_ptr<MaterialAsset> cachedMaterial;
    std::vector<SlotCache> cachedSlotMaterials;
};

// ── カメラ ────────────────────────────────────────────────────────────────
struct CameraComponent {
    Camera camera;
    bool isPrimary = false;

    CameraComponent() {
        camera.setPerspective(60.0f, 16.0f / 9.0f, 0.1f, 1000.0f);
    }
};

// ── Lua スクリプト ────────────────────────────────────────────────────────
struct ScriptComponent {
    std::string scriptPath; // assets/scripts/xxx.lua
    std::unique_ptr<ScriptInstance> instance;

    FALU_SCENE_API ScriptComponent();
    FALU_SCENE_API ~ScriptComponent();

    FALU_SCENE_API ScriptComponent(ScriptComponent&&) noexcept;
    FALU_SCENE_API ScriptComponent& operator=(ScriptComponent&&) noexcept;
};

struct NativeScriptComponent
{
    std::unique_ptr<NativeScript> instance;
    // 実生成遅延用
    std::function<std::unique_ptr<NativeScript>()> factory;
    std::string scriptName;
    std::string scriptFields; // FALU_PROP(Inspector表示&保存情報)も保持先
    bool initialize = false;

    template<typename T>
    void bind()
    {
        factory = []() { return std::make_unique<T>(); };
    }

    void bindByName(const std::string& name)
    {
        scriptName = name;
        factory = [name]() { return NativeScriptRegistry::get().create(name); };
    }
};

struct LightComponent
{
    FaluEngine::LightType type = FaluEngine::LightType::Directional;
    glm::vec3 color = { 1.0f,1.0f,1.0f };
    float intensity = 1.0f;
    float range = 10.0f;
    float spotInner = 20.0f;
    float spotOuter = 30.0f;
    bool enable = true;

    // Shadow settings
    bool castShadow = true;
    bool softShadow = true;
    float shadowBias = 0.005f;
    float pcfRadius = 1.5f;
    float shadowNormalBias = 1.0f;
    float shadowDistance = 40.0f;
    int shadowCascades = 4;
};

struct SkySphereComponent
{
    std::string texturePath;
    glm::vec4 topColor = { 0.1f,0.3f,0.7f,1.0f };
    glm::vec4 horizonColor = { 0.6f,0.7f,0.8f,1.0f };
    glm::vec4 bottomColor = { 0.2f,0.15f,0.1f,1.0f };
    float exposure = 1.0f;
    bool enabled = true;

    std::shared_ptr<FaluEngine::TextureAsset> cachedTexture;
};

struct AnimatorComponent
{
    std::string currentClipName;
    FaluEngine::AssetRef clipAsset; // .fanim
    float playbackTime = 0.0f;
    float playbackSpeed = 1.0f;
    bool playing = true;
    bool loop = true;

    std::vector<glm::mat4> boneMatrices;
};

struct ImageComponent
{
    std::string texturePath;
    glm::vec4 color = { 1.0f,1.0f,1.0f,1.0f };
    glm::vec4 uvRect = { 0.0f,0.0f,1.0f,1.0f }; // UV座標とサイズ
    bool pointFilter = false; // ドットの描画を鮮明化するための設定
    bool visible = true;

    std::shared_ptr<TextureAsset> cachedTexture;
};

struct ButtonComponent
{
    bool interactable = true;
    glm::vec4 normalColor = { 1.0f,1.0f,1.0f,1.0f };
    glm::vec4 hoveredColor = { 0.9f,0.9f,0.9f,1.0f };
    glm::vec4 pressedColor = { 0.7f,0.7f,0.7f,1.0f };

    bool focusable = true;
    bool defaultFocus = false;

    bool isHovered = false;
    bool isPressed = false;
    bool isFocused = false;
    bool isSubmitting = false;
};

struct TextComponent
{
    std::string text;
    float fontSize = 24.0f;
    glm::vec4 color = { 1,1,1,1 };
    std::string fontPath;
};

/// @brief スプライトアニメーションを再生しImageComponentに現在情報を書き込む
struct SpriteAnimatorComponent
{
    std::string clipPath; // .fanim2d
    float time = 0.0f; // 
    float speed = 1.0f;
    bool playing = true;
    bool pixelPerfect = true; // ポイントフィルターを有効にするか否か

    //---- 以下はランタイム状態 ----
    bool started = false;
    int lastFrame = -1;
    std::string cachedClipPath;
    std::shared_ptr<SpriteClipAsset> cachedClip;
    std::shared_ptr<SpriteSheetAsset> cachedSheet;
};

//======= Audio ========

struct AudioSourceComponent
{
    std::string clipPath;
    float volume = 1.0f;
    bool loop = false;
    bool playOnAwake = true;

    // 内部状態(エディタには描画しない)
    bool hasStarted = false;
    AudioVoiceHandle handle;
};

} // namespace FaluEngine
