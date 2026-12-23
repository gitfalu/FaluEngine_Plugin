#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <d3d11.h>
#include <wrl/client.h>
#include <glm/glm.hpp>
#include <cstdint>
#include <FaluEngine/EngineExport.h>

using Microsoft::WRL::ComPtr;

namespace FaluEngine
{

	class FALU_GRAPHICS_API ShadowMap
	{
	public:
		static constexpr uint32_t kMaxCascades = 4;

		bool create(ID3D11Device* device, uint32_t size = 2048);
		void release();

		void bindForWrite(ID3D11DeviceContext* context,uint32_t cascade);
		void bindForRead(ID3D11DeviceContext* context, uint32_t slot);

		void unbind(ID3D11DeviceContext* context, uint32_t slot);

		void clear(ID3D11DeviceContext* context,uint32_t cascade);

		[[nodiscard]] ID3D11ShaderResourceView* getSRV() const noexcept { return m_srv.Get(); }
		[[nodiscard]] uint32_t getSize() const noexcept { return m_size; }
		[[nodiscard]] bool isValid() const noexcept { return m_srv != nullptr; }
	private:
		ComPtr<ID3D11Texture2D> m_texture;
		ComPtr<ID3D11DepthStencilView> m_dsv[kMaxCascades];
		ComPtr<ID3D11ShaderResourceView> m_srv;

		uint32_t m_size = 2048;
	};
}
