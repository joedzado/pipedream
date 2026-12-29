#include "pipe_engine.hpp"
#include "render_ui.hpp"
#include "store.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <print>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

using namespace pipedream;

auto make_sid(std::uint32_t id) -> std::string {
    char buf[33];
    std::snprintf(buf, sizeof(buf), "deadbeefcafebabe%016llx",
                  static_cast<unsigned long long>(0x9E3779B97F4A7C15ULL * (id + 1ULL)));
    return std::string(buf, 32);
}

auto build_board_corpus() -> std::vector<Game> {
    static constexpr std::array<int, 16> k_stages_pick{{
        0, 1, 2, 4, 5, 8, 9, 10, 14, 15, 20, 25, 30, 35, 40, 43,
    }};
    std::vector<Game> out;
    out.reserve(k_stages_pick.size());
    for (std::size_t b = 0; b < k_stages_pick.size(); ++b) {
        Game g(0xC0FFEE123400ULL + (b * 977ULL));
        g.start_new_game(k_stages_pick[b], 1000);
        int placed = 0;
        for (int idx = 0; idx < k_cells && placed < 22; idx += 3) {
            if (g.click_cell(idx, 1050 + (idx * 5)).changed) {
                ++placed;
            }
        }
        g.set_fast_forward(true, 2000);
        (void)g.tick(2090);
        g.set_fast_forward(false, 2090);
        out.push_back(g);
    }
    return out;
}

void bench_store_25k() {
    constexpr int k_threads = 8;
    constexpr int k_per_thread = 3200; // 8 * 3,200 = 25,600 concurrent games (100x of 256)
    std::vector<std::string> sids(static_cast<std::size_t>(k_threads * k_per_thread));
    for (std::size_t i = 0; i < sids.size(); ++i) {
        sids[i] = make_sid(static_cast<std::uint32_t>(i));
    }

    auto run_wave = [&](std::int64_t base_t) -> std::uint64_t {
        std::atomic<std::uint64_t> checksum{0};
        std::vector<std::thread> pool;
        pool.reserve(k_threads);
        for (int tid = 0; tid < k_threads; ++tid) {
            pool.emplace_back([&, tid]() -> void {
                std::uint64_t acc = 0;
                const int start = tid * k_per_thread;
                const int end = start + k_per_thread;
                for (int i = start; i < end; ++i) {
                    const std::string_view sid = sids[static_cast<std::size_t>(i)];
                    const Game g = store::mutate_game(sid, [i](Game& gm, std::int64_t now) -> void {
                        (void)gm.click_cell(i % k_cells, now);
                    });
                    acc += static_cast<std::uint64_t>(g.revision());
                }
                for (int pass = 1; pass <= 3; ++pass) {
                    const std::int64_t t = base_t + (pass * 20);
                    for (int i = start; i < end; ++i) {
                        const auto snap = store::snapshot_and_tick(sids[static_cast<std::size_t>(i)], t);
                        acc += static_cast<std::uint64_t>(snap.game.score() + snap.game.countdown_seconds());
                    }
                }
                checksum.fetch_add(acc, std::memory_order_relaxed);
            });
        }
        for (auto& th : pool) {
            th.join();
        }
        return checksum.load();
    };

    // Timed waves for >= 250 ms
    std::uint64_t sink = 0;
    int waves = 0;
    const auto t0 = std::chrono::steady_clock::now();
    double elapsed_us = 0.0;
    while (elapsed_us < 250000.0) {
        sink ^= run_wave(100000 + (waves * 100));
        ++waves;
        elapsed_us =
            std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    }
    const double us_per_wave = elapsed_us / static_cast<double>(waves);
    std::print("sink={} waves={} store_25k_us {:.2f}\n", sink, waves, us_per_wave);
}

void bench_render_stage() {
    const auto corpus = build_board_corpus();
    const ui_render::ModalView no_modal;
    const std::vector<store::HighScoreRow> no_scores;

    std::size_t total_bytes = 0;
    std::size_t renders = 0;
    const auto t0 = std::chrono::steady_clock::now();
    double elapsed_ns = 0.0;
    while (elapsed_ns < 250000000.0) {
        for (int rep = 0; rep < 64; ++rep) {
            const Game& g = corpus[static_cast<std::size_t>(renders & 15U)];
            total_bytes += ui_render::render_hud(g, false).str.size();
            total_bytes += ui_render::render_stage(g, 2090, no_modal, no_scores).str.size();
            ++renders;
        }
        elapsed_ns =
            std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
    }
    std::print("bytes={} renders={} render_stage_ns {:.2f}\n", total_bytes, renders,
               elapsed_ns / static_cast<double>(renders));
}

void bench_live_tick() {
    // Simulates the per-tick live DOM patch scan across active flowing games (HUD + 70-cell diff scan,
    // matching app/routes/events.cpp). Let's expose ui_render::render_tick_patch or benchmark
    // render_hud + render_cell_button across 25,600 ticks!
    const auto corpus = build_board_corpus();
    std::size_t total_bytes = 0;
    std::size_t ticks = 0;
    const auto t0 = std::chrono::steady_clock::now();
    double elapsed_ns = 0.0;
    while (elapsed_ns < 250000000.0) {
        for (int rep = 0; rep < 256; ++rep) {
            const Game& g = corpus[static_cast<std::size_t>(ticks & 15U)];
            total_bytes += ui_render::render_hud(g, true).str.size();
            total_bytes += ui_render::render_cell_button(g, g.active_cell(), 2090).str.size();
            total_bytes += ui_render::render_cell_button(g, (g.active_cell() + 1) % k_cells, 2090).str.size();
            ++ticks;
        }
        elapsed_ns =
            std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
    }
    std::print("bytes={} ticks={} live_tick_ns {:.2f}\n", total_bytes, ticks,
               elapsed_ns / static_cast<double>(ticks));
}

} // namespace

auto main(int argc, char** argv) -> int {
    const std::string_view which = argc > 1 ? argv[1] : "all";
    if (which == "store" || which == "all") {
        bench_store_25k();
    }
    if (which == "stage" || which == "all") {
        bench_render_stage();
    }
    if (which == "tick" || which == "all") {
        bench_live_tick();
    }
    return 0;
}
