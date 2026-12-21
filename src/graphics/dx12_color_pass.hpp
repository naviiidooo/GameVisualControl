#pragma once

#include <d3d12.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>

namespace gvc::graphics {

// Independent D3D12 full-screen color pass.
// The caller owns swap-chain interception, resource transitions and frame pacing.
class Dx12ColorPass final {
public:
    static constexpr std::uint32_t FrameCount = 3;

    struct Settings {
        float brightness = 0.0F; // [-1, 1]
        float contrast = 1.0F;   // [0, 2]
        float saturation = 1.0F; // [0, 2]
        float levelPlus = 0.0F;  // [0, 1]
        float exposure = 0.0F;   // [-2, 2] EV
        float gamma = 1.0F;      // [0.5, 2]
        float vibrance = 0.0F;   // [-1, 1]
        float temperature = 0.0F;// [-1, 1]
        float red = 1.0F, green = 1.0F, blue = 1.0F;
    };

    Dx12ColorPass() = default;
    ~Dx12ColorPass();
    Dx12ColorPass(const Dx12ColorPass&) = delete;
    Dx12ColorPass& operator=(const Dx12ColorPass&) = delete;

    void Reset() noexcept;
    [[nodiscard]] HRESULT Initialize(
        ID3D12Device* device,
        DXGI_FORMAT shaderResourceFormat,
        DXGI_FORMAT renderTargetFormat) noexcept;

    // Preconditions:
    // - frameIndex is the frame slot whose GPU fence has already completed.
    // - source is in PIXEL_SHADER_RESOURCE state.
    // - destination is in RENDER_TARGET state.
    // - source and destination are different resources.
    // - commandList is recording on a queue compatible with the resources.
    // The caller owns barriers, queue synchronization and final state restoration.
    [[nodiscard]] HRESULT Record(
        ID3D12GraphicsCommandList* commandList,
        ID3D12Resource* source,
        D3D12_CPU_DESCRIPTOR_HANDLE destinationRtv,
        std::uint32_t width,
        std::uint32_t height,
        std::uint32_t frameIndex,
        const Settings& settings) noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return m_pipeline != nullptr; }

private:
    struct alignas(256) Constants {
        float brightness;
        float contrast;
        float saturation;
        float levelPlus;
        float exposure;
        float gamma;
        float vibrance;
        float temperature;
        float red, green, blue;
        float padding[53]{};
    };
    static_assert(sizeof(Constants) == 256);

    Microsoft::WRL::ComPtr<ID3D12Device> m_device;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipeline;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_srvHeap;
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, FrameCount> m_constantsBuffers;
    std::array<Constants*, FrameCount> m_mappedConstants{};
    DXGI_FORMAT m_shaderResourceFormat = DXGI_FORMAT_UNKNOWN;
    UINT m_srvDescriptorSize = 0;
};

} // namespace gvc::graphics
