#include "SceneSerializer.h"
#include "FaluEngine/Scene.h"
#include "FaluEngine/Entity.h"
#include "FaluEngine/Component.h"
#include "FaluEngine/UITypes.h"
#include "FaluEngine/LightTypes.h"
#include "FaluEngine/AudioTypes.h"
#include "FaluEngine/Application.h"
#include "physics/RigidbodyComponent.h"
#include "terrain/TerrainComponent.h"
#include "terrain/TerrainFactory.h"
#include "simulation/RippleComponent.h"
#include "simulation/ClothComponent.h"
#include "simulation/WindComponent.h"
#include "simulation/RiverFlowComponent.h"
#include "core/Logger.h"
#include "core/PathResolver.h"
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

	static glm::vec2 vec2FromJson(const json& j, const glm::vec2& def = {})
	{
		if (!j.is_object()) return def;
		return { j["x"],j["y"] };
	}
	static glm::vec3 vec3FromJson(const json& j, const glm::vec3& def = {})
	{
		if (!j.is_object()) return def;
		return { j["x"],j["y"],j["z"] };
	}

	static glm::vec4 vec4FromJson(const json& j, const glm::vec4& def = {})
	{
		if (!j.is_object()) return def;
		return { j["x"],j["y"],j["z"],j["w"]};
	}
	static glm::quat quatFromJson(const json& j, const glm::quat& def = {})
	{
		if (!j.is_object()) return def;
		return { 
			j["w"].get<float>(),j["x"].get<float>(),
			j["y"].get<float>(),j["z"].get<float>() };
	}
	
	bool SceneSerializer::serialize(const std::string& path) const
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
			json entityJson;
			auto& tag = m_scene.registry().get<TagComponent>(entity);
			entityJson["name"] = tag.name;
			entityJson["category"] = tag.category;
			entityJson["id"] = entityToId[entity];

			if (m_scene.registry().all_of<IDComponent>(entity))
				entityJson["uuid"] = m_scene.registry().get<IDComponent>(entity).uuid;

			if (m_scene.registry().all_of<TransformComponent>(entity))
			{
				auto& t = m_scene.registry().get<TransformComponent>(entity);
				entityJson["transform"] = {
					{"position",vec3ToJson(t.position)},
					{"rotation",quatToJson(t.rotation)},
					{"rotationEuler",vec3ToJson(t.rotationEulerHint)},
					{"scale",vec3ToJson(t.scale)}
				};
			}

			if (m_scene.registry().all_of<MeshComponent>(entity))
			{
				auto& m = m_scene.registry().get<MeshComponent>(entity);
				entityJson["mesh"] = {
					{"meshPath",m.meshPath},
					{"materialPath",m.materialPath},
					{"visible",m.visible}
				};
			}

			if (m_scene.registry().all_of<CameraComponent>(entity))
			{
				auto& cam = m_scene.registry().get<CameraComponent>(entity);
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

			if (m_scene.registry().all_of<RigidbodyComponent>(entity))
			{
				auto& rb = m_scene.registry().get<RigidbodyComponent>(entity);
				entityJson["rigidbody"] = {
					{"bodyType",static_cast<int>(rb.bodyType)},
					{"shape",static_cast<int>(rb.shape)},
					{"halfExtents",vec3ToJson(rb.halfExtents)},
					{"radius",rb.radius},
					{"height",rb.height},
					{"mass",rb.mass},
					{"restitution",rb.restitution},
					{"friction",rb.friction},
					{"useGravity",rb.useGravity}
				};
			}


			//======= Script ==========
			//== Lua =====
			if (m_scene.registry().all_of<ScriptComponent>(entity))
			{
				auto& sc = m_scene.registry().get<ScriptComponent>(entity);
				entityJson["script"] = {
					{"scriptPath",sc.scriptPath}
				};
			}

			//== Native(C++) =====
			if (m_scene.registry().all_of<NativeScriptComponent>(entity))
			{
				auto& nsc = m_scene.registry().get<NativeScriptComponent>(entity);
				entityJson["nativeScript"] = { {"scriptName",nsc.scriptName} };
			}
			// AnimatorComponent
			if (m_scene.registry().all_of<AnimatorComponent>(entity))
			{
				auto& anim = m_scene.registry().get<AnimatorComponent>(entity);
				entityJson["animator"] = {
					{"currentClipName",anim.currentClipName},
					{"playbackSpeed",anim.playbackSpeed},
					{"playing",anim.playing},
					{"loop",anim.loop},
				};
			}

			//===== UI =======
			// Canvas
			if (m_scene.registry().all_of<CanvasComponent>(entity))
			{
				auto& canvas = m_scene.registry().get<CanvasComponent>(entity);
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
			if (m_scene.registry().all_of<RectTransformComponent>(entity))
			{
				auto& rt = m_scene.registry().get<RectTransformComponent>(entity);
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
			if (m_scene.registry().all_of<ImageComponent>(entity))
			{
				auto& img = m_scene.registry().get<ImageComponent>(entity);
				entityJson["image"] = {
					{"texturePath",img.texturePath},
					{"color",vec4ToJson(img.color)},
					{"uvRect",vec4ToJson(img.uvRect)},
					{"pointFilter",img.pointFilter},
					{"visible",img.visible}
				};
			}

			// SpriteAnimator
			if (m_scene.registry().all_of<SpriteAnimatorComponent>(entity))
			{
				auto& sa = m_scene.registry().get<SpriteAnimatorComponent>(entity);
				entityJson["spriteAnimator"] = {
					{"clipPath",sa.clipPath},
					{"time",sa.time},
					{"speed",sa.speed},
					{"playing",sa.playing},
					{"pixelPerfect",sa.pixelPerfect}
				};
			}

			// Button
			if (m_scene.registry().all_of<ButtonComponent>(entity))
			{
				auto& btn = m_scene.registry().get<ButtonComponent>(entity);
				entityJson["button"] = {
					{"interactable",btn.interactable},
					{"normalColor",vec4ToJson(btn.normalColor)},
					{"hoveredColor",vec4ToJson(btn.hoveredColor)},
					{"pressedColor",vec4ToJson(btn.pressedColor)}
				};
			}

			// LightComponent
			if (m_scene.registry().all_of<LightComponent>(entity))
			{
				auto& lc = m_scene.registry().get<LightComponent>(entity);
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
				};
			}

			// SkySphere
			if (m_scene.registry().all_of<SkySphereComponent>(entity))
			{
				auto& sky = m_scene.registry().get<SkySphereComponent>(entity);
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
			if (m_scene.registry().all_of<TerrainComponent>(entity))
			{
				auto& terrain = m_scene.registry().get<TerrainComponent>(entity);
				entityJson["terrain"] =
				{
					{"resolutionX",terrain.resolutionX},
					{"resolutionZ",terrain.resolutionZ},
					{"sizeX",terrain.sizeX},
					{"sizeZ",terrain.sizeZ},
					{"heightScale",terrain.heightScale},
					{"noiseFrequency",terrain.noiseFrequency},
					{"lacunarity",terrain.lacunarity},
					{"persistence",terrain.persistence},
					{"seed",terrain.seed},
					{"heights",terrain.heights}
				};
			}

			// Ripple(水面)：パラメータのみ保存
			if (m_scene.registry().all_of<RippleComponent>(entity))
			{
				auto& r = m_scene.registry().get<RippleComponent>(entity);
				json waves = json::array();
				for (int i = 0; i < 4; ++i)
				{
					waves.push_back({
						{"amplitude",r.waves[i].amplitude},
						{"wavelength",r.waves[i].wavelength},
						{"directionDeg",r.waves[i].directionDeg},
						{"steepness",r.waves[i].steepness},
						});
				}
				entityJson["ripple"] =
				{
					{"simulate",r.simulate},
					{"resolution",r.resolution},
					{"sizeX",r.sizeX},{"sizeZ",r.sizeZ},
					{"centered",r.centered},
					{"uvTiling",r.uvTiling},
					{"waveSpeed",r.waveSpeed},
					{"damping",r.damping},
					{"maxHeight",r.maxHeight},
					{"absorbWidth",r.absorbWidth},
					{"waveTimeScale",r.waveTimeScale},
					{"dropPerSecond",r.dropPerSecond},
					{"dropStrength",r.dropStrength},
					{"dropRadius",r.dropRadius},
					{"seed",r.seed},
					{"waves",waves},
				};
			}

			// 布/風のパラメータ
			if (m_scene.registry().all_of<ClothComponent>(entity))
			{
				auto& c = m_scene.registry().get<ClothComponent>(entity);
				json spheres = json::array();
				for (int i = 0; i < 4; ++i)
				{
					spheres.push_back({
						{"center",{c.spheres[i].center.x,c.spheres[i].center.y,c.spheres[i].center.z}},
						{"radius",c.spheres[i].radius}
						});
				}
				entityJson["cloth"] =
				{
					{"simulate",c.simulate},{"resX",c.resX},{"resY",c.resY},
					{"width",c.width},{"height",c.height},{"pinMode",c.pinMode},
					{"doubleSided",c.doubleSided},{"uvTiling",c.uvTiling},
					{"substeps",c.substeps},{"iterations",c.iterations},
					{"stiffness",c.stiffness},{"bendStiffness",c.bendStiffness},
					{"damping",c.damping},{"gravity",c.gravity},
					{"airDrag",c.airDrag},{"areaDensity",c.areaDensity},
					{"thickness",c.thickness},{"windInfluence",c.windInfluence},
					{"groundEnabled",c.groundEnabed},{"groundY",c.groundY},
					{"friction",c.friction},{"spheres",spheres}
				};
			}
			if (m_scene.registry().all_of<WindComponent>(entity))
			{
				auto& w = m_scene.registry().get<WindComponent>(entity);
				entityJson["wind"] =
				{
					{"enabled",w.enabled},
					{"directionDeg",w.params.directionDeg},{"pitchDeg",w.params.pitchDeg},
					{"speed",w.params.speed},{"gustStrength",w.params.gustStrength},
					{"gustFrequency",w.params.gustFrequency},{"turbulence",w.params.turbulence},
					{"turbulenceScale",w.params.turbulenceScale}
				};
			}

			// River
			if (m_scene.registry().all_of<RiverFlowComponent>(entity))
			{
				auto& r = m_scene.registry().get<RiverFlowComponent>(entity);
				json pts = json::array();
				for (const auto& p : r.points) pts.push_back({ p.x,p.y,p.z });
				entityJson["river"] =
				{
					{"simulate",r.simulate},{"points",pts},
					{"width",r.params.width},
					{"lengthSegments",r.params.lengthSegments},{"widthSegments",r.params.widthSegments},
					{"flowSpeed",r.params.flowSpeed},
					{"waveAmplitude",r.params.waveAmplitude},{"waveLength",r.params.waveLength},
					{"crossAmplitude",r.params.crossAmplitude},{"crossLength",r.params.crossLength},
					{"uvLength",r.params.uvLength},{"uvWidthTiles",r.params.uvWidthTiles},
					{"uvScroll",r.params.uvScroll}
				};
			}

			// RelationshipComponent
			if (m_scene.registry().all_of<RelationshipComponent>(entity))
			{
				auto& rel = m_scene.registry().get<RelationshipComponent>(entity);
				if (rel.parent != entt::null && entityToId.count(rel.parent))
				{
					entityJson["parent"] = entityToId[rel.parent];
				}
			}

			root["entities"].push_back(entityJson);
		}

		auto fullPath = PathResolver::resolve(path);
		std::filesystem::create_directories(
			fullPath.parent_path());

		std::ofstream file(fullPath);
		if (!file.is_open()) {
			LOG_ERROR("SceneSerializer: failed to open '{}' for writting",path);
			return false;
		}

		file << root.dump(4);
		LOG_INFO("SceneSerializer: saved '{}' ({} entities)", path, orderedEntities.size());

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
		for (const auto& entityJson : root["entities"]) {
			std::string name = entityJson.value("name", "Entity");
			Entity entity = m_scene.createEntity(name);
			uint32_t savedId = entityJson.value("id", 0u);
			idMap[savedId] = static_cast<entt::entity>(entity);
			
			auto& tagComp = entity.getComponent<TagComponent>();
			tagComp.category = entityJson.value("category", "Untagged");

			if (entityJson.contains("uuid"))
				entity.getComponent<IDComponent>().uuid = entityJson["uuid"].get<uint64_t>();

			// TransformComponent
			if (entityJson.contains("transform")) {
				auto& t = entity.getComponent<TransformComponent>();
				auto& tj = entityJson["transform"];
				t.position = vec3FromJson(tj["position"]);
				t.rotation = quatFromJson(tj["rotation"],t.rotation);
				if (tj.contains("rotationEuler")) t.rotationEulerHint = vec3FromJson(tj["rotationEuler"]);
				t.syncEulerHint();
				t.scale = vec3FromJson(tj["scale"]);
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
					cam.camera.setPosition(vec3FromJson(cj["position"]));
					cam.camera.setYaw(cj.value("yaw", 90.0f));
					cam.camera.setPitch(cj.value("pitch", 0.0f));
				}
			}

			// RigidbodyComponent
			if (entityJson.contains("rigidbody")) {
				auto& rj = entityJson["rigidbody"];
				auto& rb = entity.addComponent<RigidbodyComponent>();
				rb.bodyType = static_cast<BodyType>(rj.value("bodyType",1));
				rb.shape = static_cast<ColliderShape>(rj.value("shape", 0));
				rb.halfExtents = vec3FromJson(rj["halfExtents"]);
				rb.radius = rj.value("radius", 0.5f);
				rb.height = rj.value("height", 1.0f);
				rb.mass= rj.value("mass", 1.0f);
				rb.restitution = rj.value("restitution", 0.3f);
				rb.friction= rj.value("friction", 1.0f);
				rb.useGravity= rj.value("useGravity", true);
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

			//====== UI =======
			// Canvas
			if (entityJson.contains("canvas"))
			{
				auto& cj = entityJson["canvas"];
				auto& canvas = entity.addComponent<CanvasComponent>();
				canvas.renderMode = static_cast<CanvasRenderMode>(cj.value("renderMode",0));
				canvas.referenceResolution = vec2FromJson(cj["referenceResolution"], { 1920.0f,1080.0f });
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
				rt.anchorMin = vec2FromJson(rj["anchorMin"], { 0.5f,0.5f });
				rt.anchorMax = vec2FromJson(rj["anchorMax"], { 0.5f,0.5f });
				rt.anchoredPos = vec2FromJson(rj["anchoredPos"], { 0.0f,0.0f });
				rt.sizeDelta = vec2FromJson(rj["sizeDelta"], { 100.0f,100.0f });
				rt.pivot = vec2FromJson(rj["pivot"], { 0.5f,0.5f });
				rt.rotation = rj.value("rotation", 0.0f);
				rt.scale = vec2FromJson(rj["scale"], { 1.0f,1.0f });
			}

			// Image
			if (entityJson.contains("image"))
			{
				auto& ij = entityJson["image"];
				auto& img = entity.addComponent<ImageComponent>();
				img.texturePath = ij.value("texturePath", "");
				img.color = vec4FromJson(ij["color"],{1.0f,1.0f,1.0f,1.0f});
				img.uvRect = vec4FromJson(ij["uvRect"],{0.0f,0.0f,1.0f,1.0f});
				img.pointFilter = ij.value("pointFilter", false);
				img.visible = ij.value("visible", true);
			}

			// SpriteAnimator
			if (entityJson.contains("spriteAnimator"))
			{
				auto& saj = entityJson["spriteAnimator"];
				auto& sa = entity.addComponent<SpriteAnimatorComponent>();
				sa.clipPath = saj.value("clipPath", "");
				sa.time = saj.value("time",0.0f);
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
				btn.normalColor = vec4FromJson(bj["normalColor"]);
				btn.hoveredColor = vec4FromJson(bj["hoveredColor"]);
				btn.pressedColor = vec4FromJson(bj["pressedColor"]);
			}
			
			// LightComponent
			if (entityJson.contains("light")) {
				auto& lj = entityJson["light"];
				auto& lc = entity.addComponent<LightComponent>();
				lc.type = static_cast<LightType>(lj.value("type", 0));
				lc.color = vec3FromJson(lj["color"]);
				lc.intensity = lj.value("intensity", 1.0f);
				lc.range = lj.value("range", 10.0f);
				lc.spotInner = lj.value("spotInner", 20.0f);
				lc.spotOuter = lj.value("spotOuter", 30.0f);
				lc.enable = lj.value("enable", true);
				lc.castShadow = lj.value("castShadow", true);
				lc.softShadow = lj.value("softShadow", true);
				lc.shadowBias = lj.value("shadowBias", 0.005f);
				lc.pcfRadius = lj.value("pcfRadius", 1.5f);
			}

			// SkySphereComponent
			if (entityJson.contains("skySphere")) {
				auto& sj = entityJson["skySphere"];
				auto& sky = entity.addComponent<SkySphereComponent>();
				sky.texturePath = sj.value("texturePath", "");
				sky.topColor = vec4FromJson(sj["topColor"]);
				sky.horizonColor = vec4FromJson(sj["horizonColor"]);
				sky.bottomColor = vec4FromJson(sj["bottomColor"]);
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
			if (entityJson.contains("ripple"))
			{
				auto& rj = entityJson["ripple"];
				auto& r = entity.addComponent<RippleComponent>();
				r.simulate = rj.value("simulate", true);
				r.resolution = rj.value("resolution", 128u);
				r.sizeX = rj.value("sizeX", 40.0f);
				r.sizeZ = rj.value("sizeZ", 40.0f);
				r.centered = rj.value("centered", true);
				r.uvTiling = rj.value("uvTiling", 8.0f);
				r.waveSpeed = rj.value("waveSpeed", 4.0f);
				r.damping = rj.value("damping", 0.6f);
				r.maxHeight = rj.value("maxHeight", 1.5f);
				r.absorbWidth = rj.value("absorbWidth", 8);
				r.waveTimeScale = rj.value("waveTimeScale", 1.0f);
				r.dropPerSecond = rj.value("dropPerSecond", 0.0f);
				r.dropStrength = rj.value("dropStrength", 0.4f);
				r.dropRadius = rj.value("dropRadius", 1.0f);
				r.seed = rj.value("seed", 1u);
				if (rj.contains("waves") && rj["waves"].is_array())
				{
					for (size_t i = 0; i < 4 && i < rj["waves"].size(); ++i)
					{
						auto& wj = rj["waves"][i];
						r.waves[i].amplitude = wj.value("amplitude", 0.0f);
						r.waves[i].wavelength = wj.value("wavelength", 10.0f);
						r.waves[i].directionDeg = wj.value("directionDeg", 0.0f);
						r.waves[i].steepness = wj.value("steepness", 0.5f);
					}
				}
			}

			// ClothComponent
			if (entityJson.contains("cloth"))
			{
				auto& cj = entityJson["cloth"];
				auto& c = entity.addComponent<ClothComponent>();
				c.simulate = cj.value("simulate", true);
				c.resX = cj.value("resX", 24u); c.resY = cj.value("resY", 24u);
				c.width = cj.value("width", 2.0f); c.height = cj.value("height", 2.0f);
				c.pinMode = cj.value("pinMode", 0);
				c.doubleSided = cj.value("doubleSided", true);
				c.uvTiling = cj.value("uvTiling", 1.0f);
				c.substeps = cj.value("substeps", cj.value("subSteps",4)); c.iterations = cj.value("iterations", 6);
				c.stiffness = cj.value("stiffness", 1.0f);
				c.bendStiffness = cj.value("bendStiffness", 0.3f);
				c.damping = cj.value("damping", 0.2f);
				c.gravity = cj.value("gravity", 9.8f);
				c.airDrag = cj.value("airDrag", 0.25f);
				c.areaDensity = cj.value("areaDensity", 0.5f);
				c.thickness = cj.value("thickness", 0.02f);
				c.windInfluence = cj.value("windInfluence", 1.0f);
				c.groundEnabed = cj.value("groundEnabled", cj.value("groundEnabed",false));
				c.groundY = cj.value("groundY",0.0f);
				c.friction = cj.value("friction", 0.5f);
				if (cj.contains("spheres") && cj["spheres"].is_array())
				{
					for (size_t i = 0; i < 4 && i < cj["spheres"].size(); ++i)
					{
						auto& sj = cj["spheres"][i];
						if (sj.contains("center") && sj["center"].is_array() &&
							sj["center"].size() == 3)
							c.spheres[i].center = { sj["center"][0].get<float>(),sj["center"][1].get<float>(),sj["center"][2].get<float>() };
						c.spheres[i].radius = sj.value("radius", 0.0f);
					}
				}
			}

			// WindComponent
			if (entityJson.contains("wind"))
			{
				auto& wj = entityJson["wind"];
				auto& w = entity.addComponent<WindComponent>();
				w.enabled = wj.value("enabled", true);
				w.params.directionDeg = wj.value("directionDeg", 0.0f);
				w.params.pitchDeg = wj.value("pitchDeg", 0.0f);
				w.params.speed = wj.value("speed", 4.0f);
				w.params.gustStrength = wj.value("gustStrength", 0.4f);
				w.params.gustFrequency = wj.value("gustFrequency", 0.3f);
				w.params.turbulence = wj.value("turbulence", 0.25f);
				w.params.turbulenceScale = wj.value("turbulenceScale", 0.35f);
			}

			// RiverComponent
			if (entityJson.contains("river"))
			{
				auto& rj = entityJson["river"];
				auto& r = entity.addComponent<RiverFlowComponent>();
				r.simulate = rj.value("simulate", true);
				if (rj.contains("points") && rj["points"].is_array())
				{
					r.points.clear();
					for (auto& pj : rj["points"])
						if (pj.is_array() && pj.size() == 3)
							r.points.push_back({ pj[0].get<float>(),pj[1].get<float>(),pj[2].get<float>() });
				}
				r.params.width = rj.value("width", 4.0f);
				r.params.lengthSegments = rj.value("lengthSegments", 64u);
				r.params.widthSegments = rj.value("widthSegments", 8u);
				r.params.flowSpeed = rj.value("flowSpeed", 2.0f);
				r.params.waveAmplitude = rj.value("waveAmplitude", 0.05f);
				r.params.waveLength = rj.value("waveLength", 2.0f);
				r.params.crossAmplitude = rj.value("crossAmplitude", 0.02f);
				r.params.crossLength = rj.value("crossLength", 1.2f);
				r.params.uvLength = rj.value("uvLength", 4.0f);
				r.params.uvWidthTiles = rj.value("uvWidthTiles", 1.0f);
				r.params.uvScroll = rj.value("uvScroll", true);
			}
		}

		// 親子関係の復元
		for (const auto& entityJson : root["entities"])
		{
			if (!entityJson.contains("parent")) continue;

			uint32_t savedId = entityJson.value("id", 0u);
			uint32_t savedParentId = entityJson.value("parent", 0u);

			auto itChild = idMap.find(savedId);
			auto itParent = idMap.find(savedParentId);
			if (itChild == idMap.end() || itParent == idMap.end()) continue;

			Entity child(itChild->second, &m_scene);
			Entity parent(itParent->second, &m_scene);
			child.setParent(parent);
		}
		if (auto* renderer = static_cast<DX11Renderer*>(getActiveRenderer()))
		{
			rebuildAllPendingTerrains(m_scene, renderer->getDevice());
		}

		LOG_INFO("SceneSerializer: loaded '{}' ({} entities)", 
			path, root["entities"].size());
		return true;
	}
}
