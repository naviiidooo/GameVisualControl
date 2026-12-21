#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <atomic>
#include <array>
#include <cstdint>
#include <mutex>
#include <thread>
#include "app/control_protocol.hpp"
#include "graphics/dx12_color_pass.hpp"

using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT kWidth=960, kHeight=540, kFrames=3;
constexpr wchar_t kPipe[]=L"\\\\.\\pipe\\GameVisualControl.DX12";
constexpr UINT WM_HOST_STATUS=WM_APP+1;
HWND g_hwnd{};
std::atomic<bool> g_running{true}, g_connected{false};
std::mutex g_settingsMutex;
gvc::graphics::Dx12ColorPass::Settings g_settings{};
ComPtr<ID3D12Device> g_device;
ComPtr<ID3D12CommandQueue> g_queue;
ComPtr<IDXGISwapChain3> g_swapchain;
ComPtr<ID3D12DescriptorHeap> g_rtvHeap, g_sourceRtvHeap;
std::array<ComPtr<ID3D12Resource>,kFrames> g_backbuffers;
std::array<ComPtr<ID3D12CommandAllocator>,kFrames> g_allocators;
std::array<UINT64,kFrames> g_fenceValues{};
UINT64 g_nextFenceValue{};
ComPtr<ID3D12GraphicsCommandList> g_commandList;
ComPtr<ID3D12Fence> g_fence;
HANDLE g_fenceEvent{};
ComPtr<ID3D12Resource> g_source;
gvc::graphics::Dx12ColorPass g_colorPass;
UINT g_rtvStep{};
void SetHostStatus(bool connected) {
    g_connected.store(connected);
    if(g_hwnd) PostMessageW(g_hwnd,WM_HOST_STATUS,connected?1:0,0);
}
void PipeServer() {
    while(g_running.load()) {
        HANDLE pipe=CreateNamedPipeW(kPipe,PIPE_ACCESS_INBOUND,
            PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT,1,sizeof(gvc::ControlMessage),
            sizeof(gvc::ControlMessage),0,nullptr);
        if(pipe==INVALID_HANDLE_VALUE) { Sleep(250); continue; }
        BOOL connected=ConnectNamedPipe(pipe,nullptr)?TRUE:(GetLastError()==ERROR_PIPE_CONNECTED);
        if(connected && g_running.load()) {
            SetHostStatus(true);
            while(g_running.load()) {
                gvc::ControlMessage message{};
                DWORD read=0;
                BOOL ok=ReadFile(pipe,&message,sizeof(message),&read,nullptr);
                if(!ok || read==0) break;
                if(read==sizeof(message) && message.magic==gvc::kControlMagic &&
                   message.version==gvc::kControlVersion && message.bytes==sizeof(message)) {
                    std::lock_guard lock(g_settingsMutex);
                    g_settings.brightness=message.brightness;
                    g_settings.contrast=message.contrast;
                    g_settings.saturation=message.saturation;
                    g_settings.levelPlus=message.levelPlus;
                }
            }
            SetHostStatus(false);
        }
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}
HRESULT CreateBufferResource(ID3D12Resource** output) {
    D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_DEFAULT;
    heap.CreationNodeMask=1; heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{}; desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=256; desc.Height=1; desc.DepthOrArraySize=1; desc.MipLevels=1;
    desc.SampleDesc.Count=1; desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return g_device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(output));
}
bool InitD3D() {
    ComPtr<IDXGIFactory4> factory;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
    if(FAILED(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&g_device)))) return false;
    D3D12_COMMAND_QUEUE_DESC queueDesc{}; queueDesc.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
    if(FAILED(g_device->CreateCommandQueue(&queueDesc,IID_PPV_ARGS(&g_queue)))) return false;
    DXGI_SWAP_CHAIN_DESC1 swapDesc{}; swapDesc.Width=kWidth; swapDesc.Height=kHeight;
    swapDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; swapDesc.SampleDesc.Count=1;
    swapDesc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT; swapDesc.BufferCount=kFrames;
    swapDesc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> swap1;
    if(FAILED(factory->CreateSwapChainForHwnd(g_queue.Get(),g_hwnd,&swapDesc,nullptr,nullptr,&swap1))) return false;
    if(FAILED(swap1.As(&g_swapchain))) return false;
    g_rtvStep=g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{}; rtvDesc.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvDesc.NumDescriptors=kFrames;
    if(FAILED(g_device->CreateDescriptorHeap(&rtvDesc,IID_PPV_ARGS(&g_rtvHeap)))) return false;
    auto rtv=g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for(UINT i=0;i<kFrames;++i) {
        if(FAILED(g_swapchain->GetBuffer(i,IID_PPV_ARGS(&g_backbuffers[i])))) return false;
        g_device->CreateRenderTargetView(g_backbuffers[i].Get(),nullptr,rtv);
        rtv.ptr+=g_rtvStep;
        if(FAILED(g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&g_allocators[i])))) return false;
    }
    if(FAILED(g_device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,g_allocators[0].Get(),nullptr,IID_PPV_ARGS(&g_commandList)))) return false;
    if(FAILED(g_commandList->Close())) return false;
    D3D12_DESCRIPTOR_HEAP_DESC sourceRtv{}; sourceRtv.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV; sourceRtv.NumDescriptors=1;
    if(FAILED(g_device->CreateDescriptorHeap(&sourceRtv,IID_PPV_ARGS(&g_sourceRtvHeap)))) return false;
    D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_DEFAULT; heap.CreationNodeMask=1; heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC texture{}; texture.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    texture.Width=kWidth; texture.Height=kHeight; texture.DepthOrArraySize=1; texture.MipLevels=1;
    texture.Format=DXGI_FORMAT_R8G8B8A8_UNORM; texture.SampleDesc.Count=1;
    texture.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN; texture.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{}; clear.Format=texture.Format; clear.Color[0]=0.20f; clear.Color[1]=0.42f; clear.Color[2]=0.58f; clear.Color[3]=1.0f;
    if(FAILED(g_device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&texture,
       D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,&clear,IID_PPV_ARGS(&g_source)))) return false;
    g_device->CreateRenderTargetView(g_source.Get(),nullptr,g_sourceRtvHeap->GetCPUDescriptorHandleForHeapStart());
    if(FAILED(g_colorPass.Initialize(g_device.Get(),DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R8G8B8A8_UNORM))) return false;
    if(FAILED(g_device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&g_fence)))) return false;
    g_fenceEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    return g_fenceEvent!=nullptr;
}
void WaitFrame(UINT index) {
    if(g_fence->GetCompletedValue()<g_fenceValues[index]) {
        g_fence->SetEventOnCompletion(g_fenceValues[index],g_fenceEvent);
        WaitForSingleObject(g_fenceEvent,INFINITE);
    }
}
void Transition(ID3D12Resource* resource,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{}; barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource=resource; barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore=before; barrier.Transition.StateAfter=after;
    g_commandList->ResourceBarrier(1,&barrier);
}
void Render() {
    const UINT index=g_swapchain->GetCurrentBackBufferIndex();
    WaitFrame(index);
    if(FAILED(g_allocators[index]->Reset())) return;
    if(FAILED(g_commandList->Reset(g_allocators[index].Get(),nullptr))) return;
    Transition(g_source.Get(),D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
    const float sample[4]={0.20f,0.42f,0.58f,1.0f};
    auto sourceRtv=g_sourceRtvHeap->GetCPUDescriptorHandleForHeapStart();
    g_commandList->OMSetRenderTargets(1,&sourceRtv,FALSE,nullptr);
    g_commandList->ClearRenderTargetView(sourceRtv,sample,0,nullptr);
    Transition(g_source.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    Transition(g_backbuffers[index].Get(),D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_RENDER_TARGET);
    auto target=g_rtvHeap->GetCPUDescriptorHandleForHeapStart(); target.ptr+=static_cast<SIZE_T>(index)*g_rtvStep;
    gvc::graphics::Dx12ColorPass::Settings settings;
    { std::lock_guard lock(g_settingsMutex); settings=g_settings; }
    if(FAILED(g_colorPass.Record(g_commandList.Get(),g_source.Get(),target,kWidth,kHeight,index,settings))) return;
    Transition(g_backbuffers[index].Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT);
    if(FAILED(g_commandList->Close())) return;
    ID3D12CommandList* lists[]={g_commandList.Get()}; g_queue->ExecuteCommandLists(1,lists);
    g_swapchain->Present(1,0);
    const UINT64 value=++g_nextFenceValue;
    g_fenceValues[index]=value;
    g_queue->Signal(g_fence.Get(),value);
}
void ShutdownD3D() {
    if(g_queue && g_fence) {
        const UINT64 finalValue=++g_nextFenceValue;
        g_queue->Signal(g_fence.Get(),finalValue);
        if(g_fence->GetCompletedValue()<finalValue) { g_fence->SetEventOnCompletion(finalValue,g_fenceEvent); WaitForSingleObject(g_fenceEvent,INFINITE); }
    }
    if(g_fenceEvent) CloseHandle(g_fenceEvent);
}
LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_HOST_STATUS) {
        SetWindowTextW(hwnd,wp?L"GameVisualControl — DX12 host connected":L"GameVisualControl — waiting for control app");
        return 0;
    }
    if(msg==WM_DESTROY) { g_running.store(false); PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    const wchar_t cls[]=L"GvcDx12TestHost";
    WNDCLASSW wc{}; wc.lpfnWndProc=WndProc; wc.hInstance=instance; wc.lpszClassName=cls;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    if(!RegisterClassW(&wc)) return 1;
    g_hwnd=CreateWindowExW(0,cls,L"GameVisualControl — DX12 host (waiting for control app)",
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,
        1000,620,nullptr,nullptr,instance,nullptr);
    if(!g_hwnd || !InitD3D()) { MessageBoxW(g_hwnd,L"Could not initialize the Direct3D 12 test host.",L"GameVisualControl",MB_ICONERROR); return 2; }
    ShowWindow(g_hwnd,show);
    std::thread pipeThread(PipeServer);
    MSG msg{};
    while(g_running.load()) {
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if(msg.message==WM_QUIT) { g_running.store(false); break; }
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
        if(g_running.load()) Render();
    }
    CancelSynchronousIo(pipeThread.native_handle());
    if(pipeThread.joinable()) pipeThread.join();
    ShutdownD3D();
    return 0;
}
