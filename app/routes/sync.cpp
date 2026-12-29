#include "styles.hpp"

#include "routes.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <revet/web.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "render_ui.hpp"
#include "store.hpp"

namespace {

auto parse_u64(std::string_view s) noexcept -> std::uint64_t {
    if (s.empty()) {
        return 0;
    }
    std::uint64_t v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    return (ec == std::errc{} && ptr == s.data() + s.size()) ? v : 0;
}

auto parse_i32(std::string_view s, int fallback) noexcept -> int {
    if (s.empty()) {
        return fallback;
    }
    int v = fallback;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    return (ec == std::errc{} && ptr == s.data() + s.size()) ? v : fallback;
}

auto is_modal_phase(pipedream::Phase ph) noexcept -> bool {
    return ph == pipedream::Phase::Paused || ph == pipedream::Phase::RoundWon || ph == pipedream::Phase::GameOver;
}

} // namespace

// Stateless delta tick endpoint: holds zero pinned threads or SseSlots, enabling 32,768 concurrent live games.
static auto render_get(const web::Request& req) -> web::Response {
    const std::string sid = pipedream::store::ensure_session_id(req, nullptr);
    const std::int64_t now = pipedream::store::now_ms();
    const auto snap = pipedream::store::snapshot_and_tick(sid, now);
    if (!snap.exists) {
        web::Response resp;
        resp.status = web::status::no_content;
        resp.headers["X-Next"] = "0";
        resp.headers["Cache-Control"] = "no-store";
        return resp;
    }

    const pipedream::Game& g = snap.game;
    const std::uint64_t seen_rev = parse_u64(req.query.get("r"));
    const int prev_act = parse_i32(req.query.get("a"), -1);
    const int prev_ph_i = parse_i32(req.query.get("p"), -1);

    const bool active = (g.phase() == pipedream::Phase::Countdown || g.phase() == pipedream::Phase::Flowing);
    const std::int64_t next_ms = active ? std::clamp<std::int64_t>(g.ms_until_next_event(now), 45, 350) : 0;

    if (seen_rev != 0 && g.revision() == seen_rev) {
        web::Response resp;
        resp.status = web::status::no_content;
        resp.headers["X-Rev"] = std::to_string(g.revision());
        resp.headers["X-Act"] = std::to_string(g.active_cell());
        resp.headers["X-Ph"] = std::to_string(static_cast<int>(g.phase()));
        resp.headers["X-Next"] = std::to_string(next_ms);
        resp.headers["Cache-Control"] = "no-store";
        return resp;
    }

    std::string patch = pipedream::ui_render::render_hud(g, false).str;
    const bool phase_crossed =
        (prev_ph_i >= 0 && prev_ph_i != static_cast<int>(g.phase()) &&
         (is_modal_phase(g.phase()) || is_modal_phase(static_cast<pipedream::Phase>(prev_ph_i))));

    if (phase_crossed) {
        const auto scores = (g.phase() == pipedream::Phase::GameOver) ? pipedream::store::list_high_scores()
                                                                      : std::vector<pipedream::store::HighScoreRow>{};
        const pipedream::ui_render::ModalView no_modal;
        html::Node stage_box = html::div{
            styles::stage,
            html::attr.id("stage"),
            pipedream::ui_render::render_stage(g, now, no_modal, scores),
        };
        patch += stage_box.str;
    } else {
        const int cur_act = g.active_cell();
        if (cur_act >= 0 && cur_act < pipedream::k_cells) {
            patch += pipedream::ui_render::render_cell_button(g, cur_act, now).str;
        }
        if (prev_act >= 0 && prev_act < pipedream::k_cells && prev_act != cur_act) {
            patch += pipedream::ui_render::render_cell_button(g, prev_act, now).str;
        }
        const int bombed = g.bombed_cell(now);
        if (bombed >= 0 && bombed < pipedream::k_cells && bombed != cur_act && bombed != prev_act) {
            patch += pipedream::ui_render::render_cell_button(g, bombed, now).str;
        }
    }

    web::Response resp;
    resp.status = web::status::ok;
    resp.body = std::move(patch);
    resp.headers["Content-Type"] = "text/html; charset=utf-8";
    resp.headers["X-Rev"] = std::to_string(g.revision());
    resp.headers["X-Act"] = std::to_string(g.active_cell());
    resp.headers["X-Ph"] = std::to_string(static_cast<int>(g.phase()));
    resp.headers["X-Next"] = std::to_string(next_ms);
    resp.headers["Cache-Control"] = "no-store";
    return resp;
}
