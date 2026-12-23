#include "wwr/gfx.h"

#include <SDL2/SDL_image.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define F_OK 0
#define access _access
#else
#include <unistd.h>
#endif

#define MAX_CACHED_FONTS 48

typedef struct {
    int pt_size;
    bool bold;
    TTF_Font *font;
} FontEntry;

static FontEntry g_fonts[MAX_CACHED_FONTS];
static int g_font_count = 0;
static char g_font_regular_path[512] = {0};
static char g_font_bold_path[512] = {0};

static bool file_exists(const char *path)
{
    return path && path[0] != '\0' && access(path, F_OK) == 0;
}

bool gfx_fonts_init(const char *exe_dir)
{
    char local_reg[1024] = {0};
    char local_bold[1024] = {0};

    if (exe_dir && exe_dir[0] != '\0') {
        snprintf(local_reg, sizeof(local_reg), "%s/font.ttf", exe_dir);
        snprintf(local_bold, sizeof(local_bold), "%s/font-bold.ttf", exe_dir);
    }

    const char *regular_candidates[] = {
        local_reg[0] ? local_reg : NULL,
        "font.ttf",
        "assets/font.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/Library/Fonts/Arial.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        NULL
    };

    const char *bold_candidates[] = {
        local_bold[0] ? local_bold : NULL,
        "font-bold.ttf",
        "assets/font-bold.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansBold.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf",
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/Library/Fonts/Arial Bold.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
        "C:/Windows/Fonts/arialbd.ttf",
        "C:/Windows/Fonts/segoeuib.ttf",
        NULL
    };

    /* Filter out NULL slots in index 0 cleanly by shifting */
    bool found_reg = false;
    for (int i = 0; i < (int)(sizeof(regular_candidates) / sizeof(regular_candidates[0])) - 1; ++i) {
        if (regular_candidates[i] && file_exists(regular_candidates[i])) {
            snprintf(g_font_regular_path, sizeof(g_font_regular_path), "%s", regular_candidates[i]);
            found_reg = true;
            break;
        }
    }

    bool found_bold = false;
    for (int i = 0; i < (int)(sizeof(bold_candidates) / sizeof(bold_candidates[0])) - 1; ++i) {
        if (bold_candidates[i] && file_exists(bold_candidates[i])) {
            snprintf(g_font_bold_path, sizeof(g_font_bold_path), "%s", bold_candidates[i]);
            found_bold = true;
            break;
        }
    }

    if (!found_reg && found_bold) {
        snprintf(g_font_regular_path, sizeof(g_font_regular_path), "%s", g_font_bold_path);
        found_reg = true;
    }
    if (!found_bold && found_reg) {
        snprintf(g_font_bold_path, sizeof(g_font_bold_path), "%s", g_font_regular_path);
    }

    if (!found_reg) {
        fprintf(stderr, "Error: No TrueType font found. Place font.ttf next to the binary or install fonts-dejavu-core.\n");
        return false;
    }

    g_font_count = 0;
    return true;
}

void gfx_fonts_shutdown(void)
{
    for (int i = 0; i < g_font_count; ++i) {
        if (g_fonts[i].font) {
            TTF_CloseFont(g_fonts[i].font);
            g_fonts[i].font = NULL;
        }
    }
    g_font_count = 0;
}

TTF_Font *gfx_get_font(int pt_size, bool bold)
{
    if (pt_size < 6) {
        pt_size = 6;
    }
    for (int i = 0; i < g_font_count; ++i) {
        if (g_fonts[i].pt_size == pt_size && g_fonts[i].bold == bold) {
            return g_fonts[i].font;
        }
    }

    const char *path = bold ? g_font_bold_path : g_font_regular_path;
    TTF_Font *font = TTF_OpenFont(path, pt_size);
    if (!font) {
        fprintf(stderr, "TTF_OpenFont(%s, %d) failed: %s\n", path, pt_size, TTF_GetError());
        return NULL;
    }
    /* If bold file wasn't distinct from regular, apply TTF_STYLE_BOLD */
    if (bold && strcmp(g_font_bold_path, g_font_regular_path) == 0) {
        TTF_SetFontStyle(font, TTF_STYLE_BOLD);
    }

    if (g_font_count < MAX_CACHED_FONTS) {
        g_fonts[g_font_count].pt_size = pt_size;
        g_fonts[g_font_count].bold = bold;
        g_fonts[g_font_count].font = font;
        g_font_count++;
    }
    return font;
}

bool gfx_resolve_asset(const char *exe_dir, const char *filename, char *out_path, size_t out_size)
{
    if (!filename || !out_path || out_size == 0) {
        return false;
    }
    if (file_exists(filename)) {
        snprintf(out_path, out_size, "%s", filename);
        return true;
    }
    snprintf(out_path, out_size, "src/frontend/assets/%s", filename);
    if (file_exists(out_path)) {
        return true;
    }
    if (exe_dir && exe_dir[0] != '\0') {
        snprintf(out_path, out_size, "%s/%s", exe_dir, filename);
        if (file_exists(out_path)) {
            return true;
        }
        snprintf(out_path, out_size, "%s/assets/%s", exe_dir, filename);
        if (file_exists(out_path)) {
            return true;
        }
        snprintf(out_path, out_size, "%s/../%s", exe_dir, filename);
        if (file_exists(out_path)) {
            return true;
        }
        snprintf(out_path, out_size, "%s/../src/frontend/assets/%s", exe_dir, filename);
        if (file_exists(out_path)) {
            return true;
        }
        snprintf(out_path, out_size, "%s/../share/wwr-dashboard/%s", exe_dir, filename);
        if (file_exists(out_path)) {
            return true;
        }
    }
    out_path[0] = '\0';
    return false;
}

void gfx_draw_text(SDL_Renderer *renderer, TTF_Font *font, const char *text,
                   SDL_Color color, SDL_Rect box, GfxAlign align_h, bool align_v_center)
{
    if (!renderer || !font || !text || text[0] == '\0') {
        return;
    }

    SDL_Surface *surf = TTF_RenderUTF8_Blended(font, text, color);
    if (!surf) {
        return;
    }

    SDL_Texture *tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (!tex) {
        SDL_FreeSurface(surf);
        return;
    }

    SDL_Rect dst = { box.x, box.y, surf->w, surf->h };
    if (align_h == GFX_ALIGN_CENTER) {
        dst.x = box.x + (box.w - surf->w) / 2;
    } else if (align_h == GFX_ALIGN_RIGHT) {
        dst.x = box.x + (box.w - surf->w);
    }

    if (align_v_center) {
        dst.y = box.y + (box.h - surf->h) / 2;
    }

    SDL_RenderCopy(renderer, tex, NULL, &dst);
    SDL_DestroyTexture(tex);
    SDL_FreeSurface(surf);
}

SDL_Texture *gfx_load_logo_scaled(SDL_Renderer *renderer, const char *path,
                                  int target_width, int *out_w, int *out_h)
{
    if (!renderer || !path || path[0] == '\0') {
        return NULL;
    }

    SDL_Surface *surf = IMG_Load(path);
    if (!surf) {
        fprintf(stderr, "IMG_Load(%s) failed: %s\n", path, IMG_GetError());
        return NULL;
    }

    int src_w = surf->w;
    int src_h = surf->h;
    int dst_w = target_width;
    int dst_h = (src_w > 0) ? (int)lround((double)src_h * target_width / (double)src_w) : target_width;

    SDL_Texture *tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_FreeSurface(surf);
    if (!tex) {
        return NULL;
    }

    SDL_SetTextureScaleMode(tex, SDL_ScaleModeBest);
    if (out_w) *out_w = dst_w;
    if (out_h) *out_h = dst_h;
    return tex;
}

static inline float clamp01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

/* Blend onto an SDL_PIXELFORMAT_RGBA32 surface */
static inline void blend_pixel_rgba32(SDL_Surface *surf, int x, int y, SDL_Color color, float cov)
{
    if (x < 0 || y < 0 || x >= surf->w || y >= surf->h || cov <= 0.0f) {
        return;
    }
    float sa = (color.a / 255.0f) * clamp01(cov);
    if (sa <= 0.0f) {
        return;
    }

    uint8_t *px = (uint8_t *)surf->pixels + y * surf->pitch + x * 4;
    float da = px[3] / 255.0f;
    float out_a = sa + da * (1.0f - sa);
    if (out_a <= 1e-6f) {
        px[0] = px[1] = px[2] = px[3] = 0;
        return;
    }

    float sr = color.r / 255.0f;
    float sg = color.g / 255.0f;
    float sb = color.b / 255.0f;
    float dr = px[0] / 255.0f;
    float dg = px[1] / 255.0f;
    float db = px[2] / 255.0f;

    float rr = (sr * sa + dr * da * (1.0f - sa)) / out_a;
    float gg = (sg * sa + dg * da * (1.0f - sa)) / out_a;
    float bb = (sb * sa + db * da * (1.0f - sa)) / out_a;

    px[0] = (uint8_t)lroundf(clamp01(rr) * 255.0f);
    px[1] = (uint8_t)lroundf(clamp01(gg) * 255.0f);
    px[2] = (uint8_t)lroundf(clamp01(bb) * 255.0f);
    px[3] = (uint8_t)lroundf(clamp01(out_a) * 255.0f);
}

void gfx_surf_clear(SDL_Surface *surf, SDL_Color color)
{
    if (!surf) return;
    SDL_FillRect(surf, NULL, SDL_MapRGBA(surf->format, color.r, color.g, color.b, color.a));
}

void gfx_surf_fill_circle_aa(SDL_Surface *surf, float cx, float cy, float radius, SDL_Color color)
{
    if (!surf || radius <= 0.0f) return;
    int x0 = (int)floorf(cx - radius - 1.5f);
    int y0 = (int)floorf(cy - radius - 1.5f);
    int x1 = (int)ceilf(cx + radius + 1.5f);
    int y1 = (int)ceilf(cy + radius + 1.5f);

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= surf->w) x1 = surf->w - 1;
    if (y1 >= surf->h) y1 = surf->h - 1;

    for (int y = y0; y <= y1; ++y) {
        float dy = (y + 0.5f) - cy;
        for (int x = x0; x <= x1; ++x) {
            float dx = (x + 0.5f) - cx;
            float dist = sqrtf(dx * dx + dy * dy);
            float cov = clamp01(radius + 0.5f - dist);
            if (cov > 0.0f) {
                blend_pixel_rgba32(surf, x, y, color, cov);
            }
        }
    }
}

void gfx_surf_stroke_circle_aa(SDL_Surface *surf, float cx, float cy, float radius,
                               float thickness, SDL_Color color)
{
    if (!surf || radius <= 0.0f || thickness <= 0.0f) return;
    float half_t = thickness * 0.5f;
    float outer = radius + half_t;
    int x0 = (int)floorf(cx - outer - 1.5f);
    int y0 = (int)floorf(cy - outer - 1.5f);
    int x1 = (int)ceilf(cx + outer + 1.5f);
    int y1 = (int)ceilf(cy + outer + 1.5f);

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= surf->w) x1 = surf->w - 1;
    if (y1 >= surf->h) y1 = surf->h - 1;

    for (int y = y0; y <= y1; ++y) {
        float dy = (y + 0.5f) - cy;
        for (int x = x0; x <= x1; ++x) {
            float dx = (x + 0.5f) - cx;
            float dist = fabsf(sqrtf(dx * dx + dy * dy) - radius);
            float cov = clamp01(half_t + 0.5f - dist);
            if (cov > 0.0f) {
                blend_pixel_rgba32(surf, x, y, color, cov);
            }
        }
    }
}

void gfx_surf_draw_line_aa(SDL_Surface *surf, float x1, float y1, float x2, float y2,
                           float thickness, SDL_Color color)
{
    if (!surf || thickness <= 0.0f) return;
    float half_t = thickness * 0.5f;
    float pad = half_t + 1.5f;

    int minx = (int)floorf(fminf(x1, x2) - pad);
    int miny = (int)floorf(fminf(y1, y2) - pad);
    int maxx = (int)ceilf(fmaxf(x1, x2) + pad);
    int maxy = (int)ceilf(fmaxf(y1, y2) + pad);

    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= surf->w) maxx = surf->w - 1;
    if (maxy >= surf->h) maxy = surf->h - 1;

    float vx = x2 - x1;
    float vy = y2 - y1;
    float len2 = vx * vx + vy * vy;

    for (int y = miny; y <= maxy; ++y) {
        float py = y + 0.5f;
        for (int x = minx; x <= maxx; ++x) {
            float px = x + 0.5f;
            float t = (len2 > 1e-6f) ? ((px - x1) * vx + (py - y1) * vy) / len2 : 0.0f;
            t = clamp01(t);
            float proj_x = x1 + t * vx;
            float proj_y = y1 + t * vy;
            float dx = px - proj_x;
            float dy = py - proj_y;
            float dist = sqrtf(dx * dx + dy * dy);
            float cov = clamp01(half_t + 0.5f - dist);
            if (cov > 0.0f) {
                blend_pixel_rgba32(surf, x, y, color, cov);
            }
        }
    }
}

static bool point_in_polygon(float px, float py, const GfxPoint *pts, int count)
{
    bool inside = false;
    for (int i = 0, j = count - 1; i < count; j = i++) {
        float xi = pts[i].x, yi = pts[i].y;
        float xj = pts[j].x, yj = pts[j].y;
        bool intersect = ((yi > py) != (yj > py)) &&
                         (px < (xj - xi) * (py - yi) / ((yj - yi) + 1e-9f) + xi);
        if (intersect) inside = !inside;
    }
    return inside;
}

void gfx_surf_fill_polygon_aa(SDL_Surface *surf, const GfxPoint *pts, int count, SDL_Color color)
{
    if (!surf || !pts || count < 3) return;

    float minx_f = pts[0].x, maxx_f = pts[0].x;
    float miny_f = pts[0].y, maxy_f = pts[0].y;
    for (int i = 1; i < count; ++i) {
        if (pts[i].x < minx_f) minx_f = pts[i].x;
        if (pts[i].x > maxx_f) maxx_f = pts[i].x;
        if (pts[i].y < miny_f) miny_f = pts[i].y;
        if (pts[i].y > maxy_f) maxy_f = pts[i].y;
    }

    int minx = (int)floorf(minx_f - 1.0f);
    int miny = (int)floorf(miny_f - 1.0f);
    int maxx = (int)ceilf(maxx_f + 1.0f);
    int maxy = (int)ceilf(maxy_f + 1.0f);

    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= surf->w) maxx = surf->w - 1;
    if (maxy >= surf->h) maxy = surf->h - 1;

    /* 4x4 subpixel supersampling for razor-sharp anti-aliased needle edges */
    const int SS = 4;
    const float inv_ss = 1.0f / (float)SS;
    const float inv_total = 1.0f / (float)(SS * SS);

    for (int y = miny; y <= maxy; ++y) {
        for (int x = minx; x <= maxx; ++x) {
            int hits = 0;
            for (int sy = 0; sy < SS; ++sy) {
                float py = (float)y + ((float)sy + 0.5f) * inv_ss;
                for (int sx = 0; sx < SS; ++sx) {
                    float px = (float)x + ((float)sx + 0.5f) * inv_ss;
                    if (point_in_polygon(px, py, pts, count)) {
                        hits++;
                    }
                }
            }
            if (hits > 0) {
                blend_pixel_rgba32(surf, x, y, color, (float)hits * inv_total);
            }
        }
    }
}

void gfx_draw_rect_outline(SDL_Renderer *renderer, SDL_Rect rect, int thickness, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (int i = 0; i < thickness; ++i) {
        SDL_Rect r = { rect.x + i, rect.y + i, rect.w - 2 * i, rect.h - 2 * i };
        if (r.w > 0 && r.h > 0) {
            SDL_RenderDrawRect(renderer, &r);
        }
    }
}

void gfx_draw_rounded_rect(SDL_Renderer *renderer, SDL_Rect rect, int radius, SDL_Color fill)
{
    if (rect.w <= 0 || rect.h <= 0) return;
    if (radius * 2 > rect.w) radius = rect.w / 2;
    if (radius * 2 > rect.h) radius = rect.h / 2;
    if (radius <= 0) {
        SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, fill.a);
        SDL_RenderFillRect(renderer, &rect);
        return;
    }

    SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, fill.a);
    SDL_Rect center = { rect.x + radius, rect.y, rect.w - 2 * radius, rect.h };
    SDL_RenderFillRect(renderer, &center);
    SDL_Rect left = { rect.x, rect.y + radius, radius, rect.h - 2 * radius };
    SDL_RenderFillRect(renderer, &left);
    SDL_Rect right = { rect.x + rect.w - radius, rect.y + radius, radius, rect.h - 2 * radius };
    SDL_RenderFillRect(renderer, &right);

    int cx_l = rect.x + radius;
    int cx_r = rect.x + rect.w - radius - 1;
    int cy_t = rect.y + radius;
    int cy_b = rect.y + rect.h - radius - 1;

    for (int dy = 0; dy <= radius; ++dy) {
        int dx = (int)floor(sqrt((double)(radius * radius - dy * dy)));
        SDL_RenderDrawLine(renderer, cx_l - dx, cy_t - dy, cx_l, cy_t - dy);
        SDL_RenderDrawLine(renderer, cx_r, cy_t - dy, cx_r + dx, cy_t - dy);
        SDL_RenderDrawLine(renderer, cx_l - dx, cy_b + dy, cx_l, cy_b + dy);
        SDL_RenderDrawLine(renderer, cx_r, cy_b + dy, cx_r + dx, cy_b + dy);
    }
}

void gfx_draw_rounded_rect_outline(SDL_Renderer *renderer, SDL_Rect rect, int radius,
                                   int thickness, SDL_Color color)
{
    if (rect.w <= 0 || rect.h <= 0) return;
    if (radius * 2 > rect.w) radius = rect.w / 2;
    if (radius * 2 > rect.h) radius = rect.h / 2;
    (void)thickness;

    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderDrawLine(renderer, rect.x + radius, rect.y, rect.x + rect.w - radius - 1, rect.y);
    SDL_RenderDrawLine(renderer, rect.x + radius, rect.y + rect.h - 1, rect.x + rect.w - radius - 1, rect.y + rect.h - 1);
    SDL_RenderDrawLine(renderer, rect.x, rect.y + radius, rect.x, rect.y + rect.h - radius - 1);
    SDL_RenderDrawLine(renderer, rect.x + rect.w - 1, rect.y + radius, rect.x + rect.w - 1, rect.y + rect.h - radius - 1);

    int cx_l = rect.x + radius;
    int cx_r = rect.x + rect.w - radius - 1;
    int cy_t = rect.y + radius;
    int cy_b = rect.y + rect.h - radius - 1;

    for (int i = 0; i <= 90; ++i) {
        double rad = (double)i * (3.14159265358979323846 / 180.0);
        int dx = (int)lround(cos(rad) * radius);
        int dy = (int)lround(sin(rad) * radius);
        SDL_RenderDrawPoint(renderer, cx_l - dx, cy_t - dy);
        SDL_RenderDrawPoint(renderer, cx_r + dx, cy_t - dy);
        SDL_RenderDrawPoint(renderer, cx_l - dx, cy_b + dy);
        SDL_RenderDrawPoint(renderer, cx_r + dx, cy_b + dy);
    }
}
