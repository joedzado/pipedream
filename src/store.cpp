#include "resources.hpp"

#include "store.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <revet/crypto.hpp>
#include <utility>

#ifdef __APPLE__
#include <os/lock.h>
#endif

#include "settings.hpp"

namespace pipedream::store {

namespace {

constexpr std::string_view k_cookie_name = "pd_sid";
constexpr std::size_t k_max_sessions = static_cast<std::size_t>(k_settings.num("app.max_sessions"));
constexpr std::size_t k_num_shards = 4096;
constexpr std::size_t k_shard_cap =
    std::max<std::size_t>(16, ((k_max_sessions + k_num_shards - 1) / k_num_shards) * 2U);
constexpr std::int64_t k_session_ttl_ms = k_settings.num("app.session_ttl_sec") * 1000LL;
constexpr int k_max_scores = static_cast<int>(k_settings.num("app.max_high_scores"));

struct RawSid {
    std::uint64_t w0 = 0;
    std::uint64_t w1 = 0;
    std::uint64_t w2 = 0;
    std::uint64_t w3 = 0;

    auto operator==(const RawSid&) const noexcept -> bool = default;
};

constexpr auto is_hex8(std::uint64_t x) noexcept -> bool {
    constexpr std::uint64_t k_hi = 0x8080808080808080ULL;
    const std::uint64_t dig = (x + 0x5050505050505050ULL) & ~(x + 0x4646464646464646ULL);
    const std::uint64_t hex = (x + 0x1F1F1F1F1F1F1F1FULL) & ~(x + 0x1919191919191919ULL);
    return ((~x & (dig | hex)) & k_hi) == k_hi;
}

constexpr auto verify_is_hex8() noexcept -> bool {
    for (unsigned c = 0; c < 256U; ++c) {
        const bool want = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        const std::uint64_t rep = static_cast<std::uint64_t>(c) * 0x0101010101010101ULL;
        if (is_hex8(rep) != want) {
            return false;
        }
    }
    return true;
}
static_assert(verify_is_hex8());

inline auto parse_sid(std::string_view s, RawSid& out) noexcept -> bool {
    if (s.size() != 32U) [[unlikely]] {
        return false;
    }
    std::memcpy(&out, s.data(), 32U);
    return is_hex8(out.w0) && is_hex8(out.w1) && is_hex8(out.w2) && is_hex8(out.w3);
}

inline auto is_valid_sid(std::string_view s) noexcept -> bool {
    RawSid tmp;
    return parse_sid(s, tmp);
}

inline auto hash_sid(const RawSid& r) noexcept -> std::uint64_t {
    const std::uint64_t a = (r.w0 ^ 0x9E3779B97F4A7C15ULL) * 0xBF58476D1CE4E5B9ULL;
    const std::uint64_t b = (r.w1 ^ 0x94D049BB133111EBULL) * 0xD6E8FEB86659FD93ULL;
    const std::uint64_t c = (r.w2 ^ a) * 0xBF58476D1CE4E5B9ULL;
    const std::uint64_t d = (r.w3 ^ b) * 0x94D049BB133111EBULL;
    std::uint64_t h = (c ^ (c >> 31U)) + (d ^ (d >> 29U));
    h ^= h >> 30U;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27U;
    return h;
}

struct SessionEntry {
    Game game;
    std::int64_t last_seen_ms = 0;

    SessionEntry(std::uint64_t seed, std::int64_t now) : game(seed, now), last_seen_ms(now) {}
};

#ifdef __APPLE__
struct FastLock {
    os_unfair_lock inner = OS_UNFAIR_LOCK_INIT;
    void lock() noexcept {
        os_unfair_lock_lock(&inner);
    }
    void unlock() noexcept {
        os_unfair_lock_unlock(&inner);
    }
};
#else
struct FastLock {
    std::mutex inner;
    void lock() noexcept {
        inner.lock();
    }
    void unlock() noexcept {
        inner.unlock();
    }
};
#endif

struct ShardLockGuard {
    FastLock& lk;
    explicit ShardLockGuard(FastLock& l) noexcept : lk(l) {
        lk.lock();
    }
    ShardLockGuard(const ShardLockGuard&) = delete;
    auto operator=(const ShardLockGuard&) -> ShardLockGuard& = delete;
    ~ShardLockGuard() {
        lk.unlock();
    }
};

struct alignas(64) Shard {
    FastLock lock{};
    std::uint16_t count = 0;
    std::uint16_t cap = 0;
    std::array<std::uint16_t, k_shard_cap> tags{};
    RawSid* keys = nullptr;
    SessionEntry* entries = nullptr;
    std::atomic<std::uint32_t> waiters{0};

    Shard() = default;
    Shard(const Shard&) = delete;
    auto operator=(const Shard&) -> Shard& = delete;
    ~Shard() {
        for (std::uint16_t i = 0; i < count; ++i) {
            std::destroy_at(&entries[i]);
        }
        ::operator delete(entries);
        ::operator delete(keys);
    }
};
#ifdef __APPLE__
static_assert(k_shard_cap != 16 || sizeof(Shard) == 64);
#endif

struct alignas(64) WaitBucket {
    std::mutex mu;
    std::condition_variable cv;
};

constexpr std::size_t k_wait_buckets = 64;

auto shards() -> std::array<Shard, k_num_shards>& {
    static std::array<Shard, k_num_shards> s;
    return s;
}

auto wait_buckets() -> std::array<WaitBucket, k_wait_buckets>& {
    static std::array<WaitBucket, k_wait_buckets> wb;
    return wb;
}

auto mint_sid() -> std::string {
    web::crypto::init();
    std::array<unsigned char, 16> raw{};
    randombytes_buf(raw.data(), raw.size());
    std::array<char, 33> hex{};
    sodium_bin2hex(hex.data(), hex.size(), raw.data(), raw.size());
    return std::string(hex.data(), 32);
}

[[gnu::noinline]] auto create_entry_locked(Shard& sh, const RawSid& raw, std::uint16_t tag, std::uint64_t h,
                                           std::int64_t now) -> SessionEntry& {
    if (sh.count >= k_shard_cap) {
        std::uint16_t i = 0;
        while (i < sh.count) {
            if (now - sh.entries[i].last_seen_ms > k_session_ttl_ms) {
                const std::uint16_t last = static_cast<std::uint16_t>(sh.count - 1U);
                if (i != last) {
                    sh.tags[i] = sh.tags[last];
                    sh.keys[i] = sh.keys[last];
                    sh.entries[i] = std::move(sh.entries[last]);
                }
                std::destroy_at(&sh.entries[last]);
                --sh.count;
            } else {
                ++i;
            }
        }
        if (sh.count >= k_shard_cap) {
            std::uint16_t oldest = 0;
            for (std::uint16_t j = 1; j < sh.count; ++j) {
                if (sh.entries[j].last_seen_ms < sh.entries[oldest].last_seen_ms) {
                    oldest = j;
                }
            }
            const std::uint64_t seed = h ^ (static_cast<std::uint64_t>(now) * 0x9E3779B97F4A7C15ULL);
            sh.tags[oldest] = tag;
            sh.keys[oldest] = raw;
            sh.entries[oldest] = SessionEntry(seed, now);
            return sh.entries[oldest];
        }
    }

    if (sh.count == sh.cap) {
        const auto new_cap =
            static_cast<std::uint16_t>(sh.cap == 0U ? 8U : std::min<std::size_t>(k_shard_cap, sh.cap * 2U));
        auto* new_keys = static_cast<RawSid*>(::operator new(sizeof(RawSid) * new_cap));
        auto* new_entries = static_cast<SessionEntry*>(::operator new(sizeof(SessionEntry) * new_cap));
        if (sh.count > 0U) {
            std::memcpy(new_keys, sh.keys, sizeof(RawSid) * sh.count);
            for (std::uint16_t i = 0; i < sh.count; ++i) {
                std::construct_at(&new_entries[i], std::move(sh.entries[i]));
                std::destroy_at(&sh.entries[i]);
            }
        }
        ::operator delete(sh.entries);
        ::operator delete(sh.keys);
        sh.keys = new_keys;
        sh.entries = new_entries;
        sh.cap = new_cap;
    }

    const std::uint16_t idx = sh.count++;
    sh.tags[idx] = tag;
    sh.keys[idx] = raw;
    const std::uint64_t seed = h ^ (static_cast<std::uint64_t>(now) * 0x9E3779B97F4A7C15ULL);
    std::construct_at(&sh.entries[idx], seed, now);
    return sh.entries[idx];
}

inline auto get_or_create_locked(Shard& sh, const RawSid& raw, std::uint16_t tag, std::uint64_t h, std::int64_t now)
    -> SessionEntry& {
    const std::uint16_t n = sh.count;
    for (std::uint16_t i = 0; i < n; ++i) {
        if (sh.tags[i] == tag && sh.keys[i] == raw) {
            sh.entries[i].last_seen_ms = now;
            return sh.entries[i];
        }
    }
    return create_entry_locked(sh, raw, tag, h, now);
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
    RawSid raw;
    if (!parse_sid(sid, raw)) [[unlikely]] {
        return {.game = Game{}, .exists = false};
    }
    const std::uint64_t h = hash_sid(raw);
    const auto shard_idx = static_cast<std::size_t>(h >> 52U);
    const auto tag = static_cast<std::uint16_t>(h >> 36U);
    Shard& sh = shards()[shard_idx];
    const ShardLockGuard lk(sh.lock);
    SessionEntry& entry = get_or_create_locked(sh, raw, tag, h, t_ms);
    (void)entry.game.tick(t_ms);
    return {.game = entry.game, .exists = true};
}

auto mutate_game_raw(std::string_view sid, MutateCallback cb, void* ctx) -> Game {
    RawSid raw;
    if (!parse_sid(sid, raw)) [[unlikely]] {
        return Game{};
    }
    const std::int64_t t = now_ms();
    const std::uint64_t h = hash_sid(raw);
    const auto shard_idx = static_cast<std::size_t>(h >> 52U);
    const auto tag = static_cast<std::uint16_t>(h >> 36U);
    Shard& sh = shards()[shard_idx];
    bool wake = false;
    Game copy = [&]() -> Game {
        const ShardLockGuard lk(sh.lock);
        SessionEntry& entry = get_or_create_locked(sh, raw, tag, h, t);
        (void)entry.game.tick(t);
        cb(ctx, entry.game, t);
        wake = sh.waiters.load(std::memory_order_relaxed) != 0U;
        return entry.game;
    }();
    if (wake) [[unlikely]] {
        auto& wb = wait_buckets()[shard_idx & (k_wait_buckets - 1U)];
        { const std::scoped_lock wlk(wb.mu); }
        wb.cv.notify_all();
    }
    return copy;
}

void wait_for_update(std::string_view sid, std::uint64_t seen_rev, std::int64_t timeout_ms) {
    RawSid raw;
    if (timeout_ms <= 0 || !parse_sid(sid, raw)) {
        return;
    }
    const std::uint64_t h = hash_sid(raw);
    const auto shard_idx = static_cast<std::size_t>(h >> 52U);
    const auto tag = static_cast<std::uint16_t>(h >> 36U);
    Shard& sh = shards()[shard_idx];
    auto& wb = wait_buckets()[shard_idx & (k_wait_buckets - 1U)];

    sh.waiters.fetch_add(1U, std::memory_order_acq_rel);
    {
        std::unique_lock wlk(wb.mu);
        (void)wb.cv.wait_for(wlk, std::chrono::milliseconds(timeout_ms), [&]() -> bool {
            const ShardLockGuard slk(sh.lock);
            for (std::uint16_t i = 0; i < sh.count; ++i) {
                if (sh.tags[i] == tag && sh.keys[i] == raw) {
                    return sh.entries[i].game.revision() != seen_rev;
                }
            }
            return true;
        });
    }
    sh.waiters.fetch_sub(1U, std::memory_order_acq_rel);
}

} // namespace pipedream::store
