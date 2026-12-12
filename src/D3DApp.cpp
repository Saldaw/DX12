#include "D3DApp.h"

D3DApp::D3DApp(HINSTANCE hInstance) : m_hInstance(hInstance) {}

D3DApp::~D3DApp()
{
    if (m_device && m_cmdQueue)
        FlushCommandQueue();
}

bool D3DApp::Initialize()
{
    m_window.OnResize = [this](int w, int h, UINT type)
    {
        if (type == SIZE_MINIMIZED)
        {
            m_minimized = true;
            return;
        }
        m_minimized = false;
        m_width = w;
        m_height = h;
        if (m_device && w > 0 && h > 0)
            OnResize();
    };
    m_window.OnActivate = [this](bool active)
    {
        m_active = active;
        if (active) m_timer.Start(); else m_timer.Stop();
    };

    if (!m_window.Init(m_hInstance, m_width, m_height, m_title, SW_SHOW))
        return false;

    InitD3D();
    OnResize();
    return true;
}

void D3DApp::InitD3D()
{
    UINT factoryFlags = 0;
#if defined(_DEBUG)
    {
        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))
            debug->EnableDebugLayer();
        factoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
    }
#endif
    ThrowIfFailed(CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&m_factory)));

    // Аппаратное устройство, а при неудаче - WARP
    HRESULT hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&m_device));
    if (FAILED(hr))
    {
        ComPtr<IDXGIAdapter> warp;
        ThrowIfFailed(m_factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)));
        ThrowIfFailed(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_device)));
    }

    ThrowIfFailed(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)));

    m_rtvDescriptorSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    m_dsvDescriptorSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    m_cbvSrvUavDescriptorSize =
        m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    CreateCommandObjects();
    CreateSwapChain();
    CreateRtvAndDsvDescriptorHeaps();
}

void D3DApp::CreateCommandObjects()
{
    D3D12_COMMAND_QUEUE_DESC qd = {};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    qd.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    ThrowIfFailed(m_device->CreateCommandQueue(&qd, IID_PPV_ARGS(&m_cmdQueue)));

    ThrowIfFailed(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                   IID_PPV_ARGS(&m_cmdAlloc)));
    ThrowIfFailed(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_cmdAlloc.Get(),
                                              nullptr, IID_PPV_ARGS(&m_cmdList)));
    // Список создаётся открытым - закрываем, перед использованием вызываем Reset
    m_cmdList->Close();
}

void D3DApp::CreateSwapChain()
{
    m_swapChain.Reset();

    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferDesc.Width = m_width;
    sd.BufferDesc.Height = m_height;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferDesc.Format = kBackBufferFormat;
    sd.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
    sd.BufferDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = kSwapChainBufferCount;
    sd.OutputWindow = m_window.Handle();
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

    // SwapChain привязан к очереди команд
    ThrowIfFailed(m_factory->CreateSwapChain(m_cmdQueue.Get(), &sd, &m_swapChain));
}

void D3DApp::CreateRtvAndDsvDescriptorHeaps()
{
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc = {};
    rtvDesc.NumDescriptors = kSwapChainBufferCount;
    rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    rtvDesc.NodeMask = 0;
    ThrowIfFailed(m_device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&m_rtvHeap)));

    D3D12_DESCRIPTOR_HEAP_DESC dsvDesc = {};
    dsvDesc.NumDescriptors = 1;
    dsvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    dsvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    dsvDesc.NodeMask = 0;
    ThrowIfFailed(m_device->CreateDescriptorHeap(&dsvDesc, IID_PPV_ARGS(&m_dsvHeap)));
}

D3D12_CPU_DESCRIPTOR_HANDLE D3DApp::CurrentBackBufferView() const
{
    D3D12_CPU_DESCRIPTOR_HANDLE h = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(m_currBackBuffer) * m_rtvDescriptorSize;
    return h;
}

D3D12_CPU_DESCRIPTOR_HANDLE D3DApp::DepthStencilView() const
{
    return m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
}

void D3DApp::OnResize()
{
    // Все ссылки на старые буферы должны быть отпущены, а GPU - закончить работу
    FlushCommandQueue();
    ThrowIfFailed(m_cmdList->Reset(m_cmdAlloc.Get(), nullptr));

    for (int i = 0; i < kSwapChainBufferCount; ++i)
        m_swapChainBuffer[i].Reset();
    m_depthStencilBuffer.Reset();

    ThrowIfFailed(m_swapChain->ResizeBuffers(kSwapChainBufferCount, m_width, m_height,
        kBackBufferFormat, DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH));
    m_currBackBuffer = 0;

    // RTV для каждого бэкбуфера
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (UINT i = 0; i < kSwapChainBufferCount; ++i)
    {
        ThrowIfFailed(m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_swapChainBuffer[i])));
        m_device->CreateRenderTargetView(m_swapChainBuffer[i].Get(), nullptr, rtv);
        rtv.ptr += m_rtvDescriptorSize;
    }

    // Буфер глубины/трафарета
    D3D12_RESOURCE_DESC ds = {};
    ds.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    ds.Alignment = 0;
    ds.Width = m_width;
    ds.Height = m_height;
    ds.DepthOrArraySize = 1;
    ds.MipLevels = 1;
    ds.Format = kDepthStencilFormat;
    ds.SampleDesc.Count = 1;
    ds.SampleDesc.Quality = 0;
    ds.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    ds.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE clear = {};
    clear.Format = kDepthStencilFormat;
    clear.DepthStencil.Depth = 1.0f;
    clear.DepthStencil.Stencil = 0;

    D3D12_HEAP_PROPERTIES hp = HeapProps(D3D12_HEAP_TYPE_DEFAULT);
    ThrowIfFailed(m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &ds,
        D3D12_RESOURCE_STATE_COMMON, &clear, IID_PPV_ARGS(&m_depthStencilBuffer)));

    m_device->CreateDepthStencilView(m_depthStencilBuffer.Get(), nullptr, DepthStencilView());

    D3D12_RESOURCE_BARRIER b = TransitionBarrier(m_depthStencilBuffer.Get(),
        D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    m_cmdList->ResourceBarrier(1, &b);

    ThrowIfFailed(m_cmdList->Close());
    ID3D12CommandList* lists[] = { m_cmdList.Get() };
    m_cmdQueue->ExecuteCommandLists(1, lists);
    FlushCommandQueue();

    // Viewport и Scissor
    m_viewport.TopLeftX = 0;
    m_viewport.TopLeftY = 0;
    m_viewport.Width = static_cast<float>(m_width);
    m_viewport.Height = static_cast<float>(m_height);
    m_viewport.MinDepth = 0.0f;
    m_viewport.MaxDepth = 1.0f;
    m_scissorRect = { 0, 0, m_width, m_height };
}

void D3DApp::FlushCommandQueue()
{
    uint64_t fenceValue = ++m_fenceValue;
    ThrowIfFailed(m_cmdQueue->Signal(m_fence.Get(), fenceValue));
    if (m_fence->GetCompletedValue() < fenceValue)
    {
        HANDLE ev = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        ThrowIfFailed(m_fence->SetEventOnCompletion(fenceValue, ev));
        WaitForSingleObject(ev, INFINITE);
        CloseHandle(ev);
    }
}

void D3DApp::BeginFrame(ID3D12PipelineState* pso, const float clearColor[4])
{
    // GPU закончил прошлый кадр (Flush в EndFrame) - аллокатор можно сбросить
    ThrowIfFailed(m_cmdAlloc->Reset());
    ThrowIfFailed(m_cmdList->Reset(m_cmdAlloc.Get(), pso));

    m_cmdList->RSSetViewports(1, &m_viewport);
    m_cmdList->RSSetScissorRects(1, &m_scissorRect);

    D3D12_RESOURCE_BARRIER b = TransitionBarrier(CurrentBackBuffer(),
        D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    m_cmdList->ResourceBarrier(1, &b);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = CurrentBackBufferView();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = DepthStencilView();
    m_cmdList->ClearRenderTargetView(rtv, clearColor, 0, nullptr);
    m_cmdList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                                     1.0f, 0, 0, nullptr);
    m_cmdList->OMSetRenderTargets(1, &rtv, TRUE, &dsv);
}

void D3DApp::EndFrame()
{
    D3D12_RESOURCE_BARRIER b = TransitionBarrier(CurrentBackBuffer(),
        D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    m_cmdList->ResourceBarrier(1, &b);

    ThrowIfFailed(m_cmdList->Close());
    ID3D12CommandList* lists[] = { m_cmdList.Get() };
    m_cmdQueue->ExecuteCommandLists(1, lists);

    ThrowIfFailed(m_swapChain->Present(0, 0));
    m_currBackBuffer = (m_currBackBuffer + 1) % kSwapChainBufferCount;

    FlushCommandQueue();
}

int D3DApp::Run()
{
    m_timer.Reset();
    while (m_window.ProcessMessages())
    {
        m_timer.Tick();
        if (m_active && !m_minimized)
        {
            CalculateFrameStats();
            Update(m_timer);
            Draw(m_timer);
        }
        else
        {
            Sleep(100);
        }
        m_window.Input().EndFrame();
    }
    return 0;
}

void D3DApp::CalculateFrameStats()
{
    static int frameCnt = 0;
    static float timeElapsed = 0.0f;
    ++frameCnt;
    if (m_timer.TotalTime() - timeElapsed >= 1.0f)
    {
        float fps = static_cast<float>(frameCnt);
        float mspf = 1000.0f / fps;
        m_window.SetTitle(m_title + L"    fps: " + std::to_wstring(static_cast<int>(fps)) +
                          L"   mspf: " + std::to_wstring(mspf));
        frameCnt = 0;
        timeElapsed += 1.0f;
    }
}
