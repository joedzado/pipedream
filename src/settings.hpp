#pragma once

#include "embed_config.hpp"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
// NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,hicpp-avoid-c-arrays,modernize-avoid-c-arrays)
inline constexpr char k_settings_text[] = {
#embed "../revet.toml"
    , 0};
#pragma clang diagnostic pop

inline constexpr embed_config::Config k_settings{k_settings_text};
