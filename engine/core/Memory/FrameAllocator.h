/*****************************************************************//**.
 * \file   FrameAllocator.h
 * \brief  フレームごとのメモリ管理を行うアロケーター（メモリ領域管理オブジェクト）　
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <type_traits>
#include <vector>

namespace FaluEngine
{
	/// @brief メモリの最大値をあらかじめ確保して使用するメモリを前から順番に連続的に割振る
	class FrameAllocator
	{
	public:
		explicit FrameAllocator(std::size_t chunkBytes = 4u * 1024u * 1024u)
			: m_chunkBytes(chunkBytes) {}
		~FrameAllocator() { for (auto& c : m_chunks) std::free(c.data); }

		FrameAllocator(const FrameAllocator&) = delete;
		FrameAllocator& operator=(const FrameAllocator&) = delete;
		/// @brief 
		/// @param bytes 
		/// @param align 
		/// @return 
		[[nodiscard]] inline void* allocate(std::size_t bytes, std::size_t align = alignof(std::max_align_t))
		{
			assert(align != 0 && (align & (align - 1)) == 0 && "align は２のべき乗であること");
			if (bytes == 0) bytes = 1;
			for (; m_current < m_chunks.size(); ++m_current)
			{
				if (void* p = tryAlloc(m_chunks[m_current], bytes, align)) return p;
				if (m_current + 1 < m_chunks.size()) m_chunks[m_current + 1].used = 0;
			}

			const std::size_t need = bytes + align;
			addChunk(need > m_chunkBytes ? need : m_chunkBytes);
			m_current = m_chunks.size() - 1;
			return tryAlloc(m_chunks[m_current], bytes, align);
		}
		/// @brief 
		/// @tparam T 
		/// @param count 
		/// @return 
		template<typename T>
		[[nodiscard]] inline T* allocateArray(std::size_t count)
		{
			static_assert(std::is_trivially_destructible_v<T>,
				"FrameAllocator はデストラクタの実行が不要な型専用");
			return static_cast<T*>(allocate(sizeof(T) * count, alignof(T)));
		}
		/// @brief 確保されているすべてのメモリを一括で開放する
		inline void reset() noexcept
		{
			for (auto& c : m_chunks) c.used = 0;
			m_current = 0;
		}
		/// @brief 
		struct Marker { std::size_t chunk; std::size_t used; };
		/// @brief 
		/// @return 
		[[nodiscard]] inline Marker mark() const noexcept
		{
			if (m_chunks.empty()) return { 0,0 };
			return { m_current,m_chunks[m_current].used };
		}
		/// @brief 
		/// @param m 
		inline void rewind(Marker m) noexcept
		{
			if (m_chunks.empty()) return;
			m_current = m_chunk_clamp(m.chunk);
			m_chunks[m_current].used = m.used;
		}
		/// @brief 
		class Scope
		{
		public:
			explicit Scope(FrameAllocator& a) : m_a(a), m_m(a.mark()) {}
			~Scope() { m_a.rewind(m_m); }
			Scope(const Scope&) = delete;
			Scope& operator=(const Scope&) = delete;
		private:
			FrameAllocator& m_a;
			Marker m_m;
		};
		/// @brief 
		/// @return 
		[[nodiscard]] Scope scope() { return Scope(*this); }
		/// @brief 
		/// @return 
		[[nodiscard]] inline std::size_t usedBytes() const noexcept
		{
			std::size_t s = 0;
			for (std::size_t i = 0; i < m_chunks.size() && i <= m_current; ++i) s += m_chunks[i].used;
			return s;
		}
		/// @brief アロケーターのキャパシティの取得
		/// @return 
		[[nodiscard]] inline std::size_t capacityBytes() const noexcept
		{
			std::size_t s = 0;
			for (auto& c : m_chunks) s += c.size;
			return s;
		}
	private:
		struct Chunk { uint8_t* data = nullptr; std::size_t size = 0; std::size_t used = 0; };
		/// @brief 
		/// @param i 
		/// @return 
		inline std::size_t m_chunk_clamp(std::size_t i) const noexcept
		{
			return i < m_chunks.size() ? i : m_chunks.size() - 1;
		}
		/// @brief 
		/// @param c 
		/// @param bytes 
		/// @param align 
		/// @return 
		inline static void* tryAlloc(Chunk& c, std::size_t bytes, std::size_t align) noexcept
		{
			const auto base = reinterpret_cast<std::uintptr_t>(c.data) + c.used;
			const auto aligned = (base + (align - 1)) & ~static_cast<std::uintptr_t>(align - 1);
			const std::size_t newUsed = c.used + static_cast<std::size_t>(aligned - base) + bytes;
			if (newUsed > c.size) return nullptr;
			c.used = newUsed;
			return reinterpret_cast<void*>(aligned);
		}

		/// @brief メモリブロックを追加
		/// @param size 
		inline void addChunk(std::size_t size)
		{
			Chunk c;
			c.data = static_cast<uint8_t*>(std::malloc(size));
			if (!c.data) throw std::bad_alloc();
			c.size = size;
			m_chunks.push_back(c);
		}

		std::vector<Chunk> m_chunks;
		std::size_t m_current = 0;
		std::size_t m_chunkBytes;
	};
}
