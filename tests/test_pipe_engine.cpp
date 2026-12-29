#include "pipe_engine.hpp"

#include <cassert>
#include <print>

namespace {

using namespace pipedream;

void test_stages_and_passwords() {
    assert(stage_count() == 45);
    const StageSpec s1 = stage_spec(0);
    assert(s1.level == 1 && !s1.is_bonus && s1.required == 16 && s1.delay_ms == 16000);

    const StageSpec b1 = stage_spec(4);
    assert(b1.level == -1 && b1.is_bonus && b1.delay_ms == 27000);

    const StageSpec s17 = stage_spec(20);
    assert(s17.level == 17 && s17.has_end && s17.wrap_layout == 4);

    const StageSpec endless = stage_spec(46);
    assert(endless.level == 38 && !endless.is_bonus && endless.speed_ms >= 22);

    assert(find_skill_by_password("plam")->level == 5);
    assert(find_skill_by_password("  FOOZ ")->level == 33);
    assert(!find_skill_by_password("bogus").has_value());
    assert(!find_skill_by_password("").has_value());
    assert(password_for_level(1).empty());
    assert(password_for_level(8) == "plam");
    assert(password_for_level(33) == "fooz");
}

void test_placement_bombing_and_bounds() {
    Game g(12345ULL);
    g.start_new_game(0, 1000);

    assert(g.click_cell(-1, 1000).invalid);
    assert(g.click_cell(k_cells, 1000).invalid);
    assert(g.click_cell(9999, 1000).invalid);

    int free_idx = -1;
    int start_idx = -1;
    for (int i = 0; i < k_cells; ++i) {
        if (is_start_kind(g.cells()[static_cast<std::size_t>(i)].kind)) {
            start_idx = i;
        } else if (g.cells()[static_cast<std::size_t>(i)].kind == TileKind::Empty && free_idx < 0) {
            free_idx = i;
        }
    }
    assert(start_idx >= 0 && free_idx >= 0);
    assert(g.click_cell(start_idx, 1010).invalid);

    const TileKind expected = g.queue().back();
    const auto r1 = g.click_cell(free_idx, 1020);
    assert(r1.changed && !r1.bombed);
    assert(g.cells()[static_cast<std::size_t>(free_idx)].kind == expected);

    const auto r2 = g.click_cell(free_idx, 1030);
    assert(r2.changed && r2.bombed);
    assert(g.bombed_cell(1100) == free_idx);
    assert(g.click_cell(free_idx, 1100).invalid);
    assert(g.click_cell(free_idx, 1400).changed);
}

void test_bonus_sliding_puzzle() {
    Game g(999ULL);
    g.start_new_game(4, 0);
    assert(g.stage().is_bonus);

    int blank = -1;
    for (int i = 0; i < k_cells; ++i) {
        if (g.cells()[static_cast<std::size_t>(i)].kind == TileKind::Empty) {
            blank = i;
            break;
        }
    }
    assert(blank >= 0);
    const int br = blank / k_cols;
    const int bc = blank % k_cols;

    int movable_neighbor = -1;
    for (const auto [dr, dc] : std::array<std::pair<int, int>, 4>{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}}) {
        const int nr = br + dr;
        const int nc = bc + dc;
        if (nr >= 0 && nr < k_rows && nc >= 0 && nc < k_cols) {
            const int idx = (nr * k_cols) + nc;
            if (!g.cells()[static_cast<std::size_t>(idx)].fixed) {
                movable_neighbor = idx;
                break;
            }
        }
    }
    assert(movable_neighbor >= 0);
    const TileKind moved_kind = g.cells()[static_cast<std::size_t>(movable_neighbor)].kind;
    const auto out = g.click_cell(movable_neighbor, 50);
    assert(out.changed);
    assert(g.cells()[static_cast<std::size_t>(blank)].kind == moved_kind);
    assert(g.cells()[static_cast<std::size_t>(movable_neighbor)].kind == TileKind::Empty);

    g.set_fast_forward(true, 100);
    for (std::int64_t t = 200; t < 200000 && g.phase() == Phase::Flowing; t += 200) {
        (void)g.tick(t);
    }
    assert(g.phase() == Phase::RoundWon);
    assert(g.summary().unlocked_password == "plam");
}

void test_pause_fast_forward_and_spill() {
    Game g(42ULL);
    g.start_new_game(0, 0);
    assert(g.phase() == Phase::Countdown);
    assert(g.countdown_seconds() == 16);

    (void)g.tick(5000);
    assert(g.countdown_seconds() == 11);

    g.toggle_pause(5000);
    assert(g.phase() == Phase::Paused);
    assert(!g.tick(25000));
    assert(g.countdown_seconds() == 11);

    g.toggle_pause(25000);
    assert(g.phase() == Phase::Countdown);

    g.set_fast_forward(true, 25100);
    assert(g.phase() == Phase::Flowing);
    assert(g.fast_forward());

    // With no pipes placed on Level 1, flooz exits Start nozzle and spills -> GameOver.
    for (std::int64_t t = 25200; t < 30000 && g.phase() == Phase::Flowing; t += 100) {
        (void)g.tick(t);
    }
    assert(g.phase() == Phase::GameOver);
    assert(g.spill_cell() >= 0);
}

void test_all_45_stages_generate_cleanly() {
    Game g(20261229ULL);
    for (int idx = 0; idx <= 46; ++idx) {
        g.start_new_game(idx, idx * 100);
        int starts = 0;
        int ends = 0;
        for (const auto& c : g.cells()) {
            if (is_start_kind(c.kind)) {
                ++starts;
            }
            if (is_end_kind(c.kind)) {
                ++ends;
            }
        }
        assert(starts == 1);
        if (g.stage().has_end) {
            assert(ends == 1);
        } else {
            assert(ends == 0);
        }
    }
}

} // namespace

auto main() -> int {
    test_stages_and_passwords();
    test_placement_bombing_and_bounds();
    test_bonus_sliding_puzzle();
    test_pause_fast_forward_and_spill();
    test_all_45_stages_generate_cleanly();
    std::print("All Pipe Dream engine tests passed.\n");
    return 0;
}
