#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <wrl.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;

inline void ThrowIfFailed(HRESULT hr)
{
    if (FAILED(hr))
    {
        char buf[64];
        sprintf_s(buf, "HRESULT failed: 0x%08X", static_cast<unsigned>(hr));
        throw std::runtime_error(buf);
    }
}

// Размер константного буфера должен быть кратен 256 байтам
inline UINT CalcConstantBufferByteSize(UINT size) { return (size + 255) & ~255u; }

inline std::wstring ExeDir()
{
    wchar_t path[MAX_PATH] = {};
    GetModuleFileName(nullptr, path, MAX_PATH);
    std::wstring s(path);
    return s.substr(0, s.find_last_of(L"\\/") + 1);
}

// --- Мини-замена d3dx12.h ---

inline D3D12_HEAP_PROPERTIES HeapProps(D3D12_HEAP_TYPE type)
{
    D3D12_HEAP_PROPERTIES p = {};
    p.Type = type;
    p.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    p.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
    p.CreationNodeMask = 1;
    p.VisibleNodeMask = 1;
    return p;
}

inline D3D12_RESOURCE_DESC BufferDesc(UINT64 size)
{
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Alignment = 0;
    d.Width = size;
    d.Height = 1;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.Format = DXGI_FORMAT_UNKNOWN;
    d.SampleDesc.Count = 1;
    d.SampleDesc.Quality = 0;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    d.Flags = D3D12_RESOURCE_FLAG_NONE;
    return d;
}

inline D3D12_RESOURCE_BARRIER TransitionBarrier(ID3D12Resource* res,
                                                D3D12_RESOURCE_STATES before,
                                                D3D12_RESOURCE_STATES after)
{
    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    b.Transition.pResource = res;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    return b;
}

// Создаёт буфер в DEFAULT куче и копирует в него данные через UPLOAD буфер.
// uploader должен жить, пока GPU не выполнит копирование.
inline ComPtr<ID3D12Resource> CreateDefaultBuffer(ID3D12Device* device,
                                                  ID3D12GraphicsCommandList* cmdList,
                                                  const void* data, UINT64 byteSize,
                                                  ComPtr<ID3D12Resource>& uploader)
{
    ComPtr<ID3D12Resource> defaultBuffer;
    D3D12_HEAP_PROPERTIES hpDefault = HeapProps(D3D12_HEAP_TYPE_DEFAULT);
    D3D12_HEAP_PROPERTIES hpUpload = HeapProps(D3D12_HEAP_TYPE_UPLOAD);
    D3D12_RESOURCE_DESC desc = BufferDesc(byteSize);

    ThrowIfFailed(device->CreateCommittedResource(&hpDefault, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&defaultBuffer)));
    ThrowIfFailed(device->CreateCommittedResource(&hpUpload, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploader)));

    void* mapped = nullptr;
    D3D12_RANGE noRead = { 0, 0 };
    ThrowIfFailed(uploader->Map(0, &noRead, &mapped));
    std::memcpy(mapped, data, static_cast<size_t>(byteSize));
    uploader->Unmap(0, nullptr);

    cmdList->CopyBufferRegion(defaultBuffer.Get(), 0, uploader.Get(), 0, byteSize);
    D3D12_RESOURCE_BARRIER b = TransitionBarrier(defaultBuffer.Get(),
        D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_GENERIC_READ);
    cmdList->ResourceBarrier(1, &b);
    return defaultBuffer;
}

// Upload-буфер для констант, постоянно отображённый в память CPU.
template <typename T>
class UploadBuffer
{
public:
    UploadBuffer(ID3D12Device* device, UINT elementCount)
    {
        m_elementByteSize = CalcConstantBufferByteSize(sizeof(T));
        D3D12_HEAP_PROPERTIES hp = HeapProps(D3D12_HEAP_TYPE_UPLOAD);
        D3D12_RESOURCE_DESC desc = BufferDesc(UINT64(m_elementByteSize) * elementCount);
        ThrowIfFailed(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_buffer)));
        ThrowIfFailed(m_buffer->Map(0, nullptr, reinterpret_cast<void**>(&m_mapped)));
    }
    ~UploadBuffer()
    {
        if (m_buffer) m_buffer->Unmap(0, nullptr);
        m_mapped = nullptr;
    }
    UploadBuffer(const UploadBuffer&) = delete;
    UploadBuffer& operator=(const UploadBuffer&) = delete;

    ID3D12Resource* Resource() const { return m_buffer.Get(); }
    UINT ElementByteSize() const { return m_elementByteSize; }
    void CopyData(UINT index, const T& data)
    {
        std::memcpy(m_mapped + index * m_elementByteSize, &data, sizeof(T));
    }

private:
    ComPtr<ID3D12Resource> m_buffer;
    BYTE* m_mapped = nullptr;
    UINT m_elementByteSize = 0;
};

// Загружает скомпилированный .cso, а если его нет - компилирует .hlsl "на лету".
inline ComPtr<ID3DBlob> LoadShader(const std::wstring& name, const char* entry, const char* target)
{
    std::wstring dir = ExeDir() + L"Shaders\\";
    std::wstring cso = dir + name + (target[0] == 'v' ? L"_VS.cso" : L"_PS.cso");

    ComPtr<ID3DBlob> blob;
    if (SUCCEEDED(D3DReadFileToBlob(cso.c_str(), &blob)))
        return blob;

    UINT flags = 0;
#if defined(_DEBUG)
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif
    ComPtr<ID3DBlob> errors;
    HRESULT hr = D3DCompileFromFile((dir + name + L".hlsl").c_str(), nullptr,
        D3D_COMPILE_STANDARD_FILE_INCLUDE, entry, target, flags, 0, &blob, &errors);
    if (errors)
        OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
    if (FAILED(hr))
    {
        std::string msg = "Shader compilation failed";
        if (errors) msg += std::string(": ") + static_cast<const char*>(errors->GetBufferPointer());
        throw std::runtime_error(msg);
    }
    return blob;
}
