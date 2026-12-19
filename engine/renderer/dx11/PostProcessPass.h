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
	};

	class FALU_GRAPHICS_API PostProcessPass
	{
	public:
		bool init(ID3D11Device* device);
		void shutdown();

		void apply(ID3D11Device* device, ID3D11DeviceContext* ctx, const PostProcessParams& params);

		[[nodiscard]] bool isReady() const noexcept { return m_ready; }

	private:
		template<typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		struct Target
		{
			ComPtr<ID3D11Texture2D> tex;
			ComPtr<ID3D11RenderTargetView> rtv;
			ComPtr<ID3D11ShaderResourceView> srv;
			uint32_t w = 0, h = 0;
		};

		struct CB
		{
			float texelX = 0.0f, texelY = 0.0f;
			float bloomThreshold = 0.8f, bloomKnee = 0.5f;
			float bloomIntensity = 0.35f, exposure = 1.0f, contrast = 1.0f, saturation = 1.0f;
			float vignetteIntensity = 0.0f, vignetteSmoothness = 0.5f;
			int32_t fxaaEnabled = 0, bloomEnabled = 0;
		};

		static constexpr uint32_t kMaxLevels = 5;

		void releaseTargets();
		bool createTarget(ID3D11Device* device, Target& target, uint32_t w, uint32_t h,
			DXGI_FORMAT format, bool renderTarget);
		bool ensureTargets(ID3D11Device* device, uint32_t w, uint32_t h, DXGI_FORMAT format);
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

		Target m_scratch;
		Target m_mips[kMaxLevels];
		uint32_t m_levels = 0;
		uint32_t m_targetW = 0, m_targetH = 0;
		DXGI_FORMAT m_targetFormat = DXGI_FORMAT_UNKNOWN;
		bool m_ready = false;
		bool m_warnedFormat = false;
	};
}
