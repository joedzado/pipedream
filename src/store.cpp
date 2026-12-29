#include "resources.hpp"

#include "store.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <revet/crypto.hpp>
#include <unordered_map>

#include "settings.hpp"

namespace pipedream::store {

namespace {

constexpr std::string_view k_cookie_name = "pd_sid";
constexpr std::size_t k_max_sessions = static_cast<std::size_t>(k_settings.num("app.max_sessions"));
constexpr std::int64_t k_session_ttl_ms = k_settings.num("app.session_ttl_sec") * 1000LL;
constexpr int k_max_scores = static_cast<int>(k_settings.num("app.max_high_scores"));

struct SessionEntry {
    Game game;
    std::int64_t last_seen_ms = 0;

    explicit SessionEntry(std::uint64_t seed, std::int64_t now) : game(seed), last_seen_ms(now) {
        game.start_new_game(0, now);
    }
};

struct Hub {
    std::mutex mu;
    std::condition_variable cv;
    std::unordered_map<std::string, SessionEntry> sessions;
};

auto hub() -> Hub& {
    static Hub h;
    return h;
}

auto is_valid_sid(std::string_view s) noexcept -> bool {
    if (s.size() != 32) {
        return false;
    }
    return std::ranges::all_of(
        s, [](unsigned char c) -> bool { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

auto mint_sid() -> std::string {
    web::crypto::init();
    std::array<unsigned char, 16> raw{};
    randombytes_buf(raw.data(), raw.size());
    std::array<char, 33> hex{};
    sodium_bin2hex(hex.data(), hex.size(), raw.data(), raw.size());
    return std::string(hex.data(), 32);
}

auto seed_from_sid(std::string_view sid, std::int64_t now) noexcept -> std::uint64_t {
    std::uint64_t h = 0xCBF29CE484222325ULL ^ static_cast<std::uint64_t>(now);
    for (const unsigned char c : sid) {
        h ^= c;
        h *= 0x100000001B3ULL;
    }
    return h;
}

void prune_sessions_locked(Hub& h, std::int64_t now) {
    for (auto it = h.sessions.begin(); it != h.sessions.end();) {
        if (now - it->second.last_seen_ms > k_session_ttl_ms) {
            it = h.sessions.erase(it);
        } else {
            ++it;
        }
    }
    while (h.sessions.size() >= k_max_sessions && !h.sessions.empty()) {
        auto oldest = h.sessions.begin();
        for (auto it = std::next(oldest); it != h.sessions.end(); ++it) {
            if (it->second.last_seen_ms < oldest->second.last_seen_ms) {
                oldest = it;
            }
        }
        h.sessions.erase(oldest);
    }
}

auto get_or_create_locked(Hub& h, std::string_view sid, std::int64_t now) -> SessionEntry& {
    const std::string key(sid);
    if (const auto it = h.sessions.find(key); it != h.sessions.end()) {
        it->second.last_seen_ms = now;
        return it->second;
    }
    prune_sessions_locked(h, now);
    auto [it, _] = h.sessions.try_emplace(key, seed_from_sid(sid, now), now);
    return it->second;
}

auto sanitize_name(std::string_view raw) -> std::string {
    std::string out;
    out.reserve(24);
    for (const unsigned char c : raw) {
        if (c < 32 || c == 127) {
            continue;
        }
        if (out.empty() && c == ' ') {
            continue;
        }
        out.push_back(static_cast<char>(c));
        if (out.size() >= 20) {
            break;
        }
    }
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out.empty() ? std::string("Plumber") : out;
}

} // namespace

auto now_ms() noexcept -> std::int64_t {
    const auto tp = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(tp).count();
}

void init_db() {
    auto db = resources::scores_db<db::Write>();
    db.exec("PRAGMA auto_vacuum = INCREMENTAL;");
    db.exec("PRAGMA journal_mode = WAL;");
    db.exec("PRAGMA synchronous = NORMAL;");
    db.exec("PRAGMA foreign_keys = ON;");
    db.exec("PRAGMA journal_size_limit = 65536;");
    db.exec("CREATE TABLE IF NOT EXISTS high_scores ("
            "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "  name TEXT NOT NULL,"
            "  score INTEGER NOT NULL,"
            "  level INTEGER NOT NULL,"
            "  created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%d', 'now'))"
            ");");
    db.exec("CREATE INDEX IF NOT EXISTS idx_high_scores_rank ON high_scores(score DESC, id ASC);");
}

auto list_high_scores() -> std::vector<HighScoreRow> {
    std::vector<HighScoreRow> out;
    out.reserve(static_cast<std::size_t>(k_max_scores));
    auto db = resources::scores_db<db::Read>();
    const auto rows = db.query_as<std::string, std::int64_t, std::int64_t, std::string>(
        "SELECT name, score, level, created_at FROM high_scores ORDER BY score DESC, id ASC LIMIT 10;");
    int rank = 1;
    for (const auto& [name, score, level, created_at] : rows) {
        out.push_back(HighScoreRow{
            .rank = rank++,
            .name = name,
            .score = static_cast<int>(score),
            .level = static_cast<int>(level),
            .created_at = created_at,
        });
    }
    return out;
}

auto qualifies_high_score(int score) -> bool {
    if (score <= 0) {
        return false;
    }
    auto db = resources::scores_db<db::Read>();
    const auto rows =
        db.query_as<std::int64_t, std::int64_t>("SELECT COUNT(*), COALESCE(MIN(score), 0) FROM high_scores;");
    for (const auto& [cnt, min_score] : rows) {
        return cnt < k_max_scores || score > min_score;
    }
    return true;
}

void record_high_score(std::string_view raw_name, int score, int level) {
    if (score <= 0) {
        return;
    }
    const std::string clean = sanitize_name(raw_name);
    auto db = resources::scores_db<db::Write>();
    db.exec("BEGIN IMMEDIATE;");
    try {
        db.exec("INSERT INTO high_scores(name, score, level) VALUES (?, ?, ?);", clean, score, std::max(1, level));
        db.exec("DELETE FROM high_scores WHERE id NOT IN ("
                "  SELECT id FROM high_scores ORDER BY score DESC, id ASC LIMIT 10"
                ");");
        db.exec("COMMIT;");
    } catch (...) {
        db.exec("ROLLBACK;");
        throw;
    }
    db.exec("PRAGMA incremental_vacuum(4);");
}

auto ensure_session_id(const web::Request& req, std::string* new_cookie_sid) -> std::string {
    const std::string_view cur = req.cookies.get_view(k_cookie_name);
    if (is_valid_sid(cur)) {
        return std::string(cur);
    }
    std::string fresh = mint_sid();
    if (new_cookie_sid != nullptr) {
        *new_cookie_sid = fresh;
    }
    return fresh;
}

void attach_session_cookie(web::Response& resp, std::string_view sid) {
    if (sid.empty()) {
        return;
    }
    resp.cookies[std::string(k_cookie_name)] = std::string(sid);
    resp.keep_cookies_for(std::chrono::seconds(k_settings.num("app.session_ttl_sec")));
}

auto snapshot_and_tick(std::string_view sid, std::int64_t t_ms) -> Snapshot {
    if (!is_valid_sid(sid)) {
        return {.game = Game{}, .exists = false};
    }
    auto& h = hub();
    const std::scoped_lock lk(h.mu);
    auto& entry = get_or_create_locked(h, sid, t_ms);
    (void)entry.game.tick(t_ms);
    return {.game = entry.game, .exists = true};
}

auto mutate_game(std::string_view sid, const std::function<void(Game&, std::int64_t)>& mutator) -> Game {
    const std::int64_t t = now_ms();
    auto& h = hub();
    Game copy;
    {
        const std::scoped_lock lk(h.mu);
        auto& entry = get_or_create_locked(h, sid, t);
        (void)entry.game.tick(t);
        mutator(entry.game, t);
        copy = entry.game;
    }
    h.cv.notify_all();
    return copy;
}

void wait_for_update(std::string_view sid, std::uint64_t seen_rev, std::int64_t timeout_ms) {
    if (!is_valid_sid(sid) || timeout_ms <= 0) {
        return;
    }
    auto& h = hub();
    std::unique_lock lk(h.mu);
    const std::string key(sid);
    (void)h.cv.wait_for(lk, std::chrono::milliseconds(timeout_ms), [&]() -> bool {
        const auto it = h.sessions.find(key);
        return it == h.sessions.end() || it->second.game.revision() != seen_rev;
    });
}

} // namespace pipedream::store
