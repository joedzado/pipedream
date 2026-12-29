#pragma once

#include <cstdint>
#include <memory>
#include <revet/web.hpp>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "pipe_engine.hpp"

namespace pipedream::store {

struct HighScoreRow {
    int rank = 1;
    std::string name;
    int score = 0;
    int level = 1;
    std::string created_at;
};

[[nodiscard]] auto now_ms() noexcept -> std::int64_t;

void init_db();
[[nodiscard]] auto list_high_scores() -> std::vector<HighScoreRow>;
[[nodiscard]] auto qualifies_high_score(int score) -> bool;
void record_high_score(std::string_view raw_name, int score, int level);

// Returns validated 32-hex session id from cookie, or mints a new one and sets Set-Cookie on resp_cookies.
[[nodiscard]] auto ensure_session_id(const web::Request& req, std::string* new_cookie_sid = nullptr) -> std::string;
void attach_session_cookie(web::Response& resp, std::string_view sid);

// Thread-safe access to a session's Game; automatically evicts expired / LRU sessions above max_sessions.
template<typename Fn>
auto with_game(std::string_view sid, Fn&& fn) -> decltype(auto);

struct Snapshot {
    Game game;
    bool exists = false;
};

using MutateCallback = void (*)(void* ctx, Game& g, std::int64_t now);

[[nodiscard]] auto snapshot_and_tick(std::string_view sid, std::int64_t t_ms) -> Snapshot;
[[nodiscard]] auto mutate_game_raw(std::string_view sid, MutateCallback cb, void* ctx) -> Game;

template <typename Fn>
[[nodiscard]] inline auto mutate_game(std::string_view sid, Fn&& mutator) -> Game {
    using FnVal = std::remove_reference_t<Fn>;
    return mutate_game_raw(
        sid,
        +[](void* ctx, Game& g, std::int64_t now) -> void { (*static_cast<FnVal*>(ctx))(g, now); },
        const_cast<void*>(static_cast<const void*>(std::addressof(mutator))));
}

// Blocks until the session's revision advances past `seen_rev` or `timeout_ms` elapses (zero sleep-polling).
void wait_for_update(std::string_view sid, std::uint64_t seen_rev, std::int64_t timeout_ms);

} // namespace pipedream::store
