/*****************************************************************//**
 * \file   BuiltinRegistration.cpp
 * \brief  組み込みコンポーネントをレジストリに登録する
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#include "FaluEngine/ComponentRegistry.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/UITypes.h"
#include "physics/RigidbodyComponent.h"
#include "terrain/TerrainComponent.h"
#include "terrain/TerrainFactory.h"
#include "script/ScriptInstance.h"
#include "renderer/IRenderer.h"
#include "renderer/dx11/DX11Renderer.h"
#include "core/Logger.h"
#include <nlohmann/json.hpp>

namespace FaluEngine
{
	using json = nlohmann::json;

	namespace
	{
		using A = FieldAttr;

		template<typename T>
		std::function<bool(const void*)> when(bool(pred)(const T&))
		{
			return [pred](const void* c) { return pred(*static_cast<const T*>(c)); };
		}

		void setupTransform(ComponentBuilder<TransformComponent>& b)
		{
			b.order(0).hideFromMenu().notRemovable();
			b.field("position", &TransformComponent::position, A::Range(0, 0, 0.1f), "Position");

			b.property<glm::vec3>("rotationEuler",
				[](TransformComponent& t) { return t.getEulerDegrees(); },
				[](TransformComponent& t, const glm::vec3& v) { t.setRotationEuler(v); },
				A::Range(0, 0, 0.5f), "Rotation");
			b.field("scale", &TransformComponent::scale, A::Range(0.001f, 100.0f, 0.01f), "Scale");

			b.extraJson(
				[](TransformComponent& t, json& j) {
					j["rotation"] = { {"x",t.rotation.x},{"y",t.rotation.y} ,{"z",t.rotation.z},{"w",t.rotation.w} };
				},
				[](TransformComponent& t, const json& j) {
					auto it = j.find("rotation");
					if (it == j.end() || !it->is_object()) return;
					t.rotation = glm::quat(it->value("w", 1.0f), it->value("x", 0.0f),
						it->value("y", 0.0f), it->value("z", 0.0f));
					t.syncEulerHint();
				});
		}

		void setupMesh(ComponentBuilder<MeshComponent>& b)
		{
			b.order(10).menuName("Mesh Component");
			auto& mesh = b.field("meshPath", &MeshComponent::meshPath, A::Asset(AssetKind::Mesh), "Mesh Path");
			mesh.onChanged = [](void* c) { static_cast<MeshComponent*>(c)->cachedMesh = nullptr; };
			auto& mat = b.field("materialPath", &MeshComponent::materialPath, A::Asset(AssetKind::Material), "Material (All Slots)");
			mat.onChanged = [](void* c) { static_cast<MeshComponent*>(c)->cachedMaterial = nullptr; };

			b.field("visible", &MeshComponent::visible, {}, "Visible");

			// スロット別の指定は数がモデルで決まるためInspector側で描画し、ここでは保存と読み込みのみ行う
			b.extraJson(
				[](MeshComponent& m, json& j) {
					std::size_t n = m.slotMaterials.size();
					while (n > 0 && m.slotMaterials[n - 1].empty()) --n;
					if (n == 0) return;
					json arr = json::array();
					for (std::size_t i = 0; i < n; ++i) arr.push_back(m.slotMaterials[i].path);
					j["slotMaterials"] = std::move(arr);
				},
				[](MeshComponent& m, const json& j) {
					m.slotMaterials.clear();
					auto it = j.find("slotMaterials");
					if (it == j.end() || !it->is_array()) return;
					for (const auto& v : *it)
						m.slotMaterials.emplace_back(v.is_string() ? v.get<std::string>() : std::string());
				});

			b.onAdd([](Scene& scene, entt::entity e) {
				if (scene.registry().any_of<CanvasComponent, RectTransformComponent>(e))
				{
					LOG_WARN("MeshComponent should not be added to a UI entity!");
					return;
				}
				scene.registry().emplace<MeshComponent>(e);
				});
		}

		void setupCamera(ComponentBuilder<CameraComponent>& b)
		{
			b.order(20).menuName("Camera Component");
			b.property<float>("fovDeg",
				[](CameraComponent& c) { return c.camera.getFovDeg(); },
				[](CameraComponent& c, const float& v) {
					auto& m = c.camera; m.setPerspective(v, m.getAspectRatio(), m.getNearClip(), m.getFarClip());
				}, A::Range(10.0f, 170.0f, 0.5f), "FOV");
			b.property<float>("nearClip",
				[](CameraComponent& c) {return c.camera.getNearClip(); },
				[](CameraComponent& c, const float& v){
					auto& m = c.camera; m.setPerspective(m.getFovDeg(),m.getAspectRatio(),v,m.getFarClip());
					}, A::Range(0.001f, 10.0f, 0.01f), "Near Clip");
			b.property<float>("farClip",
				[](CameraComponent& c) {return c.camera.getFarClip(); },
				[](CameraComponent& c, const float& v){
					auto& m = c.camera; m.setPerspective(m.getFovDeg(),m.getAspectRatio(),m.getNearClip(),v);
					}, A::Range(10.0f, 10000.0f, 1.0f), "Far Clip");
			b.field("isPrimary", &CameraComponent::isPrimary, {}, "Primary");

			b.property<glm::vec3>("position",
				[](CameraComponent& c) {return c.camera.getPosition(); },
				[](CameraComponent& c, const glm::vec3& v) { c.camera.setPosition(v); }, A::Hidden());
			b.property<float>("yaw",
				[](CameraComponent& c) {return c.camera.getYaw(); },
				[](CameraComponent& c, const float& v) { c.camera.setYaw(v); }, A::Hidden());
			b.property<float>("pitch",
				[](CameraComponent& c) {return c.camera.getPitch(); },
				[](CameraComponent& c, const float& v) { c.camera.setPitch(v); }, A::Hidden());
		}

		void setupLight(ComponentBuilder<LightComponent>& b)
		{
			using L = LightComponent;
			b.order(100).menuName("Light Component");
			const auto notDirectional = when<L>(+[](const L& l) { return l.type != LightType::Directional; });
			const auto spot = when<L>(+[](const L& l) { return l.type == LightType::Spot; });
			const auto shadow = when<L>(+[](const L& l) { return l.castShadow; });

			b.field("type", &L::type, {}, "Type").options = { { 0,"Directional"},{1,"Point"},{2,"Spot"} };
			b.field("color", &L::color, A::Color(), "Color");
			b.field("intensity", &L::intensity, A::Range(0.0f, 100.0f, 0.01f), "Intensity");
			b.field("range", &L::range, A::Range(0.0f, 1000.0f, 0.1f), "Range").visibleIf = notDirectional;
			b.field("spotInner", &L::spotInner, A::Range(0.0f, 90.0f, 0.5f), "Inner Angle").visibleIf = spot;
			b.field("spotOuter", &L::spotOuter, A::Range(0.0f, 90.0f, 0.5f), "Outer Angle").visibleIf = spot;
			b.field("enable", &L::enable, {}, "Enabled");
			
			b.field("castShadow", &L::castShadow, A::Group("Shadow"), "Cast Shadow");
			b.field("softShadow", &L::softShadow, A::Group("Shadow"), "Soft Shadow").visibleIf = shadow;
			b.field("shadowBias", &L::shadowBias, A::Range(0.0f, 0.1f, 0.0001f).Format("%.4f").Grouped("Shadow"), "Bias").visibleIf = shadow;
			b.field("pcfRadius", &L::pcfRadius, A::Range(0.0f, 5.0f, 0.1f).Grouped("Shadow"), "PCF Radius").visibleIf = shadow;
			b.field("shadowNormalBias", &L::shadowNormalBias, A::Range(0.0f, 5.0f, 0.05f).Grouped("Shadow"), "Normal Bias").visibleIf = shadow;
			b.field("shadowDistance", &L::shadowDistance, A::Range(5.0f, 500.0f, 1.0f).Grouped("Shadow"), "Shadow Distance").visibleIf = shadow;
			b.field("shadowCascades", &L::shadowCascades, A::Range(1, 4).Slider().Grouped("Shadow"), "Cascade").visibleIf = shadow;
			
		}
		void setupSky(ComponentBuilder<SkySphereComponent>&b)
		{
			using S = SkySphereComponent;
			b.order(110).menuName("SkySphere Component");
			b.field("texturePath", &S::texturePath, A::Asset(AssetKind::Texture), "Texture").onChanged =
				+[](void* c) { static_cast<S*>(c)->cachedTexture = nullptr; };
			b.field("topColor", &S::topColor, A::Color(), "Top");
			b.field("horizonColor", &S::horizonColor, A::Color(), "Horizon");
			b.field("bottomColor", &S::bottomColor, A::Color(), "Bottom");
			b.field("exposure", &S::exposure, A::Range(0.0f, 10.0f, 0.01f), "Exposure");
			b.field("enabled", &S::enabled, {}, "Enabled");
		}

		void setupAnimator(ComponentBuilder<AnimatorComponent>&b)
		{
			using N = AnimatorComponent;
			b.order(95).menuName("Animator Component");
			b.field("clipAsset", &N::clipAsset, A::Asset(AssetKind::AnimationClip), "Clip Asset").onChanged =
				+[](void* c) { static_cast<N*>(c)->playbackTime = 0.0f; };
			b.field("currentClipName", &N::currentClipName, {}, "Clip").visibleIf =
				when<N>(+[](const N& a) { return a.clipAsset.empty(); });
			b.field("playbackSpeed", &N::playbackSpeed, A::Range(0, 0, 0.01f), "Speed");
			b.field("playing", &N::playing, {}, "Playing");
			b.field("loop", &N::loop, {}, "Loop");
		}

		//============ Physics / Terrain ===========================
		void setupRigidbody(ComponentBuilder<RigidbodyComponent>&b)
		{
			using R = RigidbodyComponent;
			using S = ColliderShape;
			b.order(30).menuName("Rigidbody Component");
			// HeightFieldは地形が管理するので形状の設定を出さない
			const auto editable = when<R>(+[](const R& r) { return r.shape != S::HeightField; });
			
			b.field("bodyType", &R::bodyType, {}, "Body Type").options = { {0,"Static"},{1,"Dynamic"},{2,"Kinematic"} };
			auto& shape = b.field("shape", &R::shape, {}, "Shape");
			shape.options = { {int(S::Box),"Box"},{int(S::Sphere),"Sphere"},{int(S::Capsule),"Capsule"},
			{int(S::Cylinder),"Cylinder"},{int(S::ConvexHull),"ConvexHull"},{int(S::Mesh),"Mesh"} };
			shape.visibleIf = editable;
			
			b.field("halfExtents", &R::halfExtents, A::Range(0.01f, 100.0f, 0.01f), "half Extents").visibleIf =
				when<R>(+[](const R& r) { return r.shape == S::Box; });
			b.field("radius", &R::radius, A::Range(0.01f, 100.0f, 0.01f), "Radius").visibleIf =
				when<R>(+[](const R& r) { return r.shape == S::Sphere || r.shape == S::Capsule || r.shape == S::Cylinder; });
			b.field("height", &R::height,
				A::Range(0.01f, 100.0f, 0.01f).Tip("Capsule total height = Height + Radius * 2"), "Height").visibleIf =
				when<R>(+[](const R& r) { return r.shape == S::Capsule || r.shape == S::Cylinder; });
			b.field("center", &R::center, A::Range(0, 0, 0.01f), "Center").visibleIf = editable;
			b.field("scaleWithTransform", &R::scaleWithTransform, {}, "Scale With Transform").visibleIf = editable;
			b.field("isTrigger", &R::isTrigger,
				A{}.Tip("No physical response. onTriggerEnter/Stay/Exit are called on NativeScripts."), "Is Trigger");
			b.field("mass", &R::mass, A::Range(0.01f, 1000.0f, 0.1f), "Mass");
			b.field("restitution", &R::restitution, A::Range(0.0f, 1.0f, 0.01f), "Restitution");
			b.field("friction", &R::friction, A::Range(0.0f, 1.0f, 0.01f), "Friction");
			b.field("useGravity", &R::useGravity, {}, "Use Gravity");
			
			// このキーが無い古いシーンは「スケールを掛けない」扱いのままにする
			b.extraJson(
				[](R&, json&) {},
				[](R& r, const json& j) { if (!j.contains("scaleWithTransform")) r.scaleWithTransform = false; });
		}
		void setupTerrain(ComponentBuilder<TerrainComponent>&b)
		{
			using T = TerrainComponent;
			b.order(40).menuName("Terrain Field Component");
			const auto dirty = [](void* c) { static_cast<T*>(c)->dirty = true; };
			const auto add = [&](const char* name, auto member, const A& attr, const char* label) {
				b.field(name, member, attr, label).onChanged = dirty;
				};
			add("resolutionX", &T::resolutionX, A::Range(2, 512), "Resolution X");
			add("resolutionZ", &T::resolutionZ, A::Range(2, 512), "Resolution Z");
			add("sizeX", &T::sizeX, A::Range(1.0f, 10000.0f, 0.5f), "Size X");			
			add("sizeZ", &T::sizeZ, A::Range(1.0f, 10000.0f, 0.5f), "Size Z");
			add("heightScale", &T::heightScale, A::Range(0.0f, 1000.0f, 0.1f), "Height Scale");
			add("noiseFrequency", &T::noiseFrequency, A::Range(0.0001f, 1.0f, 0.001f).Format("%.4f").Grouped("Noise"), "Frequency");
			add("octaves", &T::octaves, A::Range(1, 8).Grouped("Noise"), "Octaves");
			add("lacunarity", &T::lacunarity, A::Range(1.0f, 4.0f, 0.05f).Grouped("Noise"), "Lacunarity");
			add("persistence", &T::persistence, A::Range(0.0f, 1.0f, 0.01f).Grouped("Noise"), "Persistence");
			add("seed", &T::seed, A::Group("Noise"), "Seed");
			
			// 高さ配列はInspectorに出さず保存だけ行う
			b.extraJson(
				[](T& t, json& j) { j["heights"] = t.heights; },
				[](T& t, const json& j) {
					const size_t expected = static_cast<size_t>(t.vertexCountX()) * t.vertexCountZ();
					auto it = j.find("heights");
					if (it != j.end() && it->is_array() && it->size() == expected)
					{
						t.heights = it->get<std::vector<float>>();
						t.dirty = false;
					}
					else
					{
						LOG_WARN("Terrain: heights missing/size mismatch. Will regenerate from noise.");
						t.dirty = true;
						}
					});

			b.onAdd([](Scene& scene, entt::entity e) {
			if (auto* renderer = static_cast<DX11Renderer*>(getActiveRenderer()))
				addTerrainComponents(scene, Entity(e, &scene), TerrainComponent{}, renderer->getDevice());
				});
		}

		//============ Script / Audio ==============================
		void setupScript(ComponentBuilder<ScriptComponent>&b)
		{
			b.order(80).menuName("Script(lua) Component");
			b.field("scriptPath", &ScriptComponent::scriptPath, A::Asset(AssetKind::Script), "Script").onChanged =
				[](void* c) { static_cast<ScriptComponent*>(c)->instance.reset(); };
		}

		void setupNativeScript(ComponentBuilder<NativeScriptComponent>&b)
		{
			b.order(90).menuName("Script(C++) Component");
			// 項目はスクリプトごとに違うので、まとめて保存する(Inspectorはエディタ側で描画)
			b.extraJson(
				[](NativeScriptComponent& n, json& j) {
					j["scriptName"] = n.scriptName;
					if (n.scriptFields.empty()) return;
					auto fields = json::parse(n.scriptFields, nullptr, false);
					if (!fields.is_discarded()) j["fields"] = std::move(fields);
					},
				[](NativeScriptComponent& n, const json& j) {
					n.bindByName(j.value("scriptName", ""));
					auto it = j.find("fields");
					if (it != j.end() && it->is_object()) n.scriptFields = it->dump();
					});
		}
		
		void setupAudio(ComponentBuilder<AudioSourceComponent>&b)
		{
			using S = AudioSourceComponent;
			b.order(120).menuName("AudioSource Component");
			b.field("clipPath", &S::clipPath, A::Asset(AssetKind::Audio), "Clip Path");
			b.field("volume", &S::volume, A::Range(0.0f, 1.0f).Slider(), "Volume");
			b.field("loop", &S::loop, {}, "Loop");
			b.field("playOnAwake", &S::playOnAwake, {}, "Play On Awake");
		}
		
		//============ UI ==========================================
		void setupRectTransform(ComponentBuilder<RectTransformComponent>&b)
		{
			using R = RectTransformComponent;
			b.order(5).hideFromMenu().notRemovable();
			b.field("anchorMin", &R::anchorMin, A::Range(0.0f, 1.0f, 0.01f), "Anchor Min");
			b.field("anchorMax", &R::anchorMax, A::Range(0.0f, 1.0f, 0.01f), "Anchor Max");
			b.field("anchoredPos", &R::anchoredPos, A::Range(0, 0, 1.0f), "Anchored Position");
			b.field("sizeDelta", &R::sizeDelta, A::Range(0.0f, 8192.0f, 1.0f), "Size Delta");
			b.field("pivot", &R::pivot, A::Range(0.0f, 1.0f, 0.01f), "Pivot");
			b.field("rotation", &R::rotation, A::Range(0, 0, 0.5f), "Rotation");
			b.field("scale", &R::scale, A::Range(0, 0, 0.01f), "Scale");
		}

		void setupCanvas(ComponentBuilder<CanvasComponent>&b)
		{
			using C = CanvasComponent;
			b.order(130).menuName("Canvas Component").requireComponents<RectTransformComponent>();
			b.field("renderMode", &C::renderMode, {}, "Render Mode").options =
				{ {0, "Screen Space - Overlay"}, { 1,"World Space" } };
			b.field("scaleMode", &C::scaleMode, {}, "Scale Mode").options =
				{ {0, "Constant Pixel Size"}, { 1,"Scale With Screen Size" } };
			b.field("referenceResolution", &C::referenceResolution, A::Range(1.0f, 8192.0f, 1.0f), "Reference Resolution");
			b.field("matchWidthOrHeight", &C::matchWidthOrHeight, A::Range(0.0f, 1.0f).Slider(), "Match Width/Height").visibleIf =
				when<C>(+[](const C& c) { return c.scaleMode == CanvasScaleMode::ScaleWithScreenSize; });
			b.field("sortOrder", &C::sortOrder, {}, "Sort Order");
			b.field("enabled", &C::enabled, {}, "Enabled");
		}

		void setupImage(ComponentBuilder<ImageComponent>&b)
		{
			using I = ImageComponent;
			b.order(140).menuName("Image Component");
			b.field("texturePath", &I::texturePath, A::Asset(AssetKind::Texture), "Texture Path").onChanged =
				[](void* c) { static_cast<I*>(c)->cachedTexture = nullptr; };
			b.field("color", &I::color, A::Color(), "Color");
			b.field("uvRect", &I::uvRect, A::Range(0, 0, 0.01f), "UV Rect");
			b.field("pointFilter", &I::pointFilter, {}, "Point Filter");
			b.field("visible", &I::visible, {}, "Visible");
		}

		void setupSpriteAnimator(ComponentBuilder<SpriteAnimatorComponent>&b)
		{
			using S = SpriteAnimatorComponent;
			b.order(150).menuName("Sprite Animator Component")
				.requireComponents<ImageComponent, RectTransformComponent>();
			b.field("clipPath", &S::clipPath, A::Asset(AssetKind::SpriteClip), "Clip Path").onChanged =
				[](void* c) { auto* s = static_cast<S*>(c); s->cachedClip.reset(); s->started = false; };
			b.field("time", &S::time, A::Range(0.0f, 3600.0f, 0.01f), "Time");
			b.field("speed", &S::speed, A::Range(-10.0f, 10.0f, 0.01f), "Speed");
			b.field("playing", &S::playing, {}, "Playing");
			b.field("pixelPerfect", &S::pixelPerfect, {}, "Pixel Perfect");
			
			// 以前の読み込みと同じく、キーが無ければ停止状態にする
			b.extraJson(
				[](S&, json&) {},
				[](S& s, const json& j) { if (!j.contains("playing")) s.playing = false; });
		}

		void setupButton(ComponentBuilder<ButtonComponent>&b)
		{
			using B = ButtonComponent;
			b.order(160).menuName("Button Component");
			b.field("interactable", &B::interactable, {}, "Interactable");
			b.field("focusable", &B::focusable, {}, "Focusable");
			b.field("defaultFocus", &B::defaultFocus, {}, "Default Focus");
			b.field("normalColor", &B::normalColor, A::Color(), "Normal Color");
			b.field("hoveredColor", &B::hoveredColor, A::Color(), "Hovered Color");
			b.field("pressedColor", &B::pressedColor, A::Color(), "Pressed Color");
		}
	}
	
	//                       型                       JSONキー(変更禁止)  表示名            カテゴリ
	FALU_REGISTER_COMPONENT(TransformComponent, "transform", "Transform", "Core", setupTransform);
	FALU_REGISTER_COMPONENT(RectTransformComponent, "rectTransform", "Rect Transform", "UI", setupRectTransform);
	FALU_REGISTER_COMPONENT(MeshComponent, "mesh", "Mesh", "Rendering", setupMesh);
	FALU_REGISTER_COMPONENT(CameraComponent, "camera", "Camera", "Rendering", setupCamera);
	FALU_REGISTER_COMPONENT(LightComponent, "light", "Light", "Rendering", setupLight);
	FALU_REGISTER_COMPONENT(SkySphereComponent, "skySphere", "Sky", "Rendering", setupSky);
	FALU_REGISTER_COMPONENT(AnimatorComponent, "animator", "Animator", "Rendering", setupAnimator);
	FALU_REGISTER_COMPONENT(RigidbodyComponent, "rigidbody", "Rigidbody", "Physics", setupRigidbody);
	FALU_REGISTER_COMPONENT(TerrainComponent, "terrain", "Terrain", "Terrain", setupTerrain);
	FALU_REGISTER_COMPONENT(ScriptComponent, "script", "Script", "Scripting", setupScript);
	FALU_REGISTER_COMPONENT(NativeScriptComponent, "nativeScript", "NativeScript", "Scripting", setupNativeScript);
	FALU_REGISTER_COMPONENT(AudioSourceComponent, "audioSource", "Audio", "Audio", setupAudio);
	FALU_REGISTER_COMPONENT(CanvasComponent, "canvas", "Canvas", "UI", setupCanvas);
	FALU_REGISTER_COMPONENT(ImageComponent, "image", "Image", "UI", setupImage);
	FALU_REGISTER_COMPONENT(SpriteAnimatorComponent, "spriteAnimator", "Sprite Animator", "UI", setupSpriteAnimator);
	FALU_REGISTER_COMPONENT(ButtonComponent, "button", "Button", "UI", setupButton);
	
}