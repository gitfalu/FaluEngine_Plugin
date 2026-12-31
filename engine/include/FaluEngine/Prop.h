/*****************************************************************//**
 * \file   Prop.h
 * \brief  Inspector編集と保存を行えるようにする変数を指定するための基盤
 * 仕組み: 起動時(またはスクリプト登録後の初回)に1回だけ試作インスタンスを生成し、
 * その間に各Propのコンストラクタが自分の位置(オフセット)を記録する。
 * Prop<T> は T と同じサイズで、実行時のオーバーヘッドはない。
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/EngineExport.h>
#include <glm/glm.hpp>
#include <cstddef>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <functional>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace FaluEngine
{
	/// @brief 型を判別するために使用する列挙
	enum class FieldType { Bool, Int, UInt, Float, Vec2, Vec3, Vec4, String, Struct,Asset,Entity };

	/// @brief アセット参照の種類
	enum class AssetKind { Any, Mesh, Texture, Material, Prefab, Scene, Audio, Script, Sprite, SpriteClip, AnimationClip };

	struct AssetRef
	{
		std::string path;
		AssetRef() = default;
		explicit AssetRef(std::string p) : path(std::move(p)) {}
		[[nodiscard]] bool empty() const noexcept { return path.empty(); }
	};

	struct EntityRef
	{
		uint64_t uuid = 0;
		[[nodiscard]] bool isSet() const noexcept { return uuid != 0; }
	};

	inline bool assetKindMatches(AssetKind kind, const std::string& path)
	{
		if (kind == AssetKind::Any) return true;
		const auto slash = path.find_last_of("/\\");
		const auto dot = path.find_last_of('.');
		if (dot == std::string::npos ||
			(slash != std::string::npos && dot < slash) ||
			dot + 1 >= path.size()) return false;
		std::string ext = path.substr(dot);
		for (auto& c : ext)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		switch (kind)
		{
		case FaluEngine::AssetKind::Mesh:
			return ext == ".obj" || ext == ".fbx" || ext == ".gltf" || ext == ".glb";
		case FaluEngine::AssetKind::Texture:
			return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".dds" || ext == ".tga" || ext == ".bmp" || ext == ".hdr";
		case FaluEngine::AssetKind::Material:
			return ext == ".mat";
		case FaluEngine::AssetKind::Prefab:
			return ext == ".prefab";
		case FaluEngine::AssetKind::Scene:
			return ext == ".scene";
		case FaluEngine::AssetKind::Audio:
			return ext == ".wav";
		case FaluEngine::AssetKind::Script:
			return ext == ".lua";
		case FaluEngine::AssetKind::Sprite:
			return ext == ".fsprite";
		case FaluEngine::AssetKind::SpriteClip:
			return ext == ".fanim2d";
		case FaluEngine::AssetKind::AnimationClip:
			return ext == ".fanim";
		case FaluEngine::AssetKind::Any:
			return true;
		default: return false;
		}
	}

	struct FieldAttr
	{
		float min = 0.0f, max = 0.0f;
		float speed = 0.0f;
		bool color = false;
		bool readOnly = false;
		const char* tooltip = nullptr;
		const char* group = nullptr;
		const char* items = nullptr;
		const char* format = nullptr;
		bool slider = false;
		bool hidden = false;
		bool flatten = false;

		uint32_t minCount = 0;
		AssetKind assetKind = AssetKind::Any;

		static FieldAttr Range(float mn, float mx, float spd = 0.0f) { FieldAttr a; a.min = mn; a.max = mx; a.speed = spd; return a; }
		static FieldAttr Color() { FieldAttr a; a.color = true; return a; }
		static FieldAttr ReadOnly() { FieldAttr a; a.readOnly = true; return a; }
		static FieldAttr Group(const char* g) { FieldAttr a; a.group = g; return a; }
		static FieldAttr Combo(const char* items) { FieldAttr a; a.items = items; return a; }
		static FieldAttr Hidden() { FieldAttr a; a.hidden = true; return a; }
		static FieldAttr Flatten() { FieldAttr a; a.flatten = true; return a; }
		static FieldAttr MinCount(uint32_t n) { FieldAttr a; a.minCount = n; return a; }
		static FieldAttr Asset(AssetKind k) { FieldAttr a; a.assetKind = k; return a; }

		FieldAttr Format(const char* f) const { FieldAttr a = *this; a.format = f; return a; }
		FieldAttr Slider() const { FieldAttr a = *this; a.slider = true; return a; }
		FieldAttr Grouped(const char* g) const { FieldAttr a = *this; a.group = g; return a; }
		FieldAttr Tip(const char* t)const { FieldAttr a = *this; a.tooltip = t; return a; }
		FieldAttr WithCombo(const char* i) const { FieldAttr a = *this; a.items = i; return a; }
	};

	/// @brief 列挙型の選択肢
	struct EnumOption { int value; const char* label; };

	struct FieldDesc
	{
		std::string name;
		FieldType type = FieldType::Float;
		FieldAttr attr;
		std::ptrdiff_t offset = 0;

		bool isArray = false;
		uint32_t count = 1;
		std::size_t stride = 0;

		bool isVector = false;
		std::function<std::size_t(void*)> vecSize;
		std::function<void* (void*, std::size_t)> vecAt;

		std::function<void(void*, std::size_t)> vecResize;
		std::function<void(void*, std::size_t)> vecErase;
		std::function<void(void*, std::size_t, std::size_t)> vecMove;
		std::function<void(void*)> vecAddDefault;

		std::vector<FieldDesc> children;

		std::string label;
		std::vector<EnumOption> options;

		std::function<void(void*, void*)> getter;
		std::function<void(void*, const void*)> setter;
		
		std::function<bool(const void*)> visibleIf;
		std::function<void(void*)> onChanged;
	};
	/// @brief 値を一時的に置く領域の大きさ
	inline constexpr std::size_t kPropertyBufferSize = 16;

	inline void* fieldPtr(const FieldDesc& f, void* base) { return static_cast<char*>(base) + f.offset; }
		
	class FALU_CORE_API PropCollector
	{
	public:
		PropCollector();
		~PropCollector();
		PropCollector(const PropCollector&) = delete;
		PropCollector& operator=(const PropCollector&) = delete;

		std::vector<FieldDesc> finish(const void* base);

		static void notify(const char* name, FieldType type, const FieldAttr& attr, const void* address);

		static void notifyAggregate(FieldDesc&& desc, const void* address, std::size_t extent);

	private:
		struct Item { FieldDesc desc; const void* address; std::size_t extent; };
		std::vector<Item> m_items;
		PropCollector* m_prev = nullptr;
	};

	namespace detail
	{
		template<typename M> constexpr FieldType fieldTypeOf()
		{
			if constexpr (std::is_same_v<M, bool>)				return FieldType::Bool;
			else if constexpr (std::is_same_v<M, int>)			return FieldType::Int;
			else if constexpr (std::is_same_v<M, uint32_t>)		return FieldType::UInt;
			else if constexpr (std::is_same_v<M, float>)		return FieldType::Float;
			else if constexpr (std::is_same_v<M, glm::vec2>)	return FieldType::Vec2;
			else if constexpr (std::is_same_v<M, glm::vec3>)	return FieldType::Vec3;
			else if constexpr (std::is_same_v<M, glm::vec4>)	return FieldType::Vec4;
			else if constexpr (std::is_same_v<M, std::string>)	return FieldType::String;
			else if constexpr (std::is_same_v<M, AssetRef>)		return FieldType::Asset;
			else if constexpr (std::is_same_v<M, EntityRef>)		return FieldType::Entity;
			else { static_assert(sizeof(M) == 0, "Prop<T>: 未対応"); return FieldType::Float; }
		}
	}

	template<typename T>
	class Prop
	{
	public:
		explicit Prop(const char* name, T def = T{}, const FieldAttr& attr = {}) : m_value(std::move(def))
		{
			PropCollector::notify(name, detail::fieldTypeOf<T>(), attr, this);
		}

		Prop(const Prop&) = default;
		Prop(Prop&&) = default;
		Prop& operator=(const Prop&) = default;
		Prop& operator=(Prop&&) = default;

		Prop& operator=(const T& v) { m_value = v; return *this; }

		operator T& () { return m_value; }
		operator const T& () const { return m_value; }
		T& get() { return m_value; }
		const T& get() const { return m_value; }
		T* operator->() { return &m_value; }
		const T* operator->() const { return &m_value; }

	private:
		T m_value;
	};

	template<typename T>
	std::vector<FieldDesc> collectProps()
	{
		void* mem = ::operator new(sizeof(T), std::align_val_t(alignof(T)));
		std::vector<FieldDesc> out;
		{
			PropCollector c;
			T* p = new (mem) T();
			out = c.finish(p);
			p->~T();
		}
		::operator delete(mem, std::align_val_t(alignof(T)));
		return out;
	}

	namespace detail
	{
		template<typename T> constexpr bool isScalarProp =
			std::is_same_v<T, bool> || std::is_same_v<T, int> || std::is_same_v<T, uint32_t> ||
			std::is_same_v<T, float> || std::is_same_v<T, glm::vec2> || std::is_same_v<T, glm::vec3> ||
			std::is_same_v<T, glm::vec4> || std::is_same_v<T, std::string> ||
			std::is_same_v<T, AssetRef> || std::is_same_v<T, EntityRef>;

		template<typename T> FieldType elementFieldType()
		{
			if constexpr (isScalarProp<T>) return fieldTypeOf<T>();
			else return FieldType::Struct;
		}

		template<typename T> void fillElementInfo(FieldDesc& d)
		{
			d.type = elementFieldType<T>();
			if constexpr (!isScalarProp<T>) d.children = collectProps<T>(); // T自身のFALU_PROPを収集
		}
	}

	template<typename T,std::size_t N>
	class PropArray
	{
	public:
		using InitFn = void(*)(std::size_t, T&);

		explicit PropArray(const char* name, InitFn init = nullptr, const FieldAttr& attr = {})
		{
			if (init) for (std::size_t i = 0; i < N; ++i)init(i, m_items[i]);
			build(name, attr);
		}

		template<typename U = T,std::enable_if_t<detail::isScalarProp<U>,int> = 0>
		PropArray(const char* name, const U& fill, const FieldAttr& attr = {})
		{
			for (auto& v : m_items) v = fill;
			build(name, attr);
		}

		T& operator[](std::size_t i) { return m_items[i]; }
		const T& operator[](std::size_t i) const { return m_items[i]; }
		static constexpr std::size_t size() { return N; }
		T* data() { return m_items.data(); }
		const T* data() const { return m_items.data(); }
		auto begin() { return m_items.begin(); }
		auto end() { return m_items.end(); }
		auto begin() const { return m_items.begin(); }
		auto end() const { return m_items.end(); }
		

	private:
		void build(const char* name, const FieldAttr& attr)
		{
			FieldDesc d;
			d.name = name;
			d.attr = attr;
			d.isArray = true;
			d.count = static_cast<uint32_t>(N);
			d.stride = sizeof(T);
			detail::fillElementInfo<T>(d);
			PropCollector::notifyAggregate(std::move(d), this, sizeof(m_items));
		}

		std::array<T, N> m_items{};
	};

	/// @brief 可変長配列保存用構造体
	/// @tparam T 
	template<typename T>
	class PropVector
	{
	public:
		explicit PropVector(const char* name, std::initializer_list<T> init = {}, const FieldAttr& attr = {})
			: m_items(init) // 規定値設定
		{
			FieldDesc d;
			d.name = name;
			d.attr = attr;
			d.isArray = true;
			d.isVector = true;
			d.stride = sizeof(T);
			detail::fillElementInfo<T>(d);
			d.vecSize = [](void* v) { return static_cast<std::vector<T>*>(v)->size(); };
			d.vecAt = [](void* v, std::size_t i)->void* {return &(*static_cast<std::vector<T>*>(v))[i]; };
			d.vecResize = [](void* v, std::size_t n)
				{
					auto& vec = *static_cast<std::vector<T>*>(v);
					const T fill = vec.empty() ? T{} : vec.back();
					vec.resize(n, fill);
				};
			d.vecErase = [](void* v, std::size_t i)
				{
					auto& vec = *static_cast<std::vector<T>*>(v);
					if (i < vec.size()) vec.erase(vec.begin() + static_cast<std::ptrdiff_t>(i));
				};
			d.vecMove = [](void* v, std::size_t from, std::size_t to)
				{
					auto& vec = *static_cast<std::vector<T>*>(v);
					if (from >= vec.size() || to >= vec.size() || from == to) return;
					if (from < to) std::rotate(vec.begin() + from, vec.begin() + from + 1, vec.begin() + to + 1);
					else std::rotate(vec.begin() + to, vec.begin() + from, vec.begin() + from + 1);
				};
			d.vecAddDefault = [](void* v) { static_cast<std::vector<T>*>(v)->emplace_back(); };
			PropCollector::notifyAggregate(std::move(d), this, sizeof(m_items));
		}

		std::vector<T>& get() { return m_items; }
		const std::vector<T>& get() const { return m_items; }
		operator std::vector<T>& () { return m_items; }
		operator const std::vector<T>& () const { return m_items; }
		std::vector<T>* operator->() { return &m_items; }
		const std::vector<T>* operator->() const { return &m_items; }
		T& operator[](std::size_t i) { return m_items[i]; }
		const T& operator[](std::size_t i) const { return m_items[i]; }
		std::size_t size() const { return m_items.size(); }
		bool empty() const { return m_items.empty(); }
		auto begin() { return m_items.begin(); }
		auto end() { return m_items.end(); }
		auto begin() const { return m_items.begin(); }
		auto end() const { return m_items.end(); }
		T& back() { return m_items.back(); }
		const T& back() const { return m_items.back(); }
		void push_back(const T& v) { m_items.push_back(v); }
		void pop_back() { m_items.pop_back(); }
		void clear() { m_items.clear(); }
	private:
		std::vector<T> m_items;
	};

	template<typename T>
	class PropStruct : public T
	{
	public:
		explicit PropStruct(const char* name, const FieldAttr& attr = {})
		{
			FieldDesc d;
			d.name = name;
			d.attr = attr;
			d.stride = sizeof(T);
			detail::fillElementInfo<T>(d);
			PropCollector::notifyAggregate(std::move(d), this, sizeof(T));
		}

		T& get() { return *this; }
		const T& get() const { return *this; }
	};
}

#define FALU_PROP(Type,Name, ...) ::FaluEngine::Prop<Type> Name{ #Name, __VA_ARGS__ }
#define FALU_PROP_ARRAY(Type,Name,Count, ...) ::FaluEngine::PropArray<Type,Count> Name{ #Name, __VA_ARGS__ }
#define FALU_PROP_STRUCT(Type,Name, ...) ::FaluEngine::PropStruct<Type> Name{ #Name, ##__VA_ARGS__ }
#define FALU_PROP_VECTOR(Type,Name, ...) ::FaluEngine::PropVector<Type> Name{ #Name, ##__VA_ARGS__ }	
#define FALU_PROP_ASSET(Name,Kind) ::FaluEngine::Prop<::FaluEngine::AssetRef> Name{#Name,::FaluEngine::AssetRef{},::FaluEngine::FieldAttr::Asset(Kind)}
#define FALU_PROP_ENTITY(Name) ::FaluEngine::Prop<::FaluEngine::EntityRef> Name{#Name,::FaluEngine::EntityRef{}}
