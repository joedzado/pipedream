#include "routes.hpp"

#include <charconv>
#include <optional>
#include <revet/web.hpp>
#include <string>
#include <string_view>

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

void append_json_escaped(std::string& out, std::string_view s) {
    out.push_back('"');
    for (unsigned char ch : s) {
        if (ch == '"' || ch == '\\') {
            out.push_back('\\');
            out.push_back(static_cast<char>(ch));
        } else if (ch >= 0x20U) {
            out.push_back(static_cast<char>(ch));
        }
    }
    out.push_back('"');
}

auto scores_json_response() -> web::Response {
    const auto rows = pipedream::store::list_high_scores();
    std::string out;
    out.reserve(64 + rows.size() * 64);
    out.push_back('[');
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (i != 0U) {
            out.push_back(',');
        }
        out += R"({"rank":)";
        out += std::to_string(rows[i].rank);
        out += R"(,"name":)";
        append_json_escaped(out, rows[i].name);
        out += R"(,"level":)";
        out += std::to_string(rows[i].level);
        out += R"(,"score":)";
        out += std::to_string(rows[i].score);
        out.push_back('}');
    }
    out.push_back(']');

    web::Response resp;
    resp.status = web::status::ok;
    resp.headers["Content-Type"] = "application/json; charset=utf-8";
    resp.headers["Cache-Control"] = "no-store";
    resp.body = std::move(out);
    return resp;
}

} // namespace

static auto render_get(const web::Request&) -> web::Response {
    return scores_json_response();
}

static auto render_post(const web::Request& req) -> web::Response {
    const int score = parse_int(req.form.get("score")).value_or(0);
    const int level = parse_int(req.form.get("level")).value_or(1);
    if (score > 0 && score <= 10'000'000 && level >= 1 && level <= 36) {
        pipedream::store::record_high_score(req.form.get("name"), score, level);
    }
    return scores_json_response();
}
