#include "../src/pipe_engine.cpp"

#include <cstdint>

namespace {

using namespace pipedream;

// Zero-copy shared linear-memory state read directly via TypedArrays in JS.
// Offsets (bytes):
//   0..279   : uint32_t cells[70]   (bit-packed Cell word)
//   280..291 : uint32_t dirty[3]    (70-bit dirty cell mask: [0]=0..31, [1]=32..63, [2]=64..69)
//   292..387 : int32_t  meta[24]    (HUD, phase, wrap mask, active/bombed/spill, summary, dirty flags)
//   388..392 : uint8_t  queue[5]    (5-slot dispenser TileKind)
//   393..408 : uint8_t  pw_buf[16]  (password input buffer written by JS)
struct alignas(8) SharedState {
    std::uint32_t cells[k_cells]{};
    std::uint32_t dirty[3]{};
    std::int32_t meta[24]{};
    std::uint8_t queue[k_queue_len]{};
    std::uint8_t pw_buf[16]{};
};

alignas(Game) unsigned char g_game_buf[sizeof(Game)];
inline auto g_game_ref() noexcept -> Game& { return *reinterpret_cast<Game*>(g_game_buf); }
#define g_game g_game_ref()
SharedState g_state;
int g_prev_bombed = -1;
int g_prev_spill = -1;

inline auto pack_cell(const Cell& c) noexcept -> std::uint32_t {
    return static_cast<std::uint32_t>(c.kind) |
           (static_cast<std::uint32_t>(c.fixed) << 5U) |
           (static_cast<std::uint32_t>(c.bonus_mark) << 6U) |
           (static_cast<std::uint32_t>(c.user_placed) << 7U) |
           (static_cast<std::uint32_t>(c.steps) << 8U) |
           (static_cast<std::uint32_t>(c.h_steps) << 14U) |
           (static_cast<std::uint32_t>(c.v_steps) << 19U) |
           (static_cast<std::uint32_t>(c.entry_slot) << 24U) |
           (static_cast<std::uint32_t>(c.exit_slot) << 27U) |
           (static_cast<std::uint32_t>(c.h_west) << 30U) |
           (static_cast<std::uint32_t>(c.v_south) << 31U);
}

inline void mark_dirty(int idx) noexcept {
    if (idx >= 0 && idx < k_cells) {
        const auto u = static_cast<unsigned>(idx);
        g_state.dirty[u >> 5U] |= (1U << (u & 31U));
    }
}

void sync_all(std::int64_t now_ms, bool force_all) noexcept {
    const auto& cells = g_game.cells();
    for (int i = 0; i < k_cells; ++i) {
        const std::uint32_t w = pack_cell(cells[static_cast<std::size_t>(i)]);
        if (force_all || g_state.cells[i] != w) {
            g_state.cells[i] = w;
            mark_dirty(i);
        }
    }

    const int bombed = g_game.bombed_cell(now_ms);
    if (bombed != g_prev_bombed) {
        mark_dirty(g_prev_bombed);
        mark_dirty(bombed);
        g_prev_bombed = bombed;
    }
    const int spill = (g_game.phase() == Phase::GameOver) ? g_game.spill_cell() : -1;
    if (spill != g_prev_spill) {
        mark_dirty(g_prev_spill);
        mark_dirty(spill);
        g_prev_spill = spill;
    }

    const auto& q = g_game.queue();
    for (int i = 0; i < k_queue_len; ++i) {
        const auto v = static_cast<std::uint8_t>(q[static_cast<std::size_t>(i)]);
        if (force_all || g_state.queue[i] != v) {
            g_state.queue[i] = v;
            g_state.meta[22] = 1;
        }
    }

    const StageSpec& st = g_game.stage();
    const WrapMask wm = wrap_mask(st.wrap_layout);
    const RoundSummary& sum = g_game.summary();
    int unlocked_idx = 0;
    if (!sum.unlocked_password.empty()) {
        for (int i = 1; i < static_cast<int>(k_skill_tiers.size()); ++i) {
            if (k_skill_tiers[static_cast<std::size_t>(i)].password.size() == sum.unlocked_password.size() &&
                k_skill_tiers[static_cast<std::size_t>(i)].password[0] == sum.unlocked_password[0]) {
                unlocked_idx = i;
                break;
            }
        }
    }

    const std::int32_t next_meta[22] = {
        g_game.score(),
        g_game.display_level(),
        static_cast<std::int32_t>(st.level),
        g_game.distance_left(),
        static_cast<std::int32_t>(g_game.phase()),
        g_game.countdown_seconds(),
        g_game.fast_forward() ? 1 : 0,
        st.is_bonus ? 1 : 0,
        static_cast<std::int32_t>(st.wrap_layout),
        static_cast<std::int32_t>(wm.h_rows),
        static_cast<std::int32_t>(wm.v_cols),
        g_game.active_cell(),
        bombed,
        spill,
        g_game.highest_level(),
        g_game.segments_filled(),
        static_cast<std::int32_t>(st.required),
        sum.flow_points,
        sum.bonus_points,
        sum.penalty_points,
        (sum.five_cross_jackpot ? 1 : 0) | (sum.full_board_jackpot ? 2 : 0) | (sum.reached_end ? 4 : 0),
        unlocked_idx,
    };
    for (int i = 0; i < 22; ++i) {
        if (force_all || g_state.meta[i] != next_meta[i]) {
            g_state.meta[i] = next_meta[i];
            g_state.meta[23] = 1;
        }
    }
}

} // namespace

extern "C" {

__attribute__((export_name("pd_state")))
auto pd_state() noexcept -> SharedState* {
    return &g_state;
}

__attribute__((export_name("pd_init")))
void pd_init(std::uint32_t seed_lo, std::uint32_t seed_hi, std::int32_t now_ms) noexcept {
    const std::uint64_t seed = (static_cast<std::uint64_t>(seed_hi) << 32U) | seed_lo;
    g_game = Game(seed, static_cast<std::int64_t>(now_ms));
    g_prev_bombed = -1;
    g_prev_spill = -1;
    sync_all(static_cast<std::int64_t>(now_ms), true);
}

__attribute__((export_name("pd_new")))
void pd_new(int stage_idx, std::int32_t now_ms) noexcept {
    g_game.start_new_game(stage_idx, static_cast<std::int64_t>(now_ms));
    sync_all(static_cast<std::int64_t>(now_ms), true);
}

__attribute__((export_name("pd_next")))
void pd_next(std::int32_t now_ms) noexcept {
    g_game.advance_next_stage(static_cast<std::int64_t>(now_ms));
    sync_all(static_cast<std::int64_t>(now_ms), true);
}

__attribute__((export_name("pd_click")))
auto pd_click(int idx, std::int32_t now_ms) noexcept -> int {
    const auto out = g_game.click_cell(idx, static_cast<std::int64_t>(now_ms));
    if (out.changed) {
        sync_all(static_cast<std::int64_t>(now_ms), false);
        return 1;
    }
    return 0;
}

__attribute__((export_name("pd_tick")))
auto pd_tick(std::int32_t now_ms) noexcept -> int {
    const std::int64_t t = static_cast<std::int64_t>(now_ms);
    const bool changed = g_game.tick(t);
    const int bombed = g_game.bombed_cell(t);
    if (!changed && bombed == g_prev_bombed) {
        return 0;
    }
    sync_all(t, false);
    return 1;
}

__attribute__((export_name("pd_pause")))
void pd_pause(std::int32_t now_ms) noexcept {
    g_game.toggle_pause(static_cast<std::int64_t>(now_ms));
    sync_all(static_cast<std::int64_t>(now_ms), true);
}

__attribute__((export_name("pd_fast")))
void pd_fast(std::int32_t now_ms) noexcept {
    g_game.set_fast_forward(!g_game.fast_forward(), static_cast<std::int64_t>(now_ms));
    sync_all(static_cast<std::int64_t>(now_ms), false);
}

__attribute__((export_name("pd_skill")))
auto pd_skill(int level, std::int32_t now_ms) noexcept -> int {
    const auto tier = find_skill_by_level(level);
    if (!tier.has_value()) {
        return 0;
    }
    if (tier->level <= g_game.highest_level()) {
        g_game.start_new_game(tier->stage_index, static_cast<std::int64_t>(now_ms));
        sync_all(static_cast<std::int64_t>(now_ms), true);
        return 1;
    }
    if (g_game.phase() == Phase::Countdown || g_game.phase() == Phase::Flowing) {
        g_game.toggle_pause(static_cast<std::int64_t>(now_ms));
        sync_all(static_cast<std::int64_t>(now_ms), true);
    }
    return 0;
}

__attribute__((export_name("pd_password")))
auto pd_password(int len, std::int32_t now_ms) noexcept -> int {
    if (len <= 0 || len > 16) {
        return 0;
    }
    const std::string_view pw(reinterpret_cast<const char*>(g_state.pw_buf), static_cast<std::size_t>(len));
    const auto tier = find_skill_by_password(pw);
    if (!tier.has_value()) {
        return 0;
    }
    g_game.unlock_level(tier->level);
    g_game.start_new_game(tier->stage_index, static_cast<std::int64_t>(now_ms));
    sync_all(static_cast<std::int64_t>(now_ms), true);
    return 1;
}

__attribute__((export_name("pd_clear_dirty")))
void pd_clear_dirty() noexcept {
    g_state.dirty[0] = 0;
    g_state.dirty[1] = 0;
    g_state.dirty[2] = 0;
    g_state.meta[22] = 0;
    g_state.meta[23] = 0;
}

} // extern "C"
