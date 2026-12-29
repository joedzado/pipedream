#include "pipe_engine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace pipedream {

namespace {

// Authentic 45-stage campaign table extracted from Microsoft Windows Entertainment Pack PIPE.EXE (0x76fc).
constexpr std::array<StageSpec, 45> k_stages{{
    {1, false, 55, 16000, 16, false, 0, 0, 0, 0, 0},   {2, false, 50, 15000, 18, false, 0, 0, 0, 0, 0},
    {3, false, 45, 14000, 18, false, 0, 0, 1, 0, 0},   {4, false, 45, 13000, 18, false, 0, 0, 2, 0, 0},
    {-1, true, 105, 27000, 0, false, 0, 2, 2, 0, 0},   {5, false, 65, 16000, 16, false, 1, 1, 0, 6, 0},
    {6, false, 62, 16000, 17, false, 1, 1, 0, 7, 0},   {7, false, 60, 15000, 18, false, 1, 2, 0, 8, 0},
    {8, false, 55, 14000, 19, false, 1, 2, 0, 10, 0},  {-2, true, 105, 27000, 0, false, 1, 0, 2, 0, 0},
    {9, false, 60, 20000, 18, false, 2, 0, 2, 0, 2},   {10, false, 58, 19000, 19, false, 2, 0, 2, 0, 2},
    {11, false, 56, 18000, 20, false, 2, 1, 2, 2, 3},  {12, false, 55, 18000, 21, false, 2, 3, 2, 2, 3},
    {-3, true, 55, 27000, 0, false, 2, 1, 3, 0, 3},    {13, false, 65, 16000, 17, false, 3, 1, 1, 5, 2},
    {14, false, 60, 15000, 18, false, 3, 1, 1, 6, 2},  {15, false, 50, 15000, 19, false, 3, 1, 1, 8, 3},
    {16, false, 50, 14000, 20, false, 3, 2, 2, 10, 3}, {-4, true, 105, 27000, 0, false, 3, 0, 2, 0, 3},
    {17, false, 40, 15000, 12, true, 4, 1, 0, 0, 1},   {18, false, 40, 14000, 13, false, 4, 1, 0, 1, 1},
    {19, false, 38, 13000, 14, true, 4, 1, 2, 0, 1},   {20, false, 38, 12000, 15, true, 4, 1, 2, 1, 1},
    {-5, true, 55, 27000, 0, false, 4, 0, 3, 0, 1},    {21, false, 65, 15000, 16, false, 5, 1, 3, 8, 0},
    {22, false, 60, 14000, 17, false, 5, 2, 3, 9, 0},  {23, false, 60, 13000, 16, true, 5, 2, 3, 10, 0},
    {24, false, 60, 10000, 17, true, 5, 2, 3, 11, 0},  {-6, true, 105, 27000, 0, false, 5, 3, 2, 0, 0},
    {25, false, 55, 15000, 24, false, 6, 2, 4, 0, 2},  {26, false, 50, 15000, 25, true, 6, 3, 5, 0, 2},
    {27, false, 45, 15000, 26, true, 6, 3, 6, 0, 3},   {28, false, 45, 15000, 27, true, 6, 0, 0, 0, 3},
    {-7, true, 75, 27000, 0, false, 6, 0, 5, 0, 3},    {29, false, 45, 15000, 17, false, 7, 3, 4, 4, 2},
    {30, false, 45, 14000, 18, false, 7, 3, 5, 5, 2},  {31, false, 40, 14000, 19, true, 7, 3, 5, 6, 3},
    {32, false, 40, 13000, 19, true, 7, 3, 6, 7, 3},   {-8, true, 75, 27000, 0, false, 7, 3, 6, 0, 3},
    {33, false, 40, 13000, 20, false, 2, 3, 6, 7, 2},  {34, false, 40, 12000, 20, false, 3, 3, 6, 8, 2},
    {35, false, 35, 12000, 21, true, 4, 3, 6, 8, 3},   {36, false, 30, 12000, 22, true, 5, 3, 6, 9, 3},
    {-9, true, 55, 27000, 0, false, 6, 3, 6, 0, 3},
}};

constexpr std::array<WrapMask, 8> k_wraps{{
    {.h_rows = 0x00U, .v_cols = 0x000U},
    {.h_rows = static_cast<std::uint8_t>(1U << 3U), .v_cols = 0x000U},
    {.h_rows = static_cast<std::uint8_t>((1U << 1U) | (1U << 5U)), .v_cols = 0x000U},
    {.h_rows = 0x00U, .v_cols = static_cast<std::uint16_t>((1U << 2U) | (1U << 7U))},
    {.h_rows = static_cast<std::uint8_t>(1U << 3U), .v_cols = static_cast<std::uint16_t>((1U << 4U) | (1U << 5U))},
    {.h_rows = static_cast<std::uint8_t>((1U << 1U) | (1U << 5U)), .v_cols = static_cast<std::uint16_t>(1U << 4U)},
    {.h_rows = static_cast<std::uint8_t>((1U << 0U) | (1U << 3U) | (1U << 6U)),
     .v_cols = static_cast<std::uint16_t>((1U << 2U) | (1U << 7U))},
    {.h_rows = static_cast<std::uint8_t>((1U << 1U) | (1U << 3U) | (1U << 5U)),
     .v_cols = static_cast<std::uint16_t>((1U << 1U) | (1U << 4U) | (1U << 8U))},
}};

constexpr std::array<TileKind, 7> k_basic_pieces{{
    TileKind::Vertical,
    TileKind::Horizontal,
    TileKind::Cross,
    TileKind::ElbowNW,
    TileKind::ElbowNE,
    TileKind::ElbowSE,
    TileKind::ElbowSW,
}};

constexpr std::array<TileKind, 4> k_one_way_pieces{{
    TileKind::OneWayN,
    TileKind::OneWayE,
    TileKind::OneWayS,
    TileKind::OneWayW,
}};

constexpr std::array<TileKind, 4> k_start_pieces{{
    TileKind::StartN,
    TileKind::StartE,
    TileKind::StartS,
    TileKind::StartW,
}};

constexpr std::array<TileKind, 4> k_end_pieces{{
    TileKind::EndN,
    TileKind::EndE,
    TileKind::EndS,
    TileKind::EndW,
}};

constexpr auto ascii_lower_ch(char c) noexcept -> char {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

auto eq_ascii_ci(std::string_view a, std::string_view b) noexcept -> bool {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (ascii_lower_ch(a[i]) != ascii_lower_ch(b[i])) {
            return false;
        }
    }
    return true;
}

constexpr auto one_way_entry_port(TileKind kind) noexcept -> std::uint8_t {
    switch (kind) {
        case TileKind::OneWayN:
            return k_south;
        case TileKind::OneWayE:
            return k_west;
        case TileKind::OneWayS:
            return k_north;
        case TileKind::OneWayW:
            return k_east;
        default:
            return 0;
    }
}

} // namespace

auto stage_count() noexcept -> int {
    return static_cast<int>(k_stages.size());
}

auto stage_spec(int stage_index) noexcept -> StageSpec {
    if (stage_index <= 0) {
        return k_stages.front();
    }
    if (stage_index < static_cast<int>(k_stages.size())) {
        return k_stages[static_cast<std::size_t>(stage_index)];
    }
    const int extra = stage_index - static_cast<int>(k_stages.size()) + 1;
    StageSpec s = k_stages[43];
    s.level = static_cast<std::int16_t>(36 + extra);
    s.speed_ms = static_cast<std::int16_t>(std::max(22, 30 - extra));
    s.required = static_cast<std::int16_t>(std::min(30, 22 + (extra / 2)));
    s.wrap_layout = static_cast<std::uint8_t>((extra % 7) + 1);
    return s;
}

auto wrap_mask(std::uint8_t layout) noexcept -> WrapMask {
    if (layout < k_wraps.size()) {
        return k_wraps[layout];
    }
    return k_wraps.front();
}

auto tile_ports(TileKind kind) noexcept -> std::uint8_t {
    switch (kind) {
        case TileKind::Empty:
        case TileKind::Obstacle:
            return 0;
        case TileKind::Vertical:
        case TileKind::OneWayN:
        case TileKind::OneWayS:
        case TileKind::ReservoirV:
            return k_north | k_south;
        case TileKind::Horizontal:
        case TileKind::OneWayE:
        case TileKind::OneWayW:
        case TileKind::ReservoirH:
            return k_east | k_west;
        case TileKind::Cross:
            return k_north | k_east | k_south | k_west;
        case TileKind::ElbowNW:
            return k_north | k_west;
        case TileKind::ElbowNE:
            return k_north | k_east;
        case TileKind::ElbowSE:
            return k_south | k_east;
        case TileKind::ElbowSW:
            return k_south | k_west;
        case TileKind::StartN:
        case TileKind::EndN:
            return k_north;
        case TileKind::StartE:
        case TileKind::EndE:
            return k_east;
        case TileKind::StartS:
        case TileKind::EndS:
            return k_south;
        case TileKind::StartW:
        case TileKind::EndW:
            return k_west;
    }
    return 0;
}

auto opposite_dir(std::uint8_t dir) noexcept -> std::uint8_t {
    switch (dir) {
        case k_north:
            return k_south;
        case k_south:
            return k_north;
        case k_east:
            return k_west;
        case k_west:
            return k_east;
        default:
            return 0;
    }
}

auto is_start_kind(TileKind kind) noexcept -> bool {
    return kind == TileKind::StartN || kind == TileKind::StartE || kind == TileKind::StartS || kind == TileKind::StartW;
}

auto is_end_kind(TileKind kind) noexcept -> bool {
    return kind == TileKind::EndN || kind == TileKind::EndE || kind == TileKind::EndS || kind == TileKind::EndW;
}

auto is_one_way_kind(TileKind kind) noexcept -> bool {
    return kind == TileKind::OneWayN || kind == TileKind::OneWayE || kind == TileKind::OneWayS ||
           kind == TileKind::OneWayW;
}

auto is_reservoir_kind(TileKind kind) noexcept -> bool {
    return kind == TileKind::ReservoirV || kind == TileKind::ReservoirH;
}

auto find_skill_by_level(int level) noexcept -> std::optional<SkillTier> {
    for (const auto& t : k_skill_tiers) {
        if (t.level == level) {
            return t;
        }
    }
    return std::nullopt;
}

auto find_skill_by_password(std::string_view password) noexcept -> std::optional<SkillTier> {
    while (!password.empty() && (password.front() == ' ' || password.front() == '\t')) {
        password.remove_prefix(1);
    }
    while (!password.empty() && (password.back() == ' ' || password.back() == '\t')) {
        password.remove_suffix(1);
    }
    if (password.empty()) {
        return std::nullopt;
    }
    for (const auto& t : k_skill_tiers) {
        if (!t.password.empty() && eq_ascii_ci(t.password, password)) {
            return t;
        }
    }
    return std::nullopt;
}

auto password_for_level(int level) noexcept -> std::string_view {
    std::string_view best;
    for (const auto& t : k_skill_tiers) {
        if (level >= t.level && !t.password.empty()) {
            best = t.password;
        }
    }
    return best;
}

Game::Game(std::uint64_t seed) : rng_(seed) {
    start_new_game(0, 0);
}

void Game::unlock_level(int level) noexcept {
    if (level > highest_level_) {
        highest_level_ = level;
    }
}

void Game::start_new_game(int stage_index, std::int64_t now_ms) {
    score_ = 0;
    score_submitted_ = false;
    setup_stage(std::max(0, stage_index), now_ms);
}

void Game::advance_next_stage(std::int64_t now_ms) {
    if (phase_ == Phase::RoundWon) {
        setup_stage(stage_index_ + 1, now_ms);
    }
}

void Game::toggle_pause(std::int64_t now_ms) {
    if (phase_ == Phase::Countdown || phase_ == Phase::Flowing) {
        (void)tick(now_ms);
        if (phase_ == Phase::Countdown || phase_ == Phase::Flowing) {
            paused_from_ = phase_;
            phase_ = Phase::Paused;
            last_tick_ms_ = now_ms;
            ++revision_;
        }
    } else if (phase_ == Phase::Paused) {
        phase_ = paused_from_;
        last_tick_ms_ = now_ms;
        ++revision_;
    }
}

void Game::set_fast_forward(bool enabled, std::int64_t now_ms) {
    if (phase_ != Phase::Countdown && phase_ != Phase::Flowing) {
        return;
    }
    (void)tick(now_ms);
    if (phase_ == Phase::Countdown && enabled) {
        countdown_rem_ms_ = 0;
        phase_ = Phase::Flowing;
        step_accum_ms_ = 0;
        cells_[static_cast<std::size_t>(start_cell_)].steps = 1;
    }
    if (fast_forward_ != enabled) {
        fast_forward_ = enabled;
        ++revision_;
    }
}

auto Game::draw_queue_piece() noexcept -> TileKind {
    // 7 basic pieces carry weight 3 each (21); each one_way point adds 1 across the 4 one-way tiles.
    const std::uint32_t basic_weight = 28U;
    const std::uint32_t ow_weight = static_cast<std::uint32_t>(stage_.one_way) * 2U;
    const std::uint32_t roll = rng_.bounded(basic_weight + ow_weight);
    if (roll < basic_weight) {
        // Slightly higher weight on Cross (5) and elbows/straights (3..4) matching classic feel.
        static constexpr std::array<TileKind, 28> k_bag{{
            TileKind::Vertical,   TileKind::Vertical,   TileKind::Vertical,   TileKind::Vertical, TileKind::Horizontal,
            TileKind::Horizontal, TileKind::Horizontal, TileKind::Horizontal, TileKind::Cross,    TileKind::Cross,
            TileKind::Cross,      TileKind::Cross,      TileKind::ElbowNW,    TileKind::ElbowNW,  TileKind::ElbowNW,
            TileKind::ElbowNW,    TileKind::ElbowNE,    TileKind::ElbowNE,    TileKind::ElbowNE,  TileKind::ElbowNE,
            TileKind::ElbowSE,    TileKind::ElbowSE,    TileKind::ElbowSE,    TileKind::ElbowSE,  TileKind::ElbowSW,
            TileKind::ElbowSW,    TileKind::ElbowSW,    TileKind::ElbowSW,
        }};
        return k_bag[roll];
    }
    return k_one_way_pieces[rng_.bounded(static_cast<std::uint32_t>(k_one_way_pieces.size()))];
}

auto Game::step_neighbor(int cell_idx, std::uint8_t dir) const noexcept -> std::optional<int> {
    if (cell_idx < 0 || cell_idx >= k_cells) {
        return std::nullopt;
    }
    const int r = cell_idx / k_cols;
    const int c = cell_idx % k_cols;
    const WrapMask wm = wrap_mask(stage_.wrap_layout);

    if (dir == k_north) {
        if (r > 0) {
            return ((r - 1) * k_cols) + c;
        }
        if ((wm.v_cols & static_cast<std::uint16_t>(1U << static_cast<unsigned>(c))) != 0) {
            return ((k_rows - 1) * k_cols) + c;
        }
        return std::nullopt;
    }
    if (dir == k_south) {
        if (r + 1 < k_rows) {
            return ((r + 1) * k_cols) + c;
        }
        if ((wm.v_cols & static_cast<std::uint16_t>(1U << static_cast<unsigned>(c))) != 0) {
            return c;
        }
        return std::nullopt;
    }
    if (dir == k_west) {
        if (c > 0) {
            return (r * k_cols) + (c - 1);
        }
        if ((wm.h_rows & static_cast<std::uint8_t>(1U << static_cast<unsigned>(r))) != 0) {
            return (r * k_cols) + (k_cols - 1);
        }
        return std::nullopt;
    }
    if (dir == k_east) {
        if (c + 1 < k_cols) {
            return (r * k_cols) + (c + 1);
        }
        if ((wm.h_rows & static_cast<std::uint8_t>(1U << static_cast<unsigned>(r))) != 0) {
            return r * k_cols;
        }
        return std::nullopt;
    }
    return std::nullopt;
}

void Game::setup_stage(int stage_index, std::int64_t now_ms) {
    stage_index_ = stage_index;
    stage_ = stage_spec(stage_index_);
    if (stage_.level > 0) {
        display_level_ = stage_.level;
        unlock_level(display_level_);
    }

    cells_.fill(Cell{});
    phase_ = Phase::Countdown;
    paused_from_ = Phase::Countdown;
    fast_forward_ = false;
    segments_filled_ = 0;
    end_cell_ = -1;
    spill_cell_ = -1;
    bombed_cell_ = -1;
    bomb_until_ms_ = 0;
    active_cross_vertical_ = false;
    last_tick_ms_ = now_ms;
    countdown_rem_ms_ = stage_.delay_ms;
    step_accum_ms_ = 0;
    summary_ = RoundSummary{};

    std::array<bool, k_cells> reserved{};

    // 1. Place Start tile in the interior (rows 1..5, cols 1..8) with its front neighbor kept open.
    const int sr = 1 + static_cast<int>(rng_.bounded(k_rows - 2));
    const int sc = 1 + static_cast<int>(rng_.bounded(k_cols - 2));
    start_cell_ = (sr * k_cols) + sc;
    const TileKind skind = k_start_pieces[rng_.bounded(4)];
    const std::uint8_t sport = tile_ports(skind);
    cells_[static_cast<std::size_t>(start_cell_)] = Cell{
        .kind = skind,
        .fixed = true,
        .bonus_mark = false,
        .user_placed = false,
        .steps = 0,
        .max_steps = k_nozzle_steps,
        .entry_dir = 0,
        .exit_dir = sport,
    };
    reserved[static_cast<std::size_t>(start_cell_)] = true;
    if (const auto front = step_neighbor(start_cell_, sport); front.has_value()) {
        reserved[static_cast<std::size_t>(*front)] = true;
    }
    active_cell_ = start_cell_;

    auto pick_free_cell = [&](int r_min, int r_max, int c_min, int c_max, int min_dist_start) -> int {
        for (int tries = 0; tries < 200; ++tries) {
            const int r = r_min + static_cast<int>(rng_.bounded(static_cast<std::uint32_t>(r_max - r_min + 1)));
            const int c = c_min + static_cast<int>(rng_.bounded(static_cast<std::uint32_t>(c_max - c_min + 1)));
            const int idx = (r * k_cols) + c;
            if (reserved[static_cast<std::size_t>(idx)]) {
                continue;
            }
            const int dist = std::abs(r - sr) + std::abs(c - sc);
            if (dist < min_dist_start) {
                continue;
            }
            return idx;
        }
        return -1;
    };

    // 2. Place End tile ('E') when stage requires terminating inside End pipe.
    if (stage_.has_end) {
        for (int tries = 0; tries < 200; ++tries) {
            const int idx = pick_free_cell(1, k_rows - 2, 1, k_cols - 2, 3);
            if (idx < 0) {
                break;
            }
            const TileKind ekind = k_end_pieces[rng_.bounded(4)];
            const auto efront = step_neighbor(idx, tile_ports(ekind));
            if (!efront.has_value() || reserved[static_cast<std::size_t>(*efront)]) {
                continue;
            }
            end_cell_ = idx;
            cells_[static_cast<std::size_t>(idx)] = Cell{
                .kind = ekind,
                .fixed = true,
                .max_steps = k_nozzle_steps,
            };
            reserved[static_cast<std::size_t>(idx)] = true;
            reserved[static_cast<std::size_t>(*efront)] = true;
            break;
        }
    }

    // 3. Place Reservoirs (interior so neither port faces a wall).
    for (std::uint8_t i = 0; i < stage_.reservoirs; ++i) {
        const bool vertical = (rng_.bounded(2) == 0);
        const int idx = pick_free_cell(1, k_rows - 2, 1, k_cols - 2, 2);
        if (idx < 0) {
            break;
        }
        cells_[static_cast<std::size_t>(idx)] = Cell{
            .kind = vertical ? TileKind::ReservoirV : TileKind::ReservoirH,
            .fixed = true,
            .max_steps = k_reservoir_steps,
        };
        reserved[static_cast<std::size_t>(idx)] = true;
    }

    // 4. Place Obstacles.
    for (std::uint8_t i = 0; i < stage_.obstacles; ++i) {
        const int idx = pick_free_cell(0, k_rows - 1, 0, k_cols - 1, 2);
        if (idx < 0) {
            break;
        }
        cells_[static_cast<std::size_t>(idx)] = Cell{
            .kind = TileKind::Obstacle,
            .fixed = true,
        };
        reserved[static_cast<std::size_t>(idx)] = true;
    }

    // 5. Place pre-positioned Bonus pipe sections ('B') in interior cells.
    for (std::uint8_t i = 0; i < stage_.bonus_tiles; ++i) {
        const int idx = pick_free_cell(1, k_rows - 2, 1, k_cols - 2, 1);
        if (idx < 0) {
            break;
        }
        const TileKind bkind = k_basic_pieces[rng_.bounded(static_cast<std::uint32_t>(k_basic_pieces.size()))];
        cells_[static_cast<std::size_t>(idx)] = Cell{
            .kind = bkind,
            .fixed = true,
            .bonus_mark = true,
            .max_steps = k_pipe_steps,
        };
        reserved[static_cast<std::size_t>(idx)] = true;
    }

    // 6. Sliding Bonus Stage: fill every remaining cell except 1 blank space with slidable pipes!
    if (stage_.is_bonus) {
        int blank_idx = -1;
        if (const auto front = step_neighbor(start_cell_, sport);
            front.has_value() && cells_[static_cast<std::size_t>(*front)].kind == TileKind::Empty) {
            blank_idx = *front;
        }
        for (int idx = 0; idx < k_cells; ++idx) {
            if (cells_[static_cast<std::size_t>(idx)].kind != TileKind::Empty) {
                continue;
            }
            if (blank_idx < 0) {
                blank_idx = idx;
                continue;
            }
            if (idx == blank_idx) {
                continue;
            }
            cells_[static_cast<std::size_t>(idx)] = Cell{
                .kind = draw_queue_piece(),
                .fixed = false,
                .bonus_mark = false,
                .user_placed = false,
                .max_steps = k_pipe_steps,
            };
        }
    }

    for (auto& q : queue_) {
        q = draw_queue_piece();
    }
    ++revision_;
}

auto Game::click_cell(int cell_index, std::int64_t now_ms) -> ActionOutcome {
    if (cell_index < 0 || cell_index >= k_cells) {
        return {.invalid = true};
    }
    if (phase_ != Phase::Countdown && phase_ != Phase::Flowing) {
        return {.invalid = true};
    }
    (void)tick(now_ms);
    if (phase_ != Phase::Countdown && phase_ != Phase::Flowing) {
        return {.invalid = true};
    }

    // Sliding 15-puzzle bonus round: click an orthogonally adjacent movable dry pipe to slide into empty slot.
    if (stage_.is_bonus) {
        Cell& src = cells_[static_cast<std::size_t>(cell_index)];
        if (src.kind == TileKind::Empty || src.fixed || src.has_flooz()) {
            return {.invalid = true};
        }
        const int r = cell_index / k_cols;
        const int c = cell_index % k_cols;
        static constexpr std::array<std::pair<int, int>, 4> k_dirs{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
        for (const auto [dr, dc] : k_dirs) {
            const int nr = r + dr;
            const int nc = c + dc;
            if (nr < 0 || nr >= k_rows || nc < 0 || nc >= k_cols) {
                continue;
            }
            const int nidx = (nr * k_cols) + nc;
            Cell& dst = cells_[static_cast<std::size_t>(nidx)];
            if (dst.kind == TileKind::Empty) {
                dst = src;
                src = Cell{};
                ++revision_;
                return {.changed = true, .affected_a = cell_index, .affected_b = nidx};
            }
        }
        return {.invalid = true};
    }

    // Normal dispenser placement (with brief cooldown right after bombing an existing pipe).
    if (now_ms < bomb_until_ms_) {
        return {.invalid = true};
    }
    Cell& target = cells_[static_cast<std::size_t>(cell_index)];
    if (target.fixed || target.has_flooz()) {
        return {.invalid = true};
    }

    const bool bombing = (target.kind != TileKind::Empty);
    const TileKind next_piece = queue_.back();
    for (int i = k_queue_len - 1; i > 0; --i) {
        queue_[static_cast<std::size_t>(i)] = queue_[static_cast<std::size_t>(i - 1)];
    }
    queue_[0] = draw_queue_piece();

    target = Cell{
        .kind = next_piece,
        .fixed = false,
        .bonus_mark = false,
        .user_placed = true,
        .max_steps = k_pipe_steps,
    };

    if (bombing) {
        add_score(-50);
        summary_.penalty_points += 50;
        bombed_cell_ = cell_index;
        bomb_until_ms_ = now_ms + k_bomb_cooldown_ms;
    }
    ++revision_;
    return {.changed = true, .bombed = bombing, .affected_a = cell_index};
}

auto Game::try_enter_cell(int next_idx, std::uint8_t from_dir) noexcept -> bool {
    Cell& next = cells_[static_cast<std::size_t>(next_idx)];
    const std::uint8_t ports = tile_ports(next.kind);
    if ((ports & from_dir) == 0) {
        return false;
    }

    if (is_one_way_kind(next.kind) && one_way_entry_port(next.kind) != from_dir) {
        return false;
    }

    if (next.kind == TileKind::Cross) {
        const bool vertical = (from_dir == k_north || from_dir == k_south);
        if (vertical) {
            if (next.v_steps > 0) {
                return false;
            }
            next.v_entry = from_dir;
            next.v_steps = 1;
        } else {
            if (next.h_steps > 0) {
                return false;
            }
            next.h_entry = from_dir;
            next.h_steps = 1;
        }
        active_cell_ = next_idx;
        active_cross_vertical_ = vertical;
        return true;
    }

    if (next.steps > 0) {
        return false;
    }

    next.entry_dir = from_dir;
    if (is_end_kind(next.kind)) {
        next.exit_dir = 0;
    } else {
        next.exit_dir = static_cast<std::uint8_t>(ports & ~from_dir);
    }
    next.steps = 1;
    active_cell_ = next_idx;
    active_cross_vertical_ = false;
    return true;
}

void Game::add_score(int delta) noexcept {
    score_ = std::max(0, score_ + delta);
}

void Game::finish_round(bool ended_in_end_pipe) noexcept {
    summary_.reached_end = ended_in_end_pipe;

    // Count unused user-placed dry pipes & check 70-cell full-board jackpot.
    int unused = 0;
    bool all_filled = true;
    for (const auto& c : cells_) {
        if (c.user_placed && !c.has_flooz()) {
            ++unused;
        }
        if (c.kind != TileKind::Obstacle && !c.has_flooz()) {
            all_filled = false;
        }
    }
    summary_.unused_pipes = unused;
    if (unused > 0 && !stage_.is_bonus) {
        const int pen = unused * 100;
        summary_.penalty_points += pen;
        add_score(-pen);
    }
    if (all_filled) {
        summary_.full_board_jackpot = true;
        summary_.bonus_points += 10000;
        add_score(10000);
    }

    const bool met_distance = segments_filled_ >= stage_.required;
    const bool met_end = !stage_.has_end || ended_in_end_pipe;
    const bool won = stage_.is_bonus || (met_distance && met_end);

    fast_forward_ = false;
    if (won) {
        phase_ = Phase::RoundWon;
        const StageSpec next_s = stage_spec(stage_index_ + 1);
        if (next_s.level > 0) {
            unlock_level(next_s.level);
            for (const auto& t : k_skill_tiers) {
                if (t.level == next_s.level && !t.password.empty()) {
                    summary_.unlocked_password = t.password;
                }
            }
        }
    } else {
        phase_ = Phase::GameOver;
    }
}

void Game::advance_one_flooz_step() noexcept {
    Cell& cur = cells_[static_cast<std::size_t>(active_cell_)];
    if (cur.kind == TileKind::Cross) {
        std::uint32_t st = active_cross_vertical_ ? cur.v_steps : cur.h_steps;
        if (st < k_pipe_steps) {
            ++st;
            if (active_cross_vertical_) {
                cur.v_steps = st;
            } else {
                cur.h_steps = st;
            }
            if (st == k_pipe_steps) {
                ++segments_filled_;
                const int base = (stage_.is_bonus || segments_filled_ > stage_.required) ? 100 : 50;
                const int pts = fast_forward_ ? (base * 2) : base;
                summary_.flow_points += pts;
                add_score(pts);

                if (cur.bonus_mark && (cur.h_steps == 0 || cur.v_steps == 0)) {
                    summary_.bonus_points += 500;
                    add_score(500);
                }
                if (cur.h_steps == k_pipe_steps && cur.v_steps == k_pipe_steps) {
                    ++summary_.crosses_doubled;
                    summary_.bonus_points += 500;
                    add_score(500);
                    if (summary_.crosses_doubled == 5) {
                        summary_.five_cross_jackpot = true;
                        summary_.bonus_points += 5000;
                        add_score(5000);
                    }
                }
            }
            return;
        }
        const std::uint8_t entry = active_cross_vertical_ ? cur.v_entry : cur.h_entry;
        const std::uint8_t exit_d = opposite_dir(entry);
        const auto next_idx = step_neighbor(active_cell_, exit_d);
        if (!next_idx.has_value() || !try_enter_cell(*next_idx, opposite_dir(exit_d))) {
            spill_cell_ = next_idx.value_or(active_cell_);
            finish_round(false);
        }
        return;
    }

    if (cur.steps < cur.max_steps) {
        ++cur.steps;
        if (cur.steps == cur.max_steps && !is_start_kind(cur.kind)) {
            if (is_end_kind(cur.kind)) {
                ++segments_filled_;
                const int pts = fast_forward_ ? 200 : 100;
                summary_.flow_points += pts;
                add_score(pts);
                finish_round(true);
                return;
            }
            ++segments_filled_;
            const int base = (stage_.is_bonus || segments_filled_ > stage_.required) ? 100 : 50;
            const int pts = fast_forward_ ? (base * 2) : base;
            summary_.flow_points += pts;
            add_score(pts);
            if (cur.bonus_mark || is_reservoir_kind(cur.kind)) {
                summary_.bonus_points += 500;
                add_score(500);
            }
        }
        return;
    }

    const auto next_idx = step_neighbor(active_cell_, cur.exit_dir);
    if (!next_idx.has_value() || !try_enter_cell(*next_idx, opposite_dir(cur.exit_dir))) {
        spill_cell_ = next_idx.value_or(active_cell_);
        finish_round(false);
    }
}

auto Game::tick(std::int64_t now_ms) -> bool {
    if (now_ms <= last_tick_ms_) {
        return false;
    }
    std::int64_t dt = std::min<std::int64_t>(now_ms - last_tick_ms_, 10000);
    last_tick_ms_ = now_ms;

    if (phase_ != Phase::Countdown && phase_ != Phase::Flowing) {
        return false;
    }

    bool changed = false;
    if (bombed_cell_ >= 0 && now_ms >= bomb_until_ms_) {
        bombed_cell_ = -1;
        changed = true;
    }

    if (phase_ == Phase::Countdown) {
        const int before_sec = countdown_seconds();
        if (dt < countdown_rem_ms_) {
            countdown_rem_ms_ -= dt;
            if (countdown_seconds() != before_sec) {
                changed = true;
            }
            if (changed) {
                ++revision_;
            }
            return changed;
        }
        dt -= countdown_rem_ms_;
        countdown_rem_ms_ = 0;
        phase_ = Phase::Flowing;
        step_accum_ms_ = 0;
        cells_[static_cast<std::size_t>(start_cell_)].steps = 1;
        changed = true;
    }

    if (phase_ == Phase::Flowing) {
        step_accum_ms_ += dt;
        const std::int64_t interval = fast_forward_ ? k_fast_step_ms : static_cast<std::int64_t>(stage_.speed_ms);
        int guard = 0;
        while (phase_ == Phase::Flowing && step_accum_ms_ >= interval && guard < 256) {
            step_accum_ms_ -= interval;
            advance_one_flooz_step();
            changed = true;
            ++guard;
        }
    }

    if (changed) {
        ++revision_;
    }
    return changed;
}

auto Game::ms_until_next_event(std::int64_t now_ms) const noexcept -> std::int64_t {
    if (phase_ == Phase::Countdown) {
        const std::int64_t elapsed = std::max<std::int64_t>(0, now_ms - last_tick_ms_);
        const std::int64_t rem = std::max<std::int64_t>(0, countdown_rem_ms_ - elapsed);
        const std::int64_t mod = rem % 1000;
        return std::clamp<std::int64_t>(mod == 0 ? 250 : mod, 25, 250);
    }
    if (phase_ == Phase::Flowing) {
        const std::int64_t interval = fast_forward_ ? k_fast_step_ms : static_cast<std::int64_t>(stage_.speed_ms);
        const std::int64_t elapsed = std::max<std::int64_t>(0, now_ms - last_tick_ms_);
        const std::int64_t rem = interval - (step_accum_ms_ + elapsed);
        return std::clamp<std::int64_t>(rem, 12, interval);
    }
    return 15000;
}

auto Game::distance_left() const noexcept -> int {
    if (stage_.is_bonus) {
        return 0;
    }
    return std::max(0, static_cast<int>(stage_.required) - segments_filled_);
}

auto Game::countdown_seconds() const noexcept -> int {
    if (phase_ == Phase::Countdown || (phase_ == Phase::Paused && paused_from_ == Phase::Countdown)) {
        return static_cast<int>((countdown_rem_ms_ + 999) / 1000);
    }
    return 0;
}

auto Game::bombed_cell(std::int64_t now_ms) const noexcept -> int {
    return (bombed_cell_ >= 0 && now_ms < bomb_until_ms_) ? bombed_cell_ : -1;
}

} // namespace pipedream
