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
#include <array>
#include <cstdint>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace FaluEngine
{
	/// @brief 型を判別するために使用する列挙
	enum class FieldType { Bool, Int, UInt, Float, Vec2, Vec3, Vec4, String, Struct };

	struct FieldAttr
	{
		float min = 0.0f, max = 0.0f;
		float speed = 0.0f;
		bool color = false;
		bool readOnly = false;
		const char* tooltip = nullptr;
		const char* group = nullptr;

		static FieldAttr Range(float mn, float mx, float spd = 0.0f) { FieldAttr a; a.min = mn; a.max = mx; a.speed = spd; return a; }
		static FieldAttr Color() { FieldAttr a; a.color = true; return a; }
		static FieldAttr ReadOnly() { FieldAttr a; a.readOnly = true; return a; }
		static FieldAttr Group(const char* g) { FieldAttr a; a.group = g; return a; }

		FieldAttr Grouped(const char* g) const { FieldAttr a = *this; a.group = g; return a; }
		FieldAttr Tip(const char* t)const { FieldAttr a = *this; a.tooltip = t; return a; }
	};

	struct FieldDesc
	{
		std::string name;
		FieldType type = FieldType::Float;
		FieldAttr attr;
		std::ptrdiff_t offset = 0;

		bool isArray = false;
		uint32_t count = 1;
		std::size_t stride = 0;

		std::vector<FieldDesc> children;
	};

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
			std::is_same_v<T, glm::vec4> || std::is_same_v<T, std::string>;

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

	template<typename T>
	class PropStruct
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

		T& get() { return m_value; }
		const T& get() const { return m_value; }
		T* operator->() { return &m_value; }
		const T* operator->() const { return &m_value; }
		operator T& () { return m_value; }
		operator const T& () const { return m_value; }
	private:
		T m_value{};
	};
}

#define FALU_PROP(Type,Name, ...) ::FaluEngine::Prop<Type> Name{ #Name, __VA_ARGS__ }
#define FALU_PROP_ARRAY(Type,Name,Count, ...) ::FaluEngine::PropArray<Type,Count> Name{ #Name, __VA_ARGS__ }
#define FALU_PROP_STRUCT(Type,Name, ...) ::FaluEngine::PropStruct<Type> Name{ #Name, ##__VA_ARGS__ }

