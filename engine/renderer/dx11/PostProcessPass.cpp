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

	void PostProcessPass::apply(ID3D11DeviceContext* ctx, const PostProcessParams& params,const Targets& targets)
	{
		if (!m_ready || !targets.scratch) return;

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

		const DX11TransientTexture& scratch = *targets.scratch;
		if (scratch.desc.width != td.Width || scratch.desc.height != td.Height) return;
		ctx->CopyResource(scratch.tex.Get(), tex.Get());

		const auto& mips = targets.mips;
		int32_t levels = 0;
		while (levels < kMaxLevels && mips[levels]) ++levels;
		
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

		const bool bloomOn = params.bloom && levels > 0;
		cb.bloomEnabled = bloomOn ? 1 : 0;

		if (bloomOn)
		{
			cb.texelX = 1.0f / static_cast<float>(scratch.desc.width);
			cb.texelY = 1.0f / static_cast<float>(scratch.desc.height);
			drawPass(ctx, m_psPrefilter.Get(), scratch.srv.Get(), nullptr,
				mips[0]->rtv.Get(), mips[0]->desc.width, mips[0]->desc.height, cb, nullptr);

			for (uint32_t i = 1; i < levels; ++i)
			{
				cb.texelX = 1.0f / static_cast<float>(mips[i - 1]->desc.width);
				cb.texelY = 1.0f / static_cast<float>(mips[i - 1]->desc.height);
				drawPass(ctx, m_psDown.Get(), mips[i - 1]->srv.Get(), nullptr,
					mips[i]->rtv.Get(), mips[i]->desc.width, mips[i]->desc.height, cb, nullptr);
			}

			for (uint32_t i = levels - 1; i >= 1; --i)
			{
				cb.texelX = 1.0f / static_cast<float>(mips[i]->desc.width);
				cb.texelY = 1.0f / static_cast<float>(mips[i]->desc.height);
				drawPass(ctx, m_psUp.Get(), mips[i]->srv.Get(), nullptr,
					mips[i - 1]->rtv.Get(), mips[i - 1]->desc.width, mips[i - 1]->desc.height, cb, m_additive.Get());
			}
		}

		cb.texelX = 1.0f / static_cast<float>(td.Width);
		cb.texelY = 1.0f / static_cast<float>(td.Height);
		drawPass(ctx, m_psComposite.Get(), scratch.srv.Get(),
			bloomOn ? mips[0]->srv.Get() : nullptr,
			rtv.Get(), td.Width, td.Height, cb, nullptr);

		ID3D11ShaderResourceView* nulls[2] = { nullptr,nullptr };
		ctx->PSSetShaderResources(0, 2, nulls);
		ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), dsv.Get());
		ctx->RSSetViewports(1, &oldVP);
		ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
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
