#pragma warning(disable: 4267)
#include "d3dApp.h"
#include "MathHelper.h"
#include "UploadBuffer.h"
#include "DDSTextureLoader.h"
#include "ObjLoader.h"
#include <algorithm>
#include <map>

using Microsoft::WRL::ComPtr;
using namespace DirectX;
using namespace DirectX::PackedVector;

struct ObjectConstants
{
    XMFLOAT4X4 WorldViewProj = MathHelper::Identity4x4();
    XMFLOAT4X4 World = MathHelper::Identity4x4();
    XMFLOAT4X4 WorldInvTranspose = MathHelper::Identity4x4();
};

struct LightConstants
{
    XMFLOAT3 EyePosW = { 0.0f, 0.0f, -20.0f };
    XMFLOAT3 DirectionalLight[3] = {
        { 0.57735f, -0.57735f, 0.57735f },
        { -0.57735f, -0.57735f, 0.57735f },
        { 0.0f, 0.0f, -1.0f }
    };
    XMFLOAT4 DirectionalLightColor[3] = {
        { 1.0f, 1.0f, 1.0f, 1.0f },
        { 0.8f, 0.8f, 0.8f, 1.0f },
        { 0.5f, 0.5f, 0.5f, 1.0f }
    };
};

struct TextureData
{
    ComPtr<ID3D12Resource> TextureResource = nullptr;
    ComPtr<ID3D12Resource> UploadHeap = nullptr;
    D3D12_SHADER_RESOURCE_VIEW_DESC SRVDesc = {};
};

class BoxApp : public D3DApp
{
public:
    BoxApp(HINSTANCE hInstance);
    BoxApp(const BoxApp& rhs) = delete;
    BoxApp& operator=(const BoxApp& rhs) = delete;
    ~BoxApp();

    virtual bool Initialize() override;

private:
    virtual void OnResize() override;
    virtual void Update(const GameTimer& gt) override;
    virtual void Draw(const GameTimer& gt) override;
    virtual void OnMouseDown(WPARAM btnState, int x, int y) override;
    virtual void OnMouseUp(WPARAM btnState, int x, int y) override;
    virtual void OnMouseMove(WPARAM btnState, int x, int y) override;

    void BuildDescriptorHeaps();
    void BuildConstantBuffers();
    void BuildRootSignature();
    void BuildShadersAndInputLayout();
    void BuildSponzaGeometry();
    void BuildPSO();
    void BuildLighting();
    void BuildTextures();

private:
    ComPtr<ID3D12RootSignature> mRootSignature = nullptr;
    ComPtr<ID3D12DescriptorHeap> mCbvHeap = nullptr;
    ComPtr<ID3D12DescriptorHeap> mSrvHeap = nullptr;

    std::unique_ptr<UploadBuffer<ObjectConstants>> mObjectCB = nullptr;
    std::unique_ptr<UploadBuffer<MaterialConstants>> mMaterialCB = nullptr;
    std::unique_ptr<UploadBuffer<LightConstants>> mLightCB = nullptr;

    std::unique_ptr<MeshGeometry> mSponzaGeo = nullptr;

    ComPtr<ID3DBlob> mvsByteCode = nullptr;
    ComPtr<ID3DBlob> mpsByteCode = nullptr;
    std::vector<D3D12_INPUT_ELEMENT_DESC> mInputLayout;
    ComPtr<ID3D12PipelineState> mPSO = nullptr;

    XMFLOAT4X4 mWorld = MathHelper::Identity4x4();
    XMFLOAT4X4 mView = MathHelper::Identity4x4();
    XMFLOAT4X4 mProj = MathHelper::Identity4x4();

    float mTheta = 1.5f * XM_PI;
    float mPhi = XM_PIDIV4;
    float mRadius = 5.0f;

    POINT mLastMousePos = { 0, 0 };
    XMFLOAT3 mEyePos = { 0.0f, 0.0f, -20.0f };
    XMFLOAT3 mLightDir = { 0.57735f, -0.57735f, 0.57735f };

    UINT mCbvDescriptorSize = 0;
    UINT mSrvDescriptorSize = 0;

    std::vector<TextureData> mTextures;
    std::vector<MaterialData> mMaterials;
    std::map<std::string, int> mMaterialToTextureIndex;

    static const UINT MaxTextureCount = 64;
    static const UINT MaxMaterials = 32;
    static const UINT ObjectCbvIndex = 0;
    static const UINT MaterialCbvStartIndex = 1;
    static const UINT LightCbvIndex = MaterialCbvStartIndex + MaxMaterials;
    static const UINT SrvStartIndex = LightCbvIndex + 1;
};

int WINAPI WinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE hPrevInstance, _In_ LPSTR lpCmdLine, _In_ int nCmdShow)
{
#if defined(DEBUG) || defined(_DEBUG)
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    try
    {
        BoxApp theApp(hInstance);
        if (!theApp.Initialize())
            return 0;

        return theApp.Run();
    }
    catch (DxException& e)
    {
        MessageBox(nullptr, e.ToString().c_str(), L"HR Failed", MB_OK);
        return 0;
    }
}

BoxApp::BoxApp(HINSTANCE hInstance)
    : D3DApp(hInstance)
{
}

BoxApp::~BoxApp()
{
}

bool BoxApp::Initialize()
{
    if (!D3DApp::Initialize())
        return false;

    mCbvDescriptorSize = md3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    mSrvDescriptorSize = mCbvDescriptorSize;

    ThrowIfFailed(mCommandList->Reset(mDirectCmdListAlloc.Get(), nullptr));

    BuildDescriptorHeaps();
    BuildShadersAndInputLayout();
    BuildSponzaGeometry();
    BuildTextures();
    BuildConstantBuffers();
    BuildRootSignature();
    BuildLighting();
    BuildPSO();

    ThrowIfFailed(mCommandList->Close());

    ID3D12CommandList* cmdsLists[] = { mCommandList.Get() };
    mCommandQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

    FlushCommandQueue();

    return true;
}

void BoxApp::OnResize()
{
    D3DApp::OnResize();

    XMMATRIX P = XMMatrixPerspectiveFovLH(
        0.25f * MathHelper::Pi,
        AspectRatio(),
        0.1f,
        5000.0f
    );
    XMStoreFloat4x4(&mProj, P);
}

void BoxApp::Update(const GameTimer& gt)
{
    float x = mRadius * sinf(mPhi) * cosf(mTheta);
    float z = mRadius * sinf(mPhi) * sinf(mTheta);
    float y = mRadius * cosf(mPhi);

    XMVECTOR pos = XMVectorSet(x, y, z, 1.0f);
    XMVECTOR target = XMVectorZero();
    XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    XMMATRIX view = XMMatrixLookAtLH(pos, target, up);
    XMStoreFloat4x4(&mView, view);

    XMMATRIX world = XMLoadFloat4x4(&mWorld);
    XMMATRIX proj = XMLoadFloat4x4(&mProj);
    XMMATRIX worldViewProj = world * view * proj;
    XMMATRIX worldInvTranspose = MathHelper::InverseTranspose(world);

    ObjectConstants objConstants;
    XMStoreFloat4x4(&objConstants.WorldViewProj, XMMatrixTranspose(worldViewProj));
    XMStoreFloat4x4(&objConstants.World, XMMatrixTranspose(world));
    XMStoreFloat4x4(&objConstants.WorldInvTranspose, XMMatrixTranspose(worldInvTranspose));
    mObjectCB->CopyData(0, objConstants);

    LightConstants lightConstants;
    lightConstants.EyePosW = mEyePos;
    lightConstants.DirectionalLight[0] = mLightDir;
    lightConstants.DirectionalLightColor[0] = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
    lightConstants.DirectionalLight[1] = XMFLOAT3(-0.57735f, -0.57735f, 0.57735f);
    lightConstants.DirectionalLightColor[1] = XMFLOAT4(0.5f, 0.5f, 0.5f, 1.0f);
    lightConstants.DirectionalLight[2] = XMFLOAT3(0.0f, 0.0f, -1.0f);
    lightConstants.DirectionalLightColor[2] = XMFLOAT4(0.3f, 0.3f, 0.3f, 1.0f);
    mLightCB->CopyData(0, lightConstants);

    static float totalTime = 0.0f;
    totalTime += gt.DeltaTime();

    for (size_t i = 0; i < mMaterials.size(); i++)
    {
        MaterialConstants matConstants;
        matConstants.DiffuseAlbedo = mMaterials[i].DiffuseAlbedo;
        matConstants.FresnelR0 = mMaterials[i].FresnelR0;
        matConstants.Roughness = mMaterials[i].Roughness;
        matConstants.MatTransform = MathHelper::Identity4x4();
        matConstants.TextureIndex = static_cast<float>(mMaterials[i].DiffuseTextureIndex);

        if (mMaterials[i].Name == "floor" || mMaterials[i].Name == "ceiling" ||
            mMaterials[i].Name == "bricks")
        {
            matConstants.UVScale = XMFLOAT2(2.0f, 2.0f);
        }
        else
        {
            matConstants.UVScale = XMFLOAT2(1.0f, 1.0f);
        }

        if (mMaterials[i].Name == "fabric_c" || mMaterials[i].Name == "fabric_d" ||
            mMaterials[i].Name == "fabric_e" || mMaterials[i].Name == "fabric_f" ||
            mMaterials[i].Name == "fabric_g" || mMaterials[i].Name == "fabric_a")
        {
            matConstants.UVOffset = XMFLOAT2(sinf(totalTime * 0.5f) * 0.1f, 0.0f);
        }
        else
        {
            matConstants.UVOffset = XMFLOAT2(0.0f, 0.0f);
        }

        matConstants.Time = totalTime;
        mMaterialCB->CopyData(i, matConstants);
    }
}

void BoxApp::Draw(const GameTimer& gt)
{
    ThrowIfFailed(mDirectCmdListAlloc->Reset());
    ThrowIfFailed(mCommandList->Reset(mDirectCmdListAlloc.Get(), mPSO.Get()));

    mCommandList->RSSetViewports(1, &mScreenViewport);
    mCommandList->RSSetScissorRects(1, &mScissorRect);

    auto transition = CD3DX12_RESOURCE_BARRIER::Transition(CurrentBackBuffer(),
        D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    mCommandList->ResourceBarrier(1, &transition);

    mCommandList->ClearRenderTargetView(CurrentBackBufferView(), Colors::LightSteelBlue, 0, nullptr);
    mCommandList->ClearDepthStencilView(DepthStencilView(), D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

    auto cbbv = CurrentBackBufferView();
    auto dsv = DepthStencilView();
    mCommandList->OMSetRenderTargets(1, &cbbv, true, &dsv);

    ID3D12DescriptorHeap* descriptorHeaps[] = { mCbvHeap.Get() };
    mCommandList->SetDescriptorHeaps(_countof(descriptorHeaps), descriptorHeaps);

    mCommandList->SetGraphicsRootSignature(mRootSignature.Get());

    auto vbv = mSponzaGeo->VertexBufferView();
    auto ibv = mSponzaGeo->IndexBufferView();
    mCommandList->IASetVertexBuffers(0, 1, &vbv);
    mCommandList->IASetIndexBuffer(&ibv);
    mCommandList->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    CD3DX12_GPU_DESCRIPTOR_HANDLE objCbvHandle(mCbvHeap->GetGPUDescriptorHandleForHeapStart());
    objCbvHandle.Offset(ObjectCbvIndex, mCbvDescriptorSize);
    mCommandList->SetGraphicsRootDescriptorTable(0, objCbvHandle);

    CD3DX12_GPU_DESCRIPTOR_HANDLE lightCbvHandle(mCbvHeap->GetGPUDescriptorHandleForHeapStart());
    lightCbvHandle.Offset(LightCbvIndex, mCbvDescriptorSize);
    mCommandList->SetGraphicsRootDescriptorTable(2, lightCbvHandle);

    CD3DX12_GPU_DESCRIPTOR_HANDLE srvHandle(mCbvHeap->GetGPUDescriptorHandleForHeapStart());
    srvHandle.Offset(SrvStartIndex, mCbvDescriptorSize);
    mCommandList->SetGraphicsRootDescriptorTable(3, srvHandle);

    static bool firstFrame = true;
    int drawCallCount = 0;

    for (const auto& pair : mSponzaGeo->DrawArgs)
    {
        const SubmeshGeometry& submesh = pair.second;
        if (submesh.IndexCount == 0)
            continue;

        int matIndex = -1;
        int texIndex = 0;
        for (int i = 0; i < static_cast<int>(mMaterials.size()); i++)
        {
            if (mMaterials[i].Name == pair.first)
            {
                matIndex = i;
                texIndex = mMaterials[i].DiffuseTextureIndex;
                break;
            }
        }

        if (matIndex < 0)
        {
            matIndex = 0;
            texIndex = 0;
        }

        if (firstFrame)
        {
            std::wstring matName(pair.first.begin(), pair.first.end());
            OutputDebugStringW((L"DrawCall " + std::to_wstring(drawCallCount) +
                L": material='" + matName + L"', matIndex=" +
                std::to_wstring(matIndex) + L", texIndex=" +
                std::to_wstring(texIndex) + L"\n").c_str());
        }

        CD3DX12_GPU_DESCRIPTOR_HANDLE matCbvHandle(mCbvHeap->GetGPUDescriptorHandleForHeapStart());
        matCbvHandle.Offset(MaterialCbvStartIndex + matIndex, mCbvDescriptorSize);
        mCommandList->SetGraphicsRootDescriptorTable(1, matCbvHandle);

        mCommandList->DrawIndexedInstanced(
            submesh.IndexCount,
            1,
            submesh.StartIndexLocation,
            submesh.BaseVertexLocation,
            0);

        drawCallCount++;
    }

    if (firstFrame)
    {
        firstFrame = false;
    }

    OutputDebugStringW((L"Total draw calls: " + std::to_wstring(drawCallCount) + L"\n").c_str());

    transition = CD3DX12_RESOURCE_BARRIER::Transition(CurrentBackBuffer(),
        D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    mCommandList->ResourceBarrier(1, &transition);

    ThrowIfFailed(mCommandList->Close());

    ID3D12CommandList* cmdsLists[] = { mCommandList.Get() };
    mCommandQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

    ThrowIfFailed(mSwapChain->Present(0, 0));
    mCurrBackBuffer = (mCurrBackBuffer + 1) % SwapChainBufferCount;

    FlushCommandQueue();
}

void BoxApp::OnMouseDown(WPARAM btnState, int x, int y)
{
    mLastMousePos.x = x;
    mLastMousePos.y = y;
    SetCapture(mhMainWnd);
}

void BoxApp::OnMouseUp(WPARAM btnState, int x, int y)
{
    ReleaseCapture();
}

void BoxApp::OnMouseMove(WPARAM btnState, int x, int y)
{
    if ((btnState & MK_LBUTTON) != 0)
    {
        float dx = XMConvertToRadians(0.25f * static_cast<float>(x - mLastMousePos.x));
        float dy = XMConvertToRadians(0.25f * static_cast<float>(y - mLastMousePos.y));

        mTheta += dx;
        mPhi += dy;

        mPhi = MathHelper::Clamp(mPhi, 0.1f, MathHelper::Pi - 0.1f);
    }
    else if ((btnState & MK_RBUTTON) != 0)
    {
        float dx = 0.005f * static_cast<float>(x - mLastMousePos.x);
        float dy = 0.005f * static_cast<float>(y - mLastMousePos.y);

        mRadius += dx - dy;
        mRadius = MathHelper::Clamp(mRadius, 3.0f, 15.0f);
    }

    mLastMousePos.x = x;
    mLastMousePos.y = y;
}

void BoxApp::BuildDescriptorHeaps()
{
    UINT totalDescriptors = 1 + MaxMaterials + 1 + MaxTextureCount;

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.NumDescriptors = totalDescriptors;
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    heapDesc.NodeMask = 0;

    ThrowIfFailed(md3dDevice->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&mCbvHeap)));

    mSrvHeap = mCbvHeap;
}

void BoxApp::BuildConstantBuffers()
{
    mObjectCB = std::make_unique<UploadBuffer<ObjectConstants>>(md3dDevice.Get(), 1, true);
    mMaterialCB = std::make_unique<UploadBuffer<MaterialConstants>>(md3dDevice.Get(), MaxMaterials, true);
    mLightCB = std::make_unique<UploadBuffer<LightConstants>>(md3dDevice.Get(), 1, true);

    UINT objSize = d3dUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));
    UINT matSize = d3dUtil::CalcConstantBufferByteSize(sizeof(MaterialConstants));
    UINT lightSize = d3dUtil::CalcConstantBufferByteSize(sizeof(LightConstants));

    CD3DX12_CPU_DESCRIPTOR_HANDLE cpuHandle(mCbvHeap->GetCPUDescriptorHandleForHeapStart());

    D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc = {};
    cbvDesc.BufferLocation = mObjectCB->Resource()->GetGPUVirtualAddress();
    cbvDesc.SizeInBytes = objSize;
    md3dDevice->CreateConstantBufferView(&cbvDesc, cpuHandle);
    cpuHandle.Offset(1, mCbvDescriptorSize);

    for (UINT i = 0; i < MaxMaterials; i++)
    {
        cbvDesc.BufferLocation = mMaterialCB->Resource()->GetGPUVirtualAddress() + i * matSize;
        cbvDesc.SizeInBytes = matSize;
        md3dDevice->CreateConstantBufferView(&cbvDesc, cpuHandle);
        cpuHandle.Offset(1, mCbvDescriptorSize);
    }

    cbvDesc.BufferLocation = mLightCB->Resource()->GetGPUVirtualAddress();
    cbvDesc.SizeInBytes = lightSize;
    md3dDevice->CreateConstantBufferView(&cbvDesc, cpuHandle);
    cpuHandle.Offset(1, mCbvDescriptorSize);
}

void BoxApp::BuildRootSignature()
{
    CD3DX12_ROOT_PARAMETER slotRootParameter[5];

    CD3DX12_DESCRIPTOR_RANGE cbvTable0;
    cbvTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);
    slotRootParameter[0].InitAsDescriptorTable(1, &cbvTable0);

    CD3DX12_DESCRIPTOR_RANGE cbvTable1;
    cbvTable1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 1);
    slotRootParameter[1].InitAsDescriptorTable(1, &cbvTable1);

    CD3DX12_DESCRIPTOR_RANGE cbvTable2;
    cbvTable2.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 2);
    slotRootParameter[2].InitAsDescriptorTable(1, &cbvTable2);

    CD3DX12_DESCRIPTOR_RANGE srvTable;
    srvTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 44, 0, 0);
    slotRootParameter[3].InitAsDescriptorTable(1, &srvTable);

    slotRootParameter[4].InitAsConstants(1, 3, 0);

    CD3DX12_STATIC_SAMPLER_DESC sampler(0, D3D12_FILTER_ANISOTROPIC);

    CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(5, slotRootParameter, 1, &sampler,
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

    ComPtr<ID3DBlob> serializedRootSig = nullptr;
    ComPtr<ID3DBlob> errorBlob = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
        serializedRootSig.GetAddressOf(), errorBlob.GetAddressOf());

    if (errorBlob)
        OutputDebugStringA((char*)errorBlob->GetBufferPointer());

    ThrowIfFailed(hr);

    ThrowIfFailed(md3dDevice->CreateRootSignature(
        0,
        serializedRootSig->GetBufferPointer(),
        serializedRootSig->GetBufferSize(),
        IID_PPV_ARGS(&mRootSignature)));
}

void BoxApp::BuildShadersAndInputLayout()
{
    mvsByteCode = d3dUtil::CompileShader(L"Shaders\\lighting.hlsl", nullptr, "VS", "vs_5_1");
    mpsByteCode = d3dUtil::CompileShader(L"Shaders\\lighting.hlsl", nullptr, "PS", "ps_5_1");

    mInputLayout =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
    };
}

void BoxApp::BuildSponzaGeometry()
{
    std::vector<std::wstring> paths = {
        L"Sponza\\sponza.obj",
        L"../Sponza\\sponza.obj",
        L"../../Sponza\\sponza.obj"
    };

    for (const auto& path : paths)
    {
        try
        {
            mSponzaGeo = ObjLoader::LoadObj(md3dDevice.Get(), mCommandList.Get(), path, mMaterials);
            if (mSponzaGeo)
            {
                OutputDebugStringW((L"Loaded model with " + std::to_wstring(mMaterials.size()) + L" materials\n").c_str());
                return;
            }
        }
        catch (std::exception& e) {
            OutputDebugStringA(e.what());
            continue;
        }
    }

    throw std::runtime_error("Failed to load Sponza model!");
}

void BoxApp::BuildLighting()
{
    mEyePos = XMFLOAT3(0.0f, 0.0f, -20.0f);
    mLightDir = XMFLOAT3(0.57735f, -0.57735f, 0.57735f);
}

void BoxApp::BuildPSO()
{
    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
    ZeroMemory(&psoDesc, sizeof(psoDesc));

    psoDesc.InputLayout = { mInputLayout.data(), (UINT)mInputLayout.size() };
    psoDesc.pRootSignature = mRootSignature.Get();
    psoDesc.VS = {
        reinterpret_cast<BYTE*>(mvsByteCode->GetBufferPointer()),
        mvsByteCode->GetBufferSize()
    };
    psoDesc.PS = {
        reinterpret_cast<BYTE*>(mpsByteCode->GetBufferPointer()),
        mpsByteCode->GetBufferSize()
    };
    psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
    psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
    psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
    psoDesc.SampleMask = UINT_MAX;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = mBackBufferFormat;
    psoDesc.SampleDesc.Count = m4xMsaaState ? 4 : 1;
    psoDesc.SampleDesc.Quality = m4xMsaaState ? (m4xMsaaQuality - 1) : 0;
    psoDesc.DSVFormat = mDepthStencilFormat;

    ThrowIfFailed(md3dDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&mPSO)));
}

void BoxApp::BuildTextures()
{
    std::vector<std::wstring> textureFiles = {
        L"sponza_bricks_a_diff.dds",
        L"sponza_arch_diff.dds",
        L"sponza_ceiling_a_diff.dds",
        L"sponza_column_a_diff.dds",
        L"sponza_column_b_diff.dds",
        L"sponza_column_c_diff.dds",
        L"sponza_curtain_diff.dds",
        L"sponza_curtain_blue_diff.dds",
        L"sponza_curtain_green_diff.dds",
        L"sponza_details_diff.dds",
        L"sponza_fabric_blue_diff.dds",
        L"sponza_fabric_diff.dds",
        L"sponza_fabric_green_diff.dds",
        L"sponza_flagpole_diff.dds",
        L"sponza_floor_a_diff.dds",
        L"sponza_roof_diff.dds",
        L"sponza_thorn_diff.dds",
        L"background.dds",
        L"chain_texture.dds",
        L"lion.dds",
        L"vase_dif.dds",
        L"vase_hanging.dds",
        L"vase_plant.dds",
        L"vase_round.dds",
        L"lion_ddn.dds",
        L"sponza_bricks_a_ddn.dds",
        L"sponza_arch_ddn.dds",
        L"sponza_ceiling_a_ddn.dds",
        L"sponza_column_a_ddn.dds",
        L"sponza_column_b_ddn.dds",
        L"sponza_column_c_ddn.dds",
        L"sponza_curtain_ddn.dds",
        L"sponza_details_ddn.dds",
        L"sponza_fabric_ddn.dds",
        L"sponza_flagpole_ddn.dds",
        L"sponza_floor_a_ddn.dds",
        L"sponza_roof_ddn.dds",
        L"sponza_thorn_ddn.dds",
        L"background_ddn.dds",
        L"chain_texture_ddn.dds",
        L"vase_ddn.dds",
        L"vase_hanging_ddn.dds",
        L"vase_round_ddn.dds"
    };

    CD3DX12_CPU_DESCRIPTOR_HANDLE cpuHandle(mCbvHeap->GetCPUDescriptorHandleForHeapStart());
    cpuHandle.Offset(SrvStartIndex, mCbvDescriptorSize);

    UINT loadedCount = 0;
    mMaterialToTextureIndex.clear();

    for (const auto& texFile : textureFiles)
    {
        TextureData texData = {};
        std::wstring fullPath = L"textures/" + texFile;

        HRESULT hr = CreateDDSTextureFromFile12(
            md3dDevice.Get(),
            mCommandList.Get(),
            fullPath.c_str(),
            texData.TextureResource,
            texData.UploadHeap
        );

        if (SUCCEEDED(hr) && texData.TextureResource != nullptr)
        {
            D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
            srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            srvDesc.Format = texData.TextureResource->GetDesc().Format;
            srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Texture2D.MipLevels = texData.TextureResource->GetDesc().MipLevels;
            srvDesc.Texture2D.MostDetailedMip = 0;
            srvDesc.Texture2D.ResourceMinLODClamp = 0.0f;

            md3dDevice->CreateShaderResourceView(
                texData.TextureResource.Get(),
                &srvDesc,
                cpuHandle
            );

            texData.SRVDesc = srvDesc;
            mTextures.push_back(texData);

            std::string texName(texFile.begin(), texFile.end());
            size_t dotPos = texName.find_last_of('.');
            if (dotPos != std::string::npos)
                texName = texName.substr(0, dotPos);

            mMaterialToTextureIndex[texName] = loadedCount;

            std::wstring texNameW(texName.begin(), texName.end());
            OutputDebugStringW((L"Texture '" + texNameW + L"' -> index " +
                std::to_wstring(loadedCount) + L"\n").c_str());

            cpuHandle.Offset(1, mSrvDescriptorSize);
            loadedCount++;
        }
        else
        {
            OutputDebugStringW((L"Failed to load: " + fullPath + L"\n").c_str());
        }
    }

    OutputDebugStringW((L"Loaded " + std::to_wstring(loadedCount) + L" of " +
        std::to_wstring(textureFiles.size()) + L" textures\n").c_str());

    std::map<std::string, int> materialTextureMap = {
        {"bricks", 0},
        {"arch", 1},
        {"ceiling", 2},
        {"column_a", 3},
        {"column_b", 4},
        {"column_c", 5},
        {"fabric_c", 6},
        {"fabric_g", 7},
        {"fabric_f", 8},
        {"details", 9},
        {"fabric_d", 10},
        {"fabric_a", 11},
        {"fabric_e", 12},
        {"flagpole", 13},
        {"floor", 14},
        {"roof", 15},
        {"leaf", 16},
        {"Material__298", 17},
        {"chain", 18},
        {"Material__25", 19},
        {"vase", 20},
        {"vase_hanging", 21},
        {"Material__57", 22},
        {"vase_round", 23}
    };

    for (auto& mat : mMaterials)
    {
        if (materialTextureMap.find(mat.Name) != materialTextureMap.end())
        {
            mat.DiffuseTextureIndex = materialTextureMap[mat.Name];
            std::wstring matName(mat.Name.begin(), mat.Name.end());
            OutputDebugStringW((L"Material '" + matName + L"' -> texture index " +
                std::to_wstring(mat.DiffuseTextureIndex) + L"\n").c_str());
        }
        else
        {
            mat.DiffuseTextureIndex = 0;
            std::wstring matName(mat.Name.begin(), mat.Name.end());
            OutputDebugStringW((L"Material '" + matName + L"' -> default texture (bricks)\n").c_str());
        }
    }
}