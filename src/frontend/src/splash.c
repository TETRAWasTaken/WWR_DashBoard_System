#include "wwr/splash.h"
#include "wwr/gfx.h"

#include <stdio.h>
#include <string.h>

void splash_init(SplashScreen *s, SDL_Renderer *renderer, const char *logo_path)
{
    memset(s, 0, sizeof(*s));
    if (!logo_path || logo_path[0] == '\0') {
        fprintf(stderr, "Warning: Logo path is empty\n");
        return;
    }

    s->logo_tex = gfx_load_logo_scaled(renderer, logo_path, 280, &s->logo_w, &s->logo_h);
    if (!s->logo_tex) {
        fprintf(stderr, "Warning: Logo file not found: %s\n", logo_path);
    }
}

void splash_render(const SplashScreen *s, SDL_Renderer *renderer, int screen_w, int screen_h)
{
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    const int spacing = 16;
    const int accent_w = 220;
    const int accent_h = 3;
    const int sub_h = 20;
    const int logo_h = s->logo_tex ? s->logo_h : 36;

    int total_h = logo_h + spacing + accent_h + spacing + sub_h;
    int y = (screen_h - total_h) / 2;

    if (s->logo_tex) {
        SDL_Rect dst = {
            (screen_w - s->logo_w) / 2,
            y,
            s->logo_w,
            s->logo_h
        };
        SDL_RenderCopy(renderer, s->logo_tex, NULL, &dst);
    } else {
        TTF_Font *fallback_font = gfx_get_font(28, true);
        SDL_Rect box = { 0, y, screen_w, logo_h };
        gfx_draw_text(renderer, fallback_font, "WRENCH WEILDERS RACING",
                      (SDL_Color){ 255, 255, 255, 255 }, box, GFX_ALIGN_CENTER, true);
    }

    y += logo_h + spacing;

    /* Orange accent line (#E87424) */
    SDL_Rect accent = { (screen_w - accent_w) / 2, y, accent_w, accent_h };
    SDL_SetRenderDrawColor(renderer, 0xE8, 0x74, 0x24, 255);
    SDL_RenderFillRect(renderer, &accent);

    y += accent_h + spacing;

    /* Subtitle with letter spacing */
    TTF_Font *sub_font = gfx_get_font(15, true);
    SDL_Rect sub_box = { 0, y, screen_w, sub_h };
    gfx_draw_text(renderer, sub_font, "T E L E M E T R Y   C L U S T E R",
                  (SDL_Color){ 0x9A, 0x9A, 0x9A, 255 }, sub_box, GFX_ALIGN_CENTER, true);
}

void splash_destroy(SplashScreen *s)
{
    if (s->logo_tex) {
        SDL_DestroyTexture(s->logo_tex);
        s->logo_tex = NULL;
    }
}
