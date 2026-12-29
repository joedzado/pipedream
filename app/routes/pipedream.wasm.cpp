#include "routes.hpp"

#include <revet/web.hpp>
#include <string_view>

#include "../../build/wasm/pipedream_wasm_bytes.hpp"

static auto render_get(const web::Request& req) -> web::Response {
    const std::string_view bytes(reinterpret_cast<const char*>(build_wasm_pipedream_wasm),
                                 build_wasm_pipedream_wasm_len);
    return web::serve_static_asset(req, bytes, "application/wasm", "public, max-age=31536000, immutable");
}
