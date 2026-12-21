#pragma once
#include <cstdint>
namespace gvc {
inline constexpr std::uint32_t kControlMagic = 0x31435647;
inline constexpr std::uint32_t kControlVersion = 2;
#pragma pack(push, 1)
struct ControlMessage {
    std::uint32_t magic{};
    std::uint32_t version{};
    std::uint32_t bytes{};
    std::uint32_t enabled{};
    float brightness{};
    float contrast{1.0F};
    float saturation{1.0F};
    float levelPlus{};
    std::uint32_t targetPid{};
};
#pragma pack(pop)
static_assert(sizeof(ControlMessage) == 36);
} // namespace gvc