#ifndef GFX_H
#define GFX_H

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float x;
    float y;
} GfxPoint;

/* Font management (caches sizes so fonts aren't reopened every frame) */
bool gfx_fonts_init(const char *exe_dir);
void gfx_fonts_shutdown(void);
TTF_Font *gfx_get_font(int pt_size, bool bold);

/* Resolve an asset path relative to executable directory or CWD */
bool gfx_resolve_asset(const char *exe_dir, const char *filename, char *out_path, size_t out_size);

/* Text rendering helpers */
typedef enum {
    GFX_ALIGN_LEFT = 0,
    GFX_ALIGN_CENTER = 1,
    GFX_ALIGN_RIGHT = 2
} GfxAlign;

void gfx_draw_text(SDL_Renderer *renderer, TTF_Font *font, const char *text,
                   SDL_Color color, SDL_Rect box, GfxAlign align_h, bool align_v_center);

/* Load an image (PNG/JPEG) scaled proportionally to target_width */
SDL_Texture *gfx_load_logo_scaled(SDL_Renderer *renderer, const char *path,
                                  int target_width, int *out_w, int *out_h);

/* Software anti-aliased RGBA surface drawing primitives (for crisp cached gauges & needles) */
void gfx_surf_clear(SDL_Surface *surf, SDL_Color color);
void gfx_surf_fill_circle_aa(SDL_Surface *surf, float cx, float cy, float radius, SDL_Color color);
void gfx_surf_stroke_circle_aa(SDL_Surface *surf, float cx, float cy, float radius,
                               float thickness, SDL_Color color);
void gfx_surf_draw_line_aa(SDL_Surface *surf, float x1, float y1, float x2, float y2,
                           float thickness, SDL_Color color);
void gfx_surf_fill_polygon_aa(SDL_Surface *surf, const GfxPoint *pts, int count, SDL_Color color);

/* Renderer helpers */
void gfx_draw_rect_outline(SDL_Renderer *renderer, SDL_Rect rect, int thickness, SDL_Color color);
void gfx_draw_rounded_rect(SDL_Renderer *renderer, SDL_Rect rect, int radius, SDL_Color fill);
void gfx_draw_rounded_rect_outline(SDL_Renderer *renderer, SDL_Rect rect, int radius,
                                   int thickness, SDL_Color color);

#ifdef __cplusplus
}
#endif

#endif /* GFX_H */
