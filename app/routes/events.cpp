#include "styles.hpp"

#include "routes.hpp"

#include <array>
#include <revet/web.hpp>
#include <string>
#include <vector>

#include "render_ui.hpp"
#include "store.hpp"

// Live flooz & countdown SSE stream. Sleeps on a condition variable until either the next
// simulation event is due or a user action mutates the session, and transmits ONLY the DOM
// elements whose bytes changed.
static auto render_sse(const web::Request& req, web::SSEWriter& w) -> void {
    const std::string sid = pipedream::store::ensure_session_id(req, nullptr);
    std::string sent_hud;
    std::array<std::string, pipedream::k_cells> sent_cells{};
    pipedream::Phase last_phase = pipedream::Phase::Countdown;
    bool initialized = false;
    int idle_heartbeats = 0;

    while (w.alive()) {
        const std::int64_t now = pipedream::store::now_ms();
        const auto snap = pipedream::store::snapshot_and_tick(sid, now);
        if (!snap.exists) {
            break;
        }
        const pipedream::Game& g = snap.game;

        if (!initialized) {
            sent_hud = pipedream::ui_render::render_hud(g).str;
            for (int i = 0; i < pipedream::k_cells; ++i) {
                sent_cells[static_cast<std::size_t>(i)] = pipedream::ui_render::render_cell_button(g, i, now).str;
            }
            last_phase = g.phase();
            initialized = true;
        } else {
            std::string patch;
            const std::string cur_hud = pipedream::ui_render::render_hud(g).str;
            if (cur_hud != sent_hud) {
                patch += cur_hud;
                sent_hud = cur_hud;
            }

            const bool entered_modal_phase =
                (g.phase() != last_phase) &&
                (g.phase() == pipedream::Phase::RoundWon || g.phase() == pipedream::Phase::GameOver ||
                 g.phase() == pipedream::Phase::Paused || last_phase == pipedream::Phase::Paused ||
                 last_phase == pipedream::Phase::RoundWon || last_phase == pipedream::Phase::GameOver);

            if (entered_modal_phase) {
                const auto scores = (g.phase() == pipedream::Phase::GameOver)
                                        ? pipedream::store::list_high_scores()
                                        : std::vector<pipedream::store::HighScoreRow>{};
                const pipedream::ui_render::ModalView no_modal;
                html::Node stage_box = html::div{
                    styles::stage,
                    html::attr.id("stage"),
                    pipedream::ui_render::render_stage(g, now, no_modal, scores),
                };
                patch += stage_box.str;
                for (int i = 0; i < pipedream::k_cells; ++i) {
                    sent_cells[static_cast<std::size_t>(i)] = pipedream::ui_render::render_cell_button(g, i, now).str;
                }
            } else {
                for (int i = 0; i < pipedream::k_cells; ++i) {
                    std::string cell_html = pipedream::ui_render::render_cell_button(g, i, now).str;
                    if (cell_html != sent_cells[static_cast<std::size_t>(i)]) {
                        patch += cell_html;
                        sent_cells[static_cast<std::size_t>(i)] = std::move(cell_html);
                    }
                }
            }
            last_phase = g.phase();

            if (!patch.empty()) {
                w.send(patch, "patch");
                idle_heartbeats = 0;
            } else if (++idle_heartbeats >= 2) {
                w.comment("ka");
                idle_heartbeats = 0;
            }
        }

        const std::int64_t wait_ms = g.ms_until_next_event(pipedream::store::now_ms());
        pipedream::store::wait_for_update(sid, g.revision(), wait_ms);
    }
}
