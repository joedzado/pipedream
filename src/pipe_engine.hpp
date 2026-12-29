#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace pipedream {

inline constexpr int k_cols = 10;
inline constexpr int k_rows = 7;
inline constexpr int k_cells = k_cols * k_rows;
inline constexpr int k_queue_len = 5;
inline constexpr std::uint8_t k_pipe_steps = 16;
inline constexpr std::uint8_t k_reservoir_steps = 48;
inline constexpr std::uint8_t k_nozzle_steps = 8;
inline constexpr std::int64_t k_fast_step_ms = 14;
inline constexpr std::int64_t k_bomb_cooldown_ms = 320;

inline constexpr std::uint8_t k_north = 1U << 0U;
inline constexpr std::uint8_t k_east = 1U << 1U;
inline constexpr std::uint8_t k_south = 1U << 2U;
inline constexpr std::uint8_t k_west = 1U << 3U;

enum class TileKind : std::uint8_t {
    Empty = 0,
    Vertical,
    Horizontal,
    Cross,
    ElbowNW,
    ElbowNE,
    ElbowSE,
    ElbowSW,
    OneWayN,
    OneWayE,
    OneWayS,
    OneWayW,
    StartN,
    StartE,
    StartS,
    StartW,
    EndN,
    EndE,
    EndS,
    EndW,
    ReservoirV,
    ReservoirH,
    Obstacle,
};

enum class Phase : std::uint8_t {
    Countdown = 0,
    Flowing,
    Paused,
    RoundWon,
    GameOver,
};

struct StageSpec {
    std::int16_t level = 1;        // 1..36, or -1..-9 for sliding bonus stages
    bool is_bonus = false;         // 15-puzzle sliding bonus stage every 4 levels
    std::int16_t speed_ms = 55;    // ms per 1/16th-tile flooz sub-step
    std::int32_t delay_ms = 16000; // countdown before flooz leaves Start
    std::int16_t required = 16;    // required pipe segments to clear stage
    bool has_end = false;          // flooz must terminate inside End ('E') tile
    std::uint8_t wrap_layout = 0;  // border wrap-around opening layout 0..7
    std::uint8_t reservoirs = 0;   // pre-placed reservoir count
    std::uint8_t obstacles = 0;    // pre-placed obstacle block count
    std::uint8_t bonus_tiles = 0;  // pre-placed 'B' bonus pipe count
    std::uint8_t one_way = 0;      // one-way pipe frequency weight
};

struct WrapMask {
    std::uint8_t h_rows = 0;  // bit r: (r,0) West <-> (r,9) East open
    std::uint16_t v_cols = 0; // bit c: (0,c) North <-> (6,c) South open
};

struct SkillTier {
    int level = 1;
    int stage_index = 0;
    std::string_view password;
};

inline constexpr std::array<std::uint8_t, 5> k_slot_to_dir{{0, k_north, k_east, k_south, k_west}};

constexpr auto dir_to_slot(std::uint8_t dir) noexcept -> std::uint8_t {
    switch (dir) {
        case k_north:
            return 1U;
        case k_east:
            return 2U;
        case k_south:
            return 3U;
        case k_west:
            return 4U;
        default:
            return 0U;
    }
}

inline constexpr std::array<std::uint8_t, 23> k_tile_max_steps{{
    0,                 // Empty
    k_pipe_steps,      // Vertical
    k_pipe_steps,      // Horizontal
    k_pipe_steps,      // Cross
    k_pipe_steps,      // ElbowNW
    k_pipe_steps,      // ElbowNE
    k_pipe_steps,      // ElbowSE
    k_pipe_steps,      // ElbowSW
    k_pipe_steps,      // OneWayN
    k_pipe_steps,      // OneWayE
    k_pipe_steps,      // OneWayS
    k_pipe_steps,      // OneWayW
    k_nozzle_steps,    // StartN
    k_nozzle_steps,    // StartE
    k_nozzle_steps,    // StartS
    k_nozzle_steps,    // StartW
    k_nozzle_steps,    // EndN
    k_nozzle_steps,    // EndE
    k_nozzle_steps,    // EndS
    k_nozzle_steps,    // EndW
    k_reservoir_steps, // ReservoirV
    k_reservoir_steps, // ReservoirH
    0,                 // Obstacle
}};

constexpr auto tile_max_steps(TileKind kind) noexcept -> std::uint8_t {
    return k_tile_max_steps[static_cast<std::size_t>(kind)];
}

struct Cell {
    TileKind kind : 5 = TileKind::Empty;
    bool fixed : 1 = false;
    bool bonus_mark : 1 = false;
    bool user_placed : 1 = false;

    std::uint32_t steps : 6 = 0;
    std::uint32_t h_steps : 5 = 0;
    std::uint32_t v_steps : 5 = 0;
    std::uint32_t entry_slot : 3 = 0;
    std::uint32_t exit_slot : 3 = 0;
    std::uint32_t h_west : 1 = 0;
    std::uint32_t v_south : 1 = 0;

    [[nodiscard]] constexpr auto has_flooz() const noexcept -> bool {
        return (steps | h_steps | v_steps) != 0U;
    }
    [[nodiscard]] constexpr auto max_steps() const noexcept -> std::uint8_t {
        return tile_max_steps(kind);
    }
    [[nodiscard]] constexpr auto entry_dir() const noexcept -> std::uint8_t {
        return k_slot_to_dir[entry_slot];
    }
    [[nodiscard]] constexpr auto exit_dir() const noexcept -> std::uint8_t {
        return k_slot_to_dir[exit_slot];
    }
    [[nodiscard]] constexpr auto h_entry() const noexcept -> std::uint8_t {
        return h_steps == 0U ? 0U : (h_west != 0U ? k_west : k_east);
    }
    [[nodiscard]] constexpr auto v_entry() const noexcept -> std::uint8_t {
        return v_steps == 0U ? 0U : (v_south != 0U ? k_south : k_north);
    }
};
static_assert(sizeof(Cell) == 4);

struct RoundSummary {
    int flow_points = 0;
    int bonus_points = 0;
    int penalty_points = 0;
    std::int16_t unused_pipes = 0;
    std::int16_t crosses_doubled = 0;
    bool five_cross_jackpot = false;
    bool full_board_jackpot = false;
    bool reached_end = false;
    std::string_view unlocked_password;
};

struct ActionOutcome {
    bool changed = false;
    bool bombed = false;
    bool invalid = false;
    int affected_a = -1;
    int affected_b = -1;
};

class Rng {
public:
    explicit constexpr Rng(std::uint64_t seed = 0x9E3779B97F4A7C15ULL) noexcept
        : s0_(seed != 0 ? seed : 0x9E3779B97F4A7C15ULL), s1_((seed ^ 0xBF58476D1CE4E5B9ULL) | 1ULL) {}

    [[nodiscard]] constexpr auto next_u64() noexcept -> std::uint64_t {
        std::uint64_t x = s0_;
        const std::uint64_t y = s1_;
        s0_ = y;
        x ^= x << 23U;
        s1_ = x ^ y ^ (x >> 17U) ^ (y >> 26U);
        return s1_ + y;
    }

    [[nodiscard]] constexpr auto bounded(std::uint32_t bound) noexcept -> std::uint32_t {
        return bound == 0 ? 0U : static_cast<std::uint32_t>(next_u64() % bound);
    }

private:
    std::uint64_t s0_;
    std::uint64_t s1_;
};

inline constexpr std::array<SkillTier, 9> k_skill_tiers{{
    {.level = 1, .stage_index = 0, .password = ""},
    {.level = 5, .stage_index = 5, .password = "plam"},
    {.level = 9, .stage_index = 10, .password = "zami"},
    {.level = 13, .stage_index = 15, .password = "poom"},
    {.level = 17, .stage_index = 20, .password = "dink"},
    {.level = 21, .stage_index = 25, .password = "spoo"},
    {.level = 25, .stage_index = 30, .password = "bork"},
    {.level = 29, .stage_index = 35, .password = "tarr"},
    {.level = 33, .stage_index = 40, .password = "fooz"},
}};

[[nodiscard]] auto stage_count() noexcept -> int;
[[nodiscard]] auto stage_spec(int stage_index) noexcept -> StageSpec;
[[nodiscard]] auto wrap_mask(std::uint8_t layout) noexcept -> WrapMask;
[[nodiscard]] auto tile_ports(TileKind kind) noexcept -> std::uint8_t;
[[nodiscard]] auto opposite_dir(std::uint8_t dir) noexcept -> std::uint8_t;
[[nodiscard]] auto is_start_kind(TileKind kind) noexcept -> bool;
[[nodiscard]] auto is_end_kind(TileKind kind) noexcept -> bool;
[[nodiscard]] auto is_one_way_kind(TileKind kind) noexcept -> bool;
[[nodiscard]] auto is_reservoir_kind(TileKind kind) noexcept -> bool;
[[nodiscard]] auto find_skill_by_level(int level) noexcept -> std::optional<SkillTier>;
[[nodiscard]] auto find_skill_by_password(std::string_view password) noexcept -> std::optional<SkillTier>;
[[nodiscard]] auto password_for_level(int level) noexcept -> std::string_view;

class Game {
public:
    explicit Game(std::uint64_t seed = 0x5049504544524D31ULL);
    Game(std::uint64_t seed, std::int64_t now_ms);

    void start_new_game(int stage_index, std::int64_t now_ms);
    void advance_next_stage(std::int64_t now_ms);
    void toggle_pause(std::int64_t now_ms);
    void set_fast_forward(bool enabled, std::int64_t now_ms);
    [[nodiscard]] auto click_cell(int cell_index, std::int64_t now_ms) -> ActionOutcome;

    // Advances countdown / flooz flow to now_ms. Returns true if visible state changed.
    [[nodiscard]] auto tick(std::int64_t now_ms) -> bool {
        if (now_ms <= last_tick_ms_) {
            return false;
        }
        if (phase_ != Phase::Countdown && phase_ != Phase::Flowing) {
            last_tick_ms_ = now_ms;
            return false;
        }
        return tick_active(now_ms);
    }

    // Milliseconds until the next visible countdown second or flooz sub-step.
    [[nodiscard]] auto ms_until_next_event(std::int64_t now_ms) const noexcept -> std::int64_t;

    [[nodiscard]] auto cells() const noexcept -> const std::array<Cell, k_cells>& {
        return cells_;
    }
    [[nodiscard]] auto queue() const noexcept -> const std::array<TileKind, k_queue_len>& {
        return queue_;
    }
    [[nodiscard]] auto stage() const noexcept -> const StageSpec& {
        return stage_;
    }
    [[nodiscard]] auto stage_index() const noexcept -> int {
        return stage_index_;
    }
    [[nodiscard]] auto display_level() const noexcept -> int {
        return display_level_;
    }
    [[nodiscard]] auto highest_level() const noexcept -> int {
        return highest_level_;
    }
    void unlock_level(int level) noexcept;

    [[nodiscard]] auto phase() const noexcept -> Phase {
        return phase_;
    }
    [[nodiscard]] auto phase_before_pause() const noexcept -> Phase {
        return paused_from_;
    }
    [[nodiscard]] auto fast_forward() const noexcept -> bool {
        return fast_forward_;
    }
    [[nodiscard]] auto score() const noexcept -> int {
        return score_;
    }
    [[nodiscard]] auto segments_filled() const noexcept -> int {
        return segments_filled_;
    }
    [[nodiscard]] auto distance_left() const noexcept -> int {
        return stage_.is_bonus ? 0
                               : std::max(0, static_cast<int>(stage_.required) - static_cast<int>(segments_filled_));
    }
    [[nodiscard]] auto countdown_seconds() const noexcept -> int {
        if (phase_ == Phase::Countdown || (phase_ == Phase::Paused && paused_from_ == Phase::Countdown)) {
            return static_cast<int>(static_cast<std::uint32_t>(countdown_rem_ms_ + 999) / 1000U);
        }
        return 0;
    }
    [[nodiscard]] auto active_cell() const noexcept -> int {
        return active_cell_;
    }
    [[nodiscard]] auto bombed_cell(std::int64_t now_ms) const noexcept -> int {
        return (bombed_cell_ >= 0 && now_ms < bomb_until_ms_) ? static_cast<int>(bombed_cell_) : -1;
    }
    [[nodiscard]] auto spill_cell() const noexcept -> int {
        return spill_cell_;
    }
    [[nodiscard]] auto summary() const noexcept -> const RoundSummary& {
        return summary_;
    }
    [[nodiscard]] auto score_submitted() const noexcept -> bool {
        return score_submitted_;
    }
    void mark_score_submitted() noexcept {
        score_submitted_ = true;
    }
    [[nodiscard]] auto revision() const noexcept -> std::uint64_t {
        return revision_;
    }

private:
    [[nodiscard]] auto tick_active(std::int64_t now_ms) -> bool;
    void setup_stage(int stage_index, std::int64_t now_ms);
    [[nodiscard]] auto draw_queue_piece() noexcept -> TileKind;
    [[nodiscard]] auto step_neighbor(int cell_idx, std::uint8_t dir) const noexcept -> std::optional<int>;
    [[nodiscard]] auto try_enter_cell(int next_idx, std::uint8_t from_dir) noexcept -> bool;
    void advance_one_flooz_step() noexcept;
    void finish_round(bool ended_in_end_pipe) noexcept;
    void add_score(int delta) noexcept;

    Rng rng_;
    std::array<Cell, k_cells> cells_{};
    std::array<TileKind, k_queue_len> queue_{};
    StageSpec stage_{};
    std::int16_t stage_index_ = 0;
    std::int16_t display_level_ = 1;
    std::int16_t highest_level_ = 1;

    Phase phase_ = Phase::Countdown;
    Phase paused_from_ = Phase::Countdown;
    bool fast_forward_ = false;
    bool active_cross_vertical_ = false;
    bool score_submitted_ = false;

    int score_ = 0;
    std::int16_t segments_filled_ = 0;
    std::int16_t start_cell_ = 0;
    std::int16_t end_cell_ = -1;
    std::int16_t active_cell_ = 0;
    std::int16_t spill_cell_ = -1;
    std::int16_t bombed_cell_ = -1;

    std::int64_t bomb_until_ms_ = 0;
    std::int64_t last_tick_ms_ = 0;
    std::int32_t countdown_rem_ms_ = 0;
    std::int32_t step_accum_ms_ = 0;

    RoundSummary summary_{};
    std::uint64_t revision_ = 1;
};

} // namespace pipedream
