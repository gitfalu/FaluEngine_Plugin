#include "PostProcessPass.h"
#include "core/Logger.h"
#include "core/PathResolver.h"

#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace FaluEngine
{
	bool PostProcessPass::init(ID3D11Device* device)
	{
		UINT flags = 0;
#ifdef ENGINE_DEBUG
		flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif
		auto compile = [&](const char* file, const char* entry, const char* target,
			ComPtr<ID3DBlob>& out) -> bool
			{
				const auto path = PathResolver::resolve(file);
				if (!std::filesystem::exists(path))
				{
					LOG_ERROR("PostProcess shader not found; {}", path.string());
					return false;
				}
				ComPtr<ID3DBlob> err;
				const HRESULT hr = D3DCompileFromFile(path.wstring().c_str(), nullptr, nullptr,
					entry, target, flags, 0, &out, &err);
				if (FAILED(hr))
				{
					if (err) LOG_ERROR("PostProcess shader error ({}): {}", entry,
						static_cast<char*>(err->GetBufferPointer()));
					return false;
				}
				return true;
			};

		ComPtr<ID3DBlob> blob;
		if (!compile("assets/shaders/Post.vert.hlsl", "VS", "vs_5_0", blob)) return false;
		if (FAILED(device->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &m_vs))) return false;

		// ピクセルシェーダーを作成するマクロ、使用する関数を指定してポインタに作成した情報を格納する
		auto makePS = [&](const char* entry, ComPtr<ID3D11PixelShader>& ps) -> bool
			{
				ComPtr<ID3DBlob> b;
				if (!compile("assets/shaders/Post.pixel.hlsl", entry, "ps_5_0", b)) return false;
				return SUCCEEDED(device->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps));
			};

		if (!makePS("PSPrefilter", m_psPrefilter)) return false;
		if (!makePS("PSDownsample", m_psDown)) return false;
		if (!makePS("PSUpsample", m_psUp)) return false;
		if (!makePS("PSComposite", m_psComposite)) return false;

		D3D11_BUFFER_DESC bd = {};
		bd.ByteWidth = sizeof(CB);
		bd.Usage = D3D11_USAGE_DYNAMIC;
		bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		if (FAILED(device->CreateBuffer(&bd, nullptr, &m_cb))) return false;

		D3D11_SAMPLER_DESC sd = {};
		sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		sd.MaxLOD = D3D11_FLOAT32_MAX;
		if (FAILED(device->CreateSamplerState(&sd, &m_sampler))) return false;

		D3D11_RASTERIZER_DESC rd = {};
		rd.FillMode = D3D11_FILL_SOLID;
		rd.CullMode = D3D11_CULL_NONE;
		rd.DepthClipEnable = TRUE;
		if (FAILED(device->CreateRasterizerState(&rd, &m_rasterizer))) return false;

		D3D11_DEPTH_STENCIL_DESC dd = {};
		dd.DepthEnable = FALSE;
		dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
		if (FAILED(device->CreateDepthStencilState(&dd, &m_depthOff))) return false;

		D3D11_BLEND_DESC bld = {};
		auto& rt = bld.RenderTarget[0];
		rt.BlendEnable = TRUE;
		rt.SrcBlend = D3D11_BLEND_ONE;
		rt.DestBlend = D3D11_BLEND_ONE;
		rt.BlendOp = D3D11_BLEND_OP_ADD;
		rt.SrcBlendAlpha = D3D11_BLEND_ONE;
		rt.DestBlendAlpha = D3D11_BLEND_ONE;
		rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
		rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		if (FAILED(device->CreateBlendState(&bld, &m_additive))) return false;

		m_ready = true;
		LOG_INFO("PostProcessPass: initialized");
		return true;
	}

	void PostProcessPass::shutdown()
	{
		releaseTargets();
		m_vs.Reset();
		m_psPrefilter.Reset();
		m_psDown.Reset();
		m_psUp.Reset();
		m_psComposite.Reset();
		m_cb.Reset();
		m_sampler.Reset();
		m_rasterizer.Reset();
		m_depthOff.Reset();
		m_additive.Reset();
		m_ready = false;
	}

	void PostProcessPass::apply(ID3D11Device* device, ID3D11DeviceContext* ctx, const PostProcessParams& params)
	{
		if (!m_ready) return;

		const bool colorGrade = std::fabs(params.exposure - 1.0f) > 1e-3f || std::fabs(params.contrast - 1.0f) > 1e-3f ||
			std::fabs(params.saturation - 1.0f) > 1e-3f || params.vignetteIntensity > 1e-3f;
		if (!params.bloom && !params.fxaa && !colorGrade) return;

		ComPtr<ID3D11RenderTargetView> rtv;
		ComPtr<ID3D11DepthStencilView> dsv;
		ctx->OMGetRenderTargets(1, rtv.GetAddressOf(), dsv.GetAddressOf());
		if (!rtv) return;

		ComPtr<ID3D11Resource> res;
		rtv->GetResource(res.GetAddressOf());
		ComPtr<ID3D11Texture2D> tex;
		if (FAILED(res.As(&tex))) return;

		D3D11_TEXTURE2D_DESC td = {};
		tex->GetDesc(&td);
		if (td.SampleDesc.Count != 1 || td.Format != DXGI_FORMAT_R8G8B8A8_UNORM)
		{
			if (!m_warnedFormat)
			{
				m_warnedFormat = true;
				LOG_WARN("PostProcess: unsupported render target (MSAA or format {}); skipped", static_cast<int>(td.Format));
			}
			return;
		}

		UINT numVP = 1;
		D3D11_VIEWPORT oldVP = {};
		ctx->RSGetViewports(&numVP, &oldVP);

		if (!ensureTargets(device, td.Width, td.Height, td.Format)) return;
		ctx->CopyResource(m_scratch.tex.Get(), tex.Get());

		// 共通パイプライン状態
		ctx->IASetInputLayout(nullptr);
		ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		ctx->VSSetShader(m_vs.Get(), nullptr, 0);
		ctx->RSSetState(m_rasterizer.Get());
		ctx->OMSetDepthStencilState(m_depthOff.Get(), 0);
		ctx->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
		ctx->PSSetConstantBuffers(0, 1, m_cb.GetAddressOf());

		CB cb;
		cb.bloomThreshold = params.bloomThreshold;
		cb.bloomKnee = (std::max)(params.bloomThreshold * 0.5f, 0.05f);
		cb.bloomIntensity = params.bloomIntensity;
		cb.exposure = params.exposure;
		cb.contrast = params.contrast;
		cb.saturation = params.saturation;
		cb.vignetteIntensity = params.vignetteIntensity;
		cb.vignetteSmoothness = params.vignetteSmoothness;
		cb.fxaaEnabled = params.fxaa ? 1 : 0;

		const bool bloomOn = params.bloom && m_levels > 0;
		cb.bloomEnabled = bloomOn ? 1 : 0;

		if (bloomOn)
		{
			cb.texelX = 1.0f / static_cast<float>(m_scratch.w);
			cb.texelY = 1.0f / static_cast<float>(m_scratch.h);
			drawPass(ctx, m_psPrefilter.Get(), m_scratch.srv.Get(), nullptr,
				m_mips[0].rtv.Get(), m_mips[0].w, m_mips[0].h, cb, nullptr);

			for (uint32_t i = 1; i < m_levels; ++i)
			{
				cb.texelX = 1.0f / static_cast<float>(m_mips[i - 1].w);
				cb.texelY = 1.0f / static_cast<float>(m_mips[i - 1].h);
				drawPass(ctx, m_psDown.Get(), m_mips[i - 1].srv.Get(), nullptr,
					m_mips[i].rtv.Get(), m_mips[i].w, m_mips[i].h, cb, nullptr);
			}

			for (uint32_t i = m_levels - 1; i >= 1; --i)
			{
				cb.texelX = 1.0f / static_cast<float>(m_mips[i].w);
				cb.texelY = 1.0f / static_cast<float>(m_mips[i].h);
				drawPass(ctx, m_psUp.Get(), m_mips[i].srv.Get(), nullptr,
					m_mips[i - 1].rtv.Get(), m_mips[i - 1].w, m_mips[i - 1].h, cb, m_additive.Get());
			}
		}

		cb.texelX = 1.0f / static_cast<float>(td.Width);
		cb.texelY = 1.0f / static_cast<float>(td.Height);
		drawPass(ctx, m_psComposite.Get(), m_scratch.srv.Get(),
			bloomOn ? m_mips[0].srv.Get() : nullptr,
			rtv.Get(), td.Width, td.Height, cb, nullptr);

		ID3D11ShaderResourceView* nulls[2] = { nullptr,nullptr };
		ctx->PSSetShaderResources(0, 2, nulls);
		ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), dsv.Get());
		ctx->RSSetViewports(1, &oldVP);
		ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
	}

	void PostProcessPass::releaseTargets()
	{
		m_scratch = Target{};
		for (auto& m : m_mips) m = Target{};
		m_levels = 0;
		m_targetW = m_targetH = 0;
		m_targetFormat = DXGI_FORMAT_UNKNOWN;
	}

	bool PostProcessPass::createTarget(ID3D11Device* device, Target& target, uint32_t w, uint32_t h, DXGI_FORMAT format, bool renderTarget)
	{
		target = Target{};
		D3D11_TEXTURE2D_DESC td = {};
		td.Width = w;
		td.Height = h;
		td.MipLevels = 1;
		td.ArraySize = 1;
		td.Format = format;
		td.SampleDesc.Count = 1;
		td.Usage = D3D11_USAGE_DEFAULT;
		td.BindFlags = D3D11_BIND_SHADER_RESOURCE | (renderTarget ? D3D11_BIND_RENDER_TARGET : 0);
		if(FAILED(device->CreateTexture2D(&td,nullptr,&target.tex))) return false;
		if(FAILED(device->CreateShaderResourceView(target.tex.Get(), nullptr, &target.srv))) return false;
		if (renderTarget && FAILED(device->CreateRenderTargetView(target.tex.Get(), nullptr, &target.rtv))) return false;
		target.w = w;
		target.h = h;

		return true;
	}

	bool PostProcessPass::ensureTargets(ID3D11Device* device, uint32_t w, uint32_t h, DXGI_FORMAT format)
	{
		if (m_scratch.tex && m_targetW == w && m_targetH == h && m_targetFormat == format)
			return true;

		releaseTargets();

		if (!createTarget(device, m_scratch, w, h, format, false)) { m_scratch = Target{}; return false; }

		m_levels = 0; uint32_t mw = w, mh = h;
		for (uint32_t i = 0; i < kMaxLevels; ++i)
		{
			mw = (std::max)(1u, mw / 2);
			mh = (std::max)(1u, mh / 2);
			if ((std::min)(mw, mh) < 4) break;
			if (!createTarget(device, m_mips[i], mw, mh, DXGI_FORMAT_R16G16B16A16_FLOAT, true)) break;
			++m_levels;
		}
		m_targetW = w;
		m_targetH = h;
		m_targetFormat = format;
		return true;
	}

	void PostProcessPass::drawPass(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps, ID3D11ShaderResourceView* src0, ID3D11ShaderResourceView* src1, ID3D11RenderTargetView* dst, uint32_t w, uint32_t h, const CB& cb, ID3D11BlendState* blend)
	{
		ID3D11ShaderResourceView* nulls[2] = { nullptr,nullptr };
		ctx->PSSetShaderResources(0, 2, nulls);

		ctx->OMSetRenderTargets(1, &dst, nullptr);
		const D3D11_VIEWPORT vp = { 0.0f,0.0f,static_cast<float>(w),static_cast<float>(h),0.0f,1.0f };
		ctx->RSSetViewports(1, &vp);

		D3D11_MAPPED_SUBRESOURCE mapped;
		if (SUCCEEDED(ctx->Map(m_cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
		{
			std::memcpy(mapped.pData, &cb, sizeof(CB));
			ctx->Unmap(m_cb.Get(), 0);
		}

		const float blendFactor[4] = { 0.0f,0.0f,0.0f,0.0f };
		ctx->OMSetBlendState(blend, blendFactor, 0xffffffff);
		ctx->PSSetShader(ps, nullptr, 0);
		ID3D11ShaderResourceView* srvs[2] = { src0,src1 };
		ctx->PSSetShaderResources(0, 2, srvs);
		ctx->Draw(3, 0);
	}
	
}
