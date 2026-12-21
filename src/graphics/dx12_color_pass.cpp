#include "graphics/dx12_color_pass.hpp"

#include <d3dcompiler.h>

#include <algorithm>
#include <cstring>

namespace gvc::graphics {
namespace {

constexpr char kShader[] = R"(
Texture2D<float4> SourceTexture : register(t0);
SamplerState LinearClamp : register(s0);

cbuffer ColorSettings : register(b0) {
    float Brightness;
    float Contrast;
    float Saturation;
    float LevelPlus;
};

struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VertexOutput VSMain(uint vertexId : SV_VertexID) {
    const float2 positions[3] = {
        float2(-1.0, -1.0),
        float2(-1.0,  3.0),
        float2( 3.0, -1.0)
    };
    const float2 texcoords[3] = {
        float2(0.0, 1.0),
        float2(0.0, -1.0),
        float2(2.0, 1.0)
    };
    VertexOutput output;
    output.position = float4(positions[vertexId], 0.0, 1.0);
    output.uv = texcoords[vertexId];
    return output;
}

float4 PSMain(VertexOutput input) : SV_Target {
    float4 source = SourceTexture.Sample(LinearClamp, input.uv);
    float3 color = (source.rgb - 0.5) * Contrast + 0.5 + Brightness;
    float luminance = dot(color, float3(0.2126, 0.7152, 0.0722));
    color = lerp(luminance.xxx, color, Saturation);

    float blackPoint = saturate(LevelPlus) * 0.035;
    color = saturate((color - blackPoint) / max(1.0 - 2.0 * blackPoint, 0.001));
    return float4(color, source.a);
}
)";

HRESULT CompileShader(const char* entry, const char* target,
                      Microsoft::WRL::ComPtr<ID3DBlob>& bytecode) noexcept {
    Microsoft::WRL::ComPtr<ID3DBlob> errors;
    const HRESULT hr = D3DCompile(
        kShader, sizeof(kShader) - 1, "GameVisualControl.Dx12ColorPass",
        nullptr, nullptr, entry, target,
        D3DCOMPILE_ENABLE_STRICTNESS, 0, &bytecode, &errors);
    return hr;
}

} // namespace

HRESULT Dx12ColorPass::Initialize(
    ID3D12Device* device,
    DXGI_FORMAT shaderResourceFormat,
    DXGI_FORMAT renderTargetFormat) noexcept {
    if (!device || shaderResourceFormat == DXGI_FORMAT_UNKNOWN ||
        renderTargetFormat == DXGI_FORMAT_UNKNOWN) {
        return E_INVALIDARG;
    }

    m_pipeline.Reset();
    m_rootSignature.Reset();
    m_srvHeap.Reset();
    m_constantsBuffer.Reset();
    m_device = device;
    m_shaderResourceFormat = shaderResourceFormat;
    m_mappedConstants = nullptr;

    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    range.RegisterSpace = 0;
    range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_ROOT_PARAMETER parameters[2]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[0].DescriptorTable.NumDescriptorRanges = 1;
    parameters[0].DescriptorTable.pDescriptorRanges = &range;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    parameters[1].Descriptor.ShaderRegister = 0;
    parameters[1].Descriptor.RegisterSpace = 0;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.MipLODBias = 0.0F;
    sampler.MaxAnisotropy = 1;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    sampler.BorderColor = D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK;
    sampler.MinLOD = 0.0F;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderRegister = 0;
    sampler.RegisterSpace = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 2;
    rootDesc.pParameters = parameters;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
    rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    Microsoft::WRL::ComPtr<ID3DBlob> serialized;
    Microsoft::WRL::ComPtr<ID3DBlob> errors;
    HRESULT hr = D3D12SerializeRootSignature(
        &rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
    if (FAILED(hr)) return hr;

    hr = device->CreateRootSignature(
        0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
        IID_PPV_ARGS(&m_rootSignature));
    if (FAILED(hr)) return hr;

    Microsoft::WRL::ComPtr<ID3DBlob> vertexShader;
    Microsoft::WRL::ComPtr<ID3DBlob> pixelShader;
    hr = CompileShader("VSMain", "vs_5_0", vertexShader);
    if (FAILED(hr)) return hr;
    hr = CompileShader("PSMain", "ps_5_0", pixelShader);
    if (FAILED(hr)) return hr;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{};
    pipelineDesc.pRootSignature = m_rootSignature.Get();
    pipelineDesc.VS = {vertexShader->GetBufferPointer(), vertexShader->GetBufferSize()};
    pipelineDesc.PS = {pixelShader->GetBufferPointer(), pixelShader->GetBufferSize()};
    pipelineDesc.BlendState.AlphaToCoverageEnable = FALSE;
    pipelineDesc.BlendState.IndependentBlendEnable = FALSE;
    const D3D12_RENDER_TARGET_BLEND_DESC blend{
        FALSE, FALSE,
        D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
        D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
        D3D12_LOGIC_OP_NOOP,
        D3D12_COLOR_WRITE_ENABLE_ALL
    };
    for (auto& target : pipelineDesc.BlendState.RenderTarget) target = blend;
    pipelineDesc.SampleMask = UINT_MAX;
    pipelineDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pipelineDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pipelineDesc.RasterizerState.FrontCounterClockwise = FALSE;
    pipelineDesc.RasterizerState.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
    pipelineDesc.RasterizerState.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
    pipelineDesc.RasterizerState.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
    pipelineDesc.RasterizerState.DepthClipEnable = TRUE;
    pipelineDesc.RasterizerState.MultisampleEnable = FALSE;
    pipelineDesc.RasterizerState.AntialiasedLineEnable = FALSE;
    pipelineDesc.RasterizerState.ForcedSampleCount = 0;
    pipelineDesc.RasterizerState.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
    pipelineDesc.DepthStencilState.DepthEnable = FALSE;
    pipelineDesc.DepthStencilState.StencilEnable = FALSE;
    pipelineDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pipelineDesc.NumRenderTargets = 1;
    pipelineDesc.RTVFormats[0] = renderTargetFormat;
    pipelineDesc.SampleDesc.Count = 1;

    hr = device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&m_pipeline));
    if (FAILED(hr)) return hr;

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = 1;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_srvHeap));
    if (FAILED(hr)) return hr;
    m_srvDescriptorSize = device->GetDescriptorHandleIncrementSize(
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    D3D12_HEAP_PROPERTIES heapProperties{};
    heapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;
    heapProperties.CreationNodeMask = 1;
    heapProperties.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC bufferDesc{};
    bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bufferDesc.Width = sizeof(Constants);
    bufferDesc.Height = 1;
    bufferDesc.DepthOrArraySize = 1;
    bufferDesc.MipLevels = 1;
    bufferDesc.SampleDesc.Count = 1;
    bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    hr = device->CreateCommittedResource(
        &heapProperties, D3D12_HEAP_FLAG_NONE, &bufferDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
        IID_PPV_ARGS(&m_constantsBuffer));
    if (FAILED(hr)) return hr;

    D3D12_RANGE readRange{0, 0};
    hr = m_constantsBuffer->Map(0, &readRange,
        reinterpret_cast<void**>(&m_mappedConstants));
    if (FAILED(hr)) return hr;
    *m_mappedConstants = Constants{};
    return S_OK;
}

HRESULT Dx12ColorPass::Record(
    ID3D12GraphicsCommandList* commandList,
    ID3D12Resource* source,
    D3D12_CPU_DESCRIPTOR_HANDLE destinationRtv,
    std::uint32_t width,
    std::uint32_t height,
    const Settings& settings) noexcept {
    if (!m_pipeline || !m_device || !m_mappedConstants ||
        !commandList || !source || destinationRtv.ptr == 0 ||
        width == 0 || height == 0) {
        return E_INVALIDARG;
    }

    const D3D12_RESOURCE_DESC sourceDesc = source->GetDesc();
    if (sourceDesc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
        sourceDesc.SampleDesc.Count != 1 ||
        sourceDesc.Format != m_shaderResourceFormat) {
        return E_INVALIDARG;
    }

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = m_shaderResourceFormat;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    m_device->CreateShaderResourceView(
        source, &srv, m_srvHeap->GetCPUDescriptorHandleForHeapStart());

    m_mappedConstants->brightness = std::clamp(settings.brightness, -1.0F, 1.0F);
    m_mappedConstants->contrast = std::clamp(settings.contrast, 0.0F, 2.0F);
    m_mappedConstants->saturation = std::clamp(settings.saturation, 0.0F, 2.0F);
    m_mappedConstants->levelPlus = std::clamp(settings.levelPlus, 0.0F, 1.0F);

    ID3D12DescriptorHeap* heaps[] = {m_srvHeap.Get()};
    commandList->SetDescriptorHeaps(1, heaps);
    commandList->SetGraphicsRootSignature(m_rootSignature.Get());
    commandList->SetPipelineState(m_pipeline.Get());
    commandList->SetGraphicsRootDescriptorTable(
        0, m_srvHeap->GetGPUDescriptorHandleForHeapStart());
    commandList->SetGraphicsRootConstantBufferView(
        1, m_constantsBuffer->GetGPUVirtualAddress());
    commandList->RSSetViewports(1, &D3D12_VIEWPORT{
        0.0F, 0.0F, static_cast<float>(width), static_cast<float>(height), 0.0F, 1.0F});
    commandList->RSSetScissorRects(1, &D3D12_RECT{
        0, 0, static_cast<LONG>(width), static_cast<LONG>(height)});
    commandList->OMSetRenderTargets(1, &destinationRtv, FALSE, nullptr);
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commandList->DrawInstanced(3, 1, 0, 0);
    return S_OK;
}

} // namespace gvc::graphics
