#pragma once
// Compile-time TOML reader for settings.hpp (#embed "../revet.toml").

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace embed_config {

namespace detail {

void key_not_in_config();
void value_is_not_a_string();
void value_is_not_an_integer();
void value_is_not_true_or_false();

consteval auto trim(std::string_view s) -> std::string_view {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

consteval auto unquote(std::string_view s) -> std::string_view {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

consteval auto value_text(std::string_view v) -> std::string_view {
    v = trim(v);
    if (!v.empty() && (v.front() == '"' || v.front() == '[')) {
        const char close = v.front() == '"' ? '"' : ']';
        bool in_string = v.front() == '"';
        for (std::size_t i = 1; i < v.size(); ++i) {
            if (close == ']' && v[i] == '"') {
                in_string = !in_string;
            } else if (v[i] == close && (close == '"' || !in_string)) {
                return v.substr(0, i + 1);
            }
        }
        return v;
    }
    return trim(v.substr(0, v.find('#')));
}

} // namespace detail

class Config {
public:
    consteval explicit Config(const char* nul_terminated) : text_(nul_terminated) {}

    [[nodiscard]] consteval auto str(std::string_view key) const -> std::string_view {
        const std::string_view v = require(key);
        if (v.size() < 2 || v.front() != '"' || v.back() != '"') {
            detail::value_is_not_a_string();
        }
        return v.substr(1, v.size() - 2);
    }

    [[nodiscard]] consteval auto num(std::string_view key) const -> long long {
        std::string_view v = require(key);
        bool negative = false;
        if (!v.empty() && (v.front() == '-' || v.front() == '+')) {
            negative = v.front() == '-';
            v.remove_prefix(1);
        }
        if (v.empty()) {
            detail::value_is_not_an_integer();
        }
        long long n = 0;
        for (const char c : v) {
            if (c == '_') {
                continue;
            }
            if (c < '0' || c > '9') {
                detail::value_is_not_an_integer();
            }
            n = (n * 10) + (c - '0');
        }
        return negative ? -n : n;
    }

    [[nodiscard]] consteval auto flag(std::string_view key) const -> bool {
        const std::string_view v = require(key);
        if (v == "true") {
            return true;
        }
        if (v != "false") {
            detail::value_is_not_true_or_false();
        }
        return false;
    }

private:
    std::string_view text_;

    [[nodiscard]] consteval auto require(std::string_view key) const -> std::string_view {
        const auto v = find(key);
        if (!v) {
            detail::key_not_in_config();
        }
        return *v;
    }

    [[nodiscard]] consteval auto find(std::string_view want) const -> std::optional<std::string_view> {
        std::string_view rest = text_;
        std::string_view table;
        while (!rest.empty()) {
            const std::size_t nl = rest.find('\n');
            const std::string_view line = detail::trim(rest.substr(0, nl));
            rest = nl == std::string_view::npos ? std::string_view{} : rest.substr(nl + 1);
            if (line.empty() || line.front() == '#') {
                continue;
            }
            if (line.front() == '[') {
                std::string_view h = line.substr(line.starts_with("[[") ? 2 : 1);
                h = h.substr(0, h.find(']'));
                table = detail::trim(h);
                continue;
            }
            const std::size_t eq = line.find('=');
            if (eq == std::string_view::npos) {
                continue;
            }
            const std::string_view key = detail::unquote(detail::trim(line.substr(0, eq)));
            const bool match = table.empty()
                                   ? want == key
                                   : want.size() == table.size() + 1 + key.size() && want.starts_with(table) &&
                                         want[table.size()] == '.' && want.ends_with(key);
            if (match) {
                return detail::value_text(line.substr(eq + 1));
            }
        }
        return std::nullopt;
    }
};

} // namespace embed_config
