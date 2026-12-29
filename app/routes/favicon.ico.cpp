#include "routes.hpp"

#include <revet/web.hpp>

#include "render_ui.hpp"

static auto render_get(const web::Request& req) -> web::Response {
    return web::serve_static_asset(req, pipedream::ui_render::favicon_svg(), "image/svg+xml",
                                   "public, max-age=31536000, immutable");
}
