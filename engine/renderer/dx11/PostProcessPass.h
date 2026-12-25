/*****************************************************************//**
 * \file   PostProcessPass.h
 * \brief  画面にポストプロセスをかける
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

#include "DX11TransientPool.h"

namespace FaluEngine
{
	struct PostProcessParams
	{
		bool bloom = true;
		float bloomThreshold = 0.8f;
		float bloomIntensity = 0.35f;
		bool fxaa = true;
		float exposure = 1.0f;
		float contrast = 1.05f;
		float saturation = 1.1f;
		float vignetteIntensity = 0.25f;
		float vignetteSmoothness = 0.5f;

		[[nodiscard]] bool hasEffect() const noexcept
		{
			auto differs = [](float v) { return v < 0.999f || v > 1.001f; };
			return bloom || fxaa || differs(exposure) || differs(contrast) || 
				differs(saturation) || vignetteIntensity > 1e-3f;
		}
	};

	class FALU_GRAPHICS_API PostProcessPass
	{
	public:
		static constexpr uint32_t kMaxLevels = 5;

		struct Targets
		{
			DX11TransientTexture* scratch = nullptr;
			DX11TransientTexture* mips[kMaxLevels] = {};
		};

		bool init(ID3D11Device* device);
		void shutdown();

		void apply(ID3D11DeviceContext* ctx, const PostProcessParams& params,const Targets& targets);

		[[nodiscard]] bool isReady() const noexcept { return m_ready; }

	private:
		template<typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		struct CB
		{
			float texelX = 0.0f, texelY = 0.0f;
			float bloomThreshold = 0.8f, bloomKnee = 0.5f;
			float bloomIntensity = 0.35f, exposure = 1.0f, contrast = 1.0f, saturation = 1.0f;
			float vignetteIntensity = 0.0f, vignetteSmoothness = 0.5f;
			int32_t fxaaEnabled = 0, bloomEnabled = 0;
		};

		void drawPass(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps,
			ID3D11ShaderResourceView* src0, ID3D11ShaderResourceView* src1,
			ID3D11RenderTargetView* dst, uint32_t w, uint32_t h,
			const CB& cb, ID3D11BlendState* blend);

		ComPtr<ID3D11VertexShader> m_vs;
		ComPtr<ID3D11PixelShader> m_psPrefilter, m_psDown, m_psUp, m_psComposite;
		ComPtr<ID3D11Buffer> m_cb;
		ComPtr<ID3D11SamplerState> m_sampler;
		ComPtr<ID3D11RasterizerState> m_rasterizer;
		ComPtr<ID3D11DepthStencilState> m_depthOff;
		ComPtr<ID3D11BlendState> m_additive;

		bool m_ready = false;
		bool m_warnedFormat = false;
	};
}
