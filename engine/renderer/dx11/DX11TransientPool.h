/*****************************************************************//**
 * \file   DX11TransientPool.h
 * \brief  RenderGraphの一時テクスチャを再利用するプール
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
#include <memory>
#include <vector>

#include "../RenderGraph.h"

namespace FaluEngine
{
	struct DX11TransientTexture : RGPhysicalTexture
	{
		RGTextureDesc desc;
		Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
		Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
		bool inUse = false;
		uint32_t idleFrames = 0;
	};

	class DX11TransientPool final : public IRGAllocator
	{
	public:
		void init(ID3D11Device* device) { m_device = device; }
		void clear() { m_textures.clear(); m_device = nullptr; }

		RGPhysicalTexture* acquire(const RGTextureDesc& desc) override;
		void release(RGPhysicalTexture* texture) override;

		void endFrame();
	private:
		static constexpr uint32_t kMaxIdleFrames = 3;

		ID3D11Device* m_device = nullptr;
		std::vector<std::unique_ptr<DX11TransientTexture>> m_textures;
	};
}
