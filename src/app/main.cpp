#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <tlhelp32.h>
#include <cwchar>
#include <cstring>

#include "core/settings.h"
#include "proxy/shared_settings.hpp"

namespace fs = std::filesystem;
namespace {
constexpr int ID_GAME = 101, ID_SAVE = 102, ID_APPLY = 103, ID_RESET = 104, ID_REMOVE = 105;
constexpr int ID_SLIDER_BASE = 200;
HWND g_window{}, g_game_label{}, g_status{};
HWND g_sliders[11]{}, g_values[11]{};
HBRUSH g_backgroundBrush{};
HANDLE g_settingsMapping{};
gvc::proxy::SharedSettings* g_sharedSettings{};
HFONT g_font{};
std::wstring g_game_path;
constexpr int kControlCount = 11;
const wchar_t* kNames[] = {L"Brightness", L"Contrast", L"Saturation", L"Sharpness", L"Exposure", L"Gamma", L"Vibrance", L"Temperature", L"Red channel (R)", L"Green channel (G)", L"Blue channel (B)"};
const int kMin[] = {-100, 0, 0, 0, -200, 50, -100, -100, -100, -100, -100};
const int kMax[] = {100, 200, 200, 200, 200, 200, 100, 100, 100, 100, 100};
const int kDefaults[] = {100, 100, 100, 0, 0, 100, 0, 0, 0, 0, 0};

std::wstring ConfigPath() {
    wchar_t appdata[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH)) return L"GameVisualControl.ini";
    std::wstring folder = std::wstring(appdata) + L"\\GameVisualControl";
    CreateDirectoryW(folder.c_str(), nullptr);
    return folder + L"\\GameVisualControl.ini";
}
void SetStatus(const wchar_t* value) { SetWindowTextW(g_status, value); }
int SliderValue(int index) { return static_cast<int>(SendMessageW(g_sliders[index], TBM_GETPOS, 0, 0)); }
void UpdateValue(int index) {
    wchar_t value[32]{};
    const int v = SliderValue(index);
    if (index == 0 || (index >= 4 && index != 5) || index >= 8) swprintf_s(value, L"%+d", v);
    else swprintf_s(value, L"%d%%", v);
    SetWindowTextW(g_values[index], value);
}
gvc::ImageSettings ReadSettings() {
    gvc::ImageSettings s;
    s.brightness = SliderValue(0) / 100.0F;
    s.contrast = SliderValue(1) / 100.0F;
    s.saturation = SliderValue(2) / 100.0F;
    s.sharpness = SliderValue(3) / 100.0F;
    s.exposure = SliderValue(4) / 100.0F;
    s.gamma = SliderValue(5) / 100.0F;
    s.vibrance = SliderValue(6) / 100.0F;
    s.temperature = SliderValue(7) / 100.0F;
    s.red = 1.0F + SliderValue(8) / 100.0F;
    s.green = 1.0F + SliderValue(9) / 100.0F;
    s.blue = 1.0F + SliderValue(10) / 100.0F;
    s.clamp();
    return s;
}
void SaveSettings() {
    const auto path = ConfigPath();
    for (int i = 0; i < kControlCount; ++i) {
        wchar_t key[24]{}, value[24]{};
        swprintf_s(key, L"Value%d", i);
        swprintf_s(value, L"%d", SliderValue(i));
        WritePrivateProfileStringW(L"Image", key, value, path.c_str());
    }
    WritePrivateProfileStringW(L"General", L"GamePath", g_game_path.c_str(), path.c_str());
}
void LoadSettings() {
    const auto path = ConfigPath();
    for (int i = 0; i < kControlCount; ++i) {
        wchar_t key[24]{};
        swprintf_s(key, L"Value%d", i);
        const int value = GetPrivateProfileIntW(L"Image", key, kDefaults[i], path.c_str());
        SendMessageW(g_sliders[i], TBM_SETPOS, TRUE, std::clamp(value, kMin[i], kMax[i]));
        UpdateValue(i);
    }
    wchar_t game[MAX_PATH]{};
    GetPrivateProfileStringW(L"General", L"GamePath", L"", game, MAX_PATH, path.c_str());
    g_game_path = game;
    SetWindowTextW(g_game_label, g_game_path.empty() ? L"No game selected" : g_game_path.c_str());
}
DWORD FindGameProcessId() {
    const wchar_t* base = wcsrchr(g_game_path.c_str(), L'\\');
    base = base ? base + 1 : g_game_path.c_str();
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
    DWORD found = 0;
    if (Process32FirstW(snapshot, &entry)) do {
        if (_wcsicmp(entry.szExeFile, base) == 0) { found = entry.th32ProcessID; break; }
    } while (Process32NextW(snapshot, &entry));
    CloseHandle(snapshot);
    return found;
}


bool SameFileContents(const std::wstring& a,const std::wstring& b) {
    HANDLE fa=CreateFileW(a.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    HANDLE fb=CreateFileW(b.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(fa==INVALID_HANDLE_VALUE||fb==INVALID_HANDLE_VALUE){if(fa!=INVALID_HANDLE_VALUE)CloseHandle(fa);if(fb!=INVALID_HANDLE_VALUE)CloseHandle(fb);return false;}
    LARGE_INTEGER sa{},sb{};bool same=GetFileSizeEx(fa,&sa)&&GetFileSizeEx(fb,&sb)&&sa.QuadPart==sb.QuadPart;
    char ba[8192]{},bb[8192]{};DWORD ra=0,rb=0;
    while(same){BOOL oka=ReadFile(fa,ba,sizeof(ba),&ra,nullptr),okb=ReadFile(fb,bb,sizeof(bb),&rb,nullptr);if(!oka||!okb||ra!=rb){same=false;break;}if(!ra)break;if(memcmp(ba,bb,ra)!=0){same=false;break;}}
    CloseHandle(fa);CloseHandle(fb);return same;
}
bool InitializeSharedSettings() {
    g_settingsMapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(gvc::proxy::SharedSettings),gvc::proxy::kSettingsMappingName);
    if(!g_settingsMapping)return false;
    g_sharedSettings=static_cast<gvc::proxy::SharedSettings*>(MapViewOfFile(g_settingsMapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(gvc::proxy::SharedSettings)));
    if(!g_sharedSettings)return false;
    *g_sharedSettings=gvc::proxy::SharedSettings{};
    return true;
}
void PublishSettings(bool enable) {
    if (!g_sharedSettings) return;
    InterlockedIncrement(reinterpret_cast<volatile LONG*>(&g_sharedSettings->sequence));
    const auto s = ReadSettings();
    g_sharedSettings->magic = gvc::proxy::kSettingsMagic;
    g_sharedSettings->version = 5;
    g_sharedSettings->enabled = enable ? 1u : 0u;
    g_sharedSettings->brightness=s.brightness; g_sharedSettings->contrast=s.contrast;
    g_sharedSettings->saturation=s.saturation; g_sharedSettings->sharpness=s.sharpness;
    g_sharedSettings->exposure=s.exposure; g_sharedSettings->gamma=s.gamma;
    g_sharedSettings->vibrance=s.vibrance; g_sharedSettings->temperature=s.temperature;
    g_sharedSettings->red=s.red; g_sharedSettings->green=s.green; g_sharedSettings->blue=s.blue;
    InterlockedIncrement(reinterpret_cast<volatile LONG*>(&g_sharedSettings->sequence));
}
bool LiveUpdateEnabled() {
    return g_sharedSettings && g_sharedSettings->magic == gvc::proxy::kSettingsMagic &&
           g_sharedSettings->version == 5 && g_sharedSettings->enabled != 0;
}
bool ApplyProxy() {
    if(g_game_path.empty()){SetStatus(L"Choose the game's EXE first.");return false;}
    if(!g_sharedSettings&&!InitializeSharedSettings()){SetStatus(L"Could not create the settings channel.");return false;}
    const auto settings=ReadSettings();
        PublishSettings(true);
    wchar_t appPath[MAX_PATH]{};if(!GetModuleFileNameW(nullptr,appPath,MAX_PATH)){SetStatus(L"Could not locate GameVisualControl.exe.");return false;}
    std::wstring source=appPath;auto appSlash=source.find_last_of(L"\\/");source.resize(appSlash==std::wstring::npos?0:appSlash+1);source+=L"dxgi.dll";
    if(GetFileAttributesW(source.c_str())==INVALID_FILE_ATTRIBUTES){SetStatus(L"dxgi.dll is missing beside GameVisualControl.exe.");return false;}
    std::wstring destination=g_game_path;auto gameSlash=destination.find_last_of(L"\\/");destination.resize(gameSlash==std::wstring::npos?0:gameSlash+1);destination+=L"dxgi.dll";
    if(FindGameProcessId()!=0){SetStatus(L"Close the game first. Apply again, then launch it.");return false;}
    const DWORD destinationAttrs=GetFileAttributesW(destination.c_str());
    if(destinationAttrs!=INVALID_FILE_ATTRIBUTES){
        if(SameFileContents(source,destination)){
            SetStatus(L"Current GameVisualControl proxy is installed. Keep this app open and launch/restart the game.");return true;
        }
        std::wstring backup=destination+L".gvc-backup";
        if(GetFileAttributesW(backup.c_str())!=INVALID_FILE_ATTRIBUTES){
            SetStatus(L"Update blocked: dxgi.dll.gvc-backup already exists. Keep that backup safe and rename it before updating.");return false;
        }
        if(MessageBoxW(g_window,L"A different dxgi.dll already exists in this game folder. Replace it with this GameVisualControl version? The old file will be preserved as dxgi.dll.gvc-backup. Do not continue if this belongs to another mod or tool.",L"GameVisualControl - Update DXGI proxy",MB_YESNO|MB_ICONWARNING)!=IDYES){
            SetStatus(L"Update cancelled; existing dxgi.dll was kept.");return false;
        }
        if(!MoveFileExW(destination.c_str(),backup.c_str(),MOVEFILE_WRITE_THROUGH)){
            SetStatus(L"Could not back up the existing dxgi.dll.");return false;
        }
        if(!CopyFileW(source.c_str(),destination.c_str(),TRUE)){
            MoveFileExW(backup.c_str(),destination.c_str(),MOVEFILE_WRITE_THROUGH);
            SetStatus(L"Update failed; previous dxgi.dll was restored.");return false;
        }
        SetStatus(L"GameVisualControl proxy updated. Keep this app open and launch the game.");return true;
    }
    if(MessageBoxW(g_window,L"This installs a local DXGI proxy in the selected game folder. Do not use it with games protected by anti-cheat or integrity checks. Continue?",L"GameVisualControl - DX12 proxy",MB_YESNO|MB_ICONWARNING)!=IDYES){SetStatus(L"Proxy installation cancelled.");return false;}
    if(!CopyFileW(source.c_str(),destination.c_str(),TRUE)){SetStatus(L"Could not install dxgi.dll. Check game-folder permissions.");return false;}
    SetStatus(L"DX12 proxy installed. Keep GameVisualControl open, then launch the game.");return true;
}

bool RemoveProxy() {
    if(g_game_path.empty()){SetStatus(L"Choose the game's EXE first.");return false;}
    wchar_t appPath[MAX_PATH]{};if(!GetModuleFileNameW(nullptr,appPath,MAX_PATH)){SetStatus(L"Could not locate GameVisualControl.exe.");return false;}
    std::wstring source=appPath;auto a=source.find_last_of(L"\\/");source.resize(a==std::wstring::npos?0:a+1);source+=L"dxgi.dll";
    std::wstring destination=g_game_path;auto b=destination.find_last_of(L"\\/");destination.resize(b==std::wstring::npos?0:b+1);destination+=L"dxgi.dll";
    if(GetFileAttributesW(destination.c_str())==INVALID_FILE_ATTRIBUTES){SetStatus(L"No dxgi.dll is installed in this game folder.");return false;}
    if(GetFileAttributesW(source.c_str())==INVALID_FILE_ATTRIBUTES||!SameFileContents(source,destination)){SetStatus(L"Not removed: this dxgi.dll is not an exact match for the current GameVisualControl proxy.");return false;}
    if(FindGameProcessId()!=0){SetStatus(L"Close the game before removing its DXGI proxy.");return false;}
    if(!DeleteFileW(destination.c_str())){SetStatus(L"Could not remove dxgi.dll. Check folder permissions.");return false;}
    SetStatus(L"GameVisualControl DXGI proxy removed.");return true;
}

void ChooseGame() {
    wchar_t file[MAX_PATH]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_window;
    dialog.lpstrFilter = L"Game executable (*.exe)\0*.exe\0All files (*.*)\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    dialog.lpstrTitle = L"Select game executable";
    if (GetOpenFileNameW(&dialog)) {
        g_game_path = file;
        SetWindowTextW(g_game_label, g_game_path.c_str());
        SetStatus(L"Game selected. Apply installs the DX12 proxy only if safe.");
    }
}
void AddLabel(const wchar_t* text, int x, int y, int width, int height, int id = 0) {
    HWND control = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE,
        x, y, width, height, g_window, id ? reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)) : nullptr,
        GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
}
void AddButton(const wchar_t* text, int id, int x, int y, int width) {
    HWND control = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        x, y, width, 34, g_window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
}
void AddSlider(int index, int y) {
    AddLabel(kNames[index], 28, y, 230, 22);
    g_values[index] = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_RIGHT,
        390, y, 62, 22, g_window, nullptr, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(g_values[index], WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    g_sliders[index] = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
        WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS | TBS_HORZ,
        28, y + 25, 424, 34, g_window,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_SLIDER_BASE + index)),
        GetModuleHandleW(nullptr), nullptr);
    SendMessageW(g_sliders[index], TBM_SETRANGE, TRUE, MAKELONG(kMin[index], kMax[index]));
    SendMessageW(g_sliders[index], TBM_SETPOS, TRUE, kDefaults[index]);
    SendMessageW(g_sliders[index], WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    UpdateValue(index);
}
LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wparam);
        SetTextColor(dc, RGB(226, 232, 240));
        SetBkColor(dc, RGB(24, 29, 39));
        return reinterpret_cast<LRESULT>(g_backgroundBrush);
    }
    case WM_CTLCOLORBTN: {
        HDC dc = reinterpret_cast<HDC>(wparam);
        SetTextColor(dc, RGB(245, 247, 250));
        SetBkColor(dc, RGB(43, 55, 75));
        return reinterpret_cast<LRESULT>(g_backgroundBrush);
    }
    case WM_HSCROLL:
        for (int i = 0; i < kControlCount; ++i) if (reinterpret_cast<HWND>(lparam) == g_sliders[i]) UpdateValue(i);
        if (LiveUpdateEnabled()) PublishSettings(true);
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case ID_GAME: ChooseGame(); return 0;
        case ID_SAVE: SaveSettings(); SetStatus(L"Settings saved locally."); return 0;
        case ID_APPLY: SaveSettings(); ApplyProxy(); return 0;
        case ID_REMOVE: RemoveProxy(); return 0;
        case ID_RESET:
            for (int i = 0; i < kControlCount; ++i) {
                SendMessageW(g_sliders[i], TBM_SETPOS, TRUE, kDefaults[i]);
                UpdateValue(i);
            }
            if (LiveUpdateEnabled()) PublishSettings(true);
            SetStatus(L"Image settings updated live.");
            return 0;
        }
        break;
    case WM_DESTROY:
        if (g_sharedSettings) UnmapViewOfFile(g_sharedSettings);
        if (g_settingsMapping) CloseHandle(g_settingsMapping);
        if (g_font) DeleteObject(g_font);
        if (g_backgroundBrush) DeleteObject(g_backgroundBrush);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES};
    InitCommonControlsEx(&controls);
    const wchar_t className[] = L"GVCStandaloneWindow";
    WNDCLASSW wc{};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = className;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(24, 29, 39));
    g_backgroundBrush = static_cast<HBRUSH>(wc.hbrBackground);
    if (!RegisterClassW(&wc)) return 1;
    g_window = CreateWindowExW(WS_EX_CONTROLPARENT, className, L"GameVisualControl",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 520, 1000, nullptr, nullptr, instance, nullptr);
    if (!g_window) return 1;
    g_font = CreateFontW(-16, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    AddLabel(L"GAME VISUAL CONTROL", 28, 20, 360, 30);
    AddLabel(L"IMAGE TUNING  /  DIRECTX 12", 28, 54, 420, 22);
    AddSlider(0, 100);
    AddSlider(1, 164);
    AddSlider(2, 228);
    AddSlider(3, 292);
    AddSlider(4, 356);
    AddSlider(5, 420);
    AddSlider(6, 484);
    AddSlider(7, 548);
    AddLabel(L"COLOR CHANNEL MIXER", 28, 592, 300, 22);
    AddSlider(8, 612); AddSlider(9, 676); AddSlider(10, 740);
    AddButton(L"Choose game...", ID_GAME, 28, 820, 130);
    g_game_label = CreateWindowExW(0, L"STATIC", L"No game selected",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 170, 826, 280, 24, g_window, nullptr, instance, nullptr);
    SendMessageW(g_game_label, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    AddButton(L"Reset", ID_RESET, 28, 864, 90);
    AddButton(L"Save", ID_SAVE, 130, 864, 90);
    AddButton(L"Apply", ID_APPLY, 232, 864, 120);
    AddButton(L"Remove DLL", ID_REMOVE, 362, 864, 108);
    g_status = CreateWindowExW(0, L"STATIC",
        L"Select a game, Apply to install the DX12 proxy, then launch the game.",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 28, 910, 430, 38, g_window, nullptr, instance, nullptr);
    SendMessageW(g_status, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    LoadSettings();
    if (!InitializeSharedSettings()) SetStatus(L"Settings channel could not be initialized.");
    ShowWindow(g_window, show);
    UpdateWindow(g_window);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}