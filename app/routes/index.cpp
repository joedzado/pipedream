#include "routes.hpp"

#include <revet/web.hpp>
#include <string>

#include "render_ui.hpp"
#include "store.hpp"

static auto render_get(const web::Request& req) -> web::Response {
    std::string minted_sid;
    const std::string sid = pipedream::store::ensure_session_id(req, &minted_sid);
    const std::int64_t t = pipedream::store::now_ms();
    const auto snap = pipedream::store::snapshot_and_tick(sid, t);

    pipedream::ui_render::ModalView modal;
    const std::string panel = req.query.get("panel");
    if (panel == "scores" || panel == "help" || panel == "commands" || panel == "about") {
        modal.kind = panel;
    }

    const auto scores = (modal.kind == "scores" || snap.game.phase() == pipedream::Phase::GameOver)
                            ? pipedream::store::list_high_scores()
                            : std::vector<pipedream::store::HighScoreRow>{};

    auto resp = layout(req, pipedream::ui_render::render_hud(snap.game, false),
                       pipedream::ui_render::render_hud(snap.game, true),
                       pipedream::ui_render::render_stage(snap.game, t, modal, scores), snap.game.highest_level(),
                       snap.game.phase() == pipedream::Phase::Paused);
    if (!minted_sid.empty()) {
        pipedream::store::attach_session_cookie(resp, minted_sid);
    }
    return resp;
}
