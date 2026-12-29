#include "styles.hpp"

#include "routes.hpp"

#include <format>
#include <revet/csrf.hpp>
#include <revet/web.hpp>
#include <string>

#include "pipe_engine.hpp"
#include "render_ui.hpp"
#include "scripts.hpp"
#include "settings.hpp"

namespace {

using pipedream::ui_render::uattr;

auto menu_action(std::string_view label, std::string_view shortcut, std::string_view op, std::string_view val = {},
                 std::string_view id = {}) -> html::Node {
    return html::button{
        styles::menuitem,
        html::attr.type("button"),
        id.empty() ? html::Node{} : html::Node{html::attr.id(id)},
        uattr("data-op", op),
        val.empty() ? html::Node{} : uattr("data-val", val),
        html::span{label},
        shortcut.empty() ? html::Node{} : html::Node{html::span{styles::menukey, shortcut}},
    };
}

} // namespace

[[revet::export]]
auto layout(const web::Request& req) -> web::Response {
    html::Node skill_items;
    for (const auto& tier : pipedream::k_skill_tiers) {
        const bool unlocked = tier.level == 1;
        skill_items += html::button{
            styles::menuitem,
            html::attr.type("button"),
            uattr("data-op", "skill"),
            uattr("data-val", std::to_string(tier.level)),
            html::span{std::format("Level {}", tier.level)},
            html::span{styles::menukey, uattr("data-skill-k", std::to_string(tier.level)), unlocked ? "\u2713" : "pw"},
        };
    }

    constexpr std::string_view app_title = k_settings.str("app.title");
    const std::string csrf = web::csrf::token_from(req);
    auto resp = web::to_response(html::html_doc{
        html::lang("en"),
        html::head{
            html::meta{html::attr.charset("utf-8")},
            html::meta{html::attr.name("viewport"), html::attr.content("width=device-width,initial-scale=1")},
            html::meta{html::attr.name("csrf"), html::attr.content(csrf)},
            html::title{app_title},
            html::link{html::attr.rel("icon"), html::attr.type("image/svg+xml"), html::attr.href("/favicon.ico")},
            html::collect_styles(),
            html::script{html::attr.src(scripts::pipe), html::attr.defer()},
        },
        html::body{
            html::main_el{
                styles::desktop,
                html::div{
                    styles::win,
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
                                menu_action("Pause", "F3", "pause", "", "mi-pause"),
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
                    html::div{
                        styles::hud,
                        html::attr.id("hud"),
                        html::span{styles::statbox, html::attr.id("s-lvl"), "Level: 1"},
                        html::span{styles::statbox, html::attr.id("s-score"), "Score: 0"},
                        html::span{styles::statbox, html::attr.id("s-dist"), "Dist: 16"},
                        html::span{styles::statbox, html::attr.id("s-stat"), "Flooz in 16s"},
                        html::span{styles::statbox, styles::statpass, html::attr.id("s-pass"), uattr("hidden", "")},
                    },
                    html::div{
                        styles::stage,
                        html::attr.id("stage"),
                        html::div{
                            styles::workspace,
                            html::aside{
                                styles::sidebar,
                                html::div{
                                    styles::emblem,
                                    uattr("aria-hidden", "true"),
                                    html::raw(std::string(pipedream::ui_render::favicon_svg())),
                                },
                                html::div{
                                    styles::queue,
                                    html::elem<"canvas">{styles::qcv, html::attr.id("qcv"), uattr("width", "54"),
                                                         uattr("height", "270")},
                                },
                                html::div{
                                    styles::sidebtns,
                                    html::button{styles::winbtn, styles::iconbtn, html::attr.type("button"),
                                                 html::attr.id("btn-fast"), uattr("data-op", "fast"),
                                                 uattr("title", "Fast Flooz (F)"), "\u00bb"},
                                    html::button{styles::winbtn, styles::iconbtn, html::attr.type("button"),
                                                 uattr("data-op", "panel"), uattr("data-val", "help"),
                                                 uattr("title", "How to Play (F1)"), "?"},
                                },
                            },
                            html::div{
                                styles::boardframe,
                                html::elem<"canvas">{styles::bcv, html::attr.id("bcv"), uattr("width", "640"),
                                                     uattr("height", "448")},
                            },
                        },
                        html::div{html::attr.id("modal")},
                    },
                },
            },
        },
    });
    resp.headers["Cache-Control"] = "no-store";
    return resp;
}
