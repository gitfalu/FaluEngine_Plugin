#include "SceneSerializer.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/UITypes.h"
#include "FaluEngine/LightTypes.h"
#include "FaluEngine/AudioTypes.h"
#include "FaluEngine/Application.h"
#include "FaluEngine/ComponentRegistry.h"
#include "FaluEngine/PropJson.h"
#include "physics/RigidbodyComponent.h"
#include "terrain/TerrainComponent.h"
#include "terrain/TerrainFactory.h"
#include "simulation/RippleComponent.h"
#include "simulation/ClothComponent.h"
#include "simulation/WindComponent.h"
#include "simulation/RiverFlowComponent.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
#include <algorithm>
#include "renderer/dx11/DX11Renderer.h"

#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>

using json = nlohmann::json;

namespace FaluEngine
{
	//==== glm convert helper =====
	static json vec2ToJson(const glm::vec2& v)
	{
		return { {"x",v.x},{"y",v.y} };
	}
	static json vec3ToJson(const glm::vec3& v)
	{
		return { {"x",v.x},{"y",v.y} ,{"z",v.z} };
	}
	static json vec4ToJson(const glm::vec4& v)
	{
		return { {"x",v.x},{"y",v.y} ,{"z",v.z},{"w",v.w} };
	}
	static json quatToJson(const glm::quat& q)
	{
		return { {"x",q.x},{"y",q.y} ,{"z",q.z},{"w",q.w} };
	}

	static const json& child(const json& j, const char* key)
	{
		static const json kNull;
		if (!j.is_object()) return kNull;
		auto it = j.find(key);
		return it == j.end() ? kNull : *it;
	}

	static glm::vec2 vec2FromJson(const json& j, const glm::vec2& def = {})
	{
		if (!j.is_object()) return def;
		return { j.value("x",def.x),j.value("y",def.y) };
	}
	static glm::vec3 vec3FromJson(const json& j, const glm::vec3& def = {})
	{
		if (!j.is_object()) return def;
		return { j.value("x",def.x),j.value("y",def.y),j.value("z",def.z) };
	}

	static glm::vec4 vec4FromJson(const json& j, const glm::vec4& def = {})
	{
		if (!j.is_object()) return def;
		return { j.value("x",def.x),j.value("y",def.y),j.value("z",def.z) ,j.value("w",def.w) };
	}
	static glm::quat quatFromJson(const json& j, const glm::quat& def = {})
	{
		if (!j.is_object()) return def;
		return {
			j.value("w",def.w),j.value("x",def.x),
			j.value("y",def.y),j.value("z",def.z) };
	}
	
	bool SceneSerializer::serialize(const std::string& path) const
	{
		// ファイルを開く前に文字列化する
		json root;
		std::string text;
		try
		{
			root = buildJson();
			text = root.dump(4);
		}
		catch (const json::exception& e)
		{
			LOG_ERROR("SceneSerializer: failed to serialize '{}': {}", path, e.what());
			return false;
		}

		const auto fullPath = PathResolver::resolve(path);
		std::error_code ec;
		std::filesystem::create_directories(fullPath.parent_path(), ec);

		auto tempPath = fullPath;
		tempPath += ".tmp";
		std::ofstream file(tempPath);
		if (!file.is_open())
		{
			LOG_ERROR("SceneSerializer: failed to open '{}' for writing", path);
			return false;
		}

		file << text;
		file.close();

		if (!file.fail())
			std::filesystem::rename(tempPath, fullPath, ec);
		if (file.fail() || ec)
		{
			LOG_ERROR("SceneSerializer: failed to write '{}'", path);
			std::filesystem::remove(tempPath, ec);
			return false;
		}
		
		LOG_INFO("SceneSerializer: saved '{}' ({} entities)", path, root["entities"].size());

		return true;
	}	
		
	bool SceneSerializer::deserialize(const std::string& path)
	{
		auto fullPath = PathResolver::resolve(path);
		if (!std::filesystem::exists(fullPath))
		{
			LOG_ERROR("SceneSerializer: file not found '{}'", path);
			return false;
		}

		std::ifstream file(fullPath);
		if (!file.is_open()) {
			LOG_ERROR("SceneSerializer: failed to open '{}'", path);
			return false;
		}

		json root;
		try {
			file >> root;
		}
		catch (const json::exception& e) {
			LOG_ERROR("SceneSerializer: JSON perse error: {}", e.what());
			return false;
		}

		return applyJson(root, path);
	}

	std::string SceneSerializer::serializeToString() const
	{
		return buildJson().dump();
	}

	bool SceneSerializer::deserializeFromString(const std::string& jsonText)
	{
		json root = json::parse(jsonText, nullptr, false);
		if(root.is_discarded())
		{
			LOG_ERROR("SceneSerializer: JSON parse error (in-memory snapshot)");
			return false;
		}

		return applyJson(root, "<memory>");
	}

	nlohmann::json SceneSerializer::entityToJson(Scene& scene, entt::entity entity, std::unordered_map<entt::entity, uint32_t>& entityToId)
	{
		json entityJson;
		auto& tag = scene.registry().get<TagComponent>(entity);
		entityJson["name"] = tag.name;
		entityJson["category"] = tag.category;
		entityJson["layer"] = tag.layer;
		entityJson["id"] = entityToId[entity];

		if (scene.registry().all_of<IDComponent>(entity))
			entityJson["uuid"] = scene.registry().get<IDComponent>(entity).uuid;

		if (scene.registry().all_of<TransformComponent>(entity))
		{
			auto& t = scene.registry().get<TransformComponent>(entity);
			entityJson["transform"] = {
				{"position",vec3ToJson(t.position)},
				{"rotation",quatToJson(t.rotation)},
				{"rotationEuler",vec3ToJson(t.rotationEulerHint)},
				{"scale",vec3ToJson(t.scale)}
			};
		}

		if (scene.registry().all_of<MeshComponent>(entity))
		{
			auto& m = scene.registry().get<MeshComponent>(entity);
			entityJson["mesh"] = {
				{"meshPath",m.meshPath},
				{"materialPath",m.materialPath},
				{"visible",m.visible}
			};
		}

		if (scene.registry().all_of<CameraComponent>(entity))
		{
			auto& cam = scene.registry().get<CameraComponent>(entity);
			entityJson["camera"] = {
				{"fovDeg",cam.camera.getFovDeg()},
				{"nearClip",cam.camera.getNearClip()},
				{"farClip",cam.camera.getFarClip()},
				{"isPrimary",cam.isPrimary},
				{"position",vec3ToJson(cam.camera.getPosition())},
				{"yaw",cam.camera.getYaw()},
				{"pitch",cam.camera.getPitch()}
			};
		}

		if (scene.registry().all_of<RigidbodyComponent>(entity))
		{
			auto& rb = scene.registry().get<RigidbodyComponent>(entity);
			entityJson["rigidbody"] = {
				{"bodyType",static_cast<int>(rb.bodyType)},
				{"shape",static_cast<int>(rb.shape)},
				{"halfExtents",vec3ToJson(rb.halfExtents)},
				{"radius",rb.radius},
				{"height",rb.height},
				{"mass",rb.mass},
				{"restitution",rb.restitution},
				{"friction",rb.friction},
				{"useGravity",rb.useGravity},
				{"center",vec3ToJson(rb.center)},
				{"isTrigger",rb.isTrigger},
				{"scaleWithTransform",rb.scaleWithTransform},
			};
		}


		//======= Script ==========
		//== Lua =====
		if (scene.registry().all_of<ScriptComponent>(entity))
		{
			auto& sc = scene.registry().get<ScriptComponent>(entity);
			entityJson["script"] = {
				{"scriptPath",sc.scriptPath}
			};
		}

		//== Native(C++) =====
		if (scene.registry().all_of<NativeScriptComponent>(entity))
		{
			auto& nsc = scene.registry().get<NativeScriptComponent>(entity);
			entityJson["nativeScript"] = { {"scriptName",nsc.scriptName} };

			if (!nsc.scriptFields.empty())
			{
				auto fj = json::parse(nsc.scriptFields, nullptr, false);
				if (!fj.is_discarded()) entityJson["nativeScript"]["fields"] = std::move(fj);
			}
		}
		// AnimatorComponent
		if (scene.registry().all_of<AnimatorComponent>(entity))
		{
			auto& anim = scene.registry().get<AnimatorComponent>(entity);
			entityJson["animator"] = {
				{"currentClipName",anim.currentClipName},
				{"playbackSpeed",anim.playbackSpeed},
				{"playing",anim.playing},
				{"loop",anim.loop},
			};
		}

		if (scene.registry().all_of<AudioSourceComponent>(entity))
		{
			auto& src = scene.registry().get<AudioSourceComponent>(entity);
			entityJson["audioSource"] = {
				{"clipPath",src.clipPath},
				{"volume",src.volume},
				{"loop",src.loop},
				{"playOnAwake",src.playOnAwake}
			};
		}

		//===== UI =======
		// Canvas
		if (scene.registry().all_of<CanvasComponent>(entity))
		{
			auto& canvas = scene.registry().get<CanvasComponent>(entity);
			entityJson["canvas"] = {
				{"renderMode",static_cast<int>(canvas.renderMode)},
				{"referenceResolution",vec2ToJson(canvas.referenceResolution)},
				{"sortOrder",canvas.sortOrder},
				{"scaleMode",static_cast<int>(canvas.scaleMode)},
				{"matchWidthOrHeight",canvas.matchWidthOrHeight},
				{"enabled",canvas.enabled}
			};
		}

		// RectTransform
		if (scene.registry().all_of<RectTransformComponent>(entity))
		{
			auto& rt = scene.registry().get<RectTransformComponent>(entity);
			entityJson["rectTransform"] = {
				{"anchorMin",vec2ToJson(rt.anchorMin)},
				{"anchorMax",vec2ToJson(rt.anchorMax)},
				{"anchoredPos",vec2ToJson(rt.anchoredPos)},
				{"sizeDelta",vec2ToJson(rt.sizeDelta)},
				{"pivot",vec2ToJson(rt.pivot)},
				{"rotation",rt.rotation},
				{"scale",vec2ToJson(rt.scale)}
			};
		}

		// Image
		if (scene.registry().all_of<ImageComponent>(entity))
		{
			auto& img = scene.registry().get<ImageComponent>(entity);
			entityJson["image"] = {
				{"texturePath",img.texturePath},
				{"color",vec4ToJson(img.color)},
				{"uvRect",vec4ToJson(img.uvRect)},
				{"pointFilter",img.pointFilter},
				{"visible",img.visible}
			};
		}

		// SpriteAnimator
		if (scene.registry().all_of<SpriteAnimatorComponent>(entity))
		{
			auto& sa = scene.registry().get<SpriteAnimatorComponent>(entity);
			entityJson["spriteAnimator"] = {
				{"clipPath",sa.clipPath},
				{"time",sa.time},
				{"speed",sa.speed},
				{"playing",sa.playing},
				{"pixelPerfect",sa.pixelPerfect}
			};
		}

		// Button
		if (scene.registry().all_of<ButtonComponent>(entity))
		{
			auto& btn = scene.registry().get<ButtonComponent>(entity);
			entityJson["button"] = {
				{"interactable",btn.interactable},
				{"focusable",btn.focusable},
				{"defaultFocus",btn.defaultFocus},
				{"normalColor",vec4ToJson(btn.normalColor)},
				{"hoveredColor",vec4ToJson(btn.hoveredColor)},
				{"pressedColor",vec4ToJson(btn.pressedColor)}
			};
		}

		// LightComponent
		if (scene.registry().all_of<LightComponent>(entity))
		{
			auto& lc = scene.registry().get<LightComponent>(entity);
			entityJson["light"] = {
				{"type",static_cast<int>(lc.type)},
				{"color",vec3ToJson(lc.color)},
				{"intensity",lc.intensity},
				{"range",lc.range},
				{"spotInner",lc.spotInner},
				{"spotOuter",lc.spotOuter},
				{"enable",lc.enable},
				{"castShadow",lc.castShadow},
				{"softShadow",lc.softShadow},
				{"shadowBias",lc.shadowBias},
				{"pcfRadius",lc.pcfRadius},
				{"shadowNormalBias",lc.shadowNormalBias},
				{"shadowDistance",lc.shadowDistance},
				{"shadowCascades",lc.shadowCascades},
			};
		}

		// SkySphere
		if (scene.registry().all_of<SkySphereComponent>(entity))
		{
			auto& sky = scene.registry().get<SkySphereComponent>(entity);
			entityJson["skySphere"] =
			{
				{"texturePath" , sky.texturePath},
				{"topColor" , vec4ToJson(sky.topColor)},
				{"horizonColor" , vec4ToJson(sky.horizonColor)},
				{"bottomColor" , vec4ToJson(sky.bottomColor)},
				{"exposure" , sky.exposure},
				{"enabled" , sky.enabled},
			};
		}

		// Terrain
		if (scene.registry().all_of<TerrainComponent>(entity))
		{
			auto& terrain = scene.registry().get<TerrainComponent>(entity);
			entityJson["terrain"] =
			{
				{"resolutionX",terrain.resolutionX},
				{"resolutionZ",terrain.resolutionZ},
				{"sizeX",terrain.sizeX},
				{"sizeZ",terrain.sizeZ},
				{"heightScale",terrain.heightScale},
				{"noiseFrequency",terrain.noiseFrequency},
				{"octaves",terrain.octaves},
				{"lacunarity",terrain.lacunarity},
				{"persistence",terrain.persistence},
				{"seed",terrain.seed},
				{"heights",terrain.heights}
			};
		}

		// Ripple(水面)：パラメータのみ保存
		ComponentRegistry::get().serializeEntity(scene.registry(), entity, entityJson);

		// RelationshipComponent
		if (scene.registry().all_of<RelationshipComponent>(entity))
		{
			auto& rel = scene.registry().get<RelationshipComponent>(entity);
			if (rel.parent != entt::null && entityToId.count(rel.parent))
			{
				entityJson["parent"] = entityToId[rel.parent];
			}
		}

		return entityJson;
	}
	Entity SceneSerializer::entityFromJson(Scene& scene, const nlohmann::json& entityJson, std::unordered_map<uint32_t, entt::entity>& idMap, bool regenerateUuid)
	{
		std::string name = entityJson.value("name", "Entity");
		Entity entity = scene.createEntity(name);
		uint32_t savedId = entityJson.value("id", 0u);
		idMap[savedId] = static_cast<entt::entity>(entity);

		auto& tagComp = entity.getComponent<TagComponent>();
		tagComp.category = entityJson.value("category", "Untagged");
		tagComp.layer = std::clamp(entityJson.value("layer", 0), 0, 31);

		if (!regenerateUuid && entityJson.contains("uuid"))
			entity.getComponent<IDComponent>().uuid = entityJson["uuid"].get<uint64_t>();

		// TransformComponent
		if (entityJson.contains("transform")) {
			auto& t = entity.getComponent<TransformComponent>();
			auto& tj = entityJson["transform"];
			t.position = vec3FromJson(child(tj,"position"));
			t.rotation = quatFromJson(child(tj,"rotation"), t.rotation);
			if (tj.contains("rotationEuler")) t.rotationEulerHint = vec3FromJson(child(tj,"rotationEuler"));
			t.syncEulerHint();
			t.scale = vec3FromJson(child(tj,"scale"));
		} 

		// MeshComponent
		if (entityJson.contains("mesh")) {
			auto& mj = entityJson["mesh"];
			auto& mesh = entity.addComponent<MeshComponent>();
			mesh.meshPath = mj.value("meshPath", "");
			mesh.materialPath = mj.value("materialPath", "");
			mesh.visible = mj.value("visible", true);
		}

		// CameraComponent
		if (entityJson.contains("camera")) {
			auto& cj = entityJson["camera"];
			auto& cam = entity.addComponent<CameraComponent>();
			cam.isPrimary = cj.value("isPrimary", false);
			cam.camera.setPerspective(
				cj.value("fovDeg", 60.0f),
				cam.camera.getAspectRatio(),
				cj.value("nearClip", 0.1f),
				cj.value("farClip", 1000.0f));
			if (cj.contains("position")) {
				cam.camera.setPosition(vec3FromJson(child(cj,"position")));
				cam.camera.setYaw(cj.value("yaw", 90.0f));
				cam.camera.setPitch(cj.value("pitch", 0.0f));
			}
		}

		// RigidbodyComponent
		if (entityJson.contains("rigidbody")) {
			auto& rj = entityJson["rigidbody"];
			auto& rb = entity.addComponent<RigidbodyComponent>();
			rb.bodyType = static_cast<BodyType>(rj.value("bodyType", 1));
			rb.shape = static_cast<ColliderShape>(rj.value("shape", 0));
			rb.halfExtents = vec3FromJson(child(rj,"halfExtents"));
			rb.radius = rj.value("radius", 0.5f);
			rb.height = rj.value("height", 1.0f);
			rb.mass = rj.value("mass", 1.0f);
			rb.restitution = rj.value("restitution", 0.3f);
			rb.friction = rj.value("friction", 1.0f);
			rb.useGravity = rj.value("useGravity", true);
			if (rj.contains("center")) rb.center = vec3FromJson(child(rj,"center"));
			rb.isTrigger = rj.value("isTrigger", false);
			rb.scaleWithTransform = rj.value("scaleWithTransform", false);
		}

		//======= Script =========
		//== Lua =====
		if (entityJson.contains("script")) {
			auto& sj = entityJson["script"];
			auto& sc = entity.addComponent<ScriptComponent>();
			sc.scriptPath = sj.value("scriptPath", "");
		}

		//== Native(C++) =====
		if (entityJson.contains("nativeScript"))
		{
			auto& nj = entityJson["nativeScript"];
			auto& nsc = entity.addComponent<NativeScriptComponent>();
			nsc.bindByName(nj.value("scriptName", ""));
			if (nj.contains("fields") && nj["fields"].is_object()) nsc.scriptFields = nj["fields"].dump();
		}

		// Animator
		if (entityJson.contains("animator")) {
			auto& aj = entityJson["animator"];
			auto& anim = entity.addComponent<AnimatorComponent>();
			anim.currentClipName = aj.value("currentClipName", "");
			anim.playbackSpeed = aj.value("playbackSpeed", 1.0f);
			anim.playing = aj.value("playing", true);
			anim.loop = aj.value("loop", true);
		}

		//==== Audio =====
		if (entityJson.contains("audioSource"))
		{
			auto& aj = entityJson["audioSource"];
			auto& src = entity.addComponent<AudioSourceComponent>();
			src.clipPath = aj.value("clipPath", "");
			src.volume = aj.value("volume", src.volume);
			src.loop = aj.value("loop", src.loop);
			src.playOnAwake = aj.value("playOnAwake", src.playOnAwake);
		}

		//====== UI =======
		// Canvas
		if (entityJson.contains("canvas"))
		{
			auto& cj = entityJson["canvas"];
			auto& canvas = entity.addComponent<CanvasComponent>();
			canvas.renderMode = static_cast<CanvasRenderMode>(cj.value("renderMode", 0));
			canvas.referenceResolution = vec2FromJson(child(cj,"referenceResolution"), { 1920.0f,1080.0f });
			canvas.sortOrder = cj.value("sortOrder", 0);
			canvas.scaleMode = static_cast<CanvasScaleMode>(cj.value("scaleMode", 0));
			canvas.matchWidthOrHeight = cj.value("matchWidthOrHeight", 0.5f);
			canvas.enabled = cj.value("enabled", true);
		}

		// RectTransform
		if (entityJson.contains("rectTransform"))
		{
			auto& rj = entityJson["rectTransform"];
			auto& rt = entity.addComponent<RectTransformComponent>();
			rt.anchorMin = vec2FromJson(child(rj,"anchorMin"), { 0.5f,0.5f });
			rt.anchorMax = vec2FromJson(child(rj,"anchorMax"), { 0.5f,0.5f });
			rt.anchoredPos = vec2FromJson(child(rj,"anchoredPos"), { 0.0f,0.0f });
			rt.sizeDelta = vec2FromJson(child(rj,"sizeDelta"), { 100.0f,100.0f });
			rt.pivot = vec2FromJson(child(rj,"pivot"), { 0.5f,0.5f });
			rt.rotation = rj.value("rotation", 0.0f);
			rt.scale = vec2FromJson(child(rj,"scale"), { 1.0f,1.0f });
		}

		// Image
		if (entityJson.contains("image"))
		{
			auto& ij = entityJson["image"];
			auto& img = entity.addComponent<ImageComponent>();
			img.texturePath = ij.value("texturePath", "");
			img.color = vec4FromJson(child(ij,"color"), { 1.0f,1.0f,1.0f,1.0f });
			img.uvRect = vec4FromJson(child(ij,"uvRect"), { 0.0f,0.0f,1.0f,1.0f });
			img.pointFilter = ij.value("pointFilter", false);
			img.visible = ij.value("visible", true);
		}

		// SpriteAnimator
		if (entityJson.contains("spriteAnimator"))
		{
			auto& saj = entityJson["spriteAnimator"];
			auto& sa = entity.addComponent<SpriteAnimatorComponent>();
			sa.clipPath = saj.value("clipPath", "");
			sa.time = saj.value("time", 0.0f);
			sa.speed = saj.value("speed", 1.0f);
			sa.playing = saj.value("playing", false);
			sa.pixelPerfect = saj.value("pixelPerfect", true);
		}

		// Button
		if (entityJson.contains("button"))
		{
			auto& bj = entityJson["button"];
			auto& btn = entity.addComponent<ButtonComponent>();
			btn.interactable = bj.value("interactable", true);
			btn.focusable = bj.value("focusable", true);
			btn.defaultFocus = bj.value("defaultFocus", false);
			btn.normalColor = vec4FromJson(child(bj,"normalColor"));
			btn.hoveredColor = vec4FromJson(child(bj,"hoveredColor"));
			btn.pressedColor = vec4FromJson(child(bj,"pressedColor"));
		}

		// LightComponent
		if (entityJson.contains("light")) {
			auto& lj = entityJson["light"];
			auto& lc = entity.addComponent<LightComponent>();
			lc.type = static_cast<LightType>(lj.value("type", 0));
			lc.color = vec3FromJson(child(lj,"color"));
			lc.intensity = lj.value("intensity", 1.0f);
			lc.range = lj.value("range", 10.0f);
			lc.spotInner = lj.value("spotInner", 20.0f);
			lc.spotOuter = lj.value("spotOuter", 30.0f);
			lc.enable = lj.value("enable", true);
			lc.castShadow = lj.value("castShadow", true);
			lc.softShadow = lj.value("softShadow", true);
			lc.shadowBias = lj.value("shadowBias", 0.005f);
			lc.pcfRadius = lj.value("pcfRadius", 1.5f);
			lc.shadowNormalBias = lj.value("shadowNormalBias", 1.0f);
			lc.shadowDistance = lj.value("shadowDistance", 40.0f);
			lc.shadowCascades = lj.value("shadowCascades", 4);
		}

		// SkySphereComponent
		if (entityJson.contains("skySphere")) {
			auto& sj = entityJson["skySphere"];
			auto& sky = entity.addComponent<SkySphereComponent>();
			sky.texturePath = sj.value("texturePath", "");
			sky.topColor = vec4FromJson(child(sj,"topColor"));
			sky.horizonColor = vec4FromJson(child(sj,"horizonColor"));
			sky.bottomColor = vec4FromJson(child(sj,"bottomColor"));
			sky.exposure = sj.value("exposure", 1.0f);
			sky.enabled = sj.value("enabled", true);
		}

		// TerrainComponent
		if (entityJson.contains("terrain"))
		{
			auto& tj = entityJson["terrain"];
			auto& terrain = entity.addComponent<TerrainComponent>();
			terrain.resolutionX = tj.value("resolutionX", 128u);
			terrain.resolutionZ = tj.value("resolutionZ", 128u);
			terrain.sizeX = tj.value("sizeX", 100.0f);
			terrain.sizeZ = tj.value("sizeZ", 100.0f);
			terrain.heightScale = tj.value("heightScale", 20.0f);
			terrain.noiseFrequency = tj.value("noiseFrequency", 0.02f);
			terrain.octaves = tj.value("octaves", 4);
			terrain.lacunarity = tj.value("lacunarity", 2.0f);
			terrain.persistence = tj.value("persistence", 0.5f);
			terrain.seed = tj.value("seed", 1337u);

			size_t expectedCount = static_cast<size_t>(terrain.vertexCountX()) * terrain.vertexCountZ();
			if (tj.contains("heights") && tj["heights"].is_array() && tj["heights"].size() == expectedCount)
			{
				terrain.heights = tj["heights"].get<std::vector<float>>();
				terrain.dirty = false;
			}
			else
			{
				LOG_WARN("SceneSerializer: terrain heights missing/size mismatch for '{}'. Will regenerate from noise.", name);
				terrain.dirty = true;
			}
		}

		// RippleComponent
		ComponentRegistry::get().deserializeEntity(scene, static_cast<entt::entity>(entity), entityJson);

		return entity;
	}
	void SceneSerializer::restoreHierarchy(Scene& scene, const nlohmann::json& entities, const std::unordered_map<uint32_t, entt::entity>& idMap)
	{
		for (const auto& entityJson : entities)
		{
			if (!entityJson.contains("parent")) continue;

			const uint32_t savedId = entityJson.value("id", 0u);
			const uint32_t savedParentId = entityJson.value("parent", 0u);

			auto itChild = idMap.find(savedId);
			auto itParent = idMap.find(savedParentId);
			if (itChild == idMap.end() || itParent == idMap.end()) continue;

			Entity child(itChild->second, &scene);
			Entity parent(itParent->second, &scene);
			child.setParent(parent);
		}
	}
	nlohmann::json SceneSerializer::buildJson() const
	{
		json root;
		root["scene"] = m_scene.getName();
		root["version"] = "1.0";
		root["entities"] = json::array();

		std::vector<entt::entity> orderedEntities;
		std::function<void(entt::entity)> visit = [&](entt::entity e) {
			orderedEntities.push_back(e);
			if (m_scene.registry().all_of<RelationshipComponent>(e))
			{
				auto& rel = m_scene.registry().get<RelationshipComponent>(e);
				for (auto& child : rel.children)
					visit(child);
			}
			};
		for (auto rootOrd : m_scene.getRootOrder())
		{
			visit(rootOrd);
		}

		std::unordered_map<entt::entity, uint32_t> entityToId;
		uint32_t idCounter = 0;
		for (auto entity : orderedEntities)
			entityToId[entity] = idCounter++;

		for (auto entity : orderedEntities)
		{
			root["entities"].push_back(entityToJson(m_scene, entity, entityToId));
		}

		return root;
	}
	bool SceneSerializer::applyJson(const nlohmann::json& root, const std::string& label)
	{
		const auto entitiesIt = root.find("entities");
		if (entitiesIt == root.end() || !entitiesIt->is_array())
		{
			LOG_ERROR("SceneSerializer: '{}' has no entity list", label);
			return false;
		}

		std::vector<entt::entity> toDestroy;
		{
			auto existing = m_scene.registry().view<TagComponent>();
			toDestroy.reserve(existing.size());
			for (auto entity : existing)
				toDestroy.push_back(entity);
		}

		for (auto entity : toDestroy)
		{
			if (!m_scene.registry().valid(entity)) continue;
			Entity e(entity, &m_scene);
			m_scene.destroyEntity(e);
		}

		m_scene.clearRootOrder();

		std::unordered_map<uint32_t, entt::entity> idMap;
		// restoration
		for (const auto& entityJson : root["entities"])
		{
			entityFromJson(m_scene, entityJson, idMap,/*regenerateUuid*/ false);
		}
		// 親子関係の復元
		restoreHierarchy(m_scene, root["entities"], idMap);
		if (auto* renderer = static_cast<DX11Renderer*>(getActiveRenderer()))
		{
			rebuildAllPendingTerrains(m_scene, renderer->getDevice());
		}

		LOG_INFO("SceneSerializer: loaded '{}' ({} entities)",
			label, root["entities"].size());
		return true;
	}
}
