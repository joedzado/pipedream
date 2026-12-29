#include "pipe_engine.hpp"
#include "render_ui.hpp"
#include "store.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace pipedream;

auto fnv1a(std::string_view s, std::uint64_t h = 0xCBF29CE484222325ULL) noexcept -> std::uint64_t {
    for (const unsigned char c : s) {
        h ^= c;
        h *= 0x100000001B3ULL;
    }
    return h;
}

auto fnv_u64(std::uint64_t v, std::uint64_t h) noexcept -> std::uint64_t {
    for (int i = 0; i < 8; ++i) {
        h ^= static_cast<unsigned char>((v >> (i * 8)) & 0xFFU);
        h *= 0x100000001B3ULL;
    }
    return h;
}

auto compute_engine_digest() -> std::uint64_t {
    std::uint64_t h = 0xCBF29CE484222325ULL;
    for (int stage_idx = 0; stage_idx <= 45; ++stage_idx) {
        Game g(0x515000ULL + static_cast<std::uint64_t>(stage_idx) * 1337ULL);
        g.start_new_game(stage_idx, 500);
        for (int step = 0; step < 18; ++step) {
            (void)g.click_cell((step * 7 + stage_idx) % k_cells, 520 + (step * 400));
        }
        g.set_fast_forward(true, 9000);
        for (std::int64_t t = 9050; t <= 40000; t += 150) {
            (void)g.tick(t);
        }
        h = fnv_u64(static_cast<std::uint64_t>(g.score()), h);
        h = fnv_u64(static_cast<std::uint64_t>(g.segments_filled()), h);
        h = fnv_u64(static_cast<std::uint64_t>(g.phase()), h);
        h = fnv_u64(static_cast<std::uint64_t>(g.active_cell()), h);
        for (const auto& c : g.cells()) {
            const std::uint64_t packed =
                static_cast<std::uint64_t>(c.kind) | (static_cast<std::uint64_t>(c.fixed) << 8U) |
                (static_cast<std::uint64_t>(c.bonus_mark) << 9U) | (static_cast<std::uint64_t>(c.user_placed) << 10U) |
                (static_cast<std::uint64_t>(c.steps) << 16U) | (static_cast<std::uint64_t>(c.h_steps) << 24U) |
                (static_cast<std::uint64_t>(c.v_steps) << 32U);
            h = fnv_u64(packed, h);
        }
    }
    return h;
}

auto compute_render_digest() -> std::uint64_t {
    static constexpr std::array<int, 16> k_stages_pick{{
        0, 1, 2, 4, 5, 8, 9, 10, 14, 15, 20, 25, 30, 35, 40, 43,
    }};
    std::uint64_t h = 0xCBF29CE484222325ULL;
    const ui_render::ModalView no_modal;
    const std::vector<store::HighScoreRow> sample_scores{
        store::HighScoreRow{.rank = 1, .name = "Wes", .score = 12400, .level = 9, .created_at = "2026-12-29"},
    };

    for (std::size_t b = 0; b < k_stages_pick.size(); ++b) {
        Game g(0xC0FFEE123400ULL + (b * 977ULL));
        g.start_new_game(k_stages_pick[b], 1000);
        for (int idx = 0; idx < k_cells; idx += 3) {
            (void)g.click_cell(idx, 1050 + (idx * 5));
        }
        g.set_fast_forward(true, 2000);
        (void)g.tick(2090);
        g.set_fast_forward(false, 2090);

        h = fnv1a(ui_render::render_hud(g, false).str, h);
        h = fnv1a(ui_render::render_hud(g, true).str, h);
        h = fnv1a(ui_render::render_stage(g, 2090, no_modal, sample_scores).str, h);
        for (int c = 0; c < k_cells; ++c) {
            h = fnv1a(ui_render::render_cell_button(g, c, 2090).str, h);
        }
    }
    for (const char* kind : {"scores", "help", "commands", "about", "password"}) {
        Game g(42ULL);
        g.start_new_game(0, 0);
        const ui_render::ModalView m{.kind = kind, .target_level = 9, .error = "Bogus password."};
        h = fnv1a(ui_render::render_stage(g, 0, m, sample_scores).str, h);
    }
    return h;
}

void verify_store_invariants() {
    const std::string sid = "0123456789abcdef0123456789abcdef";
    const Game g1 = store::mutate_game(sid, [](Game& g, std::int64_t now) -> void {
        g.start_new_game(5, now);
    });
    assert(g1.display_level() == 5);
    const auto snap = store::snapshot_and_tick(sid, store::now_ms());
    assert(snap.exists);
    assert(snap.game.display_level() == 5);
}

} // namespace

auto main(int argc, char** argv) -> int {
    const std::uint64_t eng = compute_engine_digest();
    const std::uint64_t rnd = compute_render_digest();
    verify_store_invariants();

    if (argc > 1 && std::strcmp(argv[1], "--dump") == 0) {
        std::print("ENGINE=0x{:016x}ULL\nRENDER=0x{:016x}ULL\n", eng, rnd);
        return 0;
    }

    constexpr std::uint64_t k_expected_engine = 0x709ae2b2775e67caULL;
    constexpr std::uint64_t k_expected_render = 0xf9c7cab4c9dab400ULL;
    if (eng != k_expected_engine) {
        std::print(stderr, "Engine parity mismatch: got 0x{:016x}, expected 0x{:016x}\n", eng, k_expected_engine);
        return 1;
    }
    if (rnd != k_expected_render) {
        std::print(stderr, "Render parity mismatch: got 0x{:016x}, expected 0x{:016x}\n", rnd, k_expected_render);
        return 1;
    }
    std::print("Parity OK (engine=0x{:016x}, render=0x{:016x})\n", eng, rnd);
    return 0;
}
