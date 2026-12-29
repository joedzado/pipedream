#include "styles.hpp"

#include "render_ui.hpp"
#include "routes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstring>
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
            const std::uint8_t ve = cell.v_entry();
            body += partial_flooz(ve, opposite_dir(ve), vf);
        }
        // Bridge band so horizontal & vertical crossover looks crisp
        body += svg::rect{svg::attr.x("22"), svg::attr.y("24"), svg::attr.width("20"), svg::attr.height("16"),
                          svg::attr.fill("#111111")};
        if (cell.h_steps > 0) {
            const double hf = static_cast<double>(cell.h_steps) / static_cast<double>(k_pipe_steps);
            const std::uint8_t he = cell.h_entry();
            body += partial_flooz(he, opposite_dir(he), hf);
        } else {
            svg::path_data bridge;
            bridge.move(22, 32).line(42, 32);
            body += svg::path{svg::attr.d(bridge), svg::attr.fill("none"), svg::attr.stroke("#303030"),
                              svg::attr.stroke_width("5")};
        }
    } else if (cell.steps > 0 && cell.max_steps() > 0) {
        const double frac = static_cast<double>(cell.steps) / static_cast<double>(cell.max_steps());
        body += partial_flooz(cell.entry_dir(), cell.exit_dir(), frac);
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

struct SvgLut {
    std::string sidebar_bonus_head;
    std::string sidebar_norm_head;
    std::array<std::string, 23> qslot_norm{};
    std::array<std::string, 23> qslot_next_close{};
    // [kind 0..22][bonus 0..1][dir_slot 0..4][steps 0..48] -> 16B-aligned svg + "</button>"
    std::vector<std::string> table_btn;
    // Single-axis or dry Cross: [bonus 0..1][axis_state 0..64] -> 16B-aligned svg + "</button>"
    std::array<std::array<std::string, 65>, 2> cross_btn{};
    std::array<std::string_view, 23> dry_btn{};

    static constexpr auto idx(std::size_t k, std::size_t bon, std::size_t ds, std::size_t st) noexcept -> std::size_t {
        return (((((k * 2U) + bon) * 5U) + ds) * 49U) + st;
    }

    SvgLut() : table_btn(23U * 2U * 5U * 49U) {
        const std::string emblem = render_emblem_svg_uncached().str;
        sidebar_bonus_head = "<div class=\"workspace\"><aside class=\"sidebar\"><div class=\"emblem\">" + emblem +
                             "</div><div class=\"queue\"><div class=\"qslide\">BONUS ROUND: Click tiles next to gap to "
                             "slide</div></div>";
        sidebar_norm_head = "<div class=\"workspace\"><aside class=\"sidebar\"><div class=\"emblem\">" + emblem +
                            "</div><div class=\"queue\" aria-label=\"Pipe dispenser\">";
        qslot_norm[0] = "<div class=\"qslot\"></div>";
        qslot_next_close[0] = "<div class=\"qslot qnext\"></div></div>";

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
                {
                    Cell c{.kind = kind, .bonus_mark = (bon != 0), .steps = 0};
                    const std::string raw_svg = render_tile_svg_uncached(c).str;
                    const std::string s_btn = raw_svg + "</button>";
                    for (std::size_t ds = 0; ds < 5; ++ds) {
                        table_btn[idx(k, bon, ds, 0)] = s_btn;
                    }
                    if (bon == 0U) {
                        qslot_norm[k] = "<div class=\"qslot\">" + raw_svg + "</div>";
                        qslot_next_close[k] = "<div class=\"qslot qnext\">" + raw_svg + "</div></div>";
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
                               .entry_slot = 0,
                               .exit_slot = dir_to_slot(ports)};
                        table_btn[idx(k, bon, 0, st)] = render_tile_svg_uncached(c).str + "</button>";
                    } else if (is_end_kind(kind)) {
                        const auto ds = static_cast<std::size_t>(dir_to_slot(ports));
                        Cell c{.kind = kind,
                               .bonus_mark = (bon != 0),
                               .steps = st,
                               .entry_slot = dir_to_slot(ports),
                               .exit_slot = 0};
                        table_btn[idx(k, bon, ds, st)] = render_tile_svg_uncached(c).str + "</button>";
                    } else {
                        for (std::size_t ds = 1; ds < 5; ++ds) {
                            const std::uint8_t ed = k_dirs[ds];
                            if ((ports & ed) == 0) {
                                continue;
                            }
                            Cell c{.kind = kind,
                                   .bonus_mark = (bon != 0),
                                   .steps = st,
                                   .entry_slot = static_cast<std::uint32_t>(ds),
                                   .exit_slot = dir_to_slot(static_cast<std::uint8_t>(ports & ~ed))};
                            table_btn[idx(k, bon, ds, st)] = render_tile_svg_uncached(c).str + "</button>";
                        }
                    }
                }
            }
            dry_btn[k] = table_btn[idx(k, 0, 0, 0)];
        }

        for (std::size_t bon = 0; bon < 2; ++bon) {
            const std::string raw_cross =
                render_tile_svg_uncached(Cell{.kind = TileKind::Cross, .bonus_mark = (bon != 0)}).str;
            cross_btn[bon][0] = raw_cross + "</button>";
            if (bon == 0U) {
                const auto ck = static_cast<std::size_t>(TileKind::Cross);
                qslot_norm[ck] = "<div class=\"qslot\">" + raw_cross + "</div>";
                qslot_next_close[ck] = "<div class=\"qslot qnext\">" + raw_cross + "</div></div>";
            }
            for (std::uint8_t st = 1; st <= k_pipe_steps; ++st) {
                cross_btn[bon][st] = render_tile_svg_uncached(Cell{
                                                                  .kind = TileKind::Cross,
                                                                  .bonus_mark = (bon != 0),
                                                                  .h_steps = st,
                                                                  .h_west = 0,
                                                              })
                                         .str +
                                     "</button>";
                cross_btn[bon][16U + st] = render_tile_svg_uncached(Cell{
                                                                        .kind = TileKind::Cross,
                                                                        .bonus_mark = (bon != 0),
                                                                        .h_steps = st,
                                                                        .h_west = 1,
                                                                    })
                                               .str +
                                           "</button>";
                cross_btn[bon][32U + st] = render_tile_svg_uncached(Cell{
                                                                        .kind = TileKind::Cross,
                                                                        .bonus_mark = (bon != 0),
                                                                        .v_steps = st,
                                                                        .v_south = 0,
                                                                    })
                                               .str +
                                           "</button>";
                cross_btn[bon][48U + st] = render_tile_svg_uncached(Cell{
                                                                        .kind = TileKind::Cross,
                                                                        .bonus_mark = (bon != 0),
                                                                        .v_steps = st,
                                                                        .v_south = 1,
                                                                    })
                                               .str +
                                           "</button>";
            }
        }
        dry_btn[static_cast<std::size_t>(TileKind::Cross)] = cross_btn[0][0];
    }
};

struct CellViews {
    // mask3 = fixed_cls | (bombed << 1) | (spilled << 2)
    std::array<std::string_view, 8> closed_empty{};
    std::array<std::string_view, 8> open_placed{};
};

struct CellLut {
    std::string arena;
    std::array<std::array<CellViews, k_cells>, 8> by_wrap{};

    CellLut() {
        arena.reserve(8U * 70U * 16U * 128U);
        struct Span {
            std::size_t off = 0;
            std::size_t len = 0;
        };
        auto add_aligned = [&](std::string_view s) -> Span {
            while ((arena.size() & 15U) != 0U) {
                arena.push_back('\0');
            }
            const Span sp{.off = arena.size(), .len = s.size()};
            arena.append(s.data(), s.size());
            return sp;
        };

        std::array<std::array<std::array<Span, 8>, k_cells>, 8> closed_sp{};
        std::array<std::array<std::array<Span, 8>, k_cells>, 8> open_sp{};

        for (std::uint8_t wl = 0; wl < 8; ++wl) {
            const WrapMask wm = wrap_mask(wl);
            for (int idx = 0; idx < k_cells; ++idx) {
                const int r = idx / k_cols;
                const int c = idx % k_cols;
                const auto rbit = static_cast<std::uint8_t>(1U << static_cast<unsigned>(r));
                const auto cbit = static_cast<std::uint16_t>(1U << static_cast<unsigned>(c));
                const bool wrap_l = (c == 0) && ((wm.h_rows & rbit) != 0);
                const bool wrap_r = (c == k_cols - 1) && ((wm.h_rows & rbit) != 0);
                const bool wrap_t = (r == 0) && ((wm.v_cols & cbit) != 0);
                const bool wrap_b = (r == k_rows - 1) && ((wm.v_cols & cbit) != 0);
                const std::string tail =
                    std::format("\" id=\"c-{}\" type=\"button\" data-c=\"{}\" aria-label=\"Row {} Column {}\">", idx,
                                idx, r + 1, c + 1);

                for (unsigned mask3 = 0; mask3 < 8U; ++mask3) {
                    const bool fixed_cls = (mask3 & 1U) != 0U;
                    const bool bombed = (mask3 & 2U) != 0U;
                    const bool spilled = (mask3 & 4U) != 0U;

                    auto build_open = [&](bool placed) -> std::string {
                        std::string s = "<button class=\"cell";
                        if (placed) {
                            s += " cellplaced";
                        }
                        if (fixed_cls) {
                            s += " cellfixed";
                        }
                        if (bombed) {
                            s += " cellbombed";
                        }
                        if (spilled) {
                            s += " cellspill";
                        }
                        if (wrap_l) {
                            s += " wrapl";
                        }
                        if (wrap_r) {
                            s += " wrapr";
                        }
                        if (wrap_t) {
                            s += " wrapt";
                        }
                        if (wrap_b) {
                            s += " wrapb";
                        }
                        s += tail;
                        return s;
                    };

                    closed_sp[wl][static_cast<std::size_t>(idx)][mask3] = add_aligned(build_open(false) + "</button>");
                    open_sp[wl][static_cast<std::size_t>(idx)][mask3] = add_aligned(build_open(true));
                }
            }
        }

        const char* base = arena.data();
        for (std::size_t wl = 0; wl < 8U; ++wl) {
            for (std::size_t idx = 0; idx < static_cast<std::size_t>(k_cells); ++idx) {
                for (std::size_t mask3 = 0; mask3 < 8U; ++mask3) {
                    const auto cs = closed_sp[wl][idx][mask3];
                    const auto os = open_sp[wl][idx][mask3];
                    by_wrap[wl][idx].closed_empty[mask3] = std::string_view(base + cs.off, cs.len);
                    by_wrap[wl][idx].open_placed[mask3] = std::string_view(base + os.off, os.len);
                }
            }
        }
    }
};

struct RenderTables {
    SvgLut svgs;
    CellLut cells;
};

const RenderTables g_rt{};

inline auto lookup_tile_svg_btn(const SvgLut& lut, const Cell& cell) noexcept -> std::string_view {
    const std::size_t bon = cell.bonus_mark ? 1U : 0U;
    if (cell.kind == TileKind::Cross) {
        if ((cell.h_steps | cell.v_steps) == 0U) {
            return lut.cross_btn[bon][0];
        }
        if (cell.v_steps == 0U && cell.h_steps <= k_pipe_steps) {
            const std::size_t off = (cell.h_west != 0U ? 16U : 0U) + cell.h_steps;
            return lut.cross_btn[bon][off];
        }
        if (cell.h_steps == 0U && cell.v_steps <= k_pipe_steps) {
            const std::size_t off = (cell.v_south != 0U ? 48U : 32U) + cell.v_steps;
            return lut.cross_btn[bon][off];
        }
        return {};
    }

    const std::size_t ds = (cell.steps == 0U) ? 0U : cell.entry_slot;
    if (cell.steps <= 48U) {
        return lut.table_btn[SvgLut::idx(static_cast<std::size_t>(cell.kind), bon, ds, cell.steps)];
    }
    return {};
}

constexpr auto make_digits2() noexcept -> std::array<char, 200> {
    std::array<char, 200> d{};
    for (std::size_t i = 0; i < 100U; ++i) {
        d[i * 2U] = static_cast<char>('0' + (i / 10U));
        d[(i * 2U) + 1U] = static_cast<char>('0' + (i % 10U));
    }
    return d;
}

inline constexpr std::array<char, 200> k_digits2 = make_digits2();

template <std::size_t N>
inline auto put_lit(char* p, const char (&lit)[N]) noexcept -> char* {
    std::memcpy(p, lit, N - 1U);
    return p + (N - 1U);
}

inline auto put_sv(char* p, std::string_view sv) noexcept -> char* {
    std::memcpy(p, sv.data(), sv.size());
    return p + sv.size();
}

inline auto put_uint(char* p, std::uint32_t u) noexcept -> char* {
    if (u < 10U) {
        *p++ = static_cast<char>('0' + u);
        return p;
    }
    if (u < 100U) {
        std::memcpy(p, &k_digits2[u * 2U], 2U);
        return p + 2U;
    }
    if (u < 10000U) {
        const std::uint32_t q = (u * 5243U) >> 19U;
        const std::uint32_t r = u - (q * 100U);
        if (q < 10U) {
            *p++ = static_cast<char>('0' + q);
            std::memcpy(p, &k_digits2[r * 2U], 2U);
            return p + 2U;
        }
        std::memcpy(p, &k_digits2[q * 2U], 2U);
        std::memcpy(p + 2U, &k_digits2[r * 2U], 2U);
        return p + 4U;
    }
    return std::to_chars(p, p + 12, u).ptr;
}

inline auto put_int(char* p, int v) noexcept -> char* {
    if (v < 0) {
        *p++ = '-';
        return put_uint(p, static_cast<std::uint32_t>(-static_cast<std::int64_t>(v)));
    }
    return put_uint(p, static_cast<std::uint32_t>(v));
}

// Bounded per-thread L1 exact memo tables (max ~1 MB/thread, zero unbounded growth).
struct HudMemoSlot {
    std::uint64_t w0 = 0;
    std::uint64_t w1 = 0;
    std::string html;
};

struct CellMemoSlot {
    std::uint64_t key = 0;
    std::string html;
};

struct StageMemoSlot {
    std::uint64_t meta = 0;
    std::array<Cell, k_cells> cells{};
    std::string html;
};

struct HudMemoBucket {
    std::array<HudMemoSlot, 2> ways{};
    std::uint8_t next = 0;
};

struct CellMemoBucket {
    std::array<CellMemoSlot, 2> ways{};
    std::uint8_t next = 0;
};

struct StageMemoBucket {
    std::array<StageMemoSlot, 4> ways{};
    std::uint8_t next = 0;
};

constexpr std::size_t k_hud_memo_buckets = 256;
constexpr std::size_t k_cell_memo_buckets = 512;
constexpr std::size_t k_stage_memo_buckets = 64;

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

[[gnu::noinline]] auto build_cell_button_uncached(std::string_view open, const Cell& cell) -> std::string {
    const std::string svg_s = render_tile_svg_uncached(cell).str;
    std::string out;
    out.reserve(open.size() + svg_s.size() + 9U);
    out.append(open);
    out.append(svg_s);
    out.append("</button>");
    return out;
}

[[gnu::noinline]] auto build_hud_miss(const Game& g, bool oob, bool bonus, int left, bool ff, Phase ph, int cd_sec)
    -> std::string {
    char buf[288];
    char* p = buf;
    const StageSpec& st = g.stage();
    if (bonus) {
        if (oob) {
            p = put_lit(p, "<div class=\"hud\" id=\"hud\" hx-swap-oob=\"outerHTML\"><span class=\"statbox\">Bonus ");
        } else {
            p = put_lit(p, "<div class=\"hud\" id=\"hud\"><span class=\"statbox\">Bonus ");
        }
        p = put_int(p, -static_cast<int>(st.level));
    } else {
        if (oob) {
            p = put_lit(p, "<div class=\"hud\" id=\"hud\" hx-swap-oob=\"outerHTML\"><span class=\"statbox\">Level: ");
        } else {
            p = put_lit(p, "<div class=\"hud\" id=\"hud\"><span class=\"statbox\">Level: ");
        }
        p = put_int(p, g.display_level());
    }
    p = put_lit(p, "</span><span class=\"statbox\">Score: ");
    p = put_int(p, g.score());

    if (bonus) {
        p = put_lit(p, "</span><span class=\"statbox statok\">Slide Puzzle</span>");
    } else if (left == 0) {
        p = put_lit(p, "</span><span class=\"statbox statok\">Distance: OK</span>");
    } else {
        p = put_lit(p, "</span><span class=\"statbox\">Distance: ");
        p = put_int(p, left);
        p = put_lit(p, "</span>");
    }

    if (ff) {
        p = put_lit(p, "<span class=\"statbox statfast\">");
    } else {
        p = put_lit(p, "<span class=\"statbox\">");
    }
    if (ph == Phase::Paused) {
        p = put_lit(p, "PAUSED</span>");
    } else if (ph == Phase::Countdown) {
        p = put_lit(p, "Start: ");
        p = put_int(p, cd_sec);
        p = put_lit(p, "s</span>");
    } else if (ph == Phase::Flowing) {
        p = ff ? put_lit(p, "FAST &gt;&gt;</span>") : put_lit(p, "FLOWING</span>");
    } else if (ph == Phase::RoundWon) {
        p = put_lit(p, "CLEAR</span>");
    } else {
        p = put_lit(p, "OVER</span>");
    }

    const int hl = g.highest_level();
    if (hl >= 5) {
        const std::string_view pw = k_skill_tiers[static_cast<std::size_t>(std::min(8, (hl - 1) >> 2))].password;
        p = put_lit(p, "<span class=\"statbox statpass\">Pass: ");
        p = put_sv(p, pw);
        p = put_lit(p, "</span></div>");
    } else {
        p = put_lit(p, "</div>");
    }
    return std::string(buf, static_cast<std::size_t>(p - buf));
}

[[gnu::noinline]] auto build_stage_miss(const Game& g, std::int64_t now_ms, const ModalView& modal,
                                        const std::vector<store::HighScoreRow>& scores) -> std::string {
    static constexpr std::string_view k_side_norm =
        "<div class=\"sidebtns\"><button class=\"winbtn iconbtn\" type=\"button\" data-op=\"fast\" title=\"Fast "
        "Forward (F)\" aria-label=\"Fast Forward\">\xc2\xbb</button><button class=\"winbtn iconbtn\" type=\"button\" "
        "data-op=\"panel\" data-val=\"help\" title=\"How to Play (F1)\" aria-label=\"How to Play\">?</button></div>"
        "</aside><div class=\"boardframe\"><div class=\"board\" id=\"board\">";
    static constexpr std::string_view k_side_fast =
        "<div class=\"sidebtns\"><button class=\"winbtn iconbtn btnpressed\" type=\"button\" data-op=\"fast\" "
        "title=\"Fast Forward (F)\" aria-label=\"Fast Forward\">\xc2\xbb</button><button class=\"winbtn iconbtn\" "
        "type=\"button\" data-op=\"panel\" data-val=\"help\" title=\"How to Play (F1)\" aria-label=\"How to Play\">"
        "?</button></div></aside><div class=\"boardframe\"><div class=\"board\" id=\"board\">";
    static constexpr std::string_view k_stage_close = "</div></div></div>";

    const Phase ph = g.phase();
    const bool hide = (ph == Phase::Paused);
    const bool is_bonus = g.stage().is_bonus;
    const std::string_view side_sv = g.fast_forward() ? k_side_fast : k_side_norm;

    std::size_t total = side_sv.size() + k_stage_close.size();
    std::array<std::string_view, k_queue_len> q_sv{};
    if (is_bonus) {
        total += g_rt.svgs.sidebar_bonus_head.size();
    } else {
        const auto& q = g.queue();
        q_sv[0] = g_rt.svgs.qslot_norm[hide ? 0U : static_cast<std::size_t>(q[0])];
        q_sv[1] = g_rt.svgs.qslot_norm[hide ? 0U : static_cast<std::size_t>(q[1])];
        q_sv[2] = g_rt.svgs.qslot_norm[hide ? 0U : static_cast<std::size_t>(q[2])];
        q_sv[3] = g_rt.svgs.qslot_norm[hide ? 0U : static_cast<std::size_t>(q[3])];
        q_sv[4] = g_rt.svgs.qslot_next_close[hide ? 0U : static_cast<std::size_t>(q[4])];
        total += g_rt.svgs.sidebar_norm_head.size() + q_sv[0].size() + q_sv[1].size() + q_sv[2].size() +
                 q_sv[3].size() + q_sv[4].size();
    }

    const std::size_t wl = g.stage().wrap_layout < 8U ? g.stage().wrap_layout : 0U;
    const auto& wrap_row = g_rt.cells.by_wrap[wl];
    const auto& cells = g.cells();
    const int bombed_idx = g.bombed_cell(now_ms);
    const int spill_idx = (ph == Phase::GameOver) ? g.spill_cell() : -1;

    std::array<std::string_view, k_cells> cell_a{};
    std::array<std::string_view, k_cells> cell_b{};
    std::vector<std::string> cold_svgs;
    for (int i = 0; i < k_cells; ++i) {
        const auto ui = static_cast<std::size_t>(i);
        const Cell& cell = cells[ui];
        const unsigned mask3 = static_cast<unsigned>(cell.fixed || cell.has_flooz()) |
                               (static_cast<unsigned>(bombed_idx == i) << 1U) |
                               (static_cast<unsigned>(spill_idx == i) << 2U);
        if (hide || cell.kind == TileKind::Empty) {
            const std::string_view full = wrap_row[ui].closed_empty[mask3];
            cell_a[ui] = full;
            total += full.size();
        } else {
            const std::string_view open = wrap_row[ui].open_placed[mask3];
            std::string_view svg_btn = lookup_tile_svg_btn(g_rt.svgs, cell);
            if (svg_btn.empty()) [[unlikely]] {
                cold_svgs.push_back(render_tile_svg_uncached(cell).str + "</button>");
                svg_btn = cold_svgs.back();
            }
            cell_a[ui] = open;
            cell_b[ui] = svg_btn;
            total += open.size() + svg_btn.size();
        }
    }

    std::string overlay_str;
    if (!modal.kind.empty() || ph == Phase::Paused || ph == Phase::RoundWon || ph == Phase::GameOver) {
        overlay_str = render_overlay(g, modal, scores).str;
        total += overlay_str.size();
    }

    std::string out;
    out.resize_and_overwrite(total, [&](char* base, std::size_t) noexcept -> std::size_t {
        char* p = base;
        if (is_bonus) {
            p = put_sv(p, g_rt.svgs.sidebar_bonus_head);
        } else {
            p = put_sv(p, g_rt.svgs.sidebar_norm_head);
            p = put_sv(p, q_sv[0]);
            p = put_sv(p, q_sv[1]);
            p = put_sv(p, q_sv[2]);
            p = put_sv(p, q_sv[3]);
            p = put_sv(p, q_sv[4]);
        }
        p = put_sv(p, side_sv);
        for (std::size_t i = 0; i < static_cast<std::size_t>(k_cells); ++i) {
            p = put_sv(p, cell_a[i]);
            if (!cell_b[i].empty()) {
                p = put_sv(p, cell_b[i]);
            }
        }
        p = put_sv(p, k_stage_close);
        if (!overlay_str.empty()) {
            p = put_sv(p, overlay_str);
        }
        return total;
    });
    return out;
}

} // namespace

auto favicon_svg() noexcept -> std::string_view {
    return k_favicon;
}

auto render_hud(const Game& g, bool oob) -> html::Node {
    static thread_local std::array<HudMemoBucket, k_hud_memo_buckets> tls_hud{};
    const StageSpec& st = g.stage();
    const bool bonus = st.is_bonus;
    const bool ff = g.fast_forward();
    const Phase ph = g.phase();
    const int left = bonus ? 0 : g.distance_left();
    const int cd_sec = (ph == Phase::Countdown) ? g.countdown_seconds() : 0;

    const std::uint64_t flags = (1ULL << 7U) | (static_cast<std::uint64_t>(oob) << 6U) |
                                (static_cast<std::uint64_t>(bonus) << 5U) | (static_cast<std::uint64_t>(ff) << 4U) |
                                (static_cast<std::uint64_t>(ph) & 7ULL);
    const std::uint64_t w0 = static_cast<std::uint64_t>(static_cast<std::uint32_t>(g.score())) |
                             ((static_cast<std::uint64_t>(static_cast<std::uint32_t>(cd_sec)) & 0x00FFFFFFULL) << 32U) |
                             (flags << 56U);
    const std::uint64_t w1 = static_cast<std::uint64_t>(static_cast<std::uint16_t>(st.level)) |
                             (static_cast<std::uint64_t>(static_cast<std::uint16_t>(g.display_level())) << 16U) |
                             (static_cast<std::uint64_t>(static_cast<std::uint16_t>(left)) << 32U) |
                             (static_cast<std::uint64_t>(static_cast<std::uint16_t>(g.highest_level())) << 48U);

    const std::size_t idx =
        static_cast<std::size_t>(((w0 * 0x9E3779B97F4A7C15ULL) ^ (w1 * 0xBF58476D1CE4E5B9ULL)) >> 56U);
    HudMemoBucket& bkt = tls_hud[idx];
    if (bkt.ways[0].w0 == w0 && bkt.ways[0].w1 == w1) [[likely]] {
        return html::Node{html::raw_tag{}, bkt.ways[0].html};
    }
    if (bkt.ways[1].w0 == w0 && bkt.ways[1].w1 == w1) [[likely]] {
        return html::Node{html::raw_tag{}, bkt.ways[1].html};
    }
    HudMemoSlot& slot = bkt.ways[bkt.next & 1U];
    bkt.next ^= 1U;
    slot.w0 = w0;
    slot.w1 = w1;
    slot.html = build_hud_miss(g, oob, bonus, left, ff, ph, cd_sec);
    return html::Node{html::raw_tag{}, slot.html};
}

auto render_cell_button(const Game& g, int idx, std::int64_t now_ms) -> html::Node {
    const std::size_t wl = g.stage().wrap_layout < 8U ? g.stage().wrap_layout : 0U;
    const auto ui = static_cast<std::size_t>(idx);
    const auto& cv = g_rt.cells.by_wrap[wl][ui];
    const Cell& cell = g.cells()[ui];
    const Phase ph = g.phase();
    const bool placed = (ph != Phase::Paused) && (cell.kind != TileKind::Empty);
    const unsigned mask3 = static_cast<unsigned>(cell.fixed || cell.has_flooz()) |
                           (static_cast<unsigned>(g.bombed_cell(now_ms) == idx) << 1U) |
                           (static_cast<unsigned>(ph == Phase::GameOver && g.spill_cell() == idx) << 2U);
    if (!placed) {
        return html::Node{html::raw_tag{}, std::string(cv.closed_empty[mask3])};
    }

    static thread_local std::array<CellMemoBucket, k_cell_memo_buckets> tls_cell{};
    const auto raw_cell = std::bit_cast<std::uint32_t>(cell);
    const std::uint64_t key = static_cast<std::uint64_t>(raw_cell) | (static_cast<std::uint64_t>(ui) << 32U) |
                              (static_cast<std::uint64_t>(wl) << 40U) | (static_cast<std::uint64_t>(mask3) << 43U) |
                              (1ULL << 63U);
    const auto cslot_idx = static_cast<std::size_t>((key * 0x9E3779B97F4A7C15ULL) >> 55U);
    CellMemoBucket& cbkt = tls_cell[cslot_idx];
    if (cbkt.ways[0].key == key) [[likely]] {
        return html::Node{html::raw_tag{}, cbkt.ways[0].html};
    }
    if (cbkt.ways[1].key == key) [[likely]] {
        return html::Node{html::raw_tag{}, cbkt.ways[1].html};
    }

    CellMemoSlot& cslot = cbkt.ways[cbkt.next & 1U];
    cbkt.next ^= 1U;
    const std::string_view open = cv.open_placed[mask3];
    const std::string_view svg_btn = lookup_tile_svg_btn(g_rt.svgs, cell);
    if (!svg_btn.empty()) [[likely]] {
        const std::size_t total = open.size() + svg_btn.size();
        cslot.html.resize_and_overwrite(total, [&](char* p, std::size_t) noexcept -> std::size_t {
            p = put_sv(p, open);
            p = put_sv(p, svg_btn);
            return total;
        });
    } else {
        cslot.html = build_cell_button_uncached(open, cell);
    }
    cslot.key = key;
    return html::Node{html::raw_tag{}, cslot.html};
}

auto render_stage(const Game& g, std::int64_t now_ms, const ModalView& modal,
                  const std::vector<store::HighScoreRow>& scores) -> html::Node {
    const Phase ph = g.phase();
    if (!modal.kind.empty() || ph == Phase::RoundWon || ph == Phase::GameOver) {
        return html::Node{html::raw_tag{}, build_stage_miss(g, now_ms, modal, scores)};
    }

    static thread_local std::array<StageMemoBucket, k_stage_memo_buckets> tls_stage{};
    const std::size_t wl = g.stage().wrap_layout < 8U ? g.stage().wrap_layout : 0U;
    const bool is_bonus = g.stage().is_bonus;
    const bool hide = (ph == Phase::Paused);
    const bool ff = g.fast_forward();
    const int bombed_idx = g.bombed_cell(now_ms);

    std::uint64_t qbits = 0;
    if (!is_bonus && !hide) {
        const auto& q = g.queue();
        qbits = static_cast<std::uint64_t>(q[0]) | (static_cast<std::uint64_t>(q[1]) << 5U) |
                (static_cast<std::uint64_t>(q[2]) << 10U) | (static_cast<std::uint64_t>(q[3]) << 15U) |
                (static_cast<std::uint64_t>(q[4]) << 20U);
    }
    const std::uint64_t meta = (1ULL << 63U) | static_cast<std::uint64_t>(wl) |
                               (static_cast<std::uint64_t>(ph) << 4U) | (static_cast<std::uint64_t>(is_bonus) << 8U) |
                               (static_cast<std::uint64_t>(ff) << 9U) |
                               (static_cast<std::uint64_t>(static_cast<std::uint16_t>(bombed_idx + 1)) << 16U) |
                               (qbits << 32U);

    const auto& cells = g.cells();
    std::uint64_t bh = meta * 0x9E3779B97F4A7C15ULL;
    const auto* cbytes = reinterpret_cast<const unsigned char*>(cells.data());
    for (std::size_t off = 0; off + 8U <= sizeof(cells); off += 32U) {
        std::uint64_t w = 0;
        std::memcpy(&w, cbytes + off, sizeof(w));
        bh = (bh ^ w) * 0xBF58476D1CE4E5B9ULL;
    }
    const auto sidx = static_cast<std::size_t>((bh >> 58U) & (k_stage_memo_buckets - 1U));
    StageMemoBucket& sbkt = tls_stage[sidx];
    for (const auto& w : sbkt.ways) {
        if (w.meta == meta && std::memcmp(w.cells.data(), cells.data(), sizeof(cells)) == 0) {
            return html::Node{html::raw_tag{}, w.html};
        }
    }

    StageMemoSlot& slot = sbkt.ways[sbkt.next & 3U];
    sbkt.next = static_cast<std::uint8_t>((sbkt.next + 1U) & 3U);
    slot.meta = meta;
    slot.cells = cells;
    slot.html = build_stage_miss(g, now_ms, modal, scores);
    return html::Node{html::raw_tag{}, slot.html};
}

} // namespace pipedream::ui_render
