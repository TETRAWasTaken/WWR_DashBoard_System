#ifndef CLUSTER_WIDGETS_H
#define CLUSTER_WIDGETS_H

#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TRACK_NUM_SEGMENTS 18
#define TRACK_MAX_POLY_PTS 32

typedef enum {
    ALIGN_H_LEFT   = 0,
    ALIGN_H_CENTER = 1,
    ALIGN_H_RIGHT  = 2
} VectorAlign;

typedef struct {
    SDL_Rect bbox;
    SDL_Texture *tex_unlit;
    SDL_Texture *tex_lit;
    SDL_Texture *tex_tip;
    SDL_Texture *tex_shift;
    bool is_redline;
} TachSegment;

typedef struct {
    float x;
    float y;
    bool is_redline;
    int num;
} TachLabel;

typedef struct {
    SDL_Texture *logo_tex;
    int logo_w;
    int logo_h;
    SDL_Texture *rails_tex;
    TachSegment segments[TRACK_NUM_SEGMENTS];
    TachLabel labels[10]; /* 0..9 */

    double rpm;
    char gear[16];
    bool has_coolant;
    double coolant;
    bool has_exhaust_temp;
    double exhaust_temp;
    double fuel;
    double lambda_val;
    bool low_fuel;
    bool is_calibrating;
    bool shift_flash_on;
    bool initialized;
} TrackClusterWidget;

void track_cluster_init(TrackClusterWidget *w, SDL_Renderer *renderer, const char *logo_path);
void track_cluster_set_state(TrackClusterWidget *w,
                             double rpm, const char *gear,
                             bool has_coolant, double coolant,
                             bool has_exhaust_temp, double exhaust_temp,
                             double fuel, double lambda_val,
                             bool low_fuel, bool is_calibrating);
void track_cluster_set_shift_flash(TrackClusterWidget *w, bool flash_on);
void track_cluster_render(TrackClusterWidget *w, SDL_Renderer *renderer);
void track_cluster_destroy(TrackClusterWidget *w);

/* High-contrast tabular TrueType digit renderer with GPU glyph caching */
void draw_vector_digits(SDL_Renderer *renderer, SDL_Rect rect, const char *text,
                        SDL_Color color, VectorAlign align, float thickness_ratio,
                        bool has_dim_inactive, SDL_Color dim_inactive);
void vector_digit_cache_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* CLUSTER_WIDGETS_H */
