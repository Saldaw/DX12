// Box Demo: куб (или модель из .obj) с освещением по Фонгу.
// Управление: ЛКМ + движение мыши - вращение камеры, колесо / W,S - приближение,
//             F - каркас/заливка, Space - пауза вращения, Esc - выход.
// Запуск:     DX12Box.exe [path\to\model.obj]

#include "D3DApp.h"
#include "Geometry.h"
#include <cstdlib>

using namespace DirectX;

struct ObjectConstants
{
    XMFLOAT4X4 World;
    XMFLOAT4X4 WorldInvTranspose;
    XMFLOAT4X4 ViewProj;
    XMFLOAT4 EyePos;
    XMFLOAT4 LightDir;
    XMFLOAT4 LightColor;
    XMFLOAT4 Ambient;
    XMFLOAT4 Specular;  // rgb + степень блеска в w
};

class BoxApp : public D3DApp
{
public:
    BoxApp(HINSTANCE h, std::wstring objPath) : D3DApp(h), m_objPath(std::move(objPath)) {}

    bool Initialize() override
    {
        if (!D3DApp::Initialize())
            return false;

        ThrowIfFailed(m_cmdList->Reset(m_cmdAlloc.Get(), nullptr));

        BuildDescriptorHeaps();
        BuildConstantBuffer();
        BuildRootSignature();
        BuildShadersAndInputLayout();
        BuildGeometry();
        BuildPSOs();

        ThrowIfFailed(m_cmdList->Close());
        ID3D12CommandList* lists[] = { m_cmdList.Get() };
        m_cmdQueue->ExecuteCommandLists(1, lists);
        FlushCommandQueue();

        m_vbUploader.Reset();
        m_ibUploader.Reset();
        UpdateProj();
        return true;
    }

protected:
    void OnResize() override
    {
        D3DApp::OnResize();
        UpdateProj();
    }

    void Update(const GameTimer& timer) override
    {
        InputDevice& in = m_window.Input();

        // --- Камера (орбитальная) ---
        if (in.IsMouseDown(InputDevice::Left))
        {
            m_theta -= XMConvertToRadians(0.25f * in.MouseDX());
            m_phi -= XMConvertToRadians(0.25f * in.MouseDY());
            m_phi = std::max(0.1f, std::min(m_phi, XM_PI - 0.1f));
        }
        m_radius -= in.MouseWheel() * 0.5f;
        if (in.IsKeyDown('W')) m_radius -= 4.0f * timer.DeltaTime();
        if (in.IsKeyDown('S')) m_radius += 4.0f * timer.DeltaTime();
        m_radius = std::max(2.0f, std::min(m_radius, 50.0f));

        if (in.WasPressed('F')) m_wireframe = !m_wireframe;
        if (in.WasPressed(VK_SPACE)) m_rotate = !m_rotate;
        if (m_rotate) m_angle += timer.DeltaTime();

        float x = m_radius * sinf(m_phi) * cosf(m_theta);
        float z = m_radius * sinf(m_phi) * sinf(m_theta);
        float y = m_radius * cosf(m_phi);
        XMVECTOR eye = XMVectorSet(x, y, z, 1.0f);
        XMMATRIX view = XMMatrixLookAtLH(eye, XMVectorZero(), XMVectorSet(0, 1, 0, 0));

        XMMATRIX world = XMMatrixRotationY(m_angle) * XMMatrixRotationX(0.4f);
        XMMATRIX viewProj = view * XMLoadFloat4x4(&m_proj);
        XMMATRIX invTranspose = XMMatrixTranspose(XMMatrixInverse(nullptr, world));

        // HLSL по умолчанию column-major, поэтому матрицы транспонируем при загрузке
        ObjectConstants c;
        XMStoreFloat4x4(&c.World, XMMatrixTranspose(world));
        XMStoreFloat4x4(&c.WorldInvTranspose, XMMatrixTranspose(invTranspose));
        XMStoreFloat4x4(&c.ViewProj, XMMatrixTranspose(viewProj));
        XMStoreFloat4(&c.EyePos, eye);
        c.LightDir = { -0.5f, -0.7f, 0.6f, 0.0f };
        c.LightColor = { 1.0f, 1.0f, 0.95f, 1.0f };
        c.Ambient = { 0.18f, 0.18f, 0.22f, 1.0f };
        c.Specular = { 0.9f, 0.9f, 0.9f, 48.0f };
        m_constants->CopyData(0, c);
    }

    void Draw(const GameTimer&) override
    {
        const float clear[4] = { 0.08f, 0.09f, 0.12f, 1.0f };
        BeginFrame(m_wireframe ? m_psoWire.Get() : m_pso.Get(), clear);

        ID3D12DescriptorHeap* heaps[] = { m_cbvHeap.Get() };
        m_cmdList->SetDescriptorHeaps(1, heaps);
        m_cmdList->SetGraphicsRootSignature(m_rootSignature.Get());

        m_cmdList->IASetVertexBuffers(0, 1, &m_vbv);
        m_cmdList->IASetIndexBuffer(&m_ibv);
        m_cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        m_cmdList->SetGraphicsRootDescriptorTable(0, m_cbvHeap->GetGPUDescriptorHandleForHeapStart());
        m_cmdList->DrawIndexedInstanced(m_indexCount, 1, 0, 0, 0);

        EndFrame();
    }

private:
    void UpdateProj()
    {
        XMMATRIX p = XMMatrixPerspectiveFovLH(0.25f * XM_PI, AspectRatio(), 0.1f, 1000.0f);
        XMStoreFloat4x4(&m_proj, p);
    }

    void BuildDescriptorHeaps()
    {
        D3D12_DESCRIPTOR_HEAP_DESC d = {};
        d.NumDescriptors = 1;
        d.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        d.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;  // к ним обращаются шейдеры
        d.NodeMask = 0;
        ThrowIfFailed(m_device->CreateDescriptorHeap(&d, IID_PPV_ARGS(&m_cbvHeap)));
    }

    void BuildConstantBuffer()
    {
        m_constants = std::make_unique<UploadBuffer<ObjectConstants>>(m_device.Get(), 1);

        D3D12_CONSTANT_BUFFER_VIEW_DESC cbv = {};
        cbv.BufferLocation = m_constants->Resource()->GetGPUVirtualAddress();
        cbv.SizeInBytes = m_constants->ElementByteSize();  // кратно 256
        m_device->CreateConstantBufferView(&cbv, m_cbvHeap->GetCPUDescriptorHandleForHeapStart());
    }

    void BuildRootSignature()
    {
        // Один корневой параметр - таблица дескрипторов из одного CBV (регистр b0)
        D3D12_DESCRIPTOR_RANGE range = {};
        range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_CBV;
        range.NumDescriptors = 1;
        range.BaseShaderRegister = 0;
        range.RegisterSpace = 0;
        range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_ROOT_PARAMETER param = {};
        param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        param.DescriptorTable.NumDescriptorRanges = 1;
        param.DescriptorTable.pDescriptorRanges = &range;
        param.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        D3D12_ROOT_SIGNATURE_DESC desc = {};
        desc.NumParameters = 1;
        desc.pParameters = &param;
        desc.NumStaticSamplers = 0;
        desc.pStaticSamplers = nullptr;
        desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        ComPtr<ID3DBlob> serialized, errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1,
                                                 &serialized, &errors);
        if (errors)
            OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        ThrowIfFailed(hr);
        ThrowIfFailed(m_device->CreateRootSignature(0, serialized->GetBufferPointer(),
            serialized->GetBufferSize(), IID_PPV_ARGS(&m_rootSignature)));
    }

    void BuildShadersAndInputLayout()
    {
        m_vs = LoadShader(L"Phong", "VS", "vs_5_1");
        m_ps = LoadShader(L"Phong", "PS", "ps_5_1");

        m_inputLayout = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };
    }

    void BuildGeometry()
    {
        MeshData mesh;
//        m_objPath = L"C:\\Users\\misha\\Downloads\\DX12Box\\DX12Box\\build\\Release\\african_head.obj";

        if (m_objPath.empty() || !LoadObj(m_objPath, mesh))
        {
            if (!m_objPath.empty())
                MessageBox(nullptr, L"Не удалось загрузить .obj, рисуем куб", L"OBJ", MB_OK);
            mesh = MakeBox(1.0f);
        }

        const UINT vbSize = static_cast<UINT>(mesh.Vertices.size() * sizeof(Vertex));
        const UINT ibSize = static_cast<UINT>(mesh.Indices.size() * sizeof(uint32_t));
        m_indexCount = static_cast<UINT>(mesh.Indices.size());

        m_vertexBuffer = CreateDefaultBuffer(m_device.Get(), m_cmdList.Get(),
                                             mesh.Vertices.data(), vbSize, m_vbUploader);
        m_indexBuffer = CreateDefaultBuffer(m_device.Get(), m_cmdList.Get(),
                                            mesh.Indices.data(), ibSize, m_ibUploader);

        m_vbv.BufferLocation = m_vertexBuffer->GetGPUVirtualAddress();
        m_vbv.SizeInBytes = vbSize;
        m_vbv.StrideInBytes = sizeof(Vertex);

        m_ibv.BufferLocation = m_indexBuffer->GetGPUVirtualAddress();
        m_ibv.SizeInBytes = ibSize;
        m_ibv.Format = DXGI_FORMAT_R32_UINT;
    }

    void BuildPSOs()
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso = {};
        pso.InputLayout = { m_inputLayout.data(), static_cast<UINT>(m_inputLayout.size()) };
        pso.pRootSignature = m_rootSignature.Get();
        pso.VS = { m_vs->GetBufferPointer(), m_vs->GetBufferSize() };
        pso.PS = { m_ps->GetBufferPointer(), m_ps->GetBufferSize() };

        D3D12_RASTERIZER_DESC rs = {};
        rs.FillMode = D3D12_FILL_MODE_SOLID;
        rs.CullMode = D3D12_CULL_MODE_BACK;
        rs.FrontCounterClockwise = FALSE;  // по часовой стрелке - лицевая сторона
        rs.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
        rs.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
        rs.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
        rs.DepthClipEnable = TRUE;
        rs.MultisampleEnable = FALSE;
        rs.AntialiasedLineEnable = FALSE;
        rs.ForcedSampleCount = 0;
        rs.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
        pso.RasterizerState = rs;

        D3D12_BLEND_DESC bs = {};
        bs.AlphaToCoverageEnable = FALSE;
        bs.IndependentBlendEnable = FALSE;
        D3D12_RENDER_TARGET_BLEND_DESC rt = {};
        rt.BlendEnable = FALSE;
        rt.LogicOpEnable = FALSE;
        rt.SrcBlend = D3D12_BLEND_ONE;
        rt.DestBlend = D3D12_BLEND_ZERO;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_ZERO;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        rt.LogicOp = D3D12_LOGIC_OP_NOOP;
        rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        for (auto& r : bs.RenderTarget) r = rt;
        pso.BlendState = bs;

        D3D12_DEPTH_STENCIL_DESC ds = {};
        ds.DepthEnable = TRUE;
        ds.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        ds.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        ds.StencilEnable = FALSE;
        ds.StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK;
        ds.StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK;
        D3D12_DEPTH_STENCILOP_DESC op = { D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                                          D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS };
        ds.FrontFace = op;
        ds.BackFace = op;
        pso.DepthStencilState = ds;

        pso.SampleMask = UINT_MAX;
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = kBackBufferFormat;
        pso.DSVFormat = kDepthStencilFormat;
        pso.SampleDesc.Count = 1;
        pso.SampleDesc.Quality = 0;

        ThrowIfFailed(m_device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&m_pso)));

        pso.RasterizerState.FillMode = D3D12_FILL_MODE_WIREFRAME;
        ThrowIfFailed(m_device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&m_psoWire)));
    }

    std::wstring m_objPath;

    ComPtr<ID3D12DescriptorHeap> m_cbvHeap;
    std::unique_ptr<UploadBuffer<ObjectConstants>> m_constants;
    ComPtr<ID3D12RootSignature> m_rootSignature;

    ComPtr<ID3DBlob> m_vs, m_ps;
    std::vector<D3D12_INPUT_ELEMENT_DESC> m_inputLayout;

    ComPtr<ID3D12Resource> m_vertexBuffer, m_indexBuffer, m_vbUploader, m_ibUploader;
    D3D12_VERTEX_BUFFER_VIEW m_vbv = {};
    D3D12_INDEX_BUFFER_VIEW m_ibv = {};
    UINT m_indexCount = 0;

    ComPtr<ID3D12PipelineState> m_pso, m_psoWire;

    XMFLOAT4X4 m_proj = {};
    float m_theta = 1.5f * XM_PI;
    float m_phi = XM_PIDIV4;
    float m_radius = 6.0f;
    float m_angle = 0.0f;
    bool m_rotate = true;
    bool m_wireframe = false;
};

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, PSTR, int)
{
    try
    {
        std::wstring obj;
        if (__argc > 1)
            obj = __wargv[1];

        BoxApp app(hInstance, obj);
        if (!app.Initialize())
            return 0;
        return app.Run();
    }
    catch (const std::exception& e)
    {
        MessageBoxA(nullptr, e.what(), "Error", MB_OK | MB_ICONERROR);
        return 1;
    }
}
