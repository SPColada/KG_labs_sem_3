#pragma once
#include <DirectXMath.h>
#include <d3d12.h>
#include <wrl.h>
#include <memory>
#include <string>
#include "d3dUtil.h"

struct Vertex {
    DirectX::XMFLOAT3 Pos;
    DirectX::XMFLOAT3 Normal;
    DirectX::XMFLOAT2 TexC;
    DirectX::XMFLOAT4 Color;
};

class ObjLoader {
public:
    static std::unique_ptr<MeshGeometry> LoadObj(
        ID3D12Device* device,
        ID3D12GraphicsCommandList* cmdList,
        const std::wstring& filename);

    static void CalculateTangentBinormal(
        Vertex* vertices,
        uint32_t vertexCount,
        uint16_t* indices,
        uint32_t indexCount);
};