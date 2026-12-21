#include <windows.h>
#include <dxgi1_6.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <array>
#include <mutex>
#include <mutex>
#include <string>
#include <vector>
#include "graphics/dx12_color_pass.hpp"
#include "proxy/shared_settings.hpp"
using Microsoft::WRL::ComPtr;
namespace {
using Factory=HRESULT(WINAPI*)(REFIID,void**);
using Factory2=HRESULT(WINAPI*)(UINT,REFIID,void**);
using CreateLegacy=HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*,IUnknown*,const DXGI_SWAP_CHAIN_DESC*,IDXGISwapChain**);
using CreateHwnd=HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*,IUnknown*,HWND,const DXGI_SWAP_CHAIN_DESC1*,const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*,IDXGIOutput*,IDXGISwapChain1**);
using CreateCore=HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*,IUnknown*,IUnknown*,const DXGI_SWAP_CHAIN_DESC1*,IDXGIOutput*,IDXGISwapChain1**);
using CreateComp=HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*,IUnknown*,const DXGI_SWAP_CHAIN_DESC1*,IDXGIOutput*,IDXGISwapChain1**);
using Present=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
using Present1=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*,UINT,UINT,const DXGI_PRESENT_PARAMETERS*);
using Resize=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT,UINT,DXGI_FORMAT,UINT);
HMODULE real{}; Factory f0{},f1{}; Factory2 f2{}; std::once_flag loadFlag; std::mutex lock;
CreateLegacy oldLegacy{}; CreateHwnd oldHwnd{}; CreateCore oldCore{}; CreateComp oldComp{}; Present oldPresent{}; Present1 oldPresent1{}; Resize oldResize{};
ComPtr<ID3D12CommandQueue> queue; ComPtr<ID3D12Device> device; ComPtr<ID3D12Fence> fence;
HANDLE fenceEvent{}; UINT64 fenceValue{}; std::array<UINT64,3> slotFence{};
std::array<ComPtr<ID3D12CommandAllocator>,3> allocators; ComPtr<ID3D12GraphicsCommandList> list;
gvc::graphics::Dx12ColorPass pass; ComPtr<ID3D12DescriptorHeap> rtvHeap;
std::vector<ComPtr<ID3D12Resource>> buffers,scratch; UINT rtvStep{},w{},h{}; DXGI_FORMAT fmt=DXGI_FORMAT_UNKNOWN; bool ready{}; bool initAttempted{}; UINT retryFrames{}; bool mapAttempted{};
HANDLE mapHandle{}; const volatile gvc::proxy::SharedSettings* shared{};
void LoadReal(){if(real)return;wchar_t d[MAX_PATH]{};UINT n=GetSystemDirectoryW(d,MAX_PATH);if(!n||n>=MAX_PATH)return;std::wstring p=d;p+=L"\\dxgi.dll";real=LoadLibraryW(p.c_str());if(real){f0=(Factory)GetProcAddress(real,"CreateDXGIFactory");f1=(Factory)GetProcAddress(real,"CreateDXGIFactory1");f2=(Factory2)GetProcAddress(real,"CreateDXGIFactory2");}}
bool Patch(void** p,void* fn,void** old){DWORD prot{};if(!VirtualProtect(p,sizeof(void*),PAGE_EXECUTE_READWRITE,&prot))return false;*old=InterlockedExchangePointer((PVOID volatile*)p,fn);DWORD x{};VirtualProtect(p,sizeof(void*),prot,&x);FlushInstructionCache(GetCurrentProcess(),p,sizeof(void*));return *old!=nullptr;}
HRESULT STDMETHODCALLTYPE PresentHook(IDXGISwapChain*,UINT,UINT);
HRESULT STDMETHODCALLTYPE Present1Hook(IDXGISwapChain1*,UINT,UINT,const DXGI_PRESENT_PARAMETERS*);
HRESULT STDMETHODCALLTYPE ResizeHook(IDXGISwapChain*,UINT,UINT,UINT,DXGI_FORMAT,UINT);
HRESULT STDMETHODCALLTYPE LegacyHook(IDXGIFactory*,IUnknown*,const DXGI_SWAP_CHAIN_DESC*,IDXGISwapChain**);
HRESULT STDMETHODCALLTYPE HwndHook(IDXGIFactory2*,IUnknown*,HWND,const DXGI_SWAP_CHAIN_DESC1*,const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*,IDXGIOutput*,IDXGISwapChain1**);
HRESULT STDMETHODCALLTYPE CoreHook(IDXGIFactory2*,IUnknown*,IUnknown*,const DXGI_SWAP_CHAIN_DESC1*,IDXGIOutput*,IDXGISwapChain1**);
HRESULT STDMETHODCALLTYPE CompHook(IDXGIFactory2*,IUnknown*,const DXGI_SWAP_CHAIN_DESC1*,IDXGIOutput*,IDXGISwapChain1**);
void HookFactory(IDXGIFactory2* x){void** v=*(void***)x;std::lock_guard g(lock);if(!oldLegacy)Patch(&v[10],(void*)LegacyHook,(void**)&oldLegacy);if(!oldHwnd)Patch(&v[15],(void*)HwndHook,(void**)&oldHwnd);if(!oldCore)Patch(&v[16],(void*)CoreHook,(void**)&oldCore);if(!oldComp)Patch(&v[21],(void*)CompHook,(void**)&oldComp);}
void HookSwapBase(IDXGISwapChain* x,IUnknown* dev){if(!x)return;std::lock_guard g(lock);if(dev){ComPtr<ID3D12CommandQueue> q;if(SUCCEEDED(dev->QueryInterface(IID_PPV_ARGS(&q))))queue=q;}void** v=*(void***)x;if(!oldPresent)Patch(&v[8],(void*)PresentHook,(void**)&oldPresent);if(!oldResize)Patch(&v[13],(void*)ResizeHook,(void**)&oldResize);}
void HookSwap(IDXGISwapChain1* x,IUnknown* dev){if(!x)return;HookSwapBase(x,dev);std::lock_guard g(lock);void** v=*(void***)x;if(!oldPresent1)Patch(&v[22],(void*)Present1Hook,(void**)&oldPresent1);}
void HookOut(void** p){if(!p||!*p)return;ComPtr<IDXGIFactory2> x;if(SUCCEEDED(((IUnknown*)*p)->QueryInterface(IID_PPV_ARGS(&x))))HookFactory(x.Get());}
HRESULT STDMETHODCALLTYPE LegacyHook(IDXGIFactory* s,IUnknown* d,const DXGI_SWAP_CHAIN_DESC* a,IDXGISwapChain** r){HRESULT x=oldLegacy(s,d,a,r);if(SUCCEEDED(x)&&r&&*r){ComPtr<IDXGISwapChain1> v;if(SUCCEEDED((*r)->QueryInterface(IID_PPV_ARGS(&v))))HookSwap(v.Get(),d);else HookSwapBase(*r,d);}return x;}
HRESULT STDMETHODCALLTYPE HwndHook(IDXGIFactory2* s,IUnknown* d,HWND h,const DXGI_SWAP_CHAIN_DESC1* a,const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* b,IDXGIOutput* o,IDXGISwapChain1** r){HRESULT x=oldHwnd(s,d,h,a,b,o,r);if(SUCCEEDED(x)&&r&&*r)HookSwap(*r,d);return x;}
HRESULT STDMETHODCALLTYPE CoreHook(IDXGIFactory2* s,IUnknown* d,IUnknown* w,const DXGI_SWAP_CHAIN_DESC1* a,IDXGIOutput* o,IDXGISwapChain1** r){HRESULT x=oldCore(s,d,w,a,o,r);if(SUCCEEDED(x)&&r&&*r)HookSwap(*r,d);return x;}
HRESULT STDMETHODCALLTYPE CompHook(IDXGIFactory2* s,IUnknown* d,const DXGI_SWAP_CHAIN_DESC1* a,IDXGIOutput* o,IDXGISwapChain1** r){HRESULT x=oldComp(s,d,a,o,r);if(SUCCEEDED(x)&&r&&*r)HookSwap(*r,d);return x;}
void Settings(gvc::graphics::Dx12ColorPass::Settings& s,bool& on){if(!shared){mapHandle=OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,gvc::proxy::kSettingsMappingName);if(mapHandle)shared=(const volatile gvc::proxy::SharedSettings*)MapViewOfFile(mapHandle,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(*shared));}if(shared&&shared->magic==gvc::proxy::kSettingsMagic&&shared->version==5){
    const volatile LONG* sequence=reinterpret_cast<const volatile LONG*>(&shared->sequence);
    for(int attempt=0;attempt<100;++attempt){
        LONG before=InterlockedCompareExchange(const_cast<volatile LONG*>(sequence),0,0);
        if(before&1) continue;
        on=shared->enabled!=0;
        s.brightness=shared->brightness;s.contrast=shared->contrast;s.saturation=shared->saturation;
        s.sharpness=shared->sharpness;s.exposure=shared->exposure;s.gamma=shared->gamma;
        s.vibrance=shared->vibrance;s.temperature=shared->temperature;
        s.red=shared->red;s.green=shared->green;s.blue=shared->blue;
        LONG after=InterlockedCompareExchange(const_cast<volatile LONG*>(sequence),0,0);
        if(before==after) return;
    }
    on=false;
}else on=false;}
void ReleaseResources(){ready=false;if(queue&&fence&&fenceEvent){UINT64 v=++fenceValue;if(SUCCEEDED(queue->Signal(fence.Get(),v))&&fence->GetCompletedValue()<v){fence->SetEventOnCompletion(v,fenceEvent);WaitForSingleObject(fenceEvent,3000);}}buffers.clear();scratch.clear();rtvHeap.Reset();list.Reset();for(auto& a:allocators)a.Reset();pass.Reset();fence.Reset();device.Reset();if(fenceEvent){CloseHandle(fenceEvent);fenceEvent=nullptr;}slotFence.fill(0);}
void Release(){ReleaseResources();initAttempted=false;retryFrames=0;}
bool Init(IDXGISwapChain* sc){ReleaseResources();if(!queue||!sc)return false;DXGI_SWAP_CHAIN_DESC d{};if(FAILED(sc->GetDesc(&d))||d.SampleDesc.Count!=1||d.BufferCount<2||d.BufferCount>8)return false;if(d.BufferDesc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&d.BufferDesc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM&&d.BufferDesc.Format!=DXGI_FORMAT_R10G10B10A2_UNORM&&d.BufferDesc.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT)return false;fmt=d.BufferDesc.Format;w=d.BufferDesc.Width;h=d.BufferDesc.Height;if(!w||!h)return false;if(FAILED(queue->GetDevice(IID_PPV_ARGS(&device)))||FAILED(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence))))return false;fenceEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!fenceEvent)return false;for(auto& a:allocators)if(FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a))))return false;if(FAILED(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocators[0].Get(),nullptr,IID_PPV_ARGS(&list))))return false;list->Close();if(FAILED(pass.Initialize(device.Get(),fmt,fmt)))return false;D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=d.BufferCount;if(FAILED(device->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&rtvHeap))))return false;rtvStep=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);buffers.resize(d.BufferCount);scratch.resize(d.BufferCount);auto r=rtvHeap->GetCPUDescriptorHandleForHeapStart();for(UINT i=0;i<d.BufferCount;++i){if(FAILED(sc->GetBuffer(i,IID_PPV_ARGS(&buffers[i]))))return false;device->CreateRenderTargetView(buffers[i].Get(),nullptr,r);D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=1;hp.VisibleNodeMask=1;D3D12_RESOURCE_DESC rd{};rd.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;rd.Width=w;rd.Height=h;rd.DepthOrArraySize=1;rd.MipLevels=1;rd.Format=fmt;rd.SampleDesc.Count=1;rd.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;if(FAILED(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&rd,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(&scratch[i]))))return false;r.ptr+=rtvStep;}ready=true;return true;}
D3D12_RESOURCE_BARRIER Barrier(ID3D12Resource* r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){D3D12_RESOURCE_BARRIER x{};x.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;x.Transition.pResource=r;x.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;x.Transition.StateBefore=a;x.Transition.StateAfter=b;return x;}
void RenderFrame(IDXGISwapChain* sc){if(!queue)return;if(!ready&&(!initAttempted||++retryFrames>=120)){std::lock_guard g(lock);if(!ready){retryFrames=0;initAttempted=true;Init(sc);}}if(ready){gvc::graphics::Dx12ColorPass::Settings s{};bool on=false;Settings(s,on);if(on){ComPtr<IDXGISwapChain3> v;if(SUCCEEDED(sc->QueryInterface(IID_PPV_ARGS(&v)))){UINT i=v->GetCurrentBackBufferIndex(),slot=i%3;if(i<buffers.size()){if(slotFence[slot]&&fence->GetCompletedValue()<slotFence[slot]){fence->SetEventOnCompletion(slotFence[slot],fenceEvent);WaitForSingleObject(fenceEvent,1000);}if(fence->GetCompletedValue()>=slotFence[slot]&&SUCCEEDED(allocators[slot]->Reset())&&SUCCEEDED(list->Reset(allocators[slot].Get(),nullptr))){auto a=Barrier(buffers[i].Get(),D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_SOURCE);auto b=Barrier(scratch[i].Get(),D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);list->ResourceBarrier(1,&a);list->ResourceBarrier(1,&b);list->CopyResource(scratch[i].Get(),buffers[i].Get());D3D12_RESOURCE_BARRIER m[]{Barrier(scratch[i].Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE),Barrier(buffers[i].Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET)};list->ResourceBarrier(2,m);auto r=rtvHeap->GetCPUDescriptorHandleForHeapStart();r.ptr+=(SIZE_T)i*rtvStep;if(SUCCEEDED(pass.Record(list.Get(),scratch[i].Get(),r,w,h,slot,s))){auto z=Barrier(buffers[i].Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT);list->ResourceBarrier(1,&z);if(SUCCEEDED(list->Close())){ID3D12CommandList* q[]{list.Get()};queue->ExecuteCommandLists(1,q);UINT64 n=++fenceValue;if(SUCCEEDED(queue->Signal(fence.Get(),n)))slotFence[slot]=n;}}}}}}}}
HRESULT STDMETHODCALLTYPE PresentHook(IDXGISwapChain* sc,UINT sync,UINT flags){if(!oldPresent)return DXGI_ERROR_INVALID_CALL;if(!(flags&DXGI_PRESENT_TEST))RenderFrame(sc);return oldPresent(sc,sync,flags);}
HRESULT STDMETHODCALLTYPE Present1Hook(IDXGISwapChain1* sc,UINT sync,UINT flags,const DXGI_PRESENT_PARAMETERS* params){if(!oldPresent1)return DXGI_ERROR_INVALID_CALL;if(!(flags&DXGI_PRESENT_TEST))RenderFrame(sc);return oldPresent1(sc,sync,flags,params);}
HRESULT STDMETHODCALLTYPE ResizeHook(IDXGISwapChain* sc,UINT n,UINT w,UINT h,DXGI_FORMAT f,UINT flags){if(!oldResize)return DXGI_ERROR_INVALID_CALL;{std::lock_guard g(lock);Release();}return oldResize(sc,n,w,h,f,flags);}
}
extern "C" HRESULT WINAPI GVC_CreateDXGIFactory(REFIID i,void** p){std::call_once(loadFlag,LoadReal);if(!f0)return DXGI_ERROR_UNSUPPORTED;HRESULT h=f0(i,p);if(SUCCEEDED(h))HookOut(p);return h;}
extern "C" HRESULT WINAPI GVC_CreateDXGIFactory1(REFIID i,void** p){std::call_once(loadFlag,LoadReal);if(!f1)return DXGI_ERROR_UNSUPPORTED;HRESULT h=f1(i,p);if(SUCCEEDED(h))HookOut(p);return h;}
extern "C" HRESULT WINAPI GVC_CreateDXGIFactory2(UINT x,REFIID i,void** p){std::call_once(loadFlag,LoadReal);if(!f2)return DXGI_ERROR_UNSUPPORTED;HRESULT h=f2(x,i,p);if(SUCCEEDED(h))HookOut(p);return h;}
extern "C" HRESULT WINAPI GVC_DXGIDeclareAdapterRemovalSupport(){std::call_once(loadFlag,LoadReal);using Fn=HRESULT(WINAPI*)();auto p=real?(Fn)GetProcAddress(real,"DXGIDeclareAdapterRemovalSupport"):nullptr;return p?p():DXGI_ERROR_UNSUPPORTED;}
extern "C" HRESULT WINAPI GVC_DXGIGetDebugInterface1(UINT x,REFIID i,void** p){std::call_once(loadFlag,LoadReal);using Fn=HRESULT(WINAPI*)(UINT,REFIID,void**);auto f=real?(Fn)GetProcAddress(real,"DXGIGetDebugInterface1"):nullptr;return f?f(x,i,p):DXGI_ERROR_UNSUPPORTED;}
BOOL WINAPI DllMain(HINSTANCE h,DWORD r,LPVOID){if(r==DLL_PROCESS_ATTACH)DisableThreadLibraryCalls(h);return TRUE;}
