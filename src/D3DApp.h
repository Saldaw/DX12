#pragma once
#include "D3DUtil.h"
#include "GameTimer.h"
#include "Window.h"

// Базовый фреймворк: окно, устройство, очередь команд, SwapChain, RTV/DSV, Viewport/Scissor.
class D3DApp
{
public:
    explicit D3DApp(HINSTANCE hInstance);
    virtual ~D3DApp();

    virtual bool Initialize();
    int Run();

protected:
    virtual void OnResize();                         // пересоздаёт буферы и вьюпорт
    virtual void Update(const GameTimer& timer) = 0;
    virtual void Draw(const GameTimer& timer) = 0;

    // Общая часть кадра: сброс списка, барьеры, очистка, установка RT.
    void BeginFrame(ID3D12PipelineState* pso, const float clearColor[4]);
    void EndFrame();                                 // барьер, Close, Execute, Present, Flush

    void FlushCommandQueue();

    ID3D12Resource* CurrentBackBuffer() const { return m_swapChainBuffer[m_currBackBuffer].Get(); }
    D3D12_CPU_DESCRIPTOR_HANDLE CurrentBackBufferView() const;
    D3D12_CPU_DESCRIPTOR_HANDLE DepthStencilView() const;
    float AspectRatio() const { return static_cast<float>(m_width) / static_cast<float>(m_height); }

    void CalculateFrameStats();
    void InitD3D();
    void CreateCommandObjects();
    void CreateSwapChain();
    void CreateRtvAndDsvDescriptorHeaps();

    static constexpr int kSwapChainBufferCount = 2;
    static constexpr DXGI_FORMAT kBackBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
    static constexpr DXGI_FORMAT kDepthStencilFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

    HINSTANCE m_hInstance;
    Window m_window;
    GameTimer m_timer;
    std::wstring m_title = L"DX12 Box";
    int m_width = 1280, m_height = 720;

    bool m_active = true;
    bool m_minimized = false;

    ComPtr<IDXGIFactory4> m_factory;
    ComPtr<IDXGISwapChain> m_swapChain;
    ComPtr<ID3D12Device> m_device;

    ComPtr<ID3D12Fence> m_fence;
    UINT64 m_fenceValue = 0;

    ComPtr<ID3D12CommandQueue> m_cmdQueue;
    ComPtr<ID3D12CommandAllocator> m_cmdAlloc;
    ComPtr<ID3D12GraphicsCommandList> m_cmdList;

    ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
    ComPtr<ID3D12DescriptorHeap> m_dsvHeap;
    UINT m_rtvDescriptorSize = 0;
    UINT m_dsvDescriptorSize = 0;
    UINT m_cbvSrvUavDescriptorSize = 0;

    int m_currBackBuffer = 0;
    ComPtr<ID3D12Resource> m_swapChainBuffer[kSwapChainBufferCount];
    ComPtr<ID3D12Resource> m_depthStencilBuffer;

    D3D12_VIEWPORT m_viewport = {};
    D3D12_RECT m_scissorRect = {};
};
