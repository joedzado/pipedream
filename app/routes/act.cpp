#include "routes.hpp"

#include <charconv>
#include <optional>
#include <revet/web.hpp>
#include <string>
#include <string_view>

#include "render_ui.hpp"
#include "store.hpp"

namespace {

auto parse_int(std::string_view s) noexcept -> std::optional<int> {
    if (s.empty()) {
        return std::nullopt;
    }
    int v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) {
        return std::nullopt;
    }
    return v;
}

} // namespace

static auto render_post(const web::Request& req) -> web::Response {
    std::string minted_sid;
    const std::string sid = pipedream::store::ensure_session_id(req, &minted_sid);
    const std::string op = req.form.get("op");
    const std::string val = req.form.get("val");

    pipedream::ui_render::ModalView modal;
    int submitted_score = 0;
    int submitted_level = 1;
    std::string submitted_name;

    const pipedream::Game game = pipedream::store::mutate_game(sid, [&](pipedream::Game& g, std::int64_t now) -> void {
        if (op == "cell") {
            if (const auto c = parse_int(req.form.get("c")); c.has_value()) {
                (void)g.click_cell(*c, now);
            }
        } else if (op == "new") {
            const int stage_idx = parse_int(val).value_or(0);
            g.start_new_game(stage_idx, now);
        } else if (op == "next") {
            g.advance_next_stage(now);
        } else if (op == "pause") {
            g.toggle_pause(now);
        } else if (op == "fast") {
            g.set_fast_forward(!g.fast_forward(), now);
        } else if (op == "skill") {
            const int lvl = parse_int(val).value_or(1);
            if (const auto tier = pipedream::find_skill_by_level(lvl); tier.has_value()) {
                if (tier->level <= g.highest_level()) {
                    g.start_new_game(tier->stage_index, now);
                } else {
                    if (g.phase() == pipedream::Phase::Countdown || g.phase() == pipedream::Phase::Flowing) {
                        g.toggle_pause(now);
                    }
                    modal.kind = "password";
                    modal.target_level = tier->level;
                }
            }
        } else if (op == "password") {
            const std::string pw = req.form.get("pw");
            if (const auto tier = pipedream::find_skill_by_password(pw); tier.has_value()) {
                g.unlock_level(tier->level);
                g.start_new_game(tier->stage_index, now);
            } else {
                modal.kind = "password";
                modal.error = "Bogus password.";
            }
        } else if (op == "score") {
            if (g.phase() == pipedream::Phase::GameOver && !g.score_submitted() && g.score() > 0) {
                submitted_score = g.score();
                submitted_level = g.display_level();
                submitted_name = req.form.get("name");
                g.mark_score_submitted();
            }
        } else if (op == "panel") {
            if (val == "scores" || val == "help" || val == "commands" || val == "about") {
                if (g.phase() == pipedream::Phase::Countdown || g.phase() == pipedream::Phase::Flowing) {
                    g.toggle_pause(now);
                }
                modal.kind = val;
            } else if (val == "close" && g.phase() == pipedream::Phase::Paused) {
                g.toggle_pause(now);
            }
        }
    });

    if (submitted_score > 0) {
        pipedream::store::record_high_score(submitted_name, submitted_score, submitted_level);
    }

    const auto scores = (modal.kind == "scores" || game.phase() == pipedream::Phase::GameOver)
                            ? pipedream::store::list_high_scores()
                            : std::vector<pipedream::store::HighScoreRow>{};

    const std::int64_t t = pipedream::store::now_ms();
    html::Node resp_node = pipedream::ui_render::render_stage(game, t, modal, scores);
    resp_node += pipedream::ui_render::render_hud(game, true);

    auto resp = web::to_response(std::move(resp_node));
    if (!minted_sid.empty()) {
        pipedream::store::attach_session_cookie(resp, minted_sid);
    }
    return resp;
}
