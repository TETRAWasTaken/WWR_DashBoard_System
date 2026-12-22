#include "wwr/cluster_widgets.h"
#include "wwr/gfx.h"

#include <SDL2/SDL_image.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ===========================================================================
 *            High-Contrast Tabular Bold TrueType Digit Renderer
 * =========================================================================== */

#define MAX_DIGIT_CACHE 192

typedef struct {
    char ch;
    int pt_size;
    uint32_t rgba;
    int tex_w;
    int tex_h;
    SDL_Texture *tex;
} DigitGlyphEntry;

static DigitGlyphEntry g_digit_cache[MAX_DIGIT_CACHE];
static int g_digit_cache_count = 0;

void vector_digit_cache_shutdown(void)
{
    for (int i = 0; i < g_digit_cache_count; ++i) {
        if (g_digit_cache[i].tex) {
            SDL_DestroyTexture(g_digit_cache[i].tex);
            g_digit_cache[i].tex = NULL;
        }
    }
    g_digit_cache_count = 0;
}

static inline uint32_t pack_rgba(SDL_Color c)
{
    return ((uint32_t)c.r << 24) | ((uint32_t)c.g << 16) | ((uint32_t)c.b << 8) | (uint32_t)c.a;
}

static SDL_Texture *get_or_render_digit_glyph(SDL_Renderer *renderer, char ch,
                                              int pt_size, SDL_Color color,
                                              int *out_w, int *out_h)
{
    uint32_t rgba = pack_rgba(color);
    for (int i = 0; i < g_digit_cache_count; ++i) {
        DigitGlyphEntry *e = &g_digit_cache[i];
        if (e->ch == ch && e->pt_size == pt_size && e->rgba == rgba) {
            *out_w = e->tex_w;
            *out_h = e->tex_h;
            return e->tex;
        }
    }

    TTF_Font *font = gfx_get_font(pt_size, true);
    if (!font) return NULL;

    char str[2] = { ch, '\0' };
    SDL_Surface *surf = TTF_RenderUTF8_Blended(font, str, color);
    if (!surf) return NULL;

    SDL_Texture *tex = SDL_CreateTextureFromSurface(renderer, surf);
    int tw = surf->w;
    int th = surf->h;
    SDL_FreeSurface(surf);
    if (!tex) return NULL;

    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);

    if (g_digit_cache_count < MAX_DIGIT_CACHE) {
        g_digit_cache[g_digit_cache_count++] = (DigitGlyphEntry){
            .ch = ch, .pt_size = pt_size, .rgba = rgba,
            .tex_w = tw, .tex_h = th, .tex = tex
        };
    }

    *out_w = tw;
    *out_h = th;
    return tex;
}

void draw_vector_digits(SDL_Renderer *renderer, SDL_Rect rect, const char *text,
                        SDL_Color color, VectorAlign align, float thickness_ratio,
                        bool has_dim_inactive, SDL_Color dim_inactive)
{
    (void)thickness_ratio;
    (void)has_dim_inactive;
    (void)dim_inactive;

    if (!renderer || !text || text[0] == '\0' || rect.w <= 0 || rect.h <= 0) return;

    int len = (int)strlen(text);
    if (len > 32) len = 32;

    /* Pick bold font size matched to rect height, shrinking if text is wider than rect.w */
    int pt_size = (int)lroundf((float)rect.h * 0.88f);
    if (pt_size < 10) pt_size = 10;

    TTF_Font *font = gfx_get_font(pt_size, true);
    if (!font) return;

    int zero_w = 0, zero_h = 0;
    TTF_SizeUTF8(font, "0", &zero_w, &zero_h);
    if (zero_w < 4) zero_w = pt_size / 2;

    int cell_widths[32];
    int total_w = 0;
    for (int i = 0; i < len; ++i) {
        char ch = text[i];
        if (ch >= '0' && ch <= '9') {
            /* Tabular fixed cell width so numbers stay rock-steady as digits change */
            cell_widths[i] = zero_w;
        } else {
            char one[2] = { ch, '\0' };
            int cw = 0, ch_h = 0;
            TTF_SizeUTF8(font, one, &cw, &ch_h);
            cell_widths[i] = (cw > 0) ? cw : (zero_w / 2);
        }
        total_w += cell_widths[i];
    }

    if (total_w > rect.w && total_w > 0) {
        float scale = (float)rect.w / (float)total_w;
        pt_size = (int)floorf((float)pt_size * scale);
        if (pt_size < 8) pt_size = 8;
        font = gfx_get_font(pt_size, true);
        if (!font) return;
        TTF_SizeUTF8(font, "0", &zero_w, &zero_h);
        if (zero_w < 4) zero_w = pt_size / 2;

        total_w = 0;
        for (int i = 0; i < len; ++i) {
            char ch = text[i];
            if (ch >= '0' && ch <= '9') {
                cell_widths[i] = zero_w;
            } else {
                char one[2] = { ch, '\0' };
                int cw = 0, ch_h = 0;
                TTF_SizeUTF8(font, one, &cw, &ch_h);
                cell_widths[i] = (cw > 0) ? cw : (zero_w / 2);
            }
            total_w += cell_widths[i];
        }
    }

    int cx;
    if (align == ALIGN_H_RIGHT) {
        cx = rect.x + rect.w - total_w;
    } else if (align == ALIGN_H_LEFT) {
        cx = rect.x;
    } else {
        cx = rect.x + (rect.w - total_w) / 2;
    }

    for (int i = 0; i < len; ++i) {
        int gw = 0, gh = 0;
        SDL_Texture *gtex = get_or_render_digit_glyph(renderer, text[i], pt_size, color, &gw, &gh);
        if (gtex) {
            SDL_Rect dst = {
                cx + (cell_widths[i] - gw) / 2,
                rect.y + (rect.h - gh) / 2,
                gw,
                gh
            };
            SDL_RenderCopy(renderer, gtex, NULL, &dst);

            if (g_digit_cache_count >= MAX_DIGIT_CACHE) {
                bool cached = false;
                for (int k = 0; k < MAX_DIGIT_CACHE; ++k) {
                    if (g_digit_cache[k].tex == gtex) { cached = true; break; }
                }
                if (!cached) SDL_DestroyTexture(gtex);
            }
        }
        cx += cell_widths[i];
    }
}

/* ===========================================================================
 *                     TrackClusterWidget Geometry & Cache
 * =========================================================================== */

static GfxPoint lerp_pt(GfxPoint a, GfxPoint b, float t)
{
    return (GfxPoint){ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
}

static GfxPoint cubic_pt(GfxPoint p0, GfxPoint p1, GfxPoint p2, GfxPoint p3, float t)
{
    float u = 1.0f - t;
    float u2 = u * u;
    float t2 = t * t;
    return (GfxPoint){
        u2 * u * p0.x + 3.0f * u2 * t * p1.x + 3.0f * u * t2 * p2.x + t2 * t * p3.x,
        u2 * u * p0.y + 3.0f * u2 * t * p1.y + 3.0f * u * t2 * p2.y + t2 * t * p3.y
    };
}

static GfxPoint eval_tach_raw(float u)
{
    /* Indian FTR-style bottom-left -> bottom-right curve -> right-vertical sweep:
     *   0.00..0.60: bottom horizontal (34,444) -> (676,444)
     *   0.60..0.74: smooth bottom-right cubic corner -> (754,366)
     *   0.74..1.00: vertical climb up right edge -> (754,114)
     */
    const GfxPoint p_start      = { 34.0f, 444.0f };
    const GfxPoint p_horiz_end  = { 676.0f, 444.0f };
    const GfxPoint p_c1         = { 734.0f, 444.0f };
    const GfxPoint p_c2         = { 754.0f, 424.0f };
    const GfxPoint p_vert_start = { 754.0f, 366.0f };
    const GfxPoint p_vert_end   = { 754.0f, 114.0f };

    if (u < 0.60f) {
        return lerp_pt(p_start, p_horiz_end, u / 0.60f);
    }
    if (u < 0.74f) {
        return cubic_pt(p_horiz_end, p_c1, p_c2, p_vert_start, (u - 0.60f) / 0.14f);
    }
    return lerp_pt(p_vert_start, p_vert_end, (u - 0.74f) / 0.26f);
}

#define SPINE_SAMPLES 401

typedef struct {
    GfxPoint spine[SPINE_SAMPLES];
    float lengths[SPINE_SAMPLES];
    float total_len;
} TachSpine;

static void build_tach_spine(TachSpine *sp)
{
    sp->lengths[0] = 0.0f;
    for (int i = 0; i < SPINE_SAMPLES; ++i) {
        sp->spine[i] = eval_tach_raw((float)i / (float)(SPINE_SAMPLES - 1));
        if (i > 0) {
            float dx = sp->spine[i].x - sp->spine[i - 1].x;
            float dy = sp->spine[i].y - sp->spine[i - 1].y;
            sp->lengths[i] = sp->lengths[i - 1] + sqrtf(dx * dx + dy * dy);
        }
    }
    sp->total_len = sp->lengths[SPINE_SAMPLES - 1];
}

static void spine_point_at_s(const TachSpine *sp, float s_norm, GfxPoint *out_pt,
                             GfxPoint *out_n, GfxPoint *out_t)
{
    if (s_norm < 0.0f) s_norm = 0.0f;
    if (s_norm > 1.0f) s_norm = 1.0f;
    float target = s_norm * sp->total_len;

    int idx = 1;
    while (idx < SPINE_SAMPLES - 1 && sp->lengths[idx] < target) {
        idx++;
    }
    float seg_len = fmaxf(1e-6f, sp->lengths[idx] - sp->lengths[idx - 1]);
    float alpha = (target - sp->lengths[idx - 1]) / seg_len;
    *out_pt = lerp_pt(sp->spine[idx - 1], sp->spine[idx], alpha);

    int i0 = (idx - 4 > 0) ? idx - 4 : 0;
    int i1 = (idx + 4 < SPINE_SAMPLES - 1) ? idx + 4 : SPINE_SAMPLES - 1;
    float tx = sp->spine[i1].x - sp->spine[i0].x;
    float ty = sp->spine[i1].y - sp->spine[i0].y;
    float mag = fmaxf(1e-6f, sqrtf(tx * tx + ty * ty));
    tx /= mag;
    ty /= mag;
    if (out_t) *out_t = (GfxPoint){ tx, ty };
    /* Inward normal: +90 deg CCW in screen coords -> points UP on bottom, LEFT on right */
    *out_n = (GfxPoint){ ty, -tx };
}

static SDL_Texture *render_segment_texture(SDL_Renderer *renderer,
                                           const GfxPoint *local_pts, int count,
                                           SDL_Rect bbox,
                                           SDL_Color fill_col, SDL_Color border_col,
                                           float border_w)
{
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(
        0, bbox.w, bbox.h, 32, SDL_PIXELFORMAT_RGBA32);
    if (!surf) return NULL;
    gfx_surf_clear(surf, (SDL_Color){ 0, 0, 0, 0 });

    gfx_surf_fill_polygon_aa(surf, local_pts, count, fill_col);
    for (int i = 0; i < count; ++i) {
        int j = (i + 1) % count;
        gfx_surf_draw_line_aa(surf, local_pts[i].x, local_pts[i].y,
                              local_pts[j].x, local_pts[j].y, border_w, border_col);
    }

    SDL_Texture *tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_FreeSurface(surf);
    if (tex) {
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    }
    return tex;
}

static void build_tach_geometry(TrackClusterWidget *w, SDL_Renderer *renderer)
{
    TachSpine sp;
    build_tach_spine(&sp);

    const float redline_s = (float)REDLINE_RPM / (float)MAX_RPM;

    /* 1. Outer baseline rail + angled Indian FTR major/minor ticks on 800x480 overlay */
    SDL_Surface *rails_surf = SDL_CreateRGBSurfaceWithFormat(0, 800, 480, 32, SDL_PIXELFORMAT_RGBA32);
    if (rails_surf) {
        gfx_surf_clear(rails_surf, (SDL_Color){ 0, 0, 0, 0 });

        GfxPoint prev_outer = {0};
        for (int i = 0; i <= 180; ++i) {
            float sk = (float)i / 180.0f;
            GfxPoint c, n, t;
            spine_point_at_s(&sp, sk, &c, &n, &t);
            GfxPoint cur_outer = { c.x - n.x * 5.0f, c.y - n.y * 5.0f };
            if (i > 0) {
                SDL_Color rail_col = (sk > redline_s)
                    ? (SDL_Color){ 225, 48, 42, 245 }
                    : (SDL_Color){ 175, 180, 190, 235 };
                gfx_surf_draw_line_aa(rails_surf, prev_outer.x, prev_outer.y,
                                      cur_outer.x, cur_outer.y, 1.7f, rail_col);
            }
            prev_outer = cur_outer;
        }

        /* Major ticks at 0..9 (every 1000 RPM) and minor ticks at 0.5..8.5 */
        for (int seg = 0; seg <= TRACK_NUM_SEGMENTS; ++seg) {
            float sk = (float)seg / (float)TRACK_NUM_SEGMENTS;
            GfxPoint c, n, t;
            spine_point_at_s(&sp, sk, &c, &n, &t);
            bool is_major = (seg % 2 == 0);
            bool is_red = (sk > redline_s + 1e-4f);

            float out_off = -5.0f;
            float in_off = is_major ? 8.5f : 2.5f;
            float slant = is_major ? 4.5f : 2.0f;

            GfxPoint p0 = { c.x + n.x * out_off, c.y + n.y * out_off };
            GfxPoint p1 = { c.x + n.x * in_off + t.x * slant, c.y + n.y * in_off + t.y * slant };

            SDL_Color tick_col = is_red
                ? (SDL_Color){ 235, 52, 46, 255 }
                : (is_major ? (SDL_Color){ 235, 238, 245, 255 } : (SDL_Color){ 145, 150, 160, 210 });
            gfx_surf_draw_line_aa(rails_surf, p0.x, p0.y, p1.x, p1.y,
                                  is_major ? 2.0f : 1.3f, tick_col);

            if (is_major) {
                int num = seg / 2;
                if (num >= 0 && num <= 9) {
                    float lbl_dist = 20.5f;
                    w->labels[num].num = num;
                    w->labels[num].x = c.x + n.x * lbl_dist + t.x * 2.5f;
                    w->labels[num].y = c.y + n.y * lbl_dist + t.y * 2.5f;
                    w->labels[num].is_redline = is_red;
                }
            }
        }

        w->rails_tex = SDL_CreateTextureFromSurface(renderer, rails_surf);
        if (w->rails_tex) {
            SDL_SetTextureBlendMode(w->rails_tex, SDL_BLENDMODE_BLEND);
        }
        SDL_FreeSurface(rails_surf);
    }

    /* 2. Build 18 sleek curved ribbon segments sitting cleanly along the track */
    const float gap_s = 0.0035f;
    const float seg_span = 1.0f / (float)TRACK_NUM_SEGMENTS;
    const float off_bot = -3.0f;
    const float off_top = 8.0f;

    for (int seg = 0; seg < TRACK_NUM_SEGMENTS; ++seg) {
        float s0 = (float)seg * seg_span + (seg > 0 ? gap_s * 0.5f : 0.0f);
        float s1 = (float)(seg + 1) * seg_span - (seg < TRACK_NUM_SEGMENTS - 1 ? gap_s * 0.5f : 0.0f);
        int sub_steps = (s0 < 0.78f && s1 > 0.56f) ? 8 : 2;

        GfxPoint poly[TRACK_MAX_POLY_PTS];
        int pcount = 0;
        GfxPoint bot_pts[12];
        int bcount = 0;

        for (int k = 0; k <= sub_steps; ++k) {
            float sk = s0 + (s1 - s0) * ((float)k / (float)sub_steps);
            GfxPoint c, n, t;
            spine_point_at_s(&sp, sk, &c, &n, &t);
            /* Slanted ends matching the Indian FTR tick slant */
            float slant_top = 3.5f;
            poly[pcount++] = (GfxPoint){ c.x + n.x * off_top + t.x * slant_top,
                                         c.y + n.y * off_top + t.y * slant_top };
            bot_pts[bcount++] = (GfxPoint){ c.x + n.x * off_bot, c.y + n.y * off_bot };
        }
        for (int k = bcount - 1; k >= 0; --k) {
            poly[pcount++] = bot_pts[k];
        }

        float seg_end_rpm = (float)(seg + 1) * ((float)MAX_RPM / (float)TRACK_NUM_SEGMENTS);
        bool is_redline = (seg_end_rpm > (float)REDLINE_RPM);

        float minx = poly[0].x, maxx = poly[0].x;
        float miny = poly[0].y, maxy = poly[0].y;
        for (int i = 1; i < pcount; ++i) {
            if (poly[i].x < minx) minx = poly[i].x;
            if (poly[i].x > maxx) maxx = poly[i].x;
            if (poly[i].y < miny) miny = poly[i].y;
            if (poly[i].y > maxy) maxy = poly[i].y;
        }
        int pad = 3;
        SDL_Rect bbox = {
            (int)floorf(minx) - pad,
            (int)floorf(miny) - pad,
            (int)ceilf(maxx - minx) + pad * 2 + 1,
            (int)ceilf(maxy - miny) + pad * 2 + 1
        };

        GfxPoint local_pts[TRACK_MAX_POLY_PTS];
        for (int i = 0; i < pcount; ++i) {
            local_pts[i].x = poly[i].x - (float)bbox.x;
            local_pts[i].y = poly[i].y - (float)bbox.y;
        }

        TachSegment *ts = &w->segments[seg];
        ts->bbox = bbox;
        ts->is_redline = is_redline;

        ts->tex_unlit = render_segment_texture(
            renderer, local_pts, pcount, bbox,
            is_redline ? (SDL_Color){ 24, 10, 10, 190 } : (SDL_Color){ 16, 18, 24, 180 },
            is_redline ? (SDL_Color){ 95, 28, 28, 170 } : (SDL_Color){ 42, 46, 56, 170 },
            0.9f
        );

        ts->tex_lit = render_segment_texture(
            renderer, local_pts, pcount, bbox,
            is_redline ? (SDL_Color){ 225, 42, 36, 225 } : (SDL_Color){ 68, 148, 225, 210 },
            is_redline ? (SDL_Color){ 255, 110, 95, 245 } : (SDL_Color){ 165, 215, 255, 235 },
            1.1f
        );

        ts->tex_tip = render_segment_texture(
            renderer, local_pts, pcount, bbox,
            is_redline ? (SDL_Color){ 255, 70, 55, 250 } : (SDL_Color){ 235, 246, 255, 250 },
            (SDL_Color){ 255, 255, 255, 255 },
            1.6f
        );

        ts->tex_shift = render_segment_texture(
            renderer, local_pts, pcount, bbox,
            (SDL_Color){ 245, 55, 45, 235 },
            (SDL_Color){ 255, 225, 215, 255 },
            1.5f
        );
    }
}

void track_cluster_init(TrackClusterWidget *w, SDL_Renderer *renderer, const char *logo_path)
{
    memset(w, 0, sizeof(*w));
    snprintf(w->gear, sizeof(w->gear), "N");
    w->fuel = (double)MAX_FUEL;
    w->lambda_val = 1.0;

    if (logo_path && logo_path[0] != '\0') {
        SDL_Surface *surf = IMG_Load(logo_path);
        if (surf) {
            w->logo_h = 28;
            w->logo_w = (surf->h > 0) ? (int)lround((double)surf->w * 28.0 / (double)surf->h) : 28;
            w->logo_tex = SDL_CreateTextureFromSurface(renderer, surf);
            if (w->logo_tex) {
                SDL_SetTextureScaleMode(w->logo_tex, SDL_ScaleModeBest);
            }
            SDL_FreeSurface(surf);
        } else {
            fprintf(stderr, "Warning: Logo file not found or unreadable: %s\n", logo_path);
        }
    }

    build_tach_geometry(w, renderer);
    w->initialized = true;
}

void track_cluster_set_shift_flash(TrackClusterWidget *w, bool flash_on)
{
    if (!w) return;
    w->shift_flash_on = flash_on;
}

void track_cluster_set_state(TrackClusterWidget *w,
                             double rpm, const char *gear,
                             bool has_coolant, double coolant,
                             bool has_exhaust_temp, double exhaust_temp,
                             double fuel, double lambda_val,
                             bool low_fuel, bool is_calibrating)
{
    if (!w) return;
    if (rpm < 0.0) rpm = 0.0;
    if (rpm > (double)MAX_RPM) rpm = (double)MAX_RPM;
    w->rpm = rpm;

    snprintf(w->gear, sizeof(w->gear), "%.*s", (int)(sizeof(w->gear) - 1), gear ? gear : "N");
    w->has_coolant = has_coolant;
    w->coolant = coolant;
    w->has_exhaust_temp = has_exhaust_temp;
    w->exhaust_temp = exhaust_temp;

    if (fuel < 0.0) fuel = 0.0;
    if (fuel > 100.0) fuel = 100.0;
    w->fuel = fuel;

    if (lambda_val < 0.5) lambda_val = 0.5;
    if (lambda_val > 2.0) lambda_val = 2.0;
    w->lambda_val = lambda_val;

    w->low_fuel = low_fuel;
    w->is_calibrating = is_calibrating;
}

static void draw_top_left_bars(const TrackClusterWidget *w, SDL_Renderer *renderer)
{
    /* --- Fuel Bar (Top-Left Row 1) --- */
    SDL_SetRenderDrawColor(renderer, 210, 210, 210, 255);
    SDL_Rect pump_body = { 22, 20, 11, 15 };
    SDL_RenderDrawRect(renderer, &pump_body);
    SDL_Rect pump_win = { 24, 22, 7, 5 };
    SDL_RenderDrawRect(renderer, &pump_win);
    SDL_RenderDrawLine(renderer, 33, 24, 36, 26);
    SDL_RenderDrawLine(renderer, 36, 26, 36, 33);
    SDL_RenderDrawLine(renderer, 20, 35, 35, 35);

    SDL_Color fuel_col = w->low_fuel ? (SDL_Color){ 235, 60, 50, 255 }
                                     : (SDL_Color){ 245, 245, 245, 255 };
    char fuel_txt[16];
    snprintf(fuel_txt, sizeof(fuel_txt), "%d%%", (int)llround(w->fuel));
    TTF_Font *val_font = gfx_get_font(16, true);
    gfx_draw_text(renderer, val_font, fuel_txt, fuel_col,
                  (SDL_Rect){ 42, 16, 138, 22 }, GFX_ALIGN_RIGHT, true);

    /* Track + 20% red marker + fill */
    SDL_SetRenderDrawColor(renderer, 42, 42, 42, 255);
    SDL_Rect bar_rect = { 22, 41, 158, 6 };
    SDL_RenderFillRect(renderer, &bar_rect);

    SDL_SetRenderDrawColor(renderer, 215, 45, 45, 255);
    SDL_Rect low_mark = { 22, 48, 30, 2 };
    SDL_RenderFillRect(renderer, &low_mark);

    int fill_w = (int)lround((double)bar_rect.w * (w->fuel / 100.0));
    if (fill_w > 0) {
        SDL_SetRenderDrawColor(renderer, fuel_col.r, fuel_col.g, fuel_col.b, fuel_col.a);
        SDL_Rect f = { bar_rect.x, bar_rect.y, fill_w, bar_rect.h };
        SDL_RenderFillRect(renderer, &f);
    }

    /* --- Lambda / AFR Bar (Top-Left Row 2) --- */
    TTF_Font *afr_lbl_font = gfx_get_font(13, true);
    gfx_draw_text(renderer, afr_lbl_font, "AFR", (SDL_Color){ 210, 210, 210, 255 },
                  (SDL_Rect){ 22, 57, 42, 20 }, GFX_ALIGN_LEFT, true);

    char lam_txt[16];
    snprintf(lam_txt, sizeof(lam_txt), "%.2f", w->lambda_val);
    gfx_draw_text(renderer, val_font, lam_txt, (SDL_Color){ 245, 245, 245, 255 },
                  (SDL_Rect){ 62, 56, 118, 22 }, GFX_ALIGN_RIGHT, true);

    SDL_SetRenderDrawColor(renderer, 42, 42, 42, 255);
    SDL_Rect l_rect = { 22, 81, 158, 6 };
    SDL_RenderFillRect(renderer, &l_rect);

    SDL_SetRenderDrawColor(renderer, 45, 145, 235, 255);
    SDL_Rect blue_mark = { 22, 88, 26, 2 };
    SDL_RenderFillRect(renderer, &blue_mark);

    SDL_SetRenderDrawColor(renderer, 232, 116, 36, 255);
    SDL_Rect orange_mark = { 154, 88, 26, 2 };
    SDL_RenderFillRect(renderer, &orange_mark);

    double ratio = (w->lambda_val - 0.80) / 0.40;
    if (ratio < 0.0) ratio = 0.0;
    if (ratio > 1.0) ratio = 1.0;
    int marker_x = l_rect.x + (int)lround(ratio * (double)(l_rect.w - 6));

    SDL_SetRenderDrawColor(renderer, 245, 245, 245, 255);
    SDL_Rect l_fill = { l_rect.x, l_rect.y, marker_x - l_rect.x + 6, l_rect.h };
    SDL_RenderFillRect(renderer, &l_fill);

    SDL_SetRenderDrawColor(renderer, 255, 148, 54, 255);
    SDL_Rect l_tick = { marker_x, l_rect.y - 1, 6, l_rect.h + 2 };
    SDL_RenderFillRect(renderer, &l_tick);
}

static void draw_top_center_header(const TrackClusterWidget *w, SDL_Renderer *renderer)
{
    int badge_x;
    if (w->logo_tex) {
        SDL_Rect ldst = { 268, 18, w->logo_w, w->logo_h };
        SDL_RenderCopy(renderer, w->logo_tex, NULL, &ldst);
        badge_x = 276 + w->logo_w;
    } else {
        TTF_Font *wwr_font = gfx_get_font(16, true);
        gfx_draw_text(renderer, wwr_font, "WWR", (SDL_Color){ 232, 116, 36, 255 },
                      (SDL_Rect){ 268, 18, 52, 28 }, GFX_ALIGN_LEFT, true);
        badge_x = 324;
    }

    const char *badge_text;
    SDL_Color dot_color;
    if (w->is_calibrating) {
        badge_text = "CALIBRATING";
        dot_color = (SDL_Color){ 255, 175, 45, 255 };
    } else if (w->low_fuel) {
        badge_text = "LOW FUEL";
        dot_color = (SDL_Color){ 235, 55, 50, 255 };
    } else {
        badge_text = "RUNNING";
        dot_color = (SDL_Color){ 46, 204, 113, 255 };
    }

    /* Filled 9px dot */
    SDL_SetRenderDrawColor(renderer, dot_color.r, dot_color.g, dot_color.b, dot_color.a);
    int dcx = badge_x + 6;
    int dcy = 32;
    for (int dy = -4; dy <= 4; ++dy) {
        int span = (int)floor(sqrt(20.25 - (double)(dy * dy)));
        SDL_RenderDrawLine(renderer, dcx - span, dcy + dy, dcx + span, dcy + dy);
    }

    SDL_Color txt_col = w->low_fuel ? dot_color : (SDL_Color){ 210, 210, 210, 255 };
    TTF_Font *badge_font = gfx_get_font(13, true);
    gfx_draw_text(renderer, badge_font, badge_text, txt_col,
                  (SDL_Rect){ badge_x + 16, 20, 160, 24 }, GFX_ALIGN_LEFT, true);
}

static void draw_tachometer(const TrackClusterWidget *w, SDL_Renderer *renderer)
{
    bool shift_active = (!w->is_calibrating && w->rpm >= (double)SHIFT_RPM && w->shift_flash_on);
    double rpm_per_seg = (double)MAX_RPM / (double)TRACK_NUM_SEGMENTS;
    double active_float = w->rpm / rpm_per_seg;

    for (int idx = 0; idx < TRACK_NUM_SEGMENTS; ++idx) {
        const TachSegment *ts = &w->segments[idx];
        bool lit = (active_float > (double)idx);
        bool is_tip = lit && (active_float <= (double)(idx + 1));

        SDL_Texture *tex = ts->tex_unlit;
        if (lit) {
            if (shift_active) tex = ts->tex_shift;
            else if (is_tip)  tex = ts->tex_tip;
            else              tex = ts->tex_lit;
        }
        if (tex) {
            SDL_RenderCopy(renderer, tex, NULL, &ts->bbox);
        }
    }

    /* Draw baseline rail & slanted ticks on top of segments like Indian FTR gauge */
    if (w->rails_tex) {
        SDL_RenderCopy(renderer, w->rails_tex, NULL, NULL);
    }

    TTF_Font *num_font = gfx_get_font(14, true);
    for (int num = 0; num <= 9; ++num) {
        const TachLabel *lbl = &w->labels[num];
        bool lit = (w->rpm >= (double)(num * 1000));
        SDL_Color num_col;
        if (lbl->is_redline && lit)  num_col = (SDL_Color){ 255, 90, 80, 255 };
        else if (lbl->is_redline)    num_col = (SDL_Color){ 205, 52, 48, 255 };
        else if (lit)                num_col = (SDL_Color){ 255, 255, 255, 255 };
        else                         num_col = (SDL_Color){ 195, 200, 210, 255 };

        char nbuf[8];
        snprintf(nbuf, sizeof(nbuf), "%d", num);
        SDL_Rect nbox = { (int)lroundf(lbl->x) - 12, (int)lroundf(lbl->y) - 10, 24, 20 };
        gfx_draw_text(renderer, num_font, nbuf, num_col, nbox, GFX_ALIGN_CENTER, true);
    }
}

static void draw_top_right_rpm_box(const TrackClusterWidget *w, SDL_Renderer *renderer)
{
    SDL_Rect box = { 638, 18, 144, 78 };
    bool shift_flash = (!w->is_calibrating && w->rpm >= (double)SHIFT_RPM && w->shift_flash_on);

    SDL_Color border = shift_flash ? (SDL_Color){ 235, 55, 50, 255 } : (SDL_Color){ 58, 58, 58, 255 };
    SDL_Color fill = shift_flash ? (SDL_Color){ 45, 10, 10, 255 } : (SDL_Color){ 10, 10, 10, 255 };

    gfx_draw_rounded_rect(renderer, box, 3, fill);
    gfx_draw_rounded_rect_outline(renderer, box, 3, 1, border);

    char rpm_buf[16];
    snprintf(rpm_buf, sizeof(rpm_buf), "%d", (int)llround(w->rpm));
    draw_vector_digits(renderer, (SDL_Rect){ 646, 25, 128, 42 }, rpm_buf,
                       (SDL_Color){ 255, 255, 255, 255 }, ALIGN_H_RIGHT, 0.16f,
                       false, (SDL_Color){ 0, 0, 0, 0 });

    TTF_Font *lbl_font = gfx_get_font(13, true);
    gfx_draw_text(renderer, lbl_font, "RPM", (SDL_Color){ 175, 175, 175, 255 },
                  (SDL_Rect){ 646, 70, 128, 20 }, GFX_ALIGN_RIGHT, true);
}

static void draw_dotted_leader(SDL_Renderer *renderer, int x1, int x2, int y)
{
    SDL_SetRenderDrawColor(renderer, 180, 180, 180, 255);
    for (int x = x1; x <= x2; x += 6) {
        SDL_Rect d = { x, y - 1, 2, 2 };
        SDL_RenderFillRect(renderer, &d);
    }
}

static void draw_center_gear(const TrackClusterWidget *w, SDL_Renderer *renderer)
{
    draw_dotted_leader(renderer, 218, 306, 286);
    draw_dotted_leader(renderer, 494, 700, 286);

    SDL_Color gear_col;
    if (!w->is_calibrating && w->rpm >= (double)SHIFT_RPM) {
        gear_col = w->shift_flash_on ? (SDL_Color){ 255, 72, 32, 255 }
                                     : (SDL_Color){ 255, 170, 55, 255 };
    } else if (!w->is_calibrating && w->rpm >= (double)REDLINE_RPM) {
        gear_col = w->shift_flash_on ? (SDL_Color){ 255, 120, 32, 255 }
                                     : (SDL_Color){ 255, 255, 255, 255 };
    } else {
        gear_col = (SDL_Color){ 255, 255, 255, 255 };
    }

    draw_vector_digits(renderer, (SDL_Rect){ 315, 166, 170, 206 }, w->gear,
                       gear_col, ALIGN_H_CENTER, 0.17f,
                       true, (SDL_Color){ 255, 255, 255, 8 });

    TTF_Font *gear_font = gfx_get_font(17, true);
    gfx_draw_text(renderer, gear_font, "GEAR", (SDL_Color){ 170, 170, 170, 255 },
                  (SDL_Rect){ 330, 382, 140, 24 }, GFX_ALIGN_CENTER, true);
}

static void draw_gradient_bar(SDL_Renderer *renderer, SDL_Rect r,
                              SDL_Color c0, SDL_Color c1, SDL_Color c2, float mid_stop)
{
    for (int i = 0; i < r.w; ++i) {
        float t = (r.w > 1) ? ((float)i / (float)(r.w - 1)) : 0.0f;
        SDL_Color a, b;
        float u;
        if (t <= mid_stop) {
            a = c0; b = c1;
            u = (mid_stop > 0.0f) ? (t / mid_stop) : 0.0f;
        } else {
            a = c1; b = c2;
            u = (mid_stop < 1.0f) ? ((t - mid_stop) / (1.0f - mid_stop)) : 1.0f;
        }
        uint8_t rr = (uint8_t)lroundf((float)a.r + ((float)b.r - (float)a.r) * u);
        uint8_t gg = (uint8_t)lroundf((float)a.g + ((float)b.g - (float)a.g) * u);
        uint8_t bb = (uint8_t)lroundf((float)a.b + ((float)b.b - (float)a.b) * u);
        SDL_SetRenderDrawColor(renderer, rr, gg, bb, 255);
        SDL_RenderDrawLine(renderer, r.x + i, r.y, r.x + i, r.y + r.h - 1);
    }
}

static void draw_right_temps(const TrackClusterWidget *w, SDL_Renderer *renderer)
{
    const int cell_x = 22;
    const int cell_w = 186;
    TTF_Font *lbl_font = gfx_get_font(12, true);

    /* --- Row 1: Exhaust Temp Cell --- */
    bool ex_hot = (w->has_exhaust_temp && w->exhaust_temp >= 850.0);
    SDL_Rect ex_cell = { cell_x, 184, cell_w, 102 };
    gfx_draw_rounded_rect(renderer, ex_cell, 3,
                          ex_hot ? (SDL_Color){ 26, 10, 6, 255 } : (SDL_Color){ 8, 8, 8, 255 });
    gfx_draw_rounded_rect_outline(renderer, ex_cell, 3, 1,
                                  ex_hot ? (SDL_Color){ 180, 70, 35, 255 } : (SDL_Color){ 42, 42, 42, 255 });

    gfx_draw_text(renderer, lbl_font, "EXHAUST \xC2\xB0" "C",
                  ex_hot ? (SDL_Color){ 232, 116, 36, 255 } : (SDL_Color){ 155, 155, 155, 255 },
                  (SDL_Rect){ cell_x + 12, 192, cell_w - 24, 16 }, GFX_ALIGN_LEFT, true);

    char ex_str[16];
    if (!w->has_exhaust_temp) {
        snprintf(ex_str, sizeof(ex_str), "--");
    } else {
        snprintf(ex_str, sizeof(ex_str), "%d", (int)llround(w->exhaust_temp));
    }
    SDL_Color ex_col = ex_hot ? (SDL_Color){ 255, 95, 55, 255 } : (SDL_Color){ 255, 255, 255, 255 };
    draw_vector_digits(renderer, (SDL_Rect){ cell_x + 14, 216, cell_w - 28, 42 }, ex_str,
                       ex_col, ALIGN_H_RIGHT, 0.16f, true, (SDL_Color){ 255, 255, 255, 8 });

    SDL_Rect ex_bar = { cell_x + 12, 270, cell_w - 24, 5 };
    draw_gradient_bar(renderer, ex_bar,
                      (SDL_Color){ 75, 75, 75, 255 },
                      (SDL_Color){ 232, 116, 36, 255 },
                      (SDL_Color){ 225, 45, 45, 255 }, 0.65f);
    if (w->has_exhaust_temp) {
        double ex_ratio = (w->exhaust_temp - 200.0) / 800.0;
        if (ex_ratio < 0.0) ex_ratio = 0.0;
        if (ex_ratio > 1.0) ex_ratio = 1.0;
        int ex_x = ex_bar.x + (int)lround(ex_ratio * (double)(ex_bar.w - 5));
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_Rect tick = { ex_x, ex_bar.y - 2, 5, ex_bar.h + 4 };
        SDL_RenderFillRect(renderer, &tick);
    }

    /* --- Row 2: Coolant Temp Cell --- */
    bool cool_hot = (w->has_coolant && w->coolant >= 105.0);
    SDL_Rect cool_cell = { cell_x, 298, cell_w, 106 };
    gfx_draw_rounded_rect(renderer, cool_cell, 3,
                          cool_hot ? (SDL_Color){ 28, 8, 8, 255 } : (SDL_Color){ 8, 8, 8, 255 });
    gfx_draw_rounded_rect_outline(renderer, cool_cell, 3, 1,
                                  cool_hot ? (SDL_Color){ 185, 45, 40, 255 } : (SDL_Color){ 42, 42, 42, 255 });

    gfx_draw_text(renderer, lbl_font, "COOLANT \xC2\xB0" "C",
                  cool_hot ? (SDL_Color){ 235, 75, 65, 255 } : (SDL_Color){ 155, 155, 155, 255 },
                  (SDL_Rect){ cell_x + 12, 306, cell_w - 24, 16 }, GFX_ALIGN_LEFT, true);

    char cool_str[16];
    if (!w->has_coolant) {
        snprintf(cool_str, sizeof(cool_str), "--");
    } else {
        snprintf(cool_str, sizeof(cool_str), "%d", (int)llround(w->coolant));
    }
    SDL_Color cool_col = cool_hot ? (SDL_Color){ 235, 65, 55, 255 } : (SDL_Color){ 245, 245, 245, 255 };
    draw_vector_digits(renderer, (SDL_Rect){ cell_x + 14, 330, cell_w - 28, 42 }, cool_str,
                       cool_col, ALIGN_H_RIGHT, 0.16f, true, (SDL_Color){ 255, 255, 255, 8 });

    SDL_Rect t_bar = { cell_x + 12, 386, cell_w - 24, 5 };
    draw_gradient_bar(renderer, t_bar,
                      (SDL_Color){ 45, 145, 235, 255 },
                      (SDL_Color){ 90, 90, 90, 255 },
                      (SDL_Color){ 225, 45, 45, 255 }, 0.55f);
    if (w->has_coolant) {
        double c_ratio = (w->coolant - 40.0) / 80.0;
        if (c_ratio < 0.0) c_ratio = 0.0;
        if (c_ratio > 1.0) c_ratio = 1.0;
        int c_x = t_bar.x + (int)lround(c_ratio * (double)(t_bar.w - 5));
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_Rect tick = { c_x, t_bar.y - 2, 5, t_bar.h + 4 };
        SDL_RenderFillRect(renderer, &tick);
    }
}

void track_cluster_render(TrackClusterWidget *w, SDL_Renderer *renderer)
{
    if (!w || !w->initialized) return;

    bool rev_limit_flash = (!w->is_calibrating && w->rpm >= (double)SHIFT_RPM && w->shift_flash_on);

    if (rev_limit_flash) {
        SDL_SetRenderDrawColor(renderer, 95, 24, 8, 255);
    } else {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    }
    SDL_RenderClear(renderer);

    draw_top_left_bars(w, renderer);
    draw_top_center_header(w, renderer);
    draw_tachometer(w, renderer);
    draw_top_right_rpm_box(w, renderer);
    draw_center_gear(w, renderer);
    draw_right_temps(w, renderer);

    if (rev_limit_flash) {
        gfx_draw_rect_outline(renderer, (SDL_Rect){ 0, 0, 800, 480 }, 6,
                              (SDL_Color){ 255, 82, 28, 255 });
    }
}

void track_cluster_destroy(TrackClusterWidget *w)
{
    if (!w) return;
    if (w->logo_tex) { SDL_DestroyTexture(w->logo_tex); w->logo_tex = NULL; }
    if (w->rails_tex) { SDL_DestroyTexture(w->rails_tex); w->rails_tex = NULL; }
    for (int i = 0; i < TRACK_NUM_SEGMENTS; ++i) {
        if (w->segments[i].tex_unlit) { SDL_DestroyTexture(w->segments[i].tex_unlit); w->segments[i].tex_unlit = NULL; }
        if (w->segments[i].tex_lit)   { SDL_DestroyTexture(w->segments[i].tex_lit);   w->segments[i].tex_lit = NULL; }
        if (w->segments[i].tex_tip)   { SDL_DestroyTexture(w->segments[i].tex_tip);   w->segments[i].tex_tip = NULL; }
        if (w->segments[i].tex_shift) { SDL_DestroyTexture(w->segments[i].tex_shift); w->segments[i].tex_shift = NULL; }
    }
    vector_digit_cache_shutdown();
    w->initialized = false;
}
