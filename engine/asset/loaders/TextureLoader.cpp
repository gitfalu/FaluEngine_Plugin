#include "TextureLoader.h"
#include "core/Logger.h"
#include "core/PathResolver.h"

#include <DirectXTex.h>
#include <filesystem>
namespace FaluEngine {

    namespace
    {
        bool createDualViewTexture(ID3D11Device* device, const DirectX::ScratchImage& image,
            DXGI_FORMAT typeless, DXGI_FORMAT unorm, DXGI_FORMAT srgb, TextureAsset& out)
        {
            const auto& meta = image.GetMetadata();

            std::vector<D3D11_SUBRESOURCE_DATA> init(meta.mipLevels);
            for (size_t mip = 0; mip < meta.mipLevels; ++mip)
            {
                const DirectX::Image* img = image.GetImage(mip, 0, 0);
                if (!img) return false;
                init[mip] = { img->pixels,static_cast<UINT>(img->rowPitch),
                    static_cast<UINT>(img->slicePitch) };
            }

            D3D11_TEXTURE2D_DESC td = {};
            td.Width = static_cast<UINT>(meta.width);
            td.Height = static_cast<UINT>(meta.height);
            td.MipLevels = static_cast<UINT>(meta.mipLevels);
            td.ArraySize = 1;
            td.Format = typeless;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

            Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
            if (FAILED(device->CreateTexture2D(&td, init.data(), &tex))) return false;

            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            sd.Texture2D.MipLevels = td.MipLevels;

            sd.Format = unorm;
            if (FAILED(device->CreateShaderResourceView(tex.Get(), &sd, &out.srv))) return false;
            sd.Format = srgb;
            return SUCCEEDED(device->CreateShaderResourceView(tex.Get(), &sd, &out.srgbSrv));
        }
    }

std::shared_ptr<TextureAsset> loadTexture(const std::string& path, ID3D11Device* device,
    ID3D11DeviceContext* context) {
    const auto fullPath = FaluEngine::PathResolver::resolve(path);
    if (!std::filesystem::exists(fullPath))
    {
        LOG_ERROR("TextureLoader: file not found '{}'", path);
        return nullptr;
    }

    std::wstring wpath = fullPath.wstring();
    DirectX::ScratchImage image;
    HRESULT hr;

    std::string ext = PathResolver::toUtf8(std::filesystem::path(path).extension());
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    if (ext == ".dds") {
        hr = DirectX::LoadFromDDSFile(wpath.c_str(), DirectX::DDS_FLAGS_NONE, nullptr, image);
        if (FAILED(hr))
        {
            LOG_ERROR("TextureLoader: Load DDS File Failed '{}'", path);
            return nullptr;
        }
    }
    else if (ext == ".hdr") {
        hr = DirectX::LoadFromHDRFile(wpath.c_str(), nullptr, image);
        if (FAILED(hr))
        {
            LOG_ERROR("TextureLoader: Load HDR File Failed '{}'", path);
            return nullptr;
        }
    }
    else {
        hr = DirectX::LoadFromWICFile(wpath.c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, nullptr, image);
        if (FAILED(hr))
        {
            LOG_ERROR("TextureLoader: Load WIC File Failed '{}'", path);
            return nullptr;
        }
    }

    if (ext != ".dds")
    {
        DirectX::ScratchImage mipChain;
        DirectX::GenerateMipMaps(*image.GetImage(0, 0, 0),
            DirectX::TEX_FILTER_DEFAULT,0,mipChain);
        image = std::move(mipChain);
    }

    const auto& meta = image.GetMetadata();
    const DXGI_FORMAT typeless = DirectX::MakeTypeless(meta.format);
    const DXGI_FORMAT unorm = DirectX::MakeTypelessUNORM(typeless);
    const DXGI_FORMAT srgb = DirectX::MakeSRGB(unorm);
    const bool dualView = DirectX::IsSRGB(srgb)
        && meta.dimension == DirectX::TEX_DIMENSION_TEXTURE2D && meta.arraySize == 1;

    auto asset = std::make_shared<TextureAsset>();
    asset->width = static_cast<uint32_t>(meta.width);
    asset->height = static_cast<uint32_t>(meta.height);
    asset->mipLevels = static_cast<uint32_t>(meta.mipLevels);

    if (dualView)
    {
        if (!createDualViewTexture(device, image, typeless, unorm, srgb, *asset))
        {
            LOG_ERROR("TextureLoader: CreateTexture failed '{}'", path);
            return nullptr;
        }
    }
    else
    {
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;

        hr = DirectX::CreateTextureEx(
            device, image.GetImages(), image.GetImageCount(), meta,
            D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0,
            DirectX::CREATETEX_DEFAULT, &resource
        );
        if (FAILED(hr))
        {
            LOG_ERROR("TextureLoader: CreateTexture failed '{}'", path);
            return nullptr;
        }

        hr = device->CreateShaderResourceView(resource.Get(), nullptr, &asset->srv);
        if (FAILED(hr))
        {
            LOG_ERROR("TextureLoader: CreateSRV failed '{}'", path);
            return nullptr;
        }
    }

    LOG_INFO("TextureLoader: loaded '{}' ({}*{}, {} mips)",
        path, asset->width, asset->height, asset->mipLevels);

    return asset;
}

void registerTextureLoader(ID3D11Device* device, ID3D11DeviceContext* context)
{
    AssetManager::get().registerLoader<TextureAsset>(
        [device, context](const std::string& path) {
            return loadTexture(path,device, context);
        }
    );
}

} // namespace FaluEngine
