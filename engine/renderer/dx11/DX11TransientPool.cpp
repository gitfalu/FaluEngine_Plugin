#include "DX11TransientPool.h"
#include "core/Logger.h"

#include <algorithm>

namespace FaluEngine
{
	RGPhysicalTexture* FaluEngine::DX11TransientPool::acquire(const RGTextureDesc& desc)
	{
		for (auto& t : m_textures)
		{
			if (!t->inUse && t->desc == desc)
			{
				t->inUse = true;
				t->idleFrames = 0;
				return t.get();
			}
		}
		if (!m_device) return nullptr;

		D3D11_TEXTURE2D_DESC td = {};
		td.Width = desc.width;
		td.Height = desc.height;
		td.MipLevels = 1;
		td.ArraySize = 1;
		td.Format = desc.format == RGFormat::RGBA16_Float
			? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
		td.SampleDesc.Count = 1;
		td.Usage = D3D11_USAGE_DEFAULT;
		td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;

		auto t = std::make_unique<DX11TransientTexture>();
		t->desc = desc;
		if (FAILED(m_device->CreateTexture2D(&td, nullptr, &t->tex)) ||
			FAILED(m_device->CreateShaderResourceView(t->tex.Get(), nullptr, &t->srv)) ||
			FAILED(m_device->CreateRenderTargetView(t->tex.Get(), nullptr, &t->rtv)))
		{
			LOG_ERROR("TransientPool: failed to create {}x{}", desc.width, desc.height);
			return nullptr;
		}
		t->inUse = true;
		LOG_INFO("TransientPool: created {}x{}", desc.width, desc.height);
		m_textures.push_back(std::move(t));
		return m_textures.back().get();
	}

	void FaluEngine::DX11TransientPool::release(RGPhysicalTexture* texture)
	{
		if (texture) static_cast<DX11TransientTexture*>(texture)->inUse = false;
	}

	void DX11TransientPool::endFrame()
	{
		for (auto& t : m_textures)
		{
			if (!t->inUse) ++t->idleFrames;
		}
		m_textures.erase(std::remove_if(m_textures.begin(), m_textures.end(),
			[](const auto& t) { return t->idleFrames > kMaxIdleFrames; }), m_textures.end());
	}
}
