#pragma once

#include <d3d12.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <cstdint>

namespace gvc::graphics {

// A small, independent D3D12 full-screen color pass.
// The caller owns swap-chain interception, resource transitions and frame pacing.
class Dx12ColorPass final {
public:
    struct Settings {
        float brightness = 0.0F; // [-1, 1]
        float contrast = 1.0F;   // [0, 2]
        float saturation = 1.0F; // [0, 2]
        float levelPlus = 0.0F;  // [0, 1]
    };

    Dx12ColorPass() = default;
    Dx12ColorPass(const Dx12ColorPass&) = delete;
    Dx12ColorPass& operator=(const Dx12ColorPass&) = delete;

    [[nodiscard]] HRESULT Initialize(
        ID3D12Device* device,
        DXGI_FORMAT shaderResourceFormat,
        DXGI_FORMAT renderTargetFormat) noexcept;

    // Preconditions:
    // - source is in PIXEL_SHADER_RESOURCE state.
    // - destination is in RENDER_TARGET state.
    // - commandList is recording on a queue compatible with the resources.
    // - source and destination are different resources.
    // The caller is responsible for barriers and restoring any state it needs.
    [[nodiscard]] HRESULT Record(
        ID3D12GraphicsCommandList* commandList,
        ID3D12Resource* source,
        D3D12_CPU_DESCRIPTOR_HANDLE destinationRtv,
        std::uint32_t width,
        std::uint32_t height,
        const Settings& settings) noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return m_pipeline != nullptr; }

private:
    struct alignas(256) Constants {
        float brightness;
        float contrast;
        float saturation;
        float levelPlus;
        float padding[60]{};
    };
    static_assert(sizeof(Constants) == 256);

    Microsoft::WRL::ComPtr<ID3D12Device> m_device;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipeline;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_srvHeap;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_constantsBuffer;
    Constants* m_mappedConstants = nullptr;
    DXGI_FORMAT m_shaderResourceFormat = DXGI_FORMAT_UNKNOWN;
    UINT m_srvDescriptorSize = 0;
};

} // namespace gvc::graphics
