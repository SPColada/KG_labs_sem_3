#include "ObjLoader.h"
#include "d3dUtil.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <map>
#include <algorithm>
#include <DirectXMath.h>

using namespace DirectX;

static std::tuple<int, int, int> parseIndex(const std::string& token)
{
    size_t pos1 = token.find('/');
    if (pos1 == std::string::npos) {
        return std::make_tuple(std::stoi(token) - 1, -1, -1);
    }
    size_t pos2 = token.find('/', pos1 + 1);
    if (pos2 == std::string::npos) {
        return std::make_tuple(
            std::stoi(token.substr(0, pos1)) - 1,
            std::stoi(token.substr(pos1 + 1)) - 1,
            -1);
    }
    return std::make_tuple(
        std::stoi(token.substr(0, pos1)) - 1,
        std::stoi(token.substr(pos1 + 1, pos2 - pos1 - 1)) - 1,
        std::stoi(token.substr(pos2 + 1)) - 1);
}

std::unique_ptr<MeshGeometry> ObjLoader::LoadObj(
    ID3D12Device* device,
    ID3D12GraphicsCommandList* cmdList,
    const std::wstring& filename)
{
    std::vector<XMFLOAT3> positions;
    std::vector<XMFLOAT3> normals;
    std::vector<XMFLOAT2> texCoords;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    std::ifstream file(filename);
    if (!file.is_open())
    {
        throw std::runtime_error("Failed to open OBJ file: " +
            std::string(filename.begin(), filename.end()));
    }

    std::string line;
    while (std::getline(file, line))
    {
        if (line.empty()) continue;

        std::istringstream ss(line);
        std::string type;
        ss >> type;

        if (type == "v")
        {
            XMFLOAT3 pos;
            ss >> pos.x >> pos.y >> pos.z;
            positions.push_back(pos);
        }
        else if (type == "vn")
        {
            XMFLOAT3 normal;
            ss >> normal.x >> normal.y >> normal.z;
            normals.push_back(normal);
        }
        else if (type == "vt")
        {
            XMFLOAT2 texCoord;
            ss >> texCoord.x >> texCoord.y;
            texCoords.push_back(texCoord);
        }
        else if (type == "f")
        {
            std::string face;
            std::vector<std::string> faceParts;
            while (ss >> face)
            {
                faceParts.push_back(face);
            }

            if (faceParts.size() >= 3)
            {
                for (size_t i = 1; i < faceParts.size() - 1; ++i)
                {
                    auto indices1 = parseIndex(faceParts[0]);
                    auto indices2 = parseIndex(faceParts[i]);
                    auto indices3 = parseIndex(faceParts[i + 1]);

                    int v1Idx = std::get<0>(indices1);
                    int t1Idx = std::get<1>(indices1);
                    int n1Idx = std::get<2>(indices1);

                    int v2Idx = std::get<0>(indices2);
                    int t2Idx = std::get<1>(indices2);
                    int n2Idx = std::get<2>(indices2);

                    int v3Idx = std::get<0>(indices3);
                    int t3Idx = std::get<1>(indices3);
                    int n3Idx = std::get<2>(indices3);

                    Vertex v1, v2, v3;

                    v1.Pos = (v1Idx >= 0 && v1Idx < (int)positions.size()) ? positions[v1Idx] : XMFLOAT3(0, 0, 0);
                    v1.Normal = (n1Idx >= 0 && n1Idx < (int)normals.size()) ? normals[n1Idx] : XMFLOAT3(0, 1, 0);
                    v1.TexC = (t1Idx >= 0 && t1Idx < (int)texCoords.size()) ? texCoords[t1Idx] : XMFLOAT2(0, 0);
                    v1.Color = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);

                    v2.Pos = (v2Idx >= 0 && v2Idx < (int)positions.size()) ? positions[v2Idx] : XMFLOAT3(0, 0, 0);
                    v2.Normal = (n2Idx >= 0 && n2Idx < (int)normals.size()) ? normals[n2Idx] : XMFLOAT3(0, 1, 0);
                    v2.TexC = (t2Idx >= 0 && t2Idx < (int)texCoords.size()) ? texCoords[t2Idx] : XMFLOAT2(0, 0);
                    v2.Color = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);

                    v3.Pos = (v3Idx >= 0 && v3Idx < (int)positions.size()) ? positions[v3Idx] : XMFLOAT3(0, 0, 0);
                    v3.Normal = (n3Idx >= 0 && n3Idx < (int)normals.size()) ? normals[n3Idx] : XMFLOAT3(0, 1, 0);
                    v3.TexC = (t3Idx >= 0 && t3Idx < (int)texCoords.size()) ? texCoords[t3Idx] : XMFLOAT2(0, 0);
                    v3.Color = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);

                    uint32_t idx1 = static_cast<uint32_t>(vertices.size());
                    vertices.push_back(v1);
                    indices.push_back(idx1);

                    uint32_t idx2 = static_cast<uint32_t>(vertices.size());
                    vertices.push_back(v2);
                    indices.push_back(idx2);

                    uint32_t idx3 = static_cast<uint32_t>(vertices.size());
                    vertices.push_back(v3);
                    indices.push_back(idx3);
                }
            }
        }
    }

    std::unique_ptr<MeshGeometry> geo = std::make_unique<MeshGeometry>();
    geo->Name = "sponza";

    const UINT vbByteSize = static_cast<UINT>(vertices.size()) * sizeof(Vertex);
    const UINT ibByteSize = static_cast<UINT>(indices.size()) * sizeof(uint32_t);

    ThrowIfFailed(D3DCreateBlob(vbByteSize, &geo->VertexBufferCPU));
    CopyMemory(geo->VertexBufferCPU->GetBufferPointer(), vertices.data(), vbByteSize);

    ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
    CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), indices.data(), ibByteSize);

    geo->VertexBufferGPU = d3dUtil::CreateDefaultBuffer(
        device,
        cmdList,
        vertices.data(),
        vbByteSize,
        geo->VertexBufferUploader);

    geo->IndexBufferGPU = d3dUtil::CreateDefaultBuffer(
        device,
        cmdList,
        indices.data(),
        ibByteSize,
        geo->IndexBufferUploader);

    geo->VertexByteStride = sizeof(Vertex);
    geo->VertexBufferByteSize = vbByteSize;
    geo->IndexFormat = DXGI_FORMAT_R32_UINT;
    geo->IndexBufferByteSize = ibByteSize;

    SubmeshGeometry submesh;
    submesh.IndexCount = static_cast<UINT>(indices.size());
    submesh.StartIndexLocation = 0;
    submesh.BaseVertexLocation = 0;
    geo->DrawArgs["sponza"] = submesh;

    return geo;
}

void ObjLoader::CalculateTangentBinormal(
    Vertex* vertices,
    uint32_t vertexCount,
    uint16_t* indices,
    uint32_t indexCount)
{
}