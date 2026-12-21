#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <atomic>
#include <mutex>
#include <algorithm>
#include <cstring>
#include "app/control_protocol.hpp"
using Microsoft::WRL::ComPtr;
namespace WGC = winrt::Windows::Graphics::Capture;
namespace WDX = winrt::Windows::Graphics::DirectX;
namespace WDX11 = winrt::Windows::Graphics::DirectX::Direct3D11;

// The SDK interop header does not expose this COM interface consistently
// across Windows SDK revisions. Declare its documented ABI and IID locally.
MIDL_INTERFACE("A9B3D012-3DF2-4EE3-B8D1-8695F457D3C1")
GvcDirect3DDxgiInterfaceAccess : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID iid, void** value) = 0;
};

namespace {
constexpr wchar_t kPipe[]=L"\\\\.\\pipe\\GameVisualControl.DX12";
std::mutex frameMutex;
ComPtr<ID3D11Texture2D> latestFrame, displayedFrame;
gvc::ControlMessage settings{};
ComPtr<ID3D11Device> device;
ComPtr<ID3D11DeviceContext> context;
ComPtr<IDXGISwapChain1> swapchain;
ComPtr<ID3D11RenderTargetView> targetView;
ComPtr<ID3D11VertexShader> vs;
ComPtr<ID3D11PixelShader> ps;
ComPtr<ID3D11SamplerState> samplerState;
ComPtr<ID3D11Buffer> constants;
ComPtr<ID3D11ShaderResourceView> frameSrv;
UINT targetWidth=1,targetHeight=1;
struct Params { float brightness,contrast,saturation,levelPlus; };
bool MakeShaders() {
 const char* vertex="struct O{float4 p:SV_POSITION;float2 uv:TEXCOORD;};O main(uint id:SV_VertexID){O o;float2 p=float2((id<<1)&2,id&2);o.uv=float2(p.x,1-p.y);o.p=float4(p*float2(2,-2)+float2(-1,1),0,1);return o;}";
 const char* pixel="Texture2D t:register(t0);SamplerState s:register(s0);cbuffer C:register(b0){float b;float c;float sat;float lp;}float4 main(float4 p:SV_POSITION,float2 uv:TEXCOORD):SV_TARGET{float4 v=t.Sample(s,uv);float3 x=(v.rgb-0.5)*c+0.5+b;float y=dot(x,float3(0.2126,0.7152,0.0722));x=lerp(y.xxx,x,sat);x=max(0,(x+lp)/(1+lp));return float4(saturate(x),1);}";
 ComPtr<ID3DBlob> vb,pb,err;
 if(FAILED(D3DCompile(vertex,strlen(vertex),nullptr,nullptr,nullptr,"main","vs_5_0",0,0,&vb,&err)))return false;
 if(FAILED(D3DCompile(pixel,strlen(pixel),nullptr,nullptr,nullptr,"main","ps_5_0",0,0,&pb,&err)))return false;
 if(FAILED(device->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,&vs)))return false;
 if(FAILED(device->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,&ps)))return false;
 D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;
 if(FAILED(device->CreateSamplerState(&sd,&samplerState)))return false;
 D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(Params);bd.Usage=D3D11_USAGE_DEFAULT;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
 return SUCCEEDED(device->CreateBuffer(&bd,nullptr,&constants));
}
bool MakeBackbuffer(UINT w,UINT h) {
 targetWidth=std::max(1u,w);targetHeight=std::max(1u,h);targetView.Reset();
 if(FAILED(swapchain->ResizeBuffers(0,targetWidth,targetHeight,DXGI_FORMAT_UNKNOWN,0)))return false;
 ComPtr<ID3D11Texture2D> back;
 return SUCCEEDED(swapchain->GetBuffer(0,IID_PPV_ARGS(&back)))&&SUCCEEDED(device->CreateRenderTargetView(back.Get(),nullptr,&targetView));
}
bool InitD3D(HWND hwnd,UINT w,UINT h) {
 D3D_FEATURE_LEVEL fl{};UINT flags=D3D11_CREATE_DEVICE_BGRA_SUPPORT;
 if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,flags,nullptr,0,D3D11_SDK_VERSION,&device,&fl,&context)))return false;
 ComPtr<IDXGIDevice> xd;ComPtr<IDXGIAdapter> ad;ComPtr<IDXGIFactory2> fac;
 if(FAILED(device.As(&xd))||FAILED(xd->GetAdapter(&ad))||FAILED(ad->GetParent(IID_PPV_ARGS(&fac))))return false;
 DXGI_SWAP_CHAIN_DESC1 d{};d.Width=std::max(1u,w);d.Height=std::max(1u,h);d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.SampleDesc.Count=1;d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;d.BufferCount=2;d.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
 if(FAILED(fac->CreateSwapChainForHwnd(device.Get(),hwnd,&d,nullptr,nullptr,&swapchain)))return false;
 return MakeBackbuffer(w,h)&&MakeShaders();
}
void Draw() {
 ComPtr<ID3D11Texture2D> frame;gvc::ControlMessage cfg;
 {std::lock_guard lock(frameMutex);frame=latestFrame;cfg=settings;}
 if(!frame||!targetView)return;
 if(frame.Get()!=displayedFrame.Get()){displayedFrame=frame;frameSrv.Reset();if(FAILED(device->CreateShaderResourceView(frame.Get(),nullptr,&frameSrv)))return;}
 Params p{cfg.brightness,cfg.contrast,cfg.saturation,cfg.levelPlus};context->UpdateSubresource(constants.Get(),0,nullptr,&p,0,0);
 ID3D11RenderTargetView* rt=targetView.Get();context->OMSetRenderTargets(1,&rt,nullptr);
 D3D11_VIEWPORT vp{0,0,static_cast<float>(targetWidth),static_cast<float>(targetHeight),0,1};context->RSSetViewports(1,&vp);
 context->IASetInputLayout(nullptr);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);context->VSSetShader(vs.Get(),nullptr,0);context->PSSetShader(ps.Get(),nullptr,0);
 ID3D11ShaderResourceView* srv=frameSrv.Get();ID3D11SamplerState* sm=samplerState.Get();ID3D11Buffer* cb=constants.Get();
 context->PSSetShaderResources(0,1,&srv);context->PSSetSamplers(0,1,&sm);context->PSSetConstantBuffers(0,1,&cb);context->Draw(3,0);
 ID3D11ShaderResourceView* none=nullptr;context->PSSetShaderResources(0,1,&none);swapchain->Present(1,0);
}
struct WindowSearch{DWORD pid;HWND hwnd;};
BOOL CALLBACK FindWindowForPid(HWND h,LPARAM value){auto*f=reinterpret_cast<WindowSearch*>(value);DWORD p=0;GetWindowThreadProcessId(h,&p);if(p==f->pid&&IsWindowVisible(h)&&GetWindow(h,GW_OWNER)==nullptr){f->hwnd=h;return FALSE;}return TRUE;}
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
 try{winrt::init_apartment(winrt::apartment_type::multi_threaded);}catch(...){return 2;}
 HANDLE pipe=CreateNamedPipeW(kPipe,PIPE_ACCESS_INBOUND,PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT,1,sizeof(gvc::ControlMessage),sizeof(gvc::ControlMessage),0,nullptr);
 if(pipe==INVALID_HANDLE_VALUE)return 3;
 BOOL conn=ConnectNamedPipe(pipe,nullptr)?TRUE:(GetLastError()==ERROR_PIPE_CONNECTED);gvc::ControlMessage cfg{};DWORD got=0;
 bool ok=conn&&ReadFile(pipe,&cfg,sizeof(cfg),&got,nullptr)&&got==sizeof(cfg)&&cfg.magic==gvc::kControlMagic&&cfg.version==gvc::kControlVersion&&cfg.bytes==sizeof(cfg);
 DisconnectNamedPipe(pipe);CloseHandle(pipe);if(!ok||!cfg.targetPid)return 4;
 WindowSearch search{cfg.targetPid,nullptr};EnumWindows(FindWindowForPid,reinterpret_cast<LPARAM>(&search));HWND game=search.hwnd;if(!game)return 5;
 RECT cr{};GetClientRect(game,&cr);POINT pt{0,0};ClientToScreen(game,&pt);UINT w=std::max(1L,cr.right-cr.left),h=std::max(1L,cr.bottom-cr.top);
 WNDCLASSW wc{};wc.lpfnWndProc=[](HWND h,UINT m,WPARAM w,LPARAM l)->LRESULT{if(m==WM_NCHITTEST)return HTTRANSPARENT;return DefWindowProcW(h,m,w,l);};wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"GVCWgcOverlay";RegisterClassW(&wc);
 HWND overlay=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"",WS_POPUP,pt.x,pt.y,w,h,nullptr,nullptr,wc.hInstance,nullptr);
 if(!overlay||!InitD3D(overlay,w,h))return 6;
 SetWindowDisplayAffinity(overlay,WDA_EXCLUDEFROMCAPTURE);ShowWindow(overlay,SW_SHOWNOACTIVATE);
 try{
  auto interop=winrt::get_activation_factory<WGC::GraphicsCaptureItem,IGraphicsCaptureItemInterop>();WGC::GraphicsCaptureItem item{nullptr};
  winrt::check_hresult(interop->CreateForWindow(game,winrt::guid_of<WGC::GraphicsCaptureItem>(),winrt::put_abi(item)));
  ComPtr<IDXGIDevice> dxgi;winrt::check_hresult(device.As(&dxgi));winrt::com_ptr<IInspectable> inspectable;
  winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(),inspectable.put()));WDX11::IDirect3DDevice winDevice=inspectable.as<WDX11::IDirect3DDevice>();
  auto pool=WGC::Direct3D11CaptureFramePool::CreateFreeThreaded(winDevice,WDX::DirectXPixelFormat::B8G8R8A8UIntNormalized,2,item.Size());
  auto session=pool.CreateCaptureSession(item);
  pool.FrameArrived([&](auto const& sender,auto const&){auto f=sender.TryGetNextFrame();if(!f)return;auto access=f.Surface().as<GvcDirect3DDxgiInterfaceAccess>();ComPtr<ID3D11Texture2D> tex;if(SUCCEEDED(access->GetInterface(IID_PPV_ARGS(&tex)))){std::lock_guard lock(frameMutex);latestFrame=tex;}});
  session.StartCapture();MSG m{};
  while(IsWindow(game)&&IsWindow(overlay)){
   RECT r{};GetClientRect(game,&r);POINT p{0,0};ClientToScreen(game,&p);UINT nw=std::max(1L,r.right-r.left),nh=std::max(1L,r.bottom-r.top);
   SetWindowPos(overlay,HWND_TOPMOST,p.x,p.y,nw,nh,SWP_NOACTIVATE);
   if(nw!=targetWidth||nh!=targetHeight)MakeBackbuffer(nw,nh);
   Draw();while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}
   if(GetAsyncKeyState(VK_END)&1)break;Sleep(1);
  }
  session.Close();pool.Close();
 }catch(...){DestroyWindow(overlay);return 7;}
 DestroyWindow(overlay);return 0;
}