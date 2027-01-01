#pragma once
#include "asset/AssetManager.h"
#include "SkeletonType.h"
#include "renderer/dx11/DX11Renderer.h"
#include <FaluEngine/EngineExport.h>
#include <vector>
#include <glm/glm.hpp>

namespace FaluEngine {

    struct SubMesh {
        uint32_t indexOffset;
        uint32_t indexCount;
        uint32_t materialSlot = 0; // マテリアルスロット名の添え字
    };

struct MeshAsset : Asset {
    // assimp でロードした頂点・インデックスデータをここに格納する
    std::vector<Vertex> vertices;
    std::vector<SkinnedVertex> skinnedVertices;
    std::vector<uint32_t> indices;
    std::vector<SubMesh> subMeshes;
    std::vector<std::string> materialSlotNames; // モデル側のマテリアル名

    Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> indexBuffer;

    bool hasSkeleton = false;
    Skeleton skeleton;

    glm::mat4 globalInverseTransform = glm::mat4(1.0f);
};

FALU_GRAPHICS_API std::shared_ptr<MeshAsset> loadMesh(const std::string& path,ID3D11Device* device);

FALU_GRAPHICS_API void registerMeshLoader(ID3D11Device* device);

} // namespace FaluEngine
