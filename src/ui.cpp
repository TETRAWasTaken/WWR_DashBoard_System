#include "ui.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "lvgl.h"

extern "C" const lv_image_dsc_t logo_big, logo_small;

namespace {

constexpr double TACH_MAX = 9000;  // end of the RPM bar
constexpr int SEGMENTS = 18;       // 500 rpm each
constexpr int REDLINE_SEG = 15;    // 7500 rpm and up
constexpr int LOW_FUEL = 20;

lv_color_t hex(uint32_t c) { return lv_color_hex(c); }

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *text(lv_obj_t *parent, int x, int y, const char *s, const lv_font_t *font, uint32_t color) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, hex(color), 0);
    lv_label_set_text(l, s);
    return l;
}

void set_text(lv_obj_t *label, const char *s) {
    if (strcmp(lv_label_get_text(label), s) != 0) lv_label_set_text(label, s);
}

// LVGL 9.2 triangle. Coordinates are in screen pixels.
void triangle(lv_layer_t *layer, float x0, float y0, float x1, float y1, float x2, float y2, lv_color_t c) {
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.p[0] = {x0, y0};
    d.p[1] = {x1, y1};
    d.p[2] = {x2, y2};
    d.bg_color = c;
    d.bg_opa = LV_OPA_COVER;
    lv_draw_triangle(layer, &d);
}

// ---------------------------------------------------------------- seven-segment digits
struct SevenSeg {
    lv_obj_t *obj;
    int count, w, h, t, gap;
    char str[8];

    void create(lv_obj_t *parent, int x, int y, int n, int dw, int dh, int thick, int space) {
        count = n; w = dw; h = dh; t = thick; gap = space;
        memset(str, 0, sizeof str);
        obj = box(parent, x, y, n * dw + (n - 1) * space, dh, 0);
        lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
        lv_obj_add_event_cb(obj, draw, LV_EVENT_DRAW_MAIN, this);
    }

    // Right-aligned.
    void set(const char *s) {
        char next[8];
        snprintf(next, sizeof next, "%*.*s", count, count, s);
        if (strcmp(next, str) == 0) return;
        strcpy(str, next);
        lv_obj_invalidate(obj);
    }

    // A pointed bar from (x0,y0) to (x1,y1), horizontal or vertical.
    void bar(lv_layer_t *l, float x0, float y0, float x1, float y1, lv_color_t c) const {
        const bool flat = y0 == y1;
        const int32_t X0 = x0, Y0 = y0, X1 = x1, Y1 = y1, R = t / 2;
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_color = c;
        const lv_area_t body = flat ? lv_area_t{X0 + R, Y0 - R, X1 - R, Y0 + R}
                                    : lv_area_t{X0 - R, Y0 + R, X0 + R, Y1 - R};
        lv_draw_rect(l, &d, &body);
        if (flat) {
            triangle(l, X0, Y0, X0 + R, Y0 - R, X0 + R, Y0 + R + 1, c);
            triangle(l, X1, Y1, X1 - R + 1, Y1 - R, X1 - R + 1, Y1 + R + 1, c);
        } else {
            triangle(l, X0, Y0, X0 - R, Y0 + R, X0 + R + 1, Y0 + R, c);
            triangle(l, X1, Y1, X1 - R, Y1 - R + 1, X1 + R + 1, Y1 - R + 1, c);
        }
    }

    static void draw(lv_event_t *e) {
        auto *s = static_cast<SevenSeg *>(lv_event_get_user_data(e));
        lv_layer_t *layer = lv_event_get_layer(e);
        lv_area_t a;
        lv_obj_get_coords(s->obj, &a);
        // bits: a=1 b=2 c=4 d=8 e=16 f=32 g=64
        static const uint8_t digits[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
        for (int i = 0; i < s->count; i++) {
            const char ch = s->str[i];
            const uint8_t m = (ch >= '0' && ch <= '9') ? digits[ch - '0'] : (ch == '-' ? 64 : 0);
            const float r = s->t / 2.0f, g = 1;
            const float L = a.x1 + i * (s->w + s->gap) + r, R = L + s->w - s->t;
            const float T = a.y1 + r, B = a.y1 + s->h - r, M = (T + B) / 2;
            const lv_color_t c = hex(0xffffff);
            if (m & 1)  s->bar(layer, L + g, T, R - g, T, c);
            if (m & 2)  s->bar(layer, R, T + g, R, M - g, c);
            if (m & 4)  s->bar(layer, R, M + g, R, B - g, c);
            if (m & 8)  s->bar(layer, L + g, B, R - g, B, c);
            if (m & 16) s->bar(layer, L, M + g, L, B - g, c);
            if (m & 32) s->bar(layer, L, T + g, L, M - g, c);
            if (m & 64) s->bar(layer, L + g, M, R - g, M, c);
        }
    }
};

// ---------------------------------------------------------------- curved RPM bar
struct Pt { float x, y; };

struct Tach {
    static constexpr int STEPS = 4;  // slices per segment, so the bend looks smooth
    static constexpr float HALF = 19;
    lv_obj_t *obj;
    Pt mid[SEGMENTS * STEPS + 1], nrm[SEGMENTS * STEPS + 1];
    lv_area_t bounds[SEGMENTS];
    int lit = 0;

    void create(lv_obj_t *parent) {
        // Centre line: straight climb, a bend, then straight across.
        std::vector<Pt> path = {{8, 500}};
        const Pt p0{170, 188}, c{204, 123}, p2{268, 123};
        for (int i = 0; i <= 40; i++) {
            const float u = i / 40.0f, v = 1 - u;
            path.push_back({v * v * p0.x + 2 * u * v * c.x + u * u * p2.x,
                            v * v * p0.y + 2 * u * v * c.y + u * u * p2.y});
        }
        path.push_back({632, 123});

        std::vector<float> len = {0};
        for (size_t i = 1; i < path.size(); i++)
            len.push_back(len.back() + std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y));

        auto at = [&](float d) {
            d = std::clamp(d, 0.0f, len.back());
            size_t i = 1;
            while (i < len.size() - 1 && len[i] < d) i++;
            const float u = (d - len[i - 1]) / (len[i] - len[i - 1]);
            return Pt{path[i - 1].x + u * (path[i].x - path[i - 1].x), path[i - 1].y + u * (path[i].y - path[i - 1].y)};
        };
        for (int i = 0; i <= SEGMENTS * STEPS; i++) {
            const float d = len.back() * i / (SEGMENTS * STEPS);
            const Pt a = at(d - 3), b = at(d + 3);
            const float n = std::hypot(b.x - a.x, b.y - a.y);
            mid[i] = at(d);
            nrm[i] = {-(b.y - a.y) / n, (b.x - a.x) / n};  // points down / right of travel
        }

        obj = box(parent, 0, 0, 800, 480, 0);
        lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
        lv_obj_add_event_cb(obj, draw, LV_EVENT_DRAW_MAIN, this);

        for (int s = 0; s < SEGMENTS; s++) {
            lv_area_t &a = bounds[s];
            a = {799, 479, 0, 0};
            for (int i = s * STEPS; i <= (s + 1) * STEPS; i++)
                for (float o : {-HALF, HALF}) {
                    const Pt p = point(i, o);
                    a.x1 = std::min<int32_t>(a.x1, p.x - 2);
                    a.y1 = std::min<int32_t>(a.y1, p.y - 2);
                    a.x2 = std::max<int32_t>(a.x2, p.x + 2);
                    a.y2 = std::max<int32_t>(a.y2, p.y + 2);
                }
        }
        // Scale numbers 1..9 sit below / right of the bar.
        for (int k = 1; k <= 9; k++) {
            const Pt p = point(k * 2 * STEPS, HALF + 16);
            char s[2] = {static_cast<char>('0' + k), 0};
            text(parent, std::min(p.x - 5, 626.0f), p.y - 9, s, &lv_font_montserrat_14, k >= 8 ? 0xc0392b : 0xffffff);
        }
    }

    Pt point(int i, float offset) const { return {mid[i].x + nrm[i].x * offset, mid[i].y + nrm[i].y * offset}; }

    void set(double rpm) {
        const int next = std::isnan(rpm) ? 0 : std::clamp<int>(std::ceil(rpm / TACH_MAX * SEGMENTS), 0, SEGMENTS);
        if (next == lit) return;
        // Redraw only the segments that changed (plus the old and new leading one).
        for (int s = std::max(std::min(lit, next) - 1, 0); s < std::max(lit, next); s++)
            lv_obj_invalidate_area(obj, &bounds[s]);
        lit = next;
    }

    static void draw(lv_event_t *e) {
        auto *t = static_cast<Tach *>(lv_event_get_user_data(e));
        lv_layer_t *layer = lv_event_get_layer(e);
        for (int s = 0; s < SEGMENTS; s++) {
            const lv_area_t &a = t->bounds[s], &clip = layer->_clip_area;
            if (a.x2 < clip.x1 || a.x1 > clip.x2 || a.y2 < clip.y1 || a.y1 > clip.y2) continue;
            const bool on = s < t->lit, lead = s == t->lit - 1, red = s >= REDLINE_SEG;
            const lv_color_t fill = hex(on ? (lead ? 0xffc87a : red ? 0xc8321e : 0xd9772f)
                                           : (red ? 0x2a0b08 : 0x140d08));
            const lv_color_t edge = hex(red ? 0x6e1d14 : 0x6b4526);
            const int first = s * STEPS, last = first + STEPS;
            auto quad = [&](Pt p, Pt q, Pt r, Pt u, lv_color_t c) {
                triangle(layer, p.x, p.y, q.x, q.y, r.x, r.y, c);
                triangle(layer, p.x, p.y, r.x, r.y, u.x, u.y, c);
                lv_draw_line_dsc_t join;
                lv_draw_line_dsc_init(&join);
                join.color = c;
                join.width = 2;
                join.p1 = {p.x, p.y};
                join.p2 = {r.x, r.y};
                lv_draw_line(layer, &join);
            };
            for (int i = first; i < last; i++) {
                // Edge colour first, then the fill inset by 2 px.
                quad(t->point(i, -HALF), t->point(i + 1, -HALF), t->point(i + 1, HALF), t->point(i, HALF), edge);
                Pt p = t->mid[i], q = t->mid[i + 1];
                const float n = std::hypot(q.x - p.x, q.y - p.y), ux = (q.x - p.x) / n, uy = (q.y - p.y) / n;
                const float in0 = i == first ? 2 : -0.5f, in1 = i == last - 1 ? 2 : -0.5f;
                auto shift = [&](Pt v, float d) { return Pt{v.x + ux * d, v.y + uy * d}; };
                quad(shift(t->point(i, -HALF + 2), in0), shift(t->point(i + 1, -HALF + 2), -in1),
                     shift(t->point(i + 1, HALF - 2), -in1), shift(t->point(i, HALF - 2), in0), fill);
            }
            if (!on) continue;
            // Dot-matrix texture.
            lv_draw_rect_dsc_t dot;
            lv_draw_rect_dsc_init(&dot);
            dot.bg_color = hex(0xffe0b8);
            dot.bg_opa = LV_OPA_50;
            for (int i = first; i < last; i++)
                for (int k = 0; k < 2; k++)
                    for (float o = -HALF + 6; o <= HALF - 6; o += 5) {
                        const Pt p = t->point(i, o), q = t->point(i + 1, o);
                        const float u = 0.25f + 0.5f * k;
                        const int32_t x = p.x + (q.x - p.x) * u, y = p.y + (q.y - p.y) * u;
                        const lv_area_t d = {x, y, x + 1, y + 1};
                        lv_draw_rect(layer, &dot, &d);
                    }
        }
    }
};

// ---------------------------------------------------------------- temperature card
struct Gauge {
    SevenSeg digits;
    lv_obj_t *marker;
    double lo, hi;

    void create(lv_obj_t *parent, int y, const char *title, uint32_t left, double min, double max) {
        lo = min; hi = max;
        lv_obj_t *card = box(parent, 596, y, 195, 104, 0x0c0c0c);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, hex(0x333333), 0);
        text(card, 11, 7, title, &lv_font_montserrat_14, 0xbbbbbb);
        digits.create(card, 85, 32, 3, 28, 46, 6, 7);
        lv_obj_t *track = box(card, 11, 88, 170, 5, left);
        lv_obj_set_style_bg_grad_color(track, hex(0xc0291c), 0);
        lv_obj_set_style_bg_grad_dir(track, LV_GRAD_DIR_HOR, 0);
        marker = box(card, 11, 84, 4, 13, 0xffffff);
    }
    void set(double v) {
        char s[8] = "---";
        if (!std::isnan(v)) snprintf(s, sizeof s, "%d", static_cast<int>(std::clamp(v, 0.0, 999.0)));
        digits.set(s);
        if (std::isnan(v)) { lv_obj_add_flag(marker, LV_OBJ_FLAG_HIDDEN); return; }
        lv_obj_remove_flag(marker, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_x(marker, 11 + static_cast<int>(166 * std::clamp((v - lo) / (hi - lo), 0.0, 1.0)));
    }
};

Tach tach;
SevenSeg gear, rpm;
Gauge exhaust, coolant;
lv_obj_t *fuel_text, *fuel_fill, *afr_text, *afr_fill, *afr_dot, *status_text, *status_dot;

lv_obj_t *new_screen() {
    lv_obj_t *s = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(s, hex(0x000000), 0);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    return s;
}

}  // namespace

void ui_splash() {
    lv_obj_t *s = new_screen();
    lv_obj_t *img = lv_image_create(s);
    lv_image_set_src(img, &logo_big);
    lv_obj_center(img);
    lv_screen_load(s);
}

void ui_dashboard() {
    lv_obj_t *s = new_screen();
    tach.create(s);

    // Fuel: small pump icon, percentage, bar.
    lv_obj_t *pump = box(s, 5, 11, 11, 16, 0x000000);
    lv_obj_set_style_border_width(pump, 2, 0);
    lv_obj_set_style_border_color(pump, hex(0xdddddd), 0);
    box(s, 3, 26, 15, 2, 0xdddddd);
    box(s, 18, 15, 2, 9, 0xdddddd);
    fuel_text = text(s, 90, 10, "--%", &lv_font_montserrat_18, 0xffffff);
    lv_obj_set_width(fuel_text, 77);
    lv_obj_set_style_text_align(fuel_text, LV_TEXT_ALIGN_RIGHT, 0);
    box(s, 3, 37, 164, 5, 0x333333);
    fuel_fill = box(s, 3, 37, 1, 5, 0xffffff);

    text(s, 3, 48, "AFR", &lv_font_montserrat_14, 0xbbbbbb);
    afr_text = text(s, 115, 45, "-.--", &lv_font_montserrat_18, 0xffffff);
    lv_obj_set_width(afr_text, 52);
    lv_obj_set_style_text_align(afr_text, LV_TEXT_ALIGN_RIGHT, 0);
    box(s, 3, 72, 164, 3, 0x6b3a14);
    afr_fill = box(s, 3, 72, 1, 3, 0x3b82d6);
    afr_dot = box(s, 3, 69, 9, 9, 0xffffff);
    lv_obj_set_style_radius(afr_dot, LV_RADIUS_CIRCLE, 0);

    lv_obj_t *img = lv_image_create(s);
    lv_image_set_src(img, &logo_small);
    lv_obj_set_pos(img, 250, 55);
    status_dot = box(s, 338, 71, 9, 9, 0x2ecc71);
    lv_obj_set_style_radius(status_dot, LV_RADIUS_CIRCLE, 0);
    status_text = text(s, 353, 67, "NO DATA", &lv_font_montserrat_14, 0xffffff);

    lv_obj_t *card = box(s, 644, 57, 147, 82, 0x0c0c0c);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, hex(0x333333), 0);
    rpm.create(card, 13, 10, 4, 24, 42, 5, 8);
    text(card, 103, 59, "RPM", &lv_font_montserrat_12, 0xbbbbbb);

    gear.create(s, 340, 205, 1, 116, 205, 25, 0);
    text(s, 372, 424, "GEAR", &lv_font_montserrat_18, 0xbbbbbb);
    for (int x = 150; x < 300; x += 7) box(s, x, 317, 4, 2, 0xdddddd);
    for (int x = 493; x < 580; x += 7) box(s, x, 317, 4, 2, 0xdddddd);

    exhaust.create(s, 238, "EXHAUST \xC2\xB0""C", 0x8a4a18, 0, 1000);
    coolant.create(s, 353, "COOLANT \xC2\xB0""C", 0x2476c8, 40, 120);

    lv_screen_load_anim(s, LV_SCR_LOAD_ANIM_NONE, 0, 0, true);  // deletes the splash
}

void ui_update(const Values &val) {
    char s[16];
    const double r = val.v[RPM], g = val.v[GEAR], f = val.v[FUEL], a = val.v[LAMBDA];

    tach.set(r);
    if (std::isnan(r)) rpm.set("----");
    else { snprintf(s, sizeof s, "%d", static_cast<int>(std::min(r, 9999.0))); rpm.set(s); }

    if (std::isnan(g)) gear.set("-");
    else if (g == 0) gear.set("0");  // neutral is shown as 0
    else { snprintf(s, sizeof s, "%d", static_cast<int>(g)); gear.set(s); }

    exhaust.set(val.v[EXHAUST]);
    coolant.set(val.v[COOLANT]);

    const double fp = std::isnan(f) ? 0 : std::clamp(f, 0.0, 100.0);
    if (std::isnan(f)) set_text(fuel_text, "--%");
    else { snprintf(s, sizeof s, "%d%%", static_cast<int>(fp)); set_text(fuel_text, s); }
    lv_obj_set_width(fuel_fill, static_cast<int>(164 * fp / 100));
    lv_obj_set_style_bg_color(fuel_fill, hex(fp < LOW_FUEL ? 0xe03020 : 0xffffff), 0);

    const int ax = std::isnan(a) ? 0 : static_cast<int>(155 * std::clamp((a - 0.8) / 0.4, 0.0, 1.0));
    if (std::isnan(a)) set_text(afr_text, "-.--");
    else { snprintf(s, sizeof s, "%.2f", a); set_text(afr_text, s); }
    lv_obj_set_width(afr_fill, ax + 1);
    lv_obj_set_x(afr_dot, 3 + ax);

    bool any = false;
    for (double x : val.v) any = any || !std::isnan(x);
    const bool low = !std::isnan(f) && f < LOW_FUEL;
    const bool no_engine = std::isnan(r);
    set_text(status_text, !any || no_engine ? "NO DATA" : low ? "LOW FUEL" : "RUNNING");
    lv_obj_set_style_bg_color(status_dot, hex(!any || no_engine || low ? 0xe03020 : 0x2ecc71), 0);
}
