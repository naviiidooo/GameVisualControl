#pragma once
#include <cstdint>
namespace gvc::proxy {
inline constexpr wchar_t kSettingsMappingName[]=L"Local\\GameVisualControl.Settings";
inline constexpr std::uint32_t kSettingsMagic=0x32564347;
#pragma pack(push,1)
struct SharedSettings {std::uint32_t magic=kSettingsMagic;std::uint32_t version=5;std::uint32_t enabled=0;std::uint32_t sequence=0;float brightness=0;float contrast=1;float saturation=1;float sharpness=0;float exposure=0;float gamma=1;float vibrance=0;float temperature=0;float red=1;float green=1;float blue=1;};
#pragma pack(pop)
static_assert(sizeof(SharedSettings)==60);
}