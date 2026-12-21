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
#include "app/control_protocol.hpp"
#include "proxy/shared_settings.hpp"

namespace fs = std::filesystem;
namespace {
constexpr int ID_GAME = 101, ID_SAVE = 102, ID_APPLY = 103, ID_RESET = 104;
constexpr int ID_SLIDER_BASE = 200;
constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\GameVisualControl.DX12";
HWND g_window{}, g_game_label{}, g_status{}, g_enable{};
HWND g_sliders[4]{}, g_values[4]{};
HANDLE g_settingsMapping{};
gvc::proxy::SharedSettings* g_sharedSettings{};
HFONT g_font{};
std::wstring g_game_path;
const wchar_t* kNames[] = {L"Brightness", L"Contrast", L"Saturation", L"LevelPlus"};
const int kMin[] = {-100, 0, 0, 0};
const int kMax[] = {100, 200, 200, 100};
const int kDefaults[] = {0, 100, 100, 0};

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
    if (index == 0) swprintf_s(value, L"%+d", v);
    else swprintf_s(value, L"%d%%", v);
    SetWindowTextW(g_values[index], value);
}
gvc::ImageSettings ReadSettings() {
    gvc::ImageSettings s;
    s.brightness = SliderValue(0) / 100.0F;
    s.contrast = SliderValue(1) / 100.0F;
    s.saturation = SliderValue(2) / 100.0F;
    s.levelPlus = SliderValue(3) / 100.0F;
    s.clamp();
    return s;
}
void SaveSettings() {
    const auto path = ConfigPath();
    for (int i = 0; i < 4; ++i) {
        wchar_t key[24]{}, value[24]{};
        swprintf_s(key, L"Value%d", i);
        swprintf_s(value, L"%d", SliderValue(i));
        WritePrivateProfileStringW(L"Image", key, value, path.c_str());
    }
    WritePrivateProfileStringW(L"General", L"GamePath", g_game_path.c_str(), path.c_str());
    WritePrivateProfileStringW(L"General", L"Enabled",
        SendMessageW(g_enable, BM_GETCHECK, 0, 0) == BST_CHECKED ? L"1" : L"0", path.c_str());
}
void LoadSettings() {
    const auto path = ConfigPath();
    for (int i = 0; i < 4; ++i) {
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
    SendMessageW(g_enable, BM_SETCHECK,
        GetPrivateProfileIntW(L"General", L"Enabled", 0, path.c_str()) ? BST_CHECKED : BST_UNCHECKED, 0);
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
bool SendToDx12Host() {
    if (SendMessageW(g_enable, BM_GETCHECK, 0, 0) != BST_CHECKED) {
        SetStatus(L"Profile is disabled. Enable it before applying."); return false;
    }
    if (g_game_path.empty()) { SetStatus(L"Choose the running game's executable first."); return false; }
    const DWORD pid = FindGameProcessId();
    if (!pid) { SetStatus(L"Game process not found. Start the game, then press Apply."); return false; }
    wchar_t appPath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, appPath, MAX_PATH);
    std::wstring hostPath(appPath);
    const auto slash = hostPath.find_last_of(L"\\/");
    hostPath.resize(slash == std::wstring::npos ? 0 : slash + 1);
    hostPath += L"GameVisualControl-CaptureHost.exe";
    if (GetFileAttributesW(hostPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        SetStatus(L"Capture host executable is missing beside GameVisualControl.exe."); return false;
    }
    STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{};
    std::wstring command = L"\"" + hostPath + L"\"";
    if (!CreateProcessW(hostPath.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        SetStatus(L"Could not start the capture host."); return false;
    }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    if (!WaitNamedPipeW(kPipeName, 8000)) {
        SetStatus(L"Capture host did not create its control pipe."); return false;
    }
    HANDLE pipe = CreateFileW(kPipeName, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) { SetStatus(L"Could not connect to the capture host."); return false; }
    const auto settings = ReadSettings();
    gvc::ControlMessage message{};
    message.magic=gvc::kControlMagic; message.version=gvc::kControlVersion; message.bytes=sizeof(message);
    message.enabled=1; message.brightness=settings.brightness; message.contrast=settings.contrast;
    message.saturation=settings.saturation; message.levelPlus=settings.levelPlus; message.targetPid=pid;
    DWORD written=0; const BOOL ok=WriteFile(pipe,&message,sizeof(message),&written,nullptr);
    CloseHandle(pipe);
    if (!ok || written!=sizeof(message)) { SetStatus(L"Could not send capture settings."); return false; }
    SetStatus(L"Capture overlay started. Press END to close it.");
    return true;
}

bool SameFileContents(const std::wstring& a, const std::wstring& b) {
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
bool ApplyProxy() {
    if(g_game_path.empty()){SetStatus(L"Choose the game's EXE first.");return false;}
    if(!g_sharedSettings&&!InitializeSharedSettings()){SetStatus(L"Could not create the settings channel.");return false;}
    const auto settings=ReadSettings();
    g_sharedSettings->magic=gvc::proxy::kSettingsMagic;g_sharedSettings->version=1;
    g_sharedSettings->enabled=SendMessageW(g_enable,BM_GETCHECK,0,0)==BST_CHECKED?1u:0u;
    g_sharedSettings->brightness=settings.brightness;g_sharedSettings->contrast=settings.contrast;
    g_sharedSettings->saturation=settings.saturation;g_sharedSettings->levelPlus=settings.levelPlus;
    wchar_t appPath[MAX_PATH]{};if(!GetModuleFileNameW(nullptr,appPath,MAX_PATH)){SetStatus(L"Could not locate GameVisualControl.exe.");return false;}
    std::wstring source=appPath;auto appSlash=source.find_last_of(L"\\/");source.resize(appSlash==std::wstring::npos?0:appSlash+1);source+=L"dxgi.dll";
    if(GetFileAttributesW(source.c_str())==INVALID_FILE_ATTRIBUTES){SetStatus(L"dxgi.dll is missing beside GameVisualControl.exe.");return false;}
    std::wstring destination=g_game_path;auto gameSlash=destination.find_last_of(L"\\/");destination.resize(gameSlash==std::wstring::npos?0:gameSlash+1);destination+=L"dxgi.dll";
    const DWORD attrs=GetFileAttributesW(destination.c_str());
    if(attrs!=INVALID_FILE_ATTRIBUTES){
        if(!SameFileContents(source,destination)){SetStatus(L"An existing dxgi.dll was found. It was not overwritten.");return false;}
        SetStatus(L"GameVisualControl DXGI proxy is installed. Keep this app open and launch/restart the game.");
        return true;
    }
    if(FindGameProcessId()!=0){SetStatus(L"Close the game first. Apply again, then launch it.");return false;}
    if(!CopyFileW(source.c_str(),destination.c_str(),TRUE)){SetStatus(L"Could not install dxgi.dll. Check game-folder permissions.");return false;}
    SetStatus(L"DX12 proxy installed. Keep GameVisualControl open, then launch the game.");
    return true;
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
        SetStatus(L"Game selected. The app will not modify the game folder.");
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
    case WM_HSCROLL:
        for (int i = 0; i < 4; ++i) if (reinterpret_cast<HWND>(lparam) == g_sliders[i]) UpdateValue(i);
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case ID_GAME: ChooseGame(); return 0;
        case ID_SAVE: SaveSettings(); SetStatus(L"Settings saved locally."); return 0;
        case ID_APPLY: SaveSettings(); ApplyProxy(); return 0;
        case ID_RESET:
            for (int i = 0; i < 4; ++i) {
                SendMessageW(g_sliders[i], TBM_SETPOS, TRUE, kDefaults[i]);
                UpdateValue(i);
            }
            SetStatus(L"Neutral image settings restored. Press Save or Apply.");
            return 0;
        }
        break;
    case WM_DESTROY:
        if (g_sharedSettings) UnmapViewOfFile(g_sharedSettings);
        if (g_settingsMapping) CloseHandle(g_settingsMapping);
        if (g_font) DeleteObject(g_font);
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
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    if (!RegisterClassW(&wc)) return 1;
    g_window = CreateWindowExW(WS_EX_CONTROLPARENT, className, L"GameVisualControl",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 500, 570, nullptr, nullptr, instance, nullptr);
    if (!g_window) return 1;
    g_font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    AddLabel(L"GAME VISUAL CONTROL", 28, 20, 330, 28);
    AddLabel(L"Independent control panel  |  DX12 backend", 28, 53, 420, 22);
    AddSlider(0, 100);
    AddSlider(1, 180);
    AddSlider(2, 260);
    AddSlider(3, 340);
    g_enable = CreateWindowExW(0, L"BUTTON", L"Enable profile",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 425, 420, 26,
        g_window, nullptr, instance, nullptr);
    SendMessageW(g_enable, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    AddButton(L"Choose game...", ID_GAME, 28, 462, 130);
    g_game_label = CreateWindowExW(0, L"STATIC", L"No game selected",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 170, 468, 280, 24, g_window, nullptr, instance, nullptr);
    SendMessageW(g_game_label, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    AddButton(L"Reset", ID_RESET, 28, 510, 90);
    AddButton(L"Save", ID_SAVE, 130, 510, 90);
    AddButton(L"Apply", ID_APPLY, 232, 510, 130);
    g_status = CreateWindowExW(0, L"STATIC",
        L"Select a game, Apply to install the DX12 proxy, then launch the game.",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 28, 552, 430, 38, g_window, nullptr, instance, nullptr);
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