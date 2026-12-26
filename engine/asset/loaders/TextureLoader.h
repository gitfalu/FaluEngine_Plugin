#pragma once
#include "asset/AssetManager.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <FaluEngine/EngineExport.h>

namespace FaluEngine {

struct TextureAsset : Asset {
    uint32_t width  = 0;
    uint32_t height = 0;
    uint32_t mipLevels = 1;

    // 値そのまま
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    // sRGBとしてリニア化して読むビュー
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srgbSrv;
    /// @brief 色として扱うスロット用のビュー
    /// @return 
    ID3D11ShaderResourceView* colorSRV() const { return srgbSrv ? srgbSrv.Get() : srv.Get(); }
    // ID3D11ShaderResourceView* srv = nullptr; // DirectX 統合後に追加
};

FALU_GRAPHICS_API std::shared_ptr<TextureAsset> loadTexture(const std::string& path,ID3D11Device* device,
    ID3D11DeviceContext* context);

FALU_GRAPHICS_API void registerTextureLoader(ID3D11Device* device, ID3D11DeviceContext* context);

} // namespace FaluEngine
