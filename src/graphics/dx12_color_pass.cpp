#include "graphics/dx12_color_pass.hpp"

#include <d3dcompiler.h>

#include <algorithm>

namespace gvc::graphics {
namespace {

constexpr char kShader[] = R"(
Texture2D<float4> SourceTexture : register(t0);
SamplerState LinearClamp : register(s0);

cbuffer ColorSettings : register(b0) {
    float Brightness;
    float Contrast;
    float Saturation;
    float Sharpness;
    float Exposure;
    float Gamma;
    float Vibrance;
    float Temperature;
    float RedGain;
    float GreenGain;
    float BlueGain;
};

struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VertexOutput VSMain(uint vertexId : SV_VertexID) {
    const float2 positions[3] = {
        float2(-1.0, -1.0), float2(-1.0, 3.0), float2(3.0, -1.0)
    };
    const float2 texcoords[3] = {
        float2(0.0, 1.0), float2(0.0, -1.0), float2(2.0, 1.0)
    };
    VertexOutput output;
    output.position = float4(positions[vertexId], 0.0, 1.0);
    output.uv = texcoords[vertexId];
    return output;
}

float4 PSMain(VertexOutput input) : SV_Target {
    float4 source = SourceTexture.Sample(LinearClamp, input.uv);
    float3 color = (source.rgb - 0.5) * Contrast + 0.5 + Brightness;
    color *= exp2(Exposure);
    uint textureWidth, textureHeight;
    SourceTexture.GetDimensions(textureWidth, textureHeight);
    float2 texel = 1.0 / float2(max(textureWidth, 1u), max(textureHeight, 1u));
    float3 north = SourceTexture.Sample(LinearClamp, input.uv + float2(0.0, -texel.y)).rgb;
    float3 south = SourceTexture.Sample(LinearClamp, input.uv + float2(0.0,  texel.y)).rgb;
    float3 east  = SourceTexture.Sample(LinearClamp, input.uv + float2( texel.x, 0.0)).rgb;
    float3 west  = SourceTexture.Sample(LinearClamp, input.uv + float2(-texel.x, 0.0)).rgb;
    float3 localBlur = (north + south + east + west) * 0.25;
    color += (source.rgb - localBlur) * Sharpness;
    float luma = dot(color, float3(0.2126, 0.7152, 0.0722));
    float chroma = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
    float vibranceAmount = Vibrance * (1.0 - saturate(chroma * 1.6));
    color = lerp(luma.xxx, color, max(0.0, Saturation + vibranceAmount));
    float3 warm = float3(1.0 + max(Temperature, 0.0) * 0.12, 1.0, 1.0 - max(Temperature, 0.0) * 0.12);
    float3 cool = float3(1.0 - max(-Temperature, 0.0) * 0.12, 1.0, 1.0 + max(-Temperature, 0.0) * 0.12);
    color *= lerp(cool, warm, step(0.0, Temperature));
    color = pow(max(color, 0.0), 1.0 / max(Gamma, 0.01));
    color *= float3(RedGain, GreenGain, BlueGain);
    return float4(color, source.a);
}
)";

HRESULT CompileShader(const char* entry, const char* target,
                      Microsoft::WRL::ComPtr<ID3DBlob>& bytecode) noexcept {
    Microsoft::WRL::ComPtr<ID3DBlob> errors;
    return D3DCompile(kShader, sizeof(kShader) - 1,
        "GameVisualControl.Dx12ColorPass", nullptr, nullptr,
        entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0,
        &bytecode, &errors);
}

} // namespace

Dx12ColorPass::~Dx12ColorPass() { Reset(); }
void Dx12ColorPass::Reset() noexcept {
    for (std::size_t i=0;i<FrameCount;++i) {
        if (m_constantsBuffers[i] && m_mappedConstants[i]) m_constantsBuffers[i]->Unmap(0,nullptr);
        m_mappedConstants[i]=nullptr; m_constantsBuffers[i].Reset();
    }
    m_pipeline.Reset(); m_rootSignature.Reset(); m_srvHeap.Reset(); m_device.Reset();
    m_shaderResourceFormat=DXGI_FORMAT_UNKNOWN; m_srvDescriptorSize=0;
}

HRESULT Dx12ColorPass::Initialize(
    ID3D12Device* device,
    DXGI_FORMAT shaderResourceFormat,
    DXGI_FORMAT renderTargetFormat) noexcept {
    if (!device || shaderResourceFormat == DXGI_FORMAT_UNKNOWN ||
        renderTargetFormat == DXGI_FORMAT_UNKNOWN) return E_INVALIDARG;

    for (std::size_t i = 0; i < FrameCount; ++i) {
        if (m_constantsBuffers[i] && m_mappedConstants[i]) {
            m_constantsBuffers[i]->Unmap(0, nullptr);
            m_mappedConstants[i] = nullptr;
        }
    }
    m_pipeline.Reset();
    m_rootSignature.Reset();
    m_srvHeap.Reset();
    for (auto& buffer : m_constantsBuffers) buffer.Reset();
    m_device = device;
    m_shaderResourceFormat = shaderResourceFormat;
    m_srvDescriptorSize = 0;

    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_ROOT_PARAMETER parameters[2]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[0].DescriptorTable.NumDescriptorRanges = 1;
    parameters[0].DescriptorTable.pDescriptorRanges = &range;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    parameters[1].Descriptor.ShaderRegister = 0;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.MaxAnisotropy = 1;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    sampler.BorderColor = D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderRegister = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 2;
    rootDesc.pParameters = parameters;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

    Microsoft::WRL::ComPtr<ID3DBlob> serialized;
    Microsoft::WRL::ComPtr<ID3DBlob> errors;
    HRESULT hr = D3D12SerializeRootSignature(
        &rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
    if (FAILED(hr)) return hr;
    hr = device->CreateRootSignature(0, serialized->GetBufferPointer(),
        serialized->GetBufferSize(), IID_PPV_ARGS(&m_rootSignature));
    if (FAILED(hr)) return hr;

    Microsoft::WRL::ComPtr<ID3DBlob> vs, ps;
    hr = CompileShader("VSMain", "vs_5_0", vs);
    if (FAILED(hr)) return hr;
    hr = CompileShader("PSMain", "ps_5_0", ps);
    if (FAILED(hr)) return hr;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = m_rootSignature.Get();
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pso.BlendState.AlphaToCoverageEnable = FALSE;
    pso.BlendState.IndependentBlendEnable = FALSE;
    const D3D12_RENDER_TARGET_BLEND_DESC blend{
        FALSE, FALSE, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
        D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
        D3D12_LOGIC_OP_NOOP, D3D12_COLOR_WRITE_ENABLE_ALL
    };
    for (auto& target : pso.BlendState.RenderTarget) target = blend;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
    pso.RasterizerState.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
    pso.RasterizerState.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.RasterizerState.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
    pso.DepthStencilState.DepthEnable = FALSE;
    pso.DepthStencilState.StencilEnable = FALSE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = renderTargetFormat;
    pso.SampleDesc.Count = 1;
    hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&m_pipeline));
    if (FAILED(hr)) return hr;

    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
    srvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvDesc.NumDescriptors = FrameCount;
    srvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    hr = device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&m_srvHeap));
    if (FAILED(hr)) return hr;
    m_srvDescriptorSize = device->GetDescriptorHandleIncrementSize(
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    heap.CreationNodeMask = 1;
    heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = sizeof(Constants);
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc.Count = 1;
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    for (std::size_t i = 0; i < FrameCount; ++i) {
        hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE,
            &buffer, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
            IID_PPV_ARGS(&m_constantsBuffers[i]));
        if (FAILED(hr)) return hr;
        D3D12_RANGE readRange{0, 0};
        hr = m_constantsBuffers[i]->Map(0, &readRange,
            reinterpret_cast<void**>(&m_mappedConstants[i]));
        if (FAILED(hr)) return hr;
        *m_mappedConstants[i] = Constants{};
    }
    return S_OK;
}

HRESULT Dx12ColorPass::Record(
    ID3D12GraphicsCommandList* commandList,
    ID3D12Resource* source,
    D3D12_CPU_DESCRIPTOR_HANDLE destinationRtv,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t frameIndex,
    const Settings& settings) noexcept {
    if (!IsInitialized() || !commandList || !source || destinationRtv.ptr == 0 ||
        width == 0 || height == 0 || frameIndex >= FrameCount) return E_INVALIDARG;

    const D3D12_RESOURCE_DESC sourceDesc = source->GetDesc();
    if (sourceDesc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
        sourceDesc.SampleDesc.Count != 1 ||
        sourceDesc.Format != m_shaderResourceFormat) return E_INVALIDARG;

    auto cpuHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
    auto gpuHandle = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
    cpuHandle.ptr += static_cast<SIZE_T>(frameIndex) * m_srvDescriptorSize;
    gpuHandle.ptr += static_cast<UINT64>(frameIndex) * m_srvDescriptorSize;

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = m_shaderResourceFormat;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    m_device->CreateShaderResourceView(source, &srv, cpuHandle);

    Constants& constants = *m_mappedConstants[frameIndex];
    constants.brightness = std::clamp(settings.brightness, -1.0F, 1.0F);
    constants.contrast = std::clamp(settings.contrast, 0.0F, 2.0F);
    constants.saturation = std::clamp(settings.saturation, 0.0F, 2.0F);
    constants.sharpness = std::clamp(settings.sharpness, 0.0F, 2.0F);
    constants.exposure = std::clamp(settings.exposure, -2.0F, 2.0F);
    constants.gamma = std::clamp(settings.gamma, 0.5F, 2.0F);
    constants.vibrance = std::clamp(settings.vibrance, -1.0F, 1.0F);
    constants.temperature = std::clamp(settings.temperature, -1.0F, 1.0F);
    constants.red = std::clamp(settings.red, 0.0F, 2.0F);
    constants.green = std::clamp(settings.green, 0.0F, 2.0F);
    constants.blue = std::clamp(settings.blue, 0.0F, 2.0F);

    ID3D12DescriptorHeap* heaps[] = {m_srvHeap.Get()};
    commandList->SetDescriptorHeaps(1, heaps);
    commandList->SetGraphicsRootSignature(m_rootSignature.Get());
    commandList->SetPipelineState(m_pipeline.Get());
    commandList->SetGraphicsRootDescriptorTable(0, gpuHandle);
    commandList->SetGraphicsRootConstantBufferView(
        1, m_constantsBuffers[frameIndex]->GetGPUVirtualAddress());

    const D3D12_VIEWPORT viewport{
        0.0F, 0.0F, static_cast<float>(width), static_cast<float>(height), 0.0F, 1.0F};
    const D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    commandList->RSSetViewports(1, &viewport);
    commandList->RSSetScissorRects(1, &scissor);
    commandList->OMSetRenderTargets(1, &destinationRtv, FALSE, nullptr);
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commandList->DrawInstanced(3, 1, 0, 0);
    return S_OK;
}

} // namespace gvc::graphics
