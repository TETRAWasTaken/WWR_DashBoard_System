#ifndef SPLASH_H
#define SPLASH_H

#include <SDL2/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    SDL_Texture *logo_tex;
    int logo_w;
    int logo_h;
} SplashScreen;

void splash_init(SplashScreen *s, SDL_Renderer *renderer, const char *logo_path);
void splash_render(const SplashScreen *s, SDL_Renderer *renderer, int screen_w, int screen_h);
void splash_destroy(SplashScreen *s);

#ifdef __cplusplus
}
#endif

#endif /* SPLASH_H */
