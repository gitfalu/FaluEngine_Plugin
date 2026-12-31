#include "MeshLoader.h"
#include "core/Logger.h"
#include "renderer/dx11/DX11Renderer.h"
#include "core/PathResolver.h"
#include "PrimitiveMeshBuilder.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>

namespace FaluEngine {

    static glm::mat4 aiMatToGlm(const aiMatrix4x4& m)
    {
        return glm::mat4(
            m.a1, m.b1, m.c1, m.d1,
            m.a2, m.b2, m.c2, m.d2,
            m.a3, m.b3, m.c3, m.d3,
            m.a4, m.b4, m.c4, m.d4
        );
    }

    static void extractBoneWeights(
        const aiMesh* mesh, Skeleton& skeleton,
        std::vector<BoneWeightData>& boneWeightData
    )
    {
        for (uint32_t b = 0; b < mesh->mNumBones; ++b)
        {
            const aiBone* bone = mesh->mBones[b];
            std::string boneName = bone->mName.C_Str();

            int boneIndex = skeleton.findBoneIndex(boneName);
            if (boneIndex < 0)
            {
                Bone newBone;
                newBone.name = boneName;
                newBone.offsetMatrix = aiMatToGlm(bone->mOffsetMatrix);
                boneIndex = static_cast<int>(skeleton.bones.size());
                skeleton.boneNameToIndex[boneName] = boneIndex;
                skeleton.bones.push_back(newBone);
            }

            for (uint32_t w = 0; w < bone->mNumWeights; ++w)
            {
                uint32_t vertexId = bone->mWeights[w].mVertexId;
                float weight = bone->mWeights[w].mWeight;
                if (vertexId < boneWeightData.size())
                    boneWeightData[vertexId].addBonedata(boneIndex, weight);
            }
        }
    }

    static void buildBoneHierarchy(
        const aiNode* node, Skeleton& skeleton, int parentIndex,
        std::vector<BoneChainLink> pendingChain = {}
    )
    {
        std::string nodeName = node->mName.C_Str();
        glm::mat4 nodeTransform = aiMatToGlm(node->mTransformation);

        pendingChain.push_back({ nodeName,nodeTransform });

        int boneIndex = skeleton.findBoneIndex(nodeName);

        int currentParent = parentIndex;
        std::vector<BoneChainLink> nextChain = pendingChain;

        if (boneIndex >= 0)
        {
            skeleton.bones[boneIndex].parentIndex = parentIndex;
            skeleton.bones[boneIndex].chain =
                pendingChain;
            glm::mat4 bindTransform = glm::mat4(1.0f);
            for (const auto& link : pendingChain)
                bindTransform = bindTransform * link.staticTransform;
            skeleton.bones[boneIndex].localBindTransform = bindTransform;

            currentParent = boneIndex;
            nextChain.clear();
        }

        for (uint32_t i = 0; i < node->mNumChildren; ++i)
        {
            buildBoneHierarchy(node->mChildren[i], skeleton, currentParent,nextChain);
        }
    }

    namespace
    {
        struct MeshInstance
        {
            const aiMesh* mesh = nullptr;
            glm::mat4 transform{ 1.0f };
        };

        float fileUnitToMeter(const aiScene* scene)
        {
            if (!scene->mMetaData) return 1.0f;

            double unit = 0.0f;

            if (!scene->mMetaData->Get("UnitScaleFactor", unit))
            {
                float unitF = 0.0f;
                if (!scene->mMetaData->Get("UnitScaleFactor", unitF)) return 1.0f;
                unit = unitF;
            }
            return unit > 0.0f ? static_cast<float>(unit * 0.01f) : 1.0f;
        }

        void collectMeshInstances(const aiScene* scene, const aiNode* node,
            const glm::mat4& parent, std::vector<MeshInstance>& out)
        {
            const glm::mat4 global = parent * aiMatToGlm(node->mTransformation);

            for (uint32_t i = 0; i < node->mNumMeshes; ++i)
                out.push_back({ scene->mMeshes[node->mMeshes[i]],global });

            for (uint32_t i = 0; i < node->mNumChildren; ++i)
                collectMeshInstances(scene, node->mChildren[i], global, out);
        }

        glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback)
        {
            const float len2 = glm::dot(v, v);
            return len2 > 1e-12f ? v / std::sqrt(len2) : fallback;
        }

        struct MeshColorSource
        {
            glm::vec4 materialColor = { 1.0f,1.0f,1.0f,1.0f };
            bool useVertexColors = false;
        };

        bool textureFileAvailable(const aiMaterial* mat, aiTextureType type, const std::filesystem::path& modelDir)
        {
            const unsigned count = mat->GetTextureCount(type);
            for (unsigned i = 0; i < count; ++i)
            {
                aiString texPath;
                if (mat->GetTexture(type, i, &texPath) != AI_SUCCESS)  continue;
                const std::string name = texPath.C_Str();
                if (name.empty()) continue;
                if (name[0] == '*') return true;
                std::error_code ec;
                std::filesystem::path p = std::filesystem::path(std::filesystem::u8path(name));
                if (std::filesystem::exists(modelDir / p, ec))return true;
                if (std::filesystem::exists(modelDir / p.filename(), ec))return true;
            }
            return false;
        }

        MeshColorSource analyzeMeshColor(const aiScene* scene, const aiMesh* mesh, const std::filesystem::path& modelDir)
        {
            MeshColorSource src;

            if (scene && mesh->mMaterialIndex < scene->mNumMaterials)
            {
                const aiMaterial* mat = scene->mMaterials[mesh->mMaterialIndex];

                const bool hasColorTexture =
                    textureFileAvailable(mat, aiTextureType_DIFFUSE, modelDir) ||
                    textureFileAvailable(mat, aiTextureType_BASE_COLOR, modelDir);
                if (!hasColorTexture)
                {
                    aiColor4D c;
                    bool found = (mat->Get(AI_MATKEY_BASE_COLOR, c) == AI_SUCCESS);
                    if (!found) found = (mat->Get(AI_MATKEY_COLOR_DIFFUSE, c) == AI_SUCCESS);
                    if (found) src.materialColor = glm::vec4(c.r, c.g, c.b, 1.0f);
                }
            }

            //== 頂点カラー =====
            if (mesh->HasVertexColors(0))
            {
                for (uint32_t v = 0; v < mesh->mNumVertices; ++v)
                {
                    const aiColor4D& c = mesh->mColors[0][v];
                    if (c.r > 0.001f || c.g > 0.001f || c.b > 0.001f)
                    {
                        src.useVertexColors = true;
                        break;
                    }
                }
            }
            return src;
        }

        glm::vec4 bakedVertexColor(const MeshColorSource& src, const aiMesh* mesh,uint32_t v)
        {
            glm::vec4 c = src.materialColor;
            if (src.useVertexColors)
            {
                const aiColor4D& vc = mesh->mColors[0][v];
                c.r *= vc.r; c.g *= vc.g; c.b *= vc.b;
            }
            c.a = 1.0f;
            return c;
        }
    }

    static std::shared_ptr<MeshAsset> createBuiltinMesh(const std::string& path, ID3D11Device* device)
    {
        PrimitiveType type;
        if (!parseBuiltinMeshPath(path, type))
        {
            LOG_ERROR("MeshLoader: unknown builtin mesh '{}'", path);
            return nullptr;
        }

        const PrimitiveMeshData data = buildPrimitiveMesh(type);
        auto asset = std::make_shared<MeshAsset>();
        asset->vertices.reserve(data.vertices.size());
        for (const auto& src : data.vertices)
        {
            Vertex v{};
            v.position = src.position;
            v.color = { 1.0f,1.0f,1.0f,1.0f };
            v.uv = src.uv;
            v.normal = src.normal;
            v.tangent = src.tangent;
            v.bitangent = src.bitangent;
            asset->vertices.push_back(v);
        }

        asset->indices = data.indices;
        asset->subMeshes.push_back({ 0u,static_cast<uint32_t>(asset->indices.size()) });

        if (device)
        {
            D3D11_BUFFER_DESC vbd = {};
            vbd.ByteWidth = static_cast<UINT>(sizeof(Vertex) * asset->vertices.size());
            vbd.Usage = D3D11_USAGE_IMMUTABLE;

            vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA vData = {};
            vData.pSysMem = asset->vertices.data();
            device->CreateBuffer(&vbd, &vData, &asset->vertexBuffer);

            D3D11_BUFFER_DESC ibd = {};
            ibd.ByteWidth = static_cast<UINT>(sizeof(uint32_t) * asset->indices.size());
            ibd.Usage = D3D11_USAGE_IMMUTABLE;
            ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
            D3D11_SUBRESOURCE_DATA iData = {};
            iData.pSysMem = asset->indices.data();
            device->CreateBuffer(&ibd, &iData, &asset->indexBuffer);
        }

        LOG_INFO("MeshLoader: created builtin '{}' ({} vertices, {} indices)",
            path, asset->vertices.size(), asset->indices.size());
        return asset;
    }

std::shared_ptr<MeshAsset> loadMesh(const std::string& path, ID3D11Device* device) 
{
    if (isBuiltinMeshPath(path))
        return createBuiltinMesh(path, device);

    const auto fullPath = PathResolver::resolve(path);
    if (!std::filesystem::exists(fullPath))
    {
        LOG_ERROR("MeshLoader: file not found '{}'", path);
        return nullptr;
    }

    Assimp::Importer importer;
    const std::string fullPathUtf8 = PathResolver::toUtf8(fullPath);
    const aiScene* scene = importer.ReadFile(fullPathUtf8,
        aiProcess_Triangulate |
        aiProcess_FlipUVs |
        aiProcess_CalcTangentSpace |
        aiProcess_GenNormals 
        //|
        //aiProcess_LimitBoneWeights // １頂点当たりのボーンのリミット
        );

    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        LOG_ERROR("MeshLoader: assimp error - {}", importer.GetErrorString());
        return nullptr;
    }

    auto asset = std::make_shared<MeshAsset>();
    
    //====== ボーンの有無のチェック
    bool anyBones = false;
    for (uint32_t m = 0; m < scene->mNumMeshes; ++m)
    {
        if (scene->mMeshes[m]->mNumBones > 0) { anyBones = true; break; }
    }
    asset->hasSkeleton = anyBones;
    asset->globalInverseTransform =
        glm::inverse(aiMatToGlm(scene->mRootNode->mTransformation));

    //===== 配置するメッシュの列挙 =======
    std::vector<MeshInstance> instances;
    if (!anyBones)
    {
        const glm::mat4 unitScale =
            glm::scale(glm::mat4(1.0f), glm::vec3(fileUnitToMeter(scene)));
        collectMeshInstances(scene, scene->mRootNode, unitScale, instances);
    }
    if (instances.empty())
    {
        for (uint32_t m = 0; m < scene->mNumMeshes; ++m)
            instances.push_back({ scene->mMeshes[m],glm::mat4(1.0f) });
    }

    //====== メッシュの読み込み
    for (const MeshInstance& instance : instances) {
        const aiMesh* mesh = instance.mesh;

        const glm::mat3 linear(instance.transform);
        const float det = glm::determinant(linear);

        const glm::mat3 normalMatrix = std::abs(det) > 1e-12f
            ? glm::transpose(glm::inverse(linear))
            : linear;

        const bool mirrored = det < 0.0f;

        SubMesh sub;
        sub.indexOffset = static_cast<uint32_t>(asset->indices.size());

        uint32_t vertexBase = anyBones
            ? static_cast<uint32_t>(asset->skinnedVertices.size())
            : static_cast<uint32_t>(asset->vertices.size());

        // ボーンのWeightの一時バッファ
        std::vector<BoneWeightData> boneWeightData(mesh->mNumVertices);
        if (anyBones)
            extractBoneWeights(mesh, asset->skeleton, boneWeightData);

        const MeshColorSource colorSource = analyzeMeshColor(scene, mesh, fullPath.parent_path());

        for (uint32_t v = 0; v < mesh->mNumVertices; ++v) {
            glm::vec3 position = {
                mesh->mVertices[v].x,
                mesh->mVertices[v].y,
                mesh->mVertices[v].z};
            //-Color
            const glm::vec4 color = bakedVertexColor(colorSource, mesh, v);
            //- UV
            glm::vec2 uv = mesh->HasTextureCoords(0)
                ? glm::vec2(mesh->mTextureCoords[0][v].x,
                            mesh->mTextureCoords[0][v].y)
                :glm::vec2( 0.0f,0.0f );
            // normal
            glm::vec3 normal = mesh->HasNormals()
                ? glm::vec3(mesh->mNormals[v].x,
                            mesh->mNormals[v].y,
                            mesh->mNormals[v].z)
                :glm::vec3( 0.0f, 1.0f, 0.0f );
            // tangent / bitangent
            glm::vec3 tangent = { 1.0f,0.0f,0.0f };
            glm::vec3 bitangent = { 0.0f,0.0f,1.0f };
            if (mesh->HasTangentsAndBitangents()) {
                tangent = {
                    mesh->mTangents[v].x,
                    mesh->mTangents[v].y,
                    mesh->mTangents[v].z
                };
                bitangent = {
                    mesh->mBitangents[v].x,
                    mesh->mBitangents[v].y,
                    mesh->mBitangents[v].z
                };
            }
            position = glm::vec3(instance.transform * glm::vec4(position, 1.0f));
            normal = safeNormalize(normalMatrix * normal, glm::vec3(0.0f, 1.0f, 0.0f));
            tangent = safeNormalize(linear * tangent, glm::vec3(1.0f, 0.0f, 0.0f));
            bitangent = safeNormalize(linear * bitangent, glm::vec3(0.0f, 0.0f, 1.0f));

            if (anyBones)
            {
                SkinnedVertex sv;
                sv.position = position;
                sv.color = color;
                sv.uv = uv;
                sv.normal = normal;
                sv.tangent = tangent;
                sv.bitangent = bitangent;

                boneWeightData[v].normalize();
                sv.boneIndices = {
                    boneWeightData[v].boneIndices[0],boneWeightData[v].boneIndices[1],
                    boneWeightData[v].boneIndices[2],boneWeightData[v].boneIndices[3]
                };
                sv.boneWeights = {
                    boneWeightData[v].boneWeights[0],boneWeightData[v].boneWeights[1],
                    boneWeightData[v].boneWeights[2],boneWeightData[v].boneWeights[3]
                };

                asset->skinnedVertices.push_back(sv);
            }
            else
            {
                Vertex vert;
                vert.position = position;
                vert.color = color;
                vert.uv = uv;
                vert.normal = normal;
                vert.tangent = tangent;
                vert.bitangent = bitangent;
                asset->vertices.push_back(vert);
            }
        }

        for (uint32_t f = 0; f < mesh->mNumFaces; ++f) 
        {
            const aiFace& face = mesh->mFaces[f];
            if (face.mNumIndices != 3) continue;

            asset->indices.push_back(vertexBase + face.mIndices[0]);
            asset->indices.push_back(vertexBase + face.mIndices[mirrored ? 2 : 1]);
            asset->indices.push_back(vertexBase + face.mIndices[mirrored ? 1 : 2]);
        }
        
        sub.indexCount = static_cast<uint32_t>(asset->indices.size()) - sub.indexOffset;
        asset->subMeshes.push_back(sub);
    }
    // ボーン階層をノードツリーから構築
    if (anyBones)
    {
        buildBoneHierarchy(scene->mRootNode, asset->skeleton, -1);
    }
    
    if (device) {
        if (anyBones)
        {
            D3D11_BUFFER_DESC vbd = {};
            vbd.ByteWidth = static_cast<UINT>(sizeof(SkinnedVertex) * asset->skinnedVertices.size());
            vbd.Usage = D3D11_USAGE_IMMUTABLE;
            vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

            D3D11_SUBRESOURCE_DATA vData = {};
            vData.pSysMem = asset->skinnedVertices.data();
            device->CreateBuffer(&vbd, &vData, &asset->vertexBuffer);
        }
        else
        {
            D3D11_BUFFER_DESC vbd = {};
            vbd.ByteWidth = static_cast<UINT>(sizeof(Vertex) * asset->vertices.size());
            vbd.Usage = D3D11_USAGE_IMMUTABLE;
            vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

            D3D11_SUBRESOURCE_DATA vData = {};
            vData.pSysMem = asset->vertices.data();
            device->CreateBuffer(&vbd, &vData, &asset->vertexBuffer);
        }

        D3D11_BUFFER_DESC ibd = {};
        ibd.ByteWidth = static_cast<UINT>(sizeof(uint32_t) * asset->indices.size());
        ibd.Usage = D3D11_USAGE_IMMUTABLE;
        ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;

        D3D11_SUBRESOURCE_DATA iData = {};
        iData.pSysMem = asset->indices.data();
        device->CreateBuffer(&ibd, &iData, &asset->indexBuffer);
    }

    LOG_INFO("MeshLoader: loaded '{}' ({} vertices, {} indices,{} bones)",
        path, 
        anyBones ? 
        asset->skinnedVertices.size() : asset->vertices.size(), 
        asset->indices.size(),
        asset->skeleton.bones.size()
    );

    return asset;
}

void registerMeshLoader(ID3D11Device* device)
{
    AssetManager::get().registerLoader<MeshAsset>(
        [device](const std::string& path) {
            return loadMesh(path, device);
        }
    );
}

} // namespace FaluEngine
