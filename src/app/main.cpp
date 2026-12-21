#include <windows.h>
#include <tlhelp32.h>
#include <commctrl.h>
#include <commdlg.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <vector>
#include <cctype>
namespace fs=std::filesystem;
namespace {
constexpr int ID_GAME=105,ID_SAVE=106,ID_RESET=107,ID_ENABLE=108,ID_APPLY=109,ID_CHECK=110;
HWND g_window{},g_gameLabel{},g_valueLabels[4]{},g_sliders[4]{},g_enable{},g_status{};
std::wstring g_gamePath;
const wchar_t* g_names[]={L"Brightness",L"Contrast",L"Saturation",L"LevelPlus"};
std::wstring ConfigPath(){wchar_t a[MAX_PATH]{};if(!GetEnvironmentVariableW(L"APPDATA",a,MAX_PATH))return L"settings.ini";std::wstring d=std::wstring(a)+L"\\GameVisualControl";CreateDirectoryW(d.c_str(),nullptr);return d+L"\\GameVisualControl_Config.ini";}
fs::path ExeDirectory(){wchar_t p[MAX_PATH]{};GetModuleFileNameW(nullptr,p,MAX_PATH);return fs::path(p).parent_path();}
void Status(const wchar_t*s){SetWindowTextW(g_status,s);}
void SetValueText(int i){int v=(int)SendMessageW(g_sliders[i],TBM_GETPOS,0,0);wchar_t t[32]{};if(i==0)swprintf_s(t,L"%+d",v);else swprintf_s(t,L"%d%%",v);SetWindowTextW(g_valueLabels[i],t);}
void SaveLocalSettings(){auto p=ConfigPath();for(int i=0;i<4;++i){wchar_t k[24]{},v[24]{};swprintf_s(k,L"Value%d",i);swprintf_s(v,L"%d",(int)SendMessageW(g_sliders[i],TBM_GETPOS,0,0));WritePrivateProfileStringW(L"Image",k,v,p.c_str());}WritePrivateProfileStringW(L"General",L"GamePath",g_gamePath.c_str(),p.c_str());WritePrivateProfileStringW(L"General",L"Enabled",SendMessageW(g_enable,BM_GETCHECK,0,0)==BST_CHECKED?L"1":L"0",p.c_str());}
void LoadSettings(){auto p=ConfigPath();const int d[]={0,100,100,0},lo[]={-100,0,0,0},hi[]={100,200,200,100};for(int i=0;i<4;++i){wchar_t k[24]{};swprintf_s(k,L"Value%d",i);int v=GetPrivateProfileIntW(L"Image",k,d[i],p.c_str());SendMessageW(g_sliders[i],TBM_SETPOS,TRUE,std::clamp(v,lo[i],hi[i]));SetValueText(i);}wchar_t game[MAX_PATH]{};GetPrivateProfileStringW(L"General",L"GamePath",L"",game,MAX_PATH,p.c_str());g_gamePath=game;SetWindowTextW(g_gameLabel,g_gamePath.empty()?L"No game selected":g_gamePath.c_str());SendMessageW(g_enable,BM_SETCHECK,GetPrivateProfileIntW(L"General",L"Enabled",0,p.c_str())?BST_CHECKED:BST_UNCHECKED,0);}
std::string Num(float v){std::ostringstream o;o<<std::fixed<<std::setprecision(4)<<v;return o.str();}
std::string Lower(std::string value){for(char &c:value)c=(char)std::tolower((unsigned char)c);return value;}
std::string Trim(std::string value){const auto a=value.find_first_not_of(" \t\r\n");if(a==std::string::npos)return {};const auto b=value.find_last_not_of(" \t\r\n");return value.substr(a,b-a+1);}
bool UpdateReShadeIniUtf8(const fs::path &path){
 std::ifstream input(path,std::ios::binary);if(!input)return false;
 std::string data((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>());input.close();
 if(data.size()>=2&&(unsigned char)data[0]==0xFF&&(unsigned char)data[1]==0xFE){
  const wchar_t *wide=reinterpret_cast<const wchar_t*>(data.data()+2);int count=(int)((data.size()-2)/sizeof(wchar_t));
  int bytes=WideCharToMultiByte(CP_UTF8,0,wide,count,nullptr,0,nullptr,nullptr);std::string converted(bytes,'\0');
  if(bytes>0)WideCharToMultiByte(CP_UTF8,0,wide,count,converted.data(),bytes,nullptr,nullptr);
  data=std::move(converted);
 }else if(data.size()>=3&&(unsigned char)data[0]==0xEF&&(unsigned char)data[1]==0xBB&&(unsigned char)data[2]==0xBF){data.erase(0,3);}
 std::vector<std::string> lines,out;std::istringstream stream(data);std::string line;
 while(std::getline(stream,line))lines.push_back(line);
 bool inGeneral=false,foundGeneral=false,presetSet=false,pathsSet=false;
 for(std::string entry:lines){
  std::string t=Trim(entry);
  if(t.size()>=2&&t.front()=='['&&t.back()==']'){
   if(inGeneral){if(!presetSet){out.push_back("PresetPath=GameVisualControl.ini");presetSet=true;}if(!pathsSet){out.push_back("EffectSearchPaths=.\\reshade-shaders\\Shaders");pathsSet=true;}}
   inGeneral=Lower(t)=="[general]";foundGeneral|=inGeneral;out.push_back(entry);continue;
  }
  if(inGeneral){
   const auto eq=t.find('=');
   if(eq!=std::string::npos){
    const std::string key=Lower(Trim(t.substr(0,eq)));
    if(key=="presetpath"){entry="PresetPath=GameVisualControl.ini";presetSet=true;}
    else if(key=="effectsearchpaths"){
     std::string value=Trim(t.substr(eq+1));
     if(Lower(value).find("reshade-shaders\\shaders")==std::string::npos){if(!value.empty())value+=",";value+=".\\reshade-shaders\\Shaders";}
     entry="EffectSearchPaths="+value;pathsSet=true;
    }
   }
  }
  out.push_back(entry);
 }
 if(inGeneral){if(!presetSet)out.push_back("PresetPath=GameVisualControl.ini");if(!pathsSet)out.push_back("EffectSearchPaths=.\\reshade-shaders\\Shaders");}
 if(!foundGeneral){out.push_back("[GENERAL]");out.push_back("PresetPath=GameVisualControl.ini");out.push_back("EffectSearchPaths=.\\reshade-shaders\\Shaders");}
 std::ofstream output(path,std::ios::binary|std::ios::trunc);if(!output)return false;
 for(const auto &entry:out)output<<entry<<"\r\n";
 return output.good();
}
bool ApplyToGame(){
 if(g_gamePath.empty()){Status(L"Choose a game executable first.");return false;}
 if(SendMessageW(g_enable,BM_GETCHECK,0,0)!=BST_CHECKED){Status(L"Enable the profile before applying.");return false;}
 fs::path dir=fs::path(g_gamePath).parent_path(),ini=dir/L"ReShade.ini";if(!fs::exists(ini))ini=dir/L"reshade.ini";
 if(!fs::exists(ini)){Status(L"ReShade was not detected beside this game.");MessageBoxW(g_window,L"ReShade.ini was not found beside the selected game. Install ReShade for this game, then try again. This build uses ReShade as its graphics API bridge.",L"ReShade not found",MB_OK|MB_ICONWARNING);return false;}
 fs::path source=ExeDirectory()/L"effects"/L"GameVisualControl.fx";if(!fs::exists(source)){Status(L"Shader file is missing beside the EXE.");MessageBoxW(g_window,L"GameVisualControl.fx is missing. Keep the effects folder beside the EXE.",L"Missing shader",MB_OK|MB_ICONERROR);return false;}
 std::error_code ec;fs::path shaderDir=dir/L"reshade-shaders"/L"Shaders";fs::create_directories(shaderDir,ec);if(ec){Status(L"Cannot create the ReShade shader folder.");return false;}
 fs::copy_file(source,shaderDir/L"GameVisualControl.fx",fs::copy_options::overwrite_existing,ec);if(ec){Status(L"Could not copy shader. Check folder permissions.");return false;}
 int b=(int)SendMessageW(g_sliders[0],TBM_GETPOS,0,0),c=(int)SendMessageW(g_sliders[1],TBM_GETPOS,0,0),s=(int)SendMessageW(g_sliders[2],TBM_GETPOS,0,0),l=(int)SendMessageW(g_sliders[3],TBM_GETPOS,0,0);
 std::ofstream preset(dir/L"GameVisualControl.ini",std::ios::binary|std::ios::trunc);if(!preset){Status(L"Cannot write the preset. Check folder permissions.");return false;}
 preset<<"[GENERAL]\r\nTechniques=GVC_ColorGrade@GameVisualControl.fx\r\nTechniqueSorting=GVC_ColorGrade@GameVisualControl.fx\r\n\r\n[GameVisualControl.fx]\r\n"
 <<"Brightness="<<Num(b/100.0f)<<"\r\nContrast="<<Num(c/100.0f)<<"\r\nSaturation="<<Num(s/100.0f)<<"\r\nLevelPlus="<<Num(l/100.0f)<<"\r\n";preset.close();
 if(!UpdateReShadeIniUtf8(ini)){Status(L"Could not safely update ReShade.ini.");MessageBoxW(g_window,L"Could not update ReShade.ini. Check that the file is writable and close the game before applying.",L"Configuration error",MB_OK|MB_ICONERROR);return false;}
 Status(L"Files installed and ReShade configuration updated. Start or restart the game, then use Check status.");MessageBoxW(g_window,L"Files and preset were installed. This does NOT mean the effect is active yet. Start or restart the game, then use Check status to verify that ReShade and the shader are detected. Your previous preset file was not overwritten.",L"GameVisualControl",MB_OK|MB_ICONINFORMATION);return true;
}

bool IsReShadeProxyName(const std::wstring &name){
 const wchar_t *known[]={L"dxgi.dll",L"d3d9.dll",L"d3d11.dll",L"d3d12.dll",L"opengl32.dll",L"dinput8.dll",L"version.dll",L"winmm.dll",L" ReShade64.dll",L"ReShade64.dll",L"ReShade32.dll"};
 for(const auto *item:known)if(_wcsicmp(name.c_str(),item)==0)return true;
 return false;
}
void CheckRuntime(){
 if(g_gamePath.empty()){Status(L"Choose a game executable first.");return;}
 const std::wstring wanted=fs::path(g_gamePath).filename().wstring();
 HANDLE processes=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
 if(processes==INVALID_HANDLE_VALUE){Status(L"Cannot inspect running processes.");return;}
 PROCESSENTRY32W pe{};pe.dwSize=sizeof(pe);DWORD pid=0;
 if(Process32FirstW(processes,&pe))do{if(_wcsicmp(pe.szExeFile,wanted.c_str())==0){pid=pe.th32ProcessID;break;}}while(Process32NextW(processes,&pe));
 CloseHandle(processes);
 if(!pid){Status(L"Game is not running. Start it, then check status again.");return;}
 HANDLE modules=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
 if(modules==INVALID_HANDLE_VALUE){Status(L"Game is running, but Windows denied module inspection. Try running GameVisualControl as administrator.");return;}
 MODULEENTRY32W me{};me.dwSize=sizeof(me);bool proxy=false;
 const fs::path gameDir=fs::path(g_gamePath).parent_path();
 if(Module32FirstW(modules,&me))do{
  if(IsReShadeProxyName(me.szModule)){
   std::error_code ec;
   if(fs::equivalent(fs::path(me.szExePath).parent_path(),gameDir,ec)&&!ec){proxy=true;break;}
  }
 }while(Module32NextW(modules,&me));
 CloseHandle(modules);
 if(!proxy){Status(L"Game is running, but no ReShade proxy DLL was confirmed in its process. Vulkan/global-layer setups need log-based verification.");return;}
 fs::path logPath=gameDir/L"ReShade.log";if(!fs::exists(logPath))logPath=gameDir/L"reshade.log";
 if(!fs::exists(logPath)){Status(L"ReShade proxy is loaded in the game. ReShade.log is not beside the EXE, so shader loading is not yet confirmed.");return;}
 std::ifstream log(logPath,std::ios::binary);std::string contents((std::istreambuf_iterator<char>(log)),std::istreambuf_iterator<char>());log.close();
 std::string lower=Lower(contents);
 if(lower.find("gamevisualcontrol.fx")==std::string::npos){Status(L"ReShade is loaded, but its log does not mention GameVisualControl.fx. Check the shader search path and restart the game.");return;}
 if(lower.find("error")!=std::string::npos&&lower.find("gamevisualcontrol.fx")!=std::string::npos){Status(L"ReShade is loaded and mentions GameVisualControl.fx, but the log contains an error. Inspect ReShade.log.");return;}
 Status(L"ReShade is loaded and GameVisualControl.fx appears in ReShade.log. This confirms detection, not visual output; check the in-game effect list.");
}

void Label(const wchar_t*s,int x,int y,int w,int h){CreateWindowExW(0,L"STATIC",s,WS_CHILD|WS_VISIBLE,x,y,w,h,g_window,nullptr,GetModuleHandleW(nullptr),nullptr);}
void Slider(int i,int y,int lo,int hi,int initial){Label(g_names[i],34,y,180,22);g_sliders[i]=CreateWindowExW(0,TRACKBAR_CLASSW,L"",WS_CHILD|WS_VISIBLE|TBS_AUTOTICKS,34,y+22,390,40,g_window,(HMENU)(INT_PTR)(101+i),GetModuleHandleW(nullptr),nullptr);SendMessageW(g_sliders[i],TBM_SETRANGE,TRUE,MAKELONG(lo,hi));SendMessageW(g_sliders[i],TBM_SETPOS,TRUE,initial);g_valueLabels[i]=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_RIGHT,380,y,44,22,g_window,nullptr,GetModuleHandleW(nullptr),nullptr);SetValueText(i);}
LRESULT CALLBACK WindowProc(HWND h,UINT m,WPARAM w,LPARAM l){switch(m){case WM_HSCROLL:for(int i=0;i<4;++i)if((HWND)l==g_sliders[i])SetValueText(i);return 0;case WM_COMMAND:switch(LOWORD(w)){case ID_GAME:{wchar_t f[MAX_PATH]{};OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.hwndOwner=h;o.lpstrFilter=L"Game executable (*.exe)\0*.exe\0All files (*.*)\0*.*\0";o.lpstrFile=f;o.nMaxFile=MAX_PATH;o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;o.lpstrTitle=L"Select game executable";if(GetOpenFileNameW(&o)){g_gamePath=f;SetWindowTextW(g_gameLabel,g_gamePath.c_str());Status(L"Game selected. Adjust settings, enable, then apply.");}return 0;}case ID_SAVE:SaveLocalSettings();Status(L"Settings saved locally. Use Apply to game to deploy the preset.");return 0;case ID_APPLY:SaveLocalSettings();ApplyToGame();return 0;case ID_CHECK:CheckRuntime();return 0;case ID_RESET:{const int d[]={0,100,100,0};for(int i=0;i<4;++i){SendMessageW(g_sliders[i],TBM_SETPOS,TRUE,d[i]);SetValueText(i);}Status(L"Defaults restored. Apply to game to update its preset.");return 0;}}break;case WM_TIMER:if(w==1)CheckRuntime();return 0;case WM_DESTROY:KillTimer(h,1);PostQuitMessage(0);return 0;}return DefWindowProcW(h,m,w,l);}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show){INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES};InitCommonControlsEx(&cc);const wchar_t cls[]=L"GVCMainWindow";WNDCLASSW wc{};wc.lpfnWndProc=WindowProc;wc.hInstance=instance;wc.lpszClassName=cls;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);if(!RegisterClassW(&wc))return 1;
 g_window=CreateWindowExW(0,cls,L"GameVisualControl",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,500,650,nullptr,nullptr,instance,nullptr);if(!g_window)return 1;
 Label(L"GAME VISUAL CONTROL",28,18,330,28);Label(L"Image adjustments",28,58,300,22);Slider(0,95,-100,100,0);Slider(1,180,0,200,100);Slider(2,265,0,200,100);Slider(3,350,0,100,0);
 g_enable=CreateWindowExW(0,L"BUTTON",L"Enable profile",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,30,430,420,26,g_window,(HMENU)(INT_PTR)ID_ENABLE,instance,nullptr);
 CreateWindowExW(0,L"BUTTON",L"Choose game...",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,30,465,130,32,g_window,(HMENU)(INT_PTR)ID_GAME,instance,nullptr);g_gameLabel=CreateWindowExW(0,L"STATIC",L"No game selected",WS_CHILD|WS_VISIBLE|SS_LEFT,170,470,280,24,g_window,nullptr,instance,nullptr);
 CreateWindowExW(0,L"BUTTON",L"Reset",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,30,515,100,34,g_window,(HMENU)(INT_PTR)ID_RESET,instance,nullptr);CreateWindowExW(0,L"BUTTON",L"Save",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,145,515,100,34,g_window,(HMENU)(INT_PTR)ID_SAVE,instance,nullptr);CreateWindowExW(0,L"BUTTON",L"Apply to game",WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,260,515,170,34,g_window,(HMENU)(INT_PTR)ID_APPLY,instance,nullptr);CreateWindowExW(0,L"BUTTON",L"Check status",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,30,550,130,28,g_window,(HMENU)(INT_PTR)ID_CHECK,instance,nullptr);
 g_status=CreateWindowExW(0,L"STATIC",L"Select a game to begin.",WS_CHILD|WS_VISIBLE|SS_LEFT,30,585,430,42,g_window,nullptr,instance,nullptr);LoadSettings();SetTimer(g_window,1,2000,nullptr);ShowWindow(g_window,show);UpdateWindow(g_window);MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}return (int)msg.wParam;}
