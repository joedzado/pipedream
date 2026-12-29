#include "styles.hpp"

#include "routes.hpp"

#include <format>
#include <revet/csrf.hpp>
#include <revet/htmx.hpp>
#include <revet/web.hpp>
#include <string>

#include "pipe_engine.hpp"
#include "render_ui.hpp"
#include "scripts.hpp"
#include "settings.hpp"

namespace {

using pipedream::ui_render::uattr;

auto menu_action(std::string_view label, std::string_view shortcut, std::string_view op, std::string_view val = {})
    -> html::Node {
    return html::button{
        styles::menuitem,     html::attr.type("button"),
        uattr("data-op", op), val.empty() ? html::Node{} : uattr("data-val", val),
        html::span{label},    shortcut.empty() ? html::Node{} : html::Node{html::span{styles::menukey, shortcut}},
    };
}

} // namespace

[[revet::export]]
auto layout(const web::Request& req, html::Node hud, html::Node hud_oob, html::Node stage_inner, int highest_level,
            bool is_paused) -> web::Response {
    if (htmx::is_request(req) && !htmx::is_boosted(req) && !req.headers.has("hx-history-restore-request")) {
        html::Node out = std::move(stage_inner);
        out += std::move(hud_oob);
        auto resp = web::to_response(std::move(out));
        resp.headers["Vary"] = "HX-Request, HX-Target";
        return resp;
    }

    html::Node skill_items;
    for (const auto& tier : pipedream::k_skill_tiers) {
        const bool unlocked = tier.level <= highest_level;
        skill_items += menu_action(std::format("Level {}", tier.level), unlocked ? "\u2713" : "pw", "skill",
                                   std::to_string(tier.level));
    }

    constexpr std::string_view app_title = k_settings.str("app.title");
    const std::string csrf = web::csrf::token_from(req);
    auto resp = web::to_response(html::html_doc{
        html::lang("en"),
        html::head{
            html::meta{html::attr.charset("utf-8")},
            html::meta{html::attr.name("viewport"), html::attr.content("width=device-width,initial-scale=1")},
            html::title{app_title},
            html::link{html::attr.rel("icon"), html::attr.type("image/svg+xml"), html::attr.href("/favicon.ico")},
            html::collect_styles(),
            htmx::script_tag(),
            html::script{html::attr.src(scripts::pipe), html::attr.defer()},
        },
        html::body{
            uattr("hx-boost", "true"),
            uattr("hx-headers", std::format(R"({{"x-csrf-token":"{}"}})", csrf)),
            html::main_el{
                styles::desktop,
                html::div{
                    styles::win,
                    uattr("data-live", urls::events),
                    html::header{
                        styles::titlebar,
                        html::span{styles::sysbox, uattr("aria-hidden", "true"), "\u2014"},
                        html::span{styles::titletext, app_title},
                        html::span{styles::sysbox, uattr("aria-hidden", "true"), "\u25bc"},
                    },
                    html::nav{
                        styles::menubar,
                        uattr("aria-label", "Game menu"),
                        html::details{
                            styles::menu,
                            html::summary{styles::menubtn, "Game"},
                            html::div{
                                styles::menulist,
                                menu_action("New Game", "F2", "new", "0"),
                                menu_action(is_paused ? "Resume" : "Pause", "F3", "pause"),
                                html::div{styles::menusep},
                                menu_action("High Scores...", "", "panel", "scores"),
                            },
                        },
                        html::details{
                            styles::menu,
                            html::summary{styles::menubtn, "Skill"},
                            html::div{styles::menulist, std::move(skill_items)},
                        },
                        html::details{
                            styles::menu,
                            html::summary{styles::menubtn, "Help"},
                            html::div{
                                styles::menulist,
                                menu_action("How to Play", "F1", "panel", "help"),
                                menu_action("Commands", "", "panel", "commands"),
                                html::div{styles::menusep},
                                menu_action("About Pipe Dream...", "", "panel", "about"),
                            },
                        },
                    },
                    std::move(hud),
                    html::div{
                        styles::stage,
                        html::attr.id("stage"),
                        std::move(stage_inner),
                    },
                },
            },
        },
    });
    resp.headers["Vary"] = "HX-Request, HX-Target";
    return resp;
}
