#pragma once
#include <DirectXMath.h>
#include <d3d12.h>
#include <wrl.h>
#include <memory>
#include <string>
#include <vector>
#include "d3dUtil.h"

struct Vertex {
    DirectX::XMFLOAT3 Pos;
    DirectX::XMFLOAT3 Normal;
    DirectX::XMFLOAT2 TexC;
    DirectX::XMFLOAT4 Color;
};

struct MaterialData {
    std::string Name;
    DirectX::XMFLOAT4 DiffuseAlbedo = { 1.0f, 1.0f, 1.0f, 1.0f };
    DirectX::XMFLOAT3 FresnelR0 = { 0.01f, 0.01f, 0.01f };
    float Roughness = 0.25f;
    std::wstring DiffuseTexturePath;
    std::wstring NormalTexturePath;
    int DiffuseTextureIndex = -1;
    int NormalTextureIndex = -1;
};

class ObjLoader {
public:
    static std::unique_ptr<MeshGeometry> LoadObj(
        ID3D12Device* device,
        ID3D12GraphicsCommandList* cmdList,
        const std::wstring& filename,
        std::vector<MaterialData>& outMaterials);

    static std::vector<MaterialData> LoadMaterials(const std::wstring& mtlFilename);
};