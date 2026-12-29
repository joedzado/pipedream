#pragma once

#include <cstdint>
#include <revet/html.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "pipe_engine.hpp"
#include "store.hpp"

namespace pipedream::ui_render {

// Emits a known compile-time attribute name directly without hitting html::detail::kValidAttrChar
// (which reads zero across multi-TU/.o boundaries in experimental ftlc 0.5.5).
[[nodiscard]] inline auto uattr(std::string_view name, std::string_view value) -> html::Node {
    return html::attr.unchecked(name, value);
}

struct ModalView {
    std::string kind; // "", "scores", "help", "commands", "about", "password"
    int target_level = 5;
    std::string error;
};

[[nodiscard]] auto favicon_svg() noexcept -> std::string_view;
[[nodiscard]] auto render_hud(const Game& g, bool oob = false) -> html::Node;
[[nodiscard]] auto render_cell_button(const Game& g, int idx, std::int64_t now_ms) -> html::Node;
[[nodiscard]] auto render_stage(const Game& g, std::int64_t now_ms, const ModalView& modal,
                                const std::vector<store::HighScoreRow>& scores) -> html::Node;

} // namespace pipedream::ui_render
