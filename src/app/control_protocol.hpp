#pragma once

#include <cstdint>

namespace gvc {

// Versioned, fixed-size message shared by the control app and the future DX12 host.
// The pipe is intentionally event-driven: the app writes only when the user presses Apply.
inline constexpr std::uint32_t kControlMagic = 0x31435647; // "GVC1"
inline constexpr std::uint32_t kControlVersion = 1;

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
};
#pragma pack(pop)

static_assert(sizeof(ControlMessage) == 32);

} // namespace gvc