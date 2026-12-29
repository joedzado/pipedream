#include "routes.hpp"

#include <revet/web.hpp>

static auto render_get(const web::Request& req) -> web::Response {
    return layout(req);
}
