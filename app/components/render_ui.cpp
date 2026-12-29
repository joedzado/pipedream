#include "styles.hpp"

#include "render_ui.hpp"
#include "routes.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <revet/htmx.hpp>
#include <revet/svg.hpp>
#include <utility>

namespace pipedream::ui_render {

namespace {

constexpr std::string_view k_favicon =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32">)"
    R"(<rect width="32" height="32" rx="4" fill="#c0c0c0" stroke="#222" stroke-width="2"/>)"
    R"(<path d="M8 16h10V6" fill="none" stroke="#111" stroke-width="7"/>)"
    R"(<path d="M8 16h10V6" fill="none" stroke="#00e600" stroke-width="3.5"/>)"
    R"(<circle cx="22" cy="22" r="5" fill="#00e600"/>)"
    R"(</svg>)";

auto int_str(int v) -> std::string {
    std::array<char, 16> buf{};
    const auto [ptr, _] = std::to_chars(buf.data(), buf.data() + buf.size(), v);
    return std::string(buf.data(), static_cast<std::size_t>(ptr - buf.data()));
}

struct Pt {
    double x = 32.0;
    double y = 32.0;
};

constexpr auto dir_edge(std::uint8_t dir) noexcept -> Pt {
    switch (dir) {
        case k_north:
            return {.x = 32.0, .y = 0.0};
        case k_east:
            return {.x = 64.0, .y = 32.0};
        case k_south:
            return {.x = 32.0, .y = 64.0};
        case k_west:
            return {.x = 0.0, .y = 32.0};
        default:
            return {.x = 32.0, .y = 32.0};
    }
}

constexpr auto lerp_pt(Pt a, Pt b, double t) noexcept -> Pt {
    return {.x = a.x + ((b.x - a.x) * t), .y = a.y + ((b.y - a.y) * t)};
}

auto flange_for_dir(std::uint8_t dir) -> html::Node {
    switch (dir) {
        case k_north:
            return svg::rect{svg::attr.x("22"), svg::attr.y("0"), svg::attr.width("20"), svg::attr.height("4"),
                             svg::attr.fill("#111111")};
        case k_south:
            return svg::rect{svg::attr.x("22"), svg::attr.y("60"), svg::attr.width("20"), svg::attr.height("4"),
                             svg::attr.fill("#111111")};
        case k_west:
            return svg::rect{svg::attr.x("0"), svg::attr.y("22"), svg::attr.width("4"), svg::attr.height("20"),
                             svg::attr.fill("#111111")};
        case k_east:
            return svg::rect{svg::attr.x("60"), svg::attr.y("22"), svg::attr.width("4"), svg::attr.height("20"),
                             svg::attr.fill("#111111")};
        default:
            return {};
    }
}

auto flooz_path(const svg::path_data& d) -> html::Node {
    if (d.empty()) {
        return {};
    }
    return html::fragment(
        svg::path{svg::attr.d(d), svg::attr.fill("none"), svg::attr.stroke("#00dd00"), svg::attr.stroke_width("9"),
                  svg::attr.stroke_linecap("butt"), svg::attr.stroke_linejoin("round")},
        svg::path{svg::attr.d(d), svg::attr.fill("none"), svg::attr.stroke("#8cff8c"), svg::attr.stroke_width("3"),
                  svg::attr.stroke_linecap("butt"), svg::attr.stroke_linejoin("round")});
}

auto partial_flooz(std::uint8_t entry_dir, std::uint8_t exit_dir, double frac) -> html::Node {
    if (frac <= 0.0) {
        return {};
    }
    frac = std::clamp(frac, 0.0, 1.0);
    constexpr Pt center{.x = 32.0, .y = 32.0};
    svg::path_data d;
    if (entry_dir == 0 && exit_dir != 0) {
        // Start nozzle: center -> exit edge
        const Pt dst = lerp_pt(center, dir_edge(exit_dir), frac);
        d.move(center.x, center.y).line(dst.x, dst.y);
    } else if (entry_dir != 0 && exit_dir == 0) {
        // End nozzle: entry edge -> center
        const Pt src = dir_edge(entry_dir);
        const Pt dst = lerp_pt(src, center, frac);
        d.move(src.x, src.y).line(dst.x, dst.y);
    } else if (entry_dir != 0 && exit_dir != 0) {
        const Pt src = dir_edge(entry_dir);
        const Pt out = dir_edge(exit_dir);
        if (frac <= 0.5) {
            const Pt mid = lerp_pt(src, center, frac * 2.0);
            d.move(src.x, src.y).line(mid.x, mid.y);
        } else {
            const Pt endp = lerp_pt(center, out, (frac - 0.5) * 2.0);
            d.move(src.x, src.y).line(center.x, center.y).line(endp.x, endp.y);
        }
    }
    return flooz_path(d);
}

auto one_way_arrow(TileKind kind) -> html::Node {
    std::string_view pts;
    switch (kind) {
        case TileKind::OneWayN:
            pts = "32,21 26,31 30,31 30,42 34,42 34,31 38,31";
            break;
        case TileKind::OneWayS:
            pts = "32,43 26,33 30,33 30,22 34,22 34,33 38,33";
            break;
        case TileKind::OneWayE:
            pts = "43,32 33,26 33,30 22,30 22,34 33,34 33,38";
            break;
        case TileKind::OneWayW:
            pts = "21,32 31,26 31,30 42,30 42,34 31,34 31,38";
            break;
        default:
            return {};
    }
    return svg::polygon{svg::attr.points(pts), svg::attr.fill("#fff275"), svg::attr.stroke("#111111"),
                        svg::attr.stroke_width("1")};
}

auto render_tile_svg_uncached(const Cell& cell) -> html::Node {
    if (cell.kind == TileKind::Empty) {
        return {};
    }

    if (cell.kind == TileKind::Obstacle) {
        return svg::svg{
            styles::tilesvg,
            svg::attr.viewbox(64, 64),
            svg::rect{svg::attr.x("5"), svg::attr.y("5"), svg::attr.width("54"), svg::attr.height("54"),
                      svg::attr.fill("#7a7a7a"), svg::attr.stroke("#2c2c2c"), svg::attr.stroke_width("2")},
            svg::line{svg::attr.x1("8"), svg::attr.y1("8"), svg::attr.x2("56"), svg::attr.y2("56"),
                      svg::attr.stroke("#4a4a4a"), svg::attr.stroke_width("2")},
            svg::line{svg::attr.x1("56"), svg::attr.y1("8"), svg::attr.x2("8"), svg::attr.y2("56"),
                      svg::attr.stroke("#4a4a4a"), svg::attr.stroke_width("2")},
            svg::circle{svg::attr.cx("13"), svg::attr.cy("13"), svg::attr.r("2.5"), svg::attr.fill("#222222")},
            svg::circle{svg::attr.cx("51"), svg::attr.cy("13"), svg::attr.r("2.5"), svg::attr.fill("#222222")},
            svg::circle{svg::attr.cx("13"), svg::attr.cy("51"), svg::attr.r("2.5"), svg::attr.fill("#222222")},
            svg::circle{svg::attr.cx("51"), svg::attr.cy("51"), svg::attr.r("2.5"), svg::attr.fill("#222222")},
        };
    }

    const std::uint8_t ports = tile_ports(cell.kind);
    html::Node body;

    // 1. Dry pipe base geometry
    if (cell.kind == TileKind::Cross) {
        svg::path_data h;
        h.move(0, 32).line(64, 32);
        svg::path_data v;
        v.move(32, 0).line(32, 64);
        body += svg::path{svg::attr.d(v), svg::attr.fill("none"), svg::attr.stroke("#111111"),
                          svg::attr.stroke_width("14")};
        body +=
            svg::path{svg::attr.d(v), svg::attr.fill("none"), svg::attr.stroke("#303030"), svg::attr.stroke_width("5")};
        body += svg::path{svg::attr.d(h), svg::attr.fill("none"), svg::attr.stroke("#111111"),
                          svg::attr.stroke_width("14")};
        body +=
            svg::path{svg::attr.d(h), svg::attr.fill("none"), svg::attr.stroke("#303030"), svg::attr.stroke_width("5")};
    } else if (is_start_kind(cell.kind) || is_end_kind(cell.kind)) {
        const Pt e = dir_edge(ports);
        svg::path_data d;
        d.move(32, 32).line(e.x, e.y);
        body += svg::path{svg::attr.d(d), svg::attr.fill("none"), svg::attr.stroke("#111111"),
                          svg::attr.stroke_width("14"), svg::attr.stroke_linecap("round")};
        body += svg::path{svg::attr.d(d), svg::attr.fill("none"), svg::attr.stroke("#303030"),
                          svg::attr.stroke_width("5"), svg::attr.stroke_linecap("round")};
    } else {
        // Two-port pipe (straight, elbow, one-way, reservoir)
        std::array<std::uint8_t, 2> dirs{};
        std::size_t di = 0;
        for (const std::uint8_t bit : {k_north, k_east, k_south, k_west}) {
            if ((ports & bit) != 0 && di < 2) {
                dirs[di++] = bit;
            }
        }
        const Pt a = dir_edge(dirs[0]);
        const Pt b = dir_edge(dirs[1]);
        svg::path_data d;
        d.move(a.x, a.y).line(32, 32).line(b.x, b.y);
        body += svg::path{svg::attr.d(d), svg::attr.fill("none"), svg::attr.stroke("#111111"),
                          svg::attr.stroke_width("14"), svg::attr.stroke_linejoin("round")};
        body += svg::path{svg::attr.d(d), svg::attr.fill("none"), svg::attr.stroke("#303030"),
                          svg::attr.stroke_width("5"), svg::attr.stroke_linejoin("round")};
        if (is_reservoir_kind(cell.kind)) {
            body += svg::rect{svg::attr.x("15"),           svg::attr.y("15"),          svg::attr.width("34"),
                              svg::attr.height("34"),      svg::attr.rx("5"),          svg::attr.fill("#222222"),
                              svg::attr.stroke("#0c0c0c"), svg::attr.stroke_width("3")};
        }
    }

    // 2. Live green flooz layer
    if (cell.kind == TileKind::Cross) {
        if (cell.v_steps > 0) {
            const double vf = static_cast<double>(cell.v_steps) / static_cast<double>(k_pipe_steps);
            body += partial_flooz(cell.v_entry, opposite_dir(cell.v_entry), vf);
        }
        // Bridge band so horizontal & vertical crossover looks crisp
        body += svg::rect{svg::attr.x("22"), svg::attr.y("24"), svg::attr.width("20"), svg::attr.height("16"),
                          svg::attr.fill("#111111")};
        if (cell.h_steps > 0) {
            const double hf = static_cast<double>(cell.h_steps) / static_cast<double>(k_pipe_steps);
            body += partial_flooz(cell.h_entry, opposite_dir(cell.h_entry), hf);
        } else {
            svg::path_data bridge;
            bridge.move(22, 32).line(42, 32);
            body += svg::path{svg::attr.d(bridge), svg::attr.fill("none"), svg::attr.stroke("#303030"),
                              svg::attr.stroke_width("5")};
        }
    } else if (cell.steps > 0 && cell.max_steps > 0) {
        const double frac = static_cast<double>(cell.steps) / static_cast<double>(cell.max_steps);
        body += partial_flooz(cell.entry_dir, cell.exit_dir, frac);
        if (is_reservoir_kind(cell.kind)) {
            const double h = 28.0 * std::clamp(frac, 0.0, 1.0);
            const double y = 46.0 - h;
            body += svg::rect{svg::attr.x("18"),     svg::attr.y(std::format("{:.1f}", y)),
                              svg::attr.width("28"), svg::attr.height(std::format("{:.1f}", h)),
                              svg::attr.rx("3"),     svg::attr.fill("#00e600")};
        }
    }

    // 3. Flanges, arrows, S/E labels, and Bonus 'B' marker
    for (const std::uint8_t bit : {k_north, k_east, k_south, k_west}) {
        if ((ports & bit) != 0) {
            body += flange_for_dir(bit);
        }
    }

    if (is_one_way_kind(cell.kind)) {
        body += one_way_arrow(cell.kind);
    }

    if (is_start_kind(cell.kind) || is_end_kind(cell.kind)) {
        const char* label = is_start_kind(cell.kind) ? "S" : "E";
        double lx = 16.0;
        double ly = 37.0;
        if (ports == k_west) {
            lx = 48.0;
            ly = 37.0;
        } else if (ports == k_north) {
            lx = 32.0;
            ly = 53.0;
        } else if (ports == k_south) {
            lx = 32.0;
            ly = 21.0;
        }
        body += svg::text{svg::attr.x(std::format("{:.0f}", lx)),
                          svg::attr.y(std::format("{:.0f}", ly)),
                          svg::attr.text_anchor("middle"),
                          svg::attr.fill("#111111"),
                          uattr("font-size", "15"),
                          uattr("font-weight", "700"),
                          label};
    }

    if (cell.bonus_mark) {
        body += svg::rect{svg::attr.x("44"),           svg::attr.y("4"),           svg::attr.width("16"),
                          svg::attr.height("16"),      svg::attr.rx("2"),          svg::attr.fill("#ffd24d"),
                          svg::attr.stroke("#5c3d00"), svg::attr.stroke_width("1")};
        body += svg::text{svg::attr.x("52"),
                          svg::attr.y("16"),
                          svg::attr.text_anchor("middle"),
                          svg::attr.fill("#111111"),
                          uattr("font-size", "11"),
                          uattr("font-weight", "800"),
                          "B"};
    }

    return svg::svg{styles::tilesvg, svg::attr.viewbox(64, 64), std::move(body)};
}

auto render_emblem_svg_uncached() -> html::Node {
    return svg::svg{
        styles::tilesvg,
        svg::attr.viewbox(48, 48),
        svg::path{svg::attr.d("M6 34 C12 20, 26 24, 34 38 L8 42 Z"), svg::attr.fill("#00e600")},
        svg::rect{svg::attr.x("18"), svg::attr.y("7"), svg::attr.width("22"), svg::attr.height("11"),
                  svg::attr.fill("#9a9a9a"), svg::attr.stroke("#111111"), svg::attr.stroke_width("2")},
        svg::rect{svg::attr.x("16"), svg::attr.y("5"), svg::attr.width("5"), svg::attr.height("15"),
                  svg::attr.fill("#cfcfcf"), svg::attr.stroke("#111111"), svg::attr.stroke_width("1.5")},
        svg::path{svg::attr.d("M18 14 Q10 18 11 31"), svg::attr.fill("none"), svg::attr.stroke("#00e600"),
                  svg::attr.stroke_width("5"), svg::attr.stroke_linecap("round")},
        svg::path{svg::attr.d("M22 39 L37 21"), svg::attr.stroke("#ececec"), svg::attr.stroke_width("5"),
                  svg::attr.stroke_linecap("round")},
        svg::path{svg::attr.d("M22 39 L37 21"), svg::attr.stroke("#222222"), svg::attr.stroke_width("1.5"),
                  svg::attr.stroke_linecap("round")},
        svg::circle{svg::attr.cx("38"), svg::attr.cy("20"), svg::attr.r("5"), svg::attr.fill("#dcdcdc"),
                    svg::attr.stroke("#222222"), svg::attr.stroke_width("1.5")},
    };
}

constexpr auto dir_slot(std::uint8_t d) noexcept -> int {
    switch (d) {
    case 0:
        return 0;
    case k_north:
        return 1;
    case k_east:
        return 2;
    case k_south:
        return 3;
    case k_west:
        return 4;
    default:
        return -1;
    }
}

struct SvgLut {
    std::string emblem;
    // [kind 0..22][bonus 0..1][dir_slot 0..4][steps 0..48] for non-Cross tiles with canonical max_steps
    std::vector<std::string> table;
    // Single-axis or dry Cross: [bonus 0..1][axis_state 0..64]
    // 0 = dry, 1..32 = h_steps(1..16) * (h_entry==E ? 0 : 16), 33..64 = v_steps(1..16) * (v_entry==N ? 0 : 16)
    std::array<std::array<std::string, 65>, 2> cross_single{};

    static constexpr auto idx(std::size_t k, std::size_t bon, std::size_t ds, std::size_t st) noexcept -> std::size_t {
        return (((((k * 2U) + bon) * 5U) + ds) * 49U) + st;
    }

    SvgLut() : emblem(render_emblem_svg_uncached().str), table(23U * 2U * 5U * 49U) {
        static constexpr std::array<std::uint8_t, 5> k_dirs{{0, k_north, k_east, k_south, k_west}};
        for (std::size_t k = 1; k <= static_cast<std::size_t>(TileKind::Obstacle); ++k) {
            const auto kind = static_cast<TileKind>(k);
            if (kind == TileKind::Cross) {
                continue;
            }
            std::uint8_t canon_max = k_pipe_steps;
            if (is_reservoir_kind(kind)) {
                canon_max = k_reservoir_steps;
            } else if (is_start_kind(kind) || is_end_kind(kind)) {
                canon_max = k_nozzle_steps;
            } else if (kind == TileKind::Obstacle) {
                canon_max = 0;
            }
            const std::uint8_t ports = tile_ports(kind);
            for (std::size_t bon = 0; bon < 2; ++bon) {
                // Dry entry (steps = 0)
                {
                    Cell c{.kind = kind, .bonus_mark = (bon != 0), .steps = 0, .max_steps = canon_max};
                    std::string s = render_tile_svg_uncached(c).str;
                    for (std::size_t ds = 0; ds < 5; ++ds) {
                        table[idx(k, bon, ds, 0)] = s;
                    }
                }
                if (kind == TileKind::Obstacle) {
                    continue;
                }
                for (std::uint8_t st = 1; st <= canon_max; ++st) {
                    if (is_start_kind(kind)) {
                        Cell c{.kind = kind,
                               .bonus_mark = (bon != 0),
                               .steps = st,
                               .max_steps = canon_max,
                               .entry_dir = 0,
                               .exit_dir = ports};
                        table[idx(k, bon, 0, st)] = render_tile_svg_uncached(c).str;
                    } else if (is_end_kind(kind)) {
                        const auto ds = static_cast<std::size_t>(dir_slot(ports));
                        Cell c{.kind = kind,
                               .bonus_mark = (bon != 0),
                               .steps = st,
                               .max_steps = canon_max,
                               .entry_dir = ports,
                               .exit_dir = 0};
                        table[idx(k, bon, ds, st)] = render_tile_svg_uncached(c).str;
                    } else {
                        for (std::size_t ds = 1; ds < 5; ++ds) {
                            const std::uint8_t ed = k_dirs[ds];
                            if ((ports & ed) == 0) {
                                continue;
                            }
                            Cell c{.kind = kind,
                                   .bonus_mark = (bon != 0),
                                   .steps = st,
                                   .max_steps = canon_max,
                                   .entry_dir = ed,
                                   .exit_dir = static_cast<std::uint8_t>(ports & ~ed)};
                            table[idx(k, bon, ds, st)] = render_tile_svg_uncached(c).str;
                        }
                    }
                }
            }
        }

        for (std::size_t bon = 0; bon < 2; ++bon) {
            cross_single[bon][0] =
                render_tile_svg_uncached(Cell{.kind = TileKind::Cross, .bonus_mark = (bon != 0)}).str;
            for (std::uint8_t st = 1; st <= k_pipe_steps; ++st) {
                cross_single[bon][st] = render_tile_svg_uncached(Cell{
                                                                     .kind = TileKind::Cross,
                                                                     .bonus_mark = (bon != 0),
                                                                     .h_steps = st,
                                                                     .h_entry = k_east,
                                                                 })
                                            .str;
                cross_single[bon][16U + st] = render_tile_svg_uncached(Cell{
                                                                           .kind = TileKind::Cross,
                                                                           .bonus_mark = (bon != 0),
                                                                           .h_steps = st,
                                                                           .h_entry = k_west,
                                                                       })
                                                  .str;
                cross_single[bon][32U + st] = render_tile_svg_uncached(Cell{
                                                                           .kind = TileKind::Cross,
                                                                           .bonus_mark = (bon != 0),
                                                                           .v_steps = st,
                                                                           .v_entry = k_north,
                                                                       })
                                                  .str;
                cross_single[bon][48U + st] = render_tile_svg_uncached(Cell{
                                                                           .kind = TileKind::Cross,
                                                                           .bonus_mark = (bon != 0),
                                                                           .v_steps = st,
                                                                           .v_entry = k_south,
                                                                       })
                                                  .str;
            }
        }
    }
};

auto svg_lut() -> const SvgLut& {
    static const SvgLut lut;
    return lut;
}

auto render_tile_svg_view(const Cell& cell, std::string& fallback) -> std::string_view {
    if (cell.kind == TileKind::Empty) {
        return {};
    }
    const auto& lut = svg_lut();
    const std::size_t bon = cell.bonus_mark ? 1U : 0U;
    if (cell.kind == TileKind::Cross) {
        if (cell.h_steps == 0 && cell.v_steps == 0) {
            return lut.cross_single[bon][0];
        }
        if (cell.v_steps == 0 && cell.h_steps <= k_pipe_steps && (cell.h_entry == k_east || cell.h_entry == k_west)) {
            const std::size_t off = (cell.h_entry == k_east ? 0U : 16U) + cell.h_steps;
            return lut.cross_single[bon][off];
        }
        if (cell.h_steps == 0 && cell.v_steps <= k_pipe_steps && (cell.v_entry == k_north || cell.v_entry == k_south)) {
            const std::size_t off = (cell.v_entry == k_north ? 32U : 48U) + cell.v_steps;
            return lut.cross_single[bon][off];
        }
        fallback = render_tile_svg_uncached(cell).str;
        return fallback;
    }

    const int ds = (cell.steps == 0) ? 0 : dir_slot(cell.entry_dir);
    if (ds >= 0 && cell.steps <= 48) {
        const std::string& hit =
            lut.table[SvgLut::idx(static_cast<std::size_t>(cell.kind), bon, static_cast<std::size_t>(ds), cell.steps)];
        if (!hit.empty()) {
            return hit;
        }
    }
    fallback = render_tile_svg_uncached(cell).str;
    return fallback;
}

void append_int(std::string& out, int v) {
    std::array<char, 16> buf{};
    const auto [ptr, _] = std::to_chars(buf.data(), buf.data() + buf.size(), v);
    out.append(buf.data(), static_cast<std::size_t>(ptr - buf.data()));
}

auto render_scores_table(const std::vector<store::HighScoreRow>& scores) -> html::Node {
    if (scores.empty()) {
        return html::p{styles::note, "No high scores recorded yet. Finish a round to claim #1."};
    }
    html::Node rows;
    for (const auto& s : scores) {
        rows += html::tr{
            html::td{std::format("{}:", s.rank)},
            html::td{s.name},
            html::td{std::format("Lv {}", s.level)},
            html::td{styles::scorenum, int_str(s.score)},
        };
    }
    return html::table{
        styles::scoretable,
        html::thead{html::tr{html::th{"#"}, html::th{"Name"}, html::th{"Lvl"}, html::th{styles::scorenum, "Score"}}},
        html::tbody{std::move(rows)},
    };
}

auto render_overlay(const Game& g, const ModalView& modal, const std::vector<store::HighScoreRow>& scores)
    -> html::Node {
    if (!modal.kind.empty()) {
        if (modal.kind == "password") {
            return html::div{
                styles::overlay,
                uattr("data-modal", "1"),
                html::div{
                    styles::dialog,
                    html::div{styles::dlghead, std::format("Skill Level {}", modal.target_level)},
                    html::div{
                        styles::dlgbody,
                        html::p{styles::note, "Enter the 4-letter password earned upon reaching this tier:"},
                        modal.error.empty() ? html::Node{} : html::Node{html::p{styles::errnote, modal.error}},
                        html::form{
                            styles::formrow,
                            uattr("hx-post", urls::act),
                            uattr("hx-target", "#stage"),
                            uattr("hx-swap", "innerHTML"),
                            html::input{html::attr.type("hidden"), html::attr.name("op"), html::attr.value("password")},
                            html::input{styles::txtin, html::attr.type("text"), html::attr.name("pw"),
                                        uattr("maxlength", "12"), html::attr.autofocus(),
                                        html::attr.placeholder("Password")},
                            html::button{styles::winbtn, html::attr.type("submit"), "OK"},
                            html::button{styles::winbtn, html::attr.type("button"), uattr("data-op", "panel"),
                                         uattr("data-val", "close"), "Cancel"},
                        },
                    },
                },
            };
        }

        if (modal.kind == "scores") {
            return html::div{
                styles::overlay,
                uattr("data-modal", "1"),
                html::div{
                    styles::dialog,
                    html::div{styles::dlghead, "High Scores"},
                    html::div{
                        styles::dlgbody,
                        render_scores_table(scores),
                        html::div{styles::dlgactions,
                                  html::button{styles::winbtn, html::attr.type("button"), uattr("data-op", "panel"),
                                               uattr("data-val", "close"), "Done"}},
                    },
                },
            };
        }

        if (modal.kind == "commands") {
            return html::div{
                styles::overlay,
                uattr("data-modal", "1"),
                html::div{
                    styles::dialog,
                    html::div{styles::dlghead, "Commands"},
                    html::div{
                        styles::dlgbody,
                        html::ul{
                            styles::helplist,
                            html::li{
                                html::b{"Click square"},
                                " — place bottom piece from left dispenser (or slide adjacent pipe on Bonus rounds)."},
                            html::li{html::b{"Click placed dry pipe"}, " — bomb & replace it (-50 pts, brief delay)."},
                            html::li{html::b{"F / >> button"}, " — toggle Fast Forward (2x segment points)."},
                            html::li{html::b{"F2"}, " — start a New Game at Level 1."},
                            html::li{html::b{"F3 / P"}, " — Pause or resume the clock."},
                            html::li{html::b{"Skill menu"}, " — jump to Levels 5..33 via 4-letter tier passwords."},
                        },
                        html::div{styles::dlgactions,
                                  html::button{styles::winbtn, html::attr.type("button"), uattr("data-op", "panel"),
                                               uattr("data-val", "close"), "OK"}},
                    },
                },
            };
        }

        if (modal.kind == "about") {
            return html::div{
                styles::overlay,
                uattr("data-modal", "1"),
                html::div{
                    styles::dialog,
                    html::div{styles::dlghead, "About Pipe Dream"},
                    html::div{
                        styles::dlgbody,
                        html::p{styles::note,
                                "Clean C++23 & Revet self-hosted rewrite compiled with FTLC, modeled after the 1990 "
                                "Windows Entertainment Pack classic (45-stage table, reservoirs, wrap walls, sliding "
                                "bonus stages, and tier passwords)."},
                        html::div{styles::dlgactions,
                                  html::button{styles::winbtn, html::attr.type("button"), uattr("data-op", "panel"),
                                               uattr("data-val", "close"), "OK"}},
                    },
                },
            };
        }

        // Default: "help" (How to Play)
        return html::div{
            styles::overlay,
            uattr("data-modal", "1"),
            html::div{
                styles::dialog,
                html::div{styles::dlghead, "How to Play Pipe Dream"},
                html::div{
                    styles::dlgbody,
                    html::ul{
                        styles::helplist,
                        html::li{"Connect a continuous pipeline from ", html::b{"S"},
                                 " long enough to clear the required ", html::b{"Distance"}, " (and into ",
                                 html::b{"E"}, " when an End pipe is on the field)."},
                        html::li{"Flooz always travels straight through ", html::b{"crosses (+)"},
                                 ". Crossing a + both ways awards ", html::b{"+500"}, " (+5,000 for 5 in one round)."},
                        html::li{html::b{"Reservoirs"}, " hold flooz 3x longer (+500). ", html::b{"Bonus (B)"},
                                 " tiles award +500. Green edge bars wrap across opposite walls."},
                        html::li{"Unused dry pipes left at round end cost ", html::b{"-100"},
                                 " each; filling every square awards ", html::b{"+10,000"}, "."},
                    },
                    html::div{styles::dlgactions,
                              html::button{styles::winbtn, html::attr.type("button"), uattr("data-op", "panel"),
                                           uattr("data-val", "close"), "OK"}},
                },
            },
        };
    }

    if (g.phase() == Phase::Paused) {
        return html::div{
            styles::overlay,
            styles::pauseveil,
            html::div{
                styles::dialog,
                html::div{styles::dlghead, "Paused"},
                html::div{
                    styles::dlgbody,
                    html::p{styles::note, "Game paused (board hidden). Press F3 or Resume to continue."},
                    html::div{styles::dlgactions, html::button{styles::winbtn, html::attr.type("button"),
                                                               uattr("data-op", "pause"), "Resume"}},
                },
            },
        };
    }

    if (g.phase() == Phase::RoundWon) {
        const RoundSummary& sum = g.summary();
        const std::string title =
            g.stage().is_bonus ? "Bonus Round Complete" : std::format("Level {} Results", g.display_level());
        return html::div{
            styles::overlay,
            html::div{
                styles::dialog,
                html::div{styles::dlghead, title},
                html::div{
                    styles::dlgbody,
                    html::div{
                        styles::resgrid,
                        html::span{"Points:"},
                        html::b{int_str(sum.flow_points)},
                        html::span{"Bonus:"},
                        html::b{int_str(sum.bonus_points)},
                        html::span{"Penalty:"},
                        html::b{sum.penalty_points > 0 ? "-" + int_str(sum.penalty_points) : "0"},
                        html::span{styles::restotal, "Score:"},
                        html::b{styles::restotal, int_str(g.score())},
                    },
                    sum.five_cross_jackpot
                        ? html::Node{html::div{styles::passbox, "5000 Point bonus for filling five crosses!"}}
                        : html::Node{},
                    sum.full_board_jackpot
                        ? html::Node{html::div{styles::passbox, "10,000 Point bonus for filling the entire grid!"}}
                        : html::Node{},
                    !sum.unlocked_password.empty()
                        ? html::Node{html::div{styles::passbox,
                                               std::format("Tier unlocked — Password: {}", sum.unlocked_password)}}
                        : html::Node{},
                    html::div{styles::dlgactions, html::button{styles::winbtn, html::attr.type("button"),
                                                               uattr("data-op", "next"), "Click for next level"}},
                },
            },
        };
    }

    if (g.phase() == Phase::GameOver) {
        const bool can_submit = !g.score_submitted() && store::qualifies_high_score(g.score());
        return html::div{
            styles::overlay,
            html::div{
                styles::dialog,
                html::div{styles::dlghead, "Game Over"},
                html::div{
                    styles::dlgbody,
                    html::div{
                        styles::resgrid,
                        html::span{"Final Level:"},
                        html::b{int_str(g.display_level())},
                        html::span{"Segments Filled:"},
                        html::b{std::format("{} / {}", g.segments_filled(), g.stage().required)},
                        html::span{styles::restotal, "Final Score:"},
                        html::b{styles::restotal, int_str(g.score())},
                    },
                    can_submit
                        ? html::Node{html::form{
                              styles::formrow,
                              uattr("hx-post", urls::act),
                              uattr("hx-target", "#stage"),
                              uattr("hx-swap", "innerHTML"),
                              html::input{html::attr.type("hidden"), html::attr.name("op"), html::attr.value("score")},
                              html::input{styles::txtin, html::attr.type("text"), html::attr.name("name"),
                                          uattr("maxlength", "20"), html::attr.autofocus(),
                                          html::attr.placeholder("Top 10! Enter name")},
                              html::button{styles::winbtn, html::attr.type("submit"), "Save Score"},
                          }}
                        : render_scores_table(scores),
                    html::div{styles::dlgactions,
                              html::button{styles::winbtn, html::attr.type("button"), uattr("data-op", "new"),
                                           uattr("data-val", "0"), "New Game (F2)"}},
                },
            },
        };
    }

    return {};
}

struct CellStrings {
    std::array<std::string, k_cells> attr_tail{};
    std::array<std::string, k_cells> plain_empty{};

    CellStrings() {
        for (int idx = 0; idx < k_cells; ++idx) {
            const int r = idx / k_cols;
            const int c = idx % k_cols;
            attr_tail[static_cast<std::size_t>(idx)] = std::format(
                "\" id=\"c-{}\" type=\"button\" data-c=\"{}\" aria-label=\"Row {} Column {}\">", idx, idx, r + 1, c + 1);
            plain_empty[static_cast<std::size_t>(idx)] =
                "<button class=\"cell" + attr_tail[static_cast<std::size_t>(idx)] + "</button>";
        }
    }
};

auto cell_strings() -> const CellStrings& {
    static const CellStrings cs;
    return cs;
}

void append_cell_button(std::string& out, const Game& g, int idx, int bombed_idx, int spill_idx, WrapMask wm,
                        bool hidden_pause) {
    const auto& cs = cell_strings();
    const Cell& cell = g.cells()[static_cast<std::size_t>(idx)];
    const int r = idx / k_cols;
    const int c = idx % k_cols;
    const std::uint8_t rbit = static_cast<std::uint8_t>(1U << static_cast<unsigned>(r));
    const std::uint16_t cbit = static_cast<std::uint16_t>(1U << static_cast<unsigned>(c));
    const bool wrap_l = (c == 0) && ((wm.h_rows & rbit) != 0);
    const bool wrap_r = (c == k_cols - 1) && ((wm.h_rows & rbit) != 0);
    const bool wrap_t = (r == 0) && ((wm.v_cols & cbit) != 0);
    const bool wrap_b = (r == k_rows - 1) && ((wm.v_cols & cbit) != 0);

    const bool placed = !hidden_pause && (cell.kind != TileKind::Empty);
    const bool fixed_cls = (cell.fixed || cell.has_flooz());
    const bool bombed = (bombed_idx == idx);
    const bool spilled = (spill_idx == idx);

    if (!placed && !fixed_cls && !bombed && !spilled && !wrap_l && !wrap_r && !wrap_t && !wrap_b) {
        out.append(cs.plain_empty[static_cast<std::size_t>(idx)]);
        return;
    }

    out.append("<button class=\"cell");
    if (placed) {
        out.append(" cellplaced");
    }
    if (fixed_cls) {
        out.append(" cellfixed");
    }
    if (bombed) {
        out.append(" cellbombed");
    }
    if (spilled) {
        out.append(" cellspill");
    }
    if (wrap_l) {
        out.append(" wrapl");
    }
    if (wrap_r) {
        out.append(" wrapr");
    }
    if (wrap_t) {
        out.append(" wrapt");
    }
    if (wrap_b) {
        out.append(" wrapb");
    }
    out.append(cs.attr_tail[static_cast<std::size_t>(idx)]);
    if (placed) {
        std::string fallback;
        out.append(render_tile_svg_view(cell, fallback));
    }
    out.append("</button>");
}

} // namespace

auto favicon_svg() noexcept -> std::string_view {
    return k_favicon;
}

auto render_hud(const Game& g, bool oob) -> html::Node {
    std::string out;
    out.reserve(240);
    out.append(oob ? "<div class=\"hud\" id=\"hud\" hx-swap-oob=\"outerHTML\"><span class=\"statbox\">"
                   : "<div class=\"hud\" id=\"hud\"><span class=\"statbox\">");
    const bool bonus = g.stage().is_bonus;
    if (bonus) {
        out.append("Bonus ");
        append_int(out, -g.stage().level);
    } else {
        out.append("Level: ");
        append_int(out, g.display_level());
    }
    out.append("</span><span class=\"statbox\">Score: ");
    append_int(out, g.score());
    out.append("</span>");

    if (bonus) {
        out.append("<span class=\"statbox statok\">Slide Puzzle</span>");
    } else {
        const int left = g.distance_left();
        if (left == 0) {
            out.append("<span class=\"statbox statok\">Distance: OK</span>");
        } else {
            out.append("<span class=\"statbox\">Distance: ");
            append_int(out, left);
            out.append("</span>");
        }
    }

    out.append(g.fast_forward() ? "<span class=\"statbox statfast\">" : "<span class=\"statbox\">");
    if (g.phase() == Phase::Paused) {
        out.append("PAUSED");
    } else if (g.phase() == Phase::Countdown) {
        out.append("Start: ");
        append_int(out, g.countdown_seconds());
        out.push_back('s');
    } else if (g.phase() == Phase::Flowing) {
        out.append(g.fast_forward() ? "FAST &gt;&gt;" : "FLOWING");
    } else if (g.phase() == Phase::RoundWon) {
        out.append("CLEAR");
    } else {
        out.append("OVER");
    }
    out.append("</span>");

    const std::string_view pw = password_for_level(g.highest_level());
    if (!pw.empty()) {
        out.append("<span class=\"statbox statpass\">Pass: ");
        out.append(pw);
        out.append("</span>");
    }
    out.append("</div>");
    return html::Node{html::raw_tag{}, std::move(out)};
}

auto render_cell_button(const Game& g, int idx, std::int64_t now_ms) -> html::Node {
    const WrapMask wm = wrap_mask(g.stage().wrap_layout);
    const int bombed_idx = g.bombed_cell(now_ms);
    const int spill_idx = (g.phase() == Phase::GameOver) ? g.spill_cell() : -1;
    const bool hidden_pause = (g.phase() == Phase::Paused);
    const Cell& cell = g.cells()[static_cast<std::size_t>(idx)];
    std::string out;
    out.reserve((!hidden_pause && cell.kind != TileKind::Empty) ? 540 : 120);
    append_cell_button(out, g, idx, bombed_idx, spill_idx, wm, hidden_pause);
    return html::Node{html::raw_tag{}, std::move(out)};
}

auto render_stage(const Game& g, std::int64_t now_ms, const ModalView& modal,
                  const std::vector<store::HighScoreRow>& scores) -> html::Node {
    const auto& lut = svg_lut();
    std::string out;
    out.reserve(16384);
    out.append("<div class=\"workspace\"><aside class=\"sidebar\"><div class=\"emblem\">");
    out.append(lut.emblem);
    out.append("</div>");

    const bool hide = (g.phase() == Phase::Paused);
    if (g.stage().is_bonus) {
        out.append("<div class=\"queue\"><div class=\"qslide\">BONUS ROUND: Click tiles next to gap to slide</div></div>");
    } else {
        out.append("<div class=\"queue\" aria-label=\"Pipe dispenser\">");
        std::string fallback;
        for (int i = 0; i < k_queue_len; ++i) {
            out.append(i == k_queue_len - 1 ? "<div class=\"qslot qnext\">" : "<div class=\"qslot\">");
            if (!hide) {
                const Cell qc{.kind = g.queue()[static_cast<std::size_t>(i)]};
                out.append(render_tile_svg_view(qc, fallback));
            }
            out.append("</div>");
        }
        out.append("</div>");
    }

    out.append("<div class=\"sidebtns\"><button class=\"winbtn iconbtn");
    if (g.fast_forward()) {
        out.append(" btnpressed");
    }
    out.append("\" type=\"button\" data-op=\"fast\" title=\"Fast Forward (F)\" aria-label=\"Fast Forward\">\xc2\xbb</button>"
               "<button class=\"winbtn iconbtn\" type=\"button\" data-op=\"panel\" data-val=\"help\" "
               "title=\"How to Play (F1)\" aria-label=\"How to Play\">?</button></div></aside>"
               "<div class=\"boardframe\"><div class=\"board\" id=\"board\">");

    const WrapMask wm = wrap_mask(g.stage().wrap_layout);
    const int bombed_idx = g.bombed_cell(now_ms);
    const int spill_idx = (g.phase() == Phase::GameOver) ? g.spill_cell() : -1;
    for (int i = 0; i < k_cells; ++i) {
        append_cell_button(out, g, i, bombed_idx, spill_idx, wm, hide);
    }
    out.append("</div></div></div>");

    if (!modal.kind.empty() || g.phase() == Phase::Paused || g.phase() == Phase::RoundWon ||
        g.phase() == Phase::GameOver) {
        out.append(render_overlay(g, modal, scores).str);
    }
    return html::Node{html::raw_tag{}, std::move(out)};
}

} // namespace pipedream::ui_render
