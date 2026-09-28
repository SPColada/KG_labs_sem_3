#include "ObjLoader.h"
#include "d3dUtil.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <unordered_map>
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

std::vector<MaterialData> ObjLoader::LoadMaterials(const std::wstring& mtlFilename)
{
    std::vector<MaterialData> materials;
    std::ifstream file(mtlFilename);
    if (!file.is_open())
    {
        OutputDebugStringW((L"Failed to open MTL file: " + mtlFilename + L"\n").c_str());
        return materials;
    }

    OutputDebugStringW((L"Loading MTL: " + mtlFilename + L"\n").c_str());

    MaterialData currentMaterial;
    bool hasCurrentMaterial = false;
    std::string line;

    while (std::getline(file, line))
    {
        size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos) continue;
        line = line.substr(start);

        if (line.empty() || line[0] == '#') continue;

        std::istringstream ss(line);
        std::string type;
        ss >> type;

        if (type == "newmtl")
        {
            if (hasCurrentMaterial)
            {
                materials.push_back(currentMaterial);
            }

            std::string name;
            std::getline(ss, name);
            size_t nstart = name.find_first_not_of(" \t");
            if (nstart != std::string::npos)
                name = name.substr(nstart);
            size_t nend = name.find_last_not_of(" \t\r\n");
            if (nend != std::string::npos)
                name = name.substr(0, nend + 1);

            currentMaterial = MaterialData();
            currentMaterial.Name = name;
            hasCurrentMaterial = true;
        }
        else if (type == "Kd")
        {
            float r, g, b;
            ss >> r >> g >> b;
            currentMaterial.DiffuseAlbedo = XMFLOAT4(r, g, b, 1.0f);
        }
        else if (type == "Ks")
        {
            float r, g, b;
            ss >> r >> g >> b;
            currentMaterial.FresnelR0 = XMFLOAT3(r, g, b);
        }
        else if (type == "Ns")
        {
            float specularPower;
            ss >> specularPower;
            currentMaterial.Roughness = 1.0f - (specularPower / 1000.0f);
            if (currentMaterial.Roughness < 0.0f) currentMaterial.Roughness = 0.0f;
            if (currentMaterial.Roughness > 1.0f) currentMaterial.Roughness = 1.0f;
        }
        else if (type == "map_Kd" || type == "map_KD")
        {
            std::string textureFile;
            std::getline(ss, textureFile);
            size_t tstart = textureFile.find_first_not_of(" \t");
            if (tstart != std::string::npos)
                textureFile = textureFile.substr(tstart);
            size_t tend = textureFile.find_last_not_of(" \t\r\n");
            if (tend != std::string::npos)
                textureFile = textureFile.substr(0, tend + 1);
            currentMaterial.DiffuseTexturePath = AnsiToWString(textureFile);
        }
        else if (type == "map_bump" || type == "map_Bump" || type == "bump" || type == "map_normal")
        {
            std::string textureFile;
            std::getline(ss, textureFile);
            size_t tstart = textureFile.find_first_not_of(" \t");
            if (tstart != std::string::npos)
                textureFile = textureFile.substr(tstart);
            size_t tend = textureFile.find_last_not_of(" \t\r\n");
            if (tend != std::string::npos)
                textureFile = textureFile.substr(0, tend + 1);
            currentMaterial.NormalTexturePath = AnsiToWString(textureFile);
        }
    }

    if (hasCurrentMaterial)
    {
        materials.push_back(currentMaterial);
    }

    OutputDebugStringW((L"Loaded " + std::to_wstring(materials.size()) + L" materials\n").c_str());
    for (const auto& mat : materials)
    {
        std::wstring name(mat.Name.begin(), mat.Name.end());
        OutputDebugStringW((L"  Material: " + name + L"\n").c_str());
    }

    return materials;
}

std::unique_ptr<MeshGeometry> ObjLoader::LoadObj(
    ID3D12Device* device,
    ID3D12GraphicsCommandList* cmdList,
    const std::wstring& filename,
    std::vector<MaterialData>& outMaterials)
{
    std::vector<XMFLOAT3> positions;
    std::vector<XMFLOAT3> normals;
    std::vector<XMFLOAT2> texCoords;
    std::vector<Vertex> allVertices;
    std::unordered_map<std::string, std::vector<uint32_t>> materialIndices;
    std::vector<std::string> materialOrder;
    std::string currentMaterial = "default";

    std::string mtlFilename = "sponza.mtl";

    std::ifstream file(filename);
    if (!file.is_open())
    {
        throw std::runtime_error("Failed to open OBJ file: " +
            std::string(filename.begin(), filename.end()));
    }

    std::wstring folder;
    size_t lastSlash = filename.find_last_of(L"\\/");
    if (lastSlash != std::wstring::npos)
    {
        folder = filename.substr(0, lastSlash + 1);
    }
    else
    {
        folder = L"./";
    }

    std::string line;
    while (std::getline(file, line))
    {
        size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos) continue;
        line = line.substr(start);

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
            texCoord.y = 1.0f - texCoord.y;
            texCoords.push_back(texCoord);
        }
        else if (type == "mtllib")
        {
            std::string mtlName;
            ss >> mtlName;
            mtlFilename = mtlName;
            OutputDebugStringW((L"Found mtllib: " + AnsiToWString(mtlFilename) + L"\n").c_str());
        }
        else if (type == "usemtl")
        {
            std::string matName;
            std::getline(ss, matName);
            size_t mstart = matName.find_first_not_of(" \t");
            if (mstart != std::string::npos)
                matName = matName.substr(mstart);
            size_t mend = matName.find_last_not_of(" \t\r\n");
            if (mend != std::string::npos)
                matName = matName.substr(0, mend + 1);

            currentMaterial = matName;
            if (materialIndices.find(currentMaterial) == materialIndices.end())
            {
                materialOrder.push_back(currentMaterial);
            }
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

                    uint32_t idx1 = static_cast<uint32_t>(allVertices.size());
                    allVertices.push_back(v1);
                    materialIndices[currentMaterial].push_back(idx1);

                    uint32_t idx2 = static_cast<uint32_t>(allVertices.size());
                    allVertices.push_back(v2);
                    materialIndices[currentMaterial].push_back(idx2);

                    uint32_t idx3 = static_cast<uint32_t>(allVertices.size());
                    allVertices.push_back(v3);
                    materialIndices[currentMaterial].push_back(idx3);
                }
            }
        }
    }

    std::vector<Vertex> finalVertices;
    std::vector<uint32_t> finalIndices;
    std::vector<std::pair<std::string, SubmeshGeometry>> drawArgs;

    UINT currentIndex = 0;
    for (const auto& matName : materialOrder)
    {
        const auto& matIdxList = materialIndices[matName];
        if (matIdxList.empty()) continue;

        SubmeshGeometry submesh;
        submesh.StartIndexLocation = currentIndex;
        submesh.IndexCount = static_cast<UINT>(matIdxList.size());
        submesh.BaseVertexLocation = 0;

        UINT baseVertex = static_cast<UINT>(finalVertices.size());
        for (uint32_t oldIdx : matIdxList)
        {
            finalIndices.push_back(baseVertex + static_cast<uint32_t>(finalVertices.size()) - baseVertex);
            finalVertices.push_back(allVertices[oldIdx]);
        }

        currentIndex += submesh.IndexCount;
        drawArgs.push_back(std::make_pair(matName, submesh));
    }

    std::wstring mtlFullPath = folder + AnsiToWString(mtlFilename);
    outMaterials = LoadMaterials(mtlFullPath);

    if (outMaterials.empty())
    {
        OutputDebugStringW(L"MTL file not found, creating default materials from submesh names\n");
        for (const auto& matName : materialOrder)
        {
            if (materialIndices[matName].empty()) continue;

            MaterialData mat;
            mat.Name = matName;
            mat.DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
            mat.FresnelR0 = XMFLOAT3(0.01f, 0.01f, 0.01f);
            mat.Roughness = 0.25f;
            mat.DiffuseTextureIndex = 0;
            outMaterials.push_back(mat);
        }
    }

    std::unique_ptr<MeshGeometry> geo = std::make_unique<MeshGeometry>();
    geo->Name = "sponza";
    geo->DrawArgs = drawArgs;

    const UINT vbByteSize = static_cast<UINT>(finalVertices.size()) * sizeof(Vertex);
    const UINT ibByteSize = static_cast<UINT>(finalIndices.size()) * sizeof(uint32_t);

    ThrowIfFailed(D3DCreateBlob(vbByteSize, &geo->VertexBufferCPU));
    CopyMemory(geo->VertexBufferCPU->GetBufferPointer(), finalVertices.data(), vbByteSize);

    ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
    CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), finalIndices.data(), ibByteSize);

    geo->VertexBufferGPU = d3dUtil::CreateDefaultBuffer(
        device,
        cmdList,
        finalVertices.data(),
        vbByteSize,
        geo->VertexBufferUploader);

    geo->IndexBufferGPU = d3dUtil::CreateDefaultBuffer(
        device,
        cmdList,
        finalIndices.data(),
        ibByteSize,
        geo->IndexBufferUploader);

    geo->VertexByteStride = sizeof(Vertex);
    geo->VertexBufferByteSize = vbByteSize;
    geo->IndexFormat = DXGI_FORMAT_R32_UINT;
    geo->IndexBufferByteSize = ibByteSize;

    return geo;
}