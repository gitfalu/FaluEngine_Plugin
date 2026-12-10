/*****************************************************************//**
 * \file   GPUProfiler.h
 * \brief  GPUのプロファイリングを行うためのデータ群と処理
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <d3d11.h>
#include <wrl/client.h>
#include <FaluEngine/EngineExport.h>

#include <cstdint>
#include <vector>

namespace FaluEngine
{
	/// @brief D3D11たむスタンプクエリを使用したGPUの計測を行うクラス
	class FALU_GRAPHICS_API GPUProfiler
	{
	public:
		bool init(ID3D11Device* device);
		void shutdown();

		void setEnable(bool v)noexcept { m_enabled = v; }

		void beginFrame(ID3D11DeviceContext* ctx);
		void endFrame(ID3D11DeviceContext* ctx);

		int beginScope(ID3D11DeviceContext* ctx, const char* name);
		void endScope(ID3D11DeviceContext* ctx, int index);

	private:
		static constexpr uint32_t kFrames = 4;
		static constexpr uint32_t kMaxScopes = 64;

		struct Scope
		{
			Microsoft::WRL::ComPtr<ID3D11Query> begin, end;
			const char* name = nullptr;
		};

		struct Frame
		{
			Microsoft::WRL::ComPtr<ID3D11Query> disjoint;
			Scope scopes[kMaxScopes];
			uint32_t count = 0;
			bool pending = false;
		};

		void resolve(ID3D11DeviceContext* ctx);

		Frame m_frames[kFrames];
		uint32_t m_write = 0;
		bool m_recording = false;
		bool m_enabled = true;
		bool m_ready = false;
	};

	class GPUScope
	{
	public:
		GPUScope(GPUProfiler& p, ID3D11DeviceContext* ctx, const char* name)
			: m_p(p), m_ctx(ctx), m_idx(p.beginScope(ctx, name)) {}
		~GPUScope() { m_p.endScope(m_ctx,m_idx); }
		GPUScope(const GPUScope&) = delete;
		GPUScope& operator=(const GPUScope&) = delete;
	private:
		GPUProfiler& m_p;
		ID3D11DeviceContext* m_ctx;
		int m_idx;
	};
}
