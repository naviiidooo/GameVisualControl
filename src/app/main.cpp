#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <string>
#include <algorithm>
#include <cwchar>
#include "core/settings.h"

namespace {
constexpr int ID_GAME=105, ID_SAVE=106, ID_RESET=107, ID_ENABLE=108;
HWND g_window{}, g_gameLabel{}, g_valueLabels[4]{}, g_sliders[4]{}, g_enable{};
std::wstring g_gamePath;
const wchar_t* g_names[] = {L"Brightness",L"Contrast",L"Saturation",L"LevelPlus"};

std::wstring ConfigPath() {
    wchar_t appData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"APPDATA",appData,MAX_PATH)) return L"settings.ini";
    std::wstring dir=std::wstring(appData)+L"\\GameVisualControl";
    CreateDirectoryW(dir.c_str(),nullptr);
    return dir+L"\\settings.ini";
}
void SetValueText(int i) {
    int v=static_cast<int>(SendMessageW(g_sliders[i],TBM_GETPOS,0,0));
    wchar_t t[32]{};
    if(i==0) swprintf_s(t,L"%+d",v); else swprintf_s(t,L"%d%%",v);
    SetWindowTextW(g_valueLabels[i],t);
}
void LoadSettings() {
    auto p=ConfigPath(); const int d[]={0,100,100,0}, lo[]={-100,0,0,0}, hi[]={100,200,200,100};
    for(int i=0;i<4;++i) {
        wchar_t k[24]{}; swprintf_s(k,L"Value%d",i);
        int v=GetPrivateProfileIntW(L"Image",k,d[i],p.c_str());
        SendMessageW(g_sliders[i],TBM_SETPOS,TRUE,std::clamp(v,lo[i],hi[i])); SetValueText(i);
    }
    wchar_t game[MAX_PATH]{};
    GetPrivateProfileStringW(L"General",L"GamePath",L"",game,MAX_PATH,p.c_str());
    g_gamePath=game; SetWindowTextW(g_gameLabel,g_gamePath.empty()?L"No game selected":g_gamePath.c_str());
    SendMessageW(g_enable,BM_SETCHECK,GetPrivateProfileIntW(L"General",L"Enabled",0,p.c_str())?BST_CHECKED:BST_UNCHECKED,0);
}
void SaveSettings() {
    auto p=ConfigPath();
    for(int i=0;i<4;++i) {
        wchar_t k[24]{},v[24]{}; swprintf_s(k,L"Value%d",i);
        swprintf_s(v,L"%d",static_cast<int>(SendMessageW(g_sliders[i],TBM_GETPOS,0,0)));
        WritePrivateProfileStringW(L"Image",k,v,p.c_str());
    }
    WritePrivateProfileStringW(L"General",L"GamePath",g_gamePath.c_str(),p.c_str());
    WritePrivateProfileStringW(L"General",L"Enabled",SendMessageW(g_enable,BM_GETCHECK,0,0)==BST_CHECKED?L"1":L"0",p.c_str());
    MessageBoxW(g_window,L"Settings saved.",L"GameVisualControl",MB_OK|MB_ICONINFORMATION);
}
void Label(const wchar_t* s,int x,int y,int w,int h) {
    CreateWindowExW(0,L"STATIC",s,WS_CHILD|WS_VISIBLE,x,y,w,h,g_window,nullptr,GetModuleHandleW(nullptr),nullptr);
}
void Slider(int i,int y,int low,int high,int initial) {
    Label(g_names[i],34,y,180,22);
    g_sliders[i]=CreateWindowExW(0,TRACKBAR_CLASSW,L"",WS_CHILD|WS_VISIBLE|TBS_AUTOTICKS,34,y+22,390,40,g_window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(101+i)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(g_sliders[i],TBM_SETRANGE,TRUE,MAKELONG(low,high));
    SendMessageW(g_sliders[i],TBM_SETPOS,TRUE,initial);
    g_valueLabels[i]=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_RIGHT,380,y,44,22,g_window,nullptr,GetModuleHandleW(nullptr),nullptr);
    SetValueText(i);
}
LRESULT CALLBACK WindowProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    switch(m) {
    case WM_HSCROLL:
        for(int i=0;i<4;++i) if(reinterpret_cast<HWND>(l)==g_sliders[i]) SetValueText(i);
        return 0;
    case WM_COMMAND:
        switch(LOWORD(w)) {
        case ID_GAME: {
            wchar_t file[MAX_PATH]{};
            OPENFILENAMEW ofn{}; ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=h;
            ofn.lpstrFilter=L"Game executable (*.exe)\0*.exe\0All files (*.*)\0*.*\0";
            ofn.lpstrFile=file; ofn.nMaxFile=MAX_PATH; ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
            ofn.lpstrTitle=L"Select game executable";
            if(GetOpenFileNameW(&ofn)){g_gamePath=file;SetWindowTextW(g_gameLabel,g_gamePath.c_str());}
            return 0;
        }
        case ID_SAVE: SaveSettings(); return 0;
        case ID_RESET: {const int d[]={0,100,100,0};for(int i=0;i<4;++i){SendMessageW(g_sliders[i],TBM_SETPOS,TRUE,d[i]);SetValueText(i);}return 0;}
        } break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES}; InitCommonControlsEx(&cc);
    const wchar_t cls[]=L"GVCMainWindow"; WNDCLASSW wc{};
    wc.lpfnWndProc=WindowProc;wc.hInstance=instance;wc.lpszClassName=cls;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    if(!RegisterClassW(&wc)) return 1;
    g_window=CreateWindowExW(0,cls,L"GameVisualControl",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
        CW_USEDEFAULT,CW_USEDEFAULT,500,585,nullptr,nullptr,instance,nullptr);
    if(!g_window)return 1;
    Label(L"GAME VISUAL CONTROL",28,18,330,28);
    Label(L"Image adjustments",28,58,300,22);
    Slider(0,95,-100,100,0); Slider(1,180,0,200,100); Slider(2,265,0,200,100); Slider(3,350,0,100,0);
    g_enable=CreateWindowExW(0,L"BUTTON",L"Enable profile (game effects not connected yet)",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,
        30,430,420,26,g_window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_ENABLE)),instance,nullptr);
    CreateWindowExW(0,L"BUTTON",L"Choose game...",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,30,465,130,32,g_window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_GAME)),instance,nullptr);
    g_gameLabel=CreateWindowExW(0,L"STATIC",L"No game selected",WS_CHILD|WS_VISIBLE|SS_LEFT,170,470,280,24,g_window,nullptr,instance,nullptr);
    CreateWindowExW(0,L"BUTTON",L"Reset",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,210,515,100,32,g_window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_RESET)),instance,nullptr);
    CreateWindowExW(0,L"BUTTON",L"Save settings",WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,320,515,130,32,g_window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_SAVE)),instance,nullptr);
    LoadSettings(); ShowWindow(g_window,show); UpdateWindow(g_window);
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return static_cast<int>(msg.wParam);
}
