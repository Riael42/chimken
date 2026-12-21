#include "raylib.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WINDOW_WIDTH 800
#define WINDOW_HEIGHT 600
#define TARGET_FPS 60
#define WINDOW_TITLE "Crow Demo"

#define ROOM_MARGIN 40
#define ROOM_X ROOM_MARGIN
#define ROOM_Y ROOM_MARGIN
#define ROOM_W (WINDOW_WIDTH - 2 * ROOM_MARGIN)
#define ROOM_H (WINDOW_HEIGHT - 2 * ROOM_MARGIN)

#define WALK_SPEED 60.0f
#define FLY_SPEED 140.0f
#define IDLE_MIN 0.5f
#define IDLE_MAX 2.0f
#define TARGET_MIN_DIST 80.0f
#define FLY_THRESHOLD 400.0f
#define FLY_BIAS_MIN 200.0f
#define FLY_BIAS_WALK_CHANCE 0.8f
#define ARRIVE_THRESHOLD 5.0f
#define WALK_FPS 8
#define FLY_FPS 8

/* 8-direction row order matches the sprite sheets: row 0..7 */
typedef enum { D_DOWN, D_DOWN_RIGHT, D_RIGHT, D_UP_RIGHT, D_UP, D_UP_LEFT, D_LEFT, D_DOWN_LEFT, DIR_COUNT } Dir8;

typedef enum { IDLE, WALKING, FLYING } State;

/* A creature kind: describes one sprite sheet and its animation layout. */
typedef struct {
    const char *name;
    const char *sheet;
    int frame_w;
    int frame_h;
    int dirs;            /* 4 or 8 */
    int walk_frames;
    int anchor_x;
    int anchor_y;
    float scale;         /* render scale (size accuracy) */
    float speed;
    int is_flyer;        /* uses a separate fly sheet */
    const char *fly_sheet;
    int fly_frame_w;
    int fly_frame_h;
    int fly_dirs;
    int fly_frames;
} CreatureDef;

static const CreatureDef creature_defs[] = {
    /* Legacy crow (4-dir walk + fly, smaller now: scale 1 on 64px frames) */
    {"crow", "assets/crowbro.png", 64, 64, 4, 2, 32, 32, 1.0f, 60.0f, 1, "assets/crowbroflying.png", 96, 94, 2, 2},
    /* New 8-direction walkers (48x48 frames, scale 2) */
    {"wolf", "assets/baked_animals_real/wolf.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"fox", "assets/baked_animals_real/fox.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"deer", "assets/baked_animals_real/deer.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"stag", "assets/baked_animals_real/stag.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"boar", "assets/baked_animals_real/boar.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"pig", "assets/baked_animals_real/pig.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"rabbit", "assets/baked_animals_real/rabbit.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"bear", "assets/baked_animals_real/bear.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"ridge_hound", "assets/baked_quads/ridge_hound.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"iron_boar", "assets/baked_quads/iron_boar.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"moss_stag", "assets/baked_quads/moss_stag.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"ash_strider", "assets/baked_quads/ash_strider.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"mire_tusker", "assets/baked_quads/mire_tusker.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
    {"dusk_stalker", "assets/baked_quads/dusk_stalker.png", 48, 48, 8, 4, 24, 44, 2.0f, 60.0f, 0, NULL, 0, 0, 0, 0},
};
#define CREATURE_COUNT (sizeof(creature_defs)/sizeof(creature_defs[0]))

/* One living entity in the room. */
typedef struct {
    const CreatureDef *def;
    Vector2 pos;
    Vector2 target;
    Dir8 dir;
    State state;
    float timer;
    int frame;
    float idle_time;
    int selected;
} Entity;

static Entity entities[64];
static int entity_count = 0;
static int selected_index = -1;

static float randf(float min, float max) {
    return min + (float)rand() / (float)RAND_MAX * (max - min);
}

static float dist_vec(Vector2 a, Vector2 b) {
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return sqrtf(dx * dx + dy * dy);
}

/* Convert a delta into one of the 8 sheet directions (row index 0..7). */
static Dir8 compute_dir8(float dx, float dy) {
    float adx = fabsf(dx);
    float ady = fabsf(dy);
    if (ady > adx) {
        if (dy > 0.0f) return dx < 0.0f ? D_DOWN_LEFT : D_DOWN_RIGHT;
        return dx < 0.0f ? D_UP_LEFT : D_UP_RIGHT;
    }
    if (dx > 0.0f) return dy < 0.0f ? D_UP_RIGHT : D_DOWN_RIGHT;
    return dy < 0.0f ? D_UP_LEFT : D_DOWN_LEFT;
}

static void pick_target(Vector2 pos, Vector2 *out) {
    for (int i = 0; i < 100; i++) {
        float x = randf((float)ROOM_X, (float)(ROOM_X + ROOM_W));
        float y = randf((float)ROOM_Y, (float)(ROOM_Y + ROOM_H));
        float d = dist_vec((Vector2){x, y}, pos);
        if (d >= TARGET_MIN_DIST) { out->x = x; out->y = y; return; }
    }
    out->x = randf((float)ROOM_X, (float)(ROOM_X + ROOM_W));
    out->y = randf((float)ROOM_Y, (float)(ROOM_Y + ROOM_H));
}

static void advance_animation(Entity *e, float dt, int is_flying, int paused, int frame_count) {
    e->timer += dt;
    if (paused) return;
    float frame_dur = 1.0f / (is_flying ? FLY_FPS : WALK_FPS);
    if (is_flying && randf(0.0f, 1.0f) < 0.25f) {
        if (e->timer >= frame_dur) e->timer = fmodf(e->timer, frame_dur);
    } else {
        while (e->timer >= frame_dur) {
            e->timer -= frame_dur;
            e->frame = (e->frame + 1) % frame_count;
        }
    }
}

static void clamp_to_room(Entity *e) {
    if (e->pos.x < (float)ROOM_X) e->pos.x = (float)ROOM_X;
    if (e->pos.y < (float)ROOM_Y) e->pos.y = (float)ROOM_Y;
    if (e->pos.x > (float)(ROOM_X + ROOM_W)) e->pos.x = (float)(ROOM_X + ROOM_W);
    if (e->pos.y > (float)(ROOM_Y + ROOM_H)) e->pos.y = (float)(ROOM_Y + ROOM_H);
}

static int def_texture_index(const CreatureDef *def) {
    for (int i = 0; i < (int)CREATURE_COUNT; i++) if (&creature_defs[i] == def) return i;
    return -1;
}

static void spawn_entity(const CreatureDef *def) {
    if (entity_count >= 64) return;
    Entity *e = &entities[entity_count++];
    e->def = def;
    e->pos = (Vector2){randf((float)ROOM_X, (float)(ROOM_X + ROOM_W)),
                       randf((float)ROOM_Y, (float)(ROOM_Y + ROOM_H))};
    e->target = e->pos;
    e->dir = D_DOWN;
    e->state = IDLE;
    e->idle_time = randf(IDLE_MIN, IDLE_MAX);
    e->timer = e->idle_time;
    e->frame = 0;
    e->selected = 0;
}

/* Anchor overrides: per (creature, dir, frame, fly) offset applied on top of atlas anchor. */
#define MAX_ANCHOR_OVERRIDES 256
typedef struct {
    int creature_index;
    int dir;
    int frame;
    int fly;
    int ox;
    int oy;
} AnchorOverride;
static AnchorOverride anchor_overrides[MAX_ANCHOR_OVERRIDES];
static int anchor_override_count = 0;

static int find_override(int ci, int dir, int frame, int fly) {
    for (int i = 0; i < anchor_override_count; i++) {
        AnchorOverride *o = &anchor_overrides[i];
        if (o->creature_index == ci && o->dir == dir && o->frame == frame && o->fly == fly) return i;
    }
    return -1;
}

static void update_entity(Entity *e, float dt, int edit_mode, int paused) {
    if (edit_mode) {
        int fly = (e->state == FLYING);
        int fc = fly ? (e->def->is_flyer ? e->def->fly_frames : 2) : e->def->walk_frames;
        advance_animation(e, dt, fly, paused, fc);
        return;
    }

    switch (e->state) {
        case IDLE:
            e->timer -= dt;
            if (e->timer <= 0.0f) {
                pick_target(e->pos, &e->target);
                float dx = e->target.x - e->pos.x;
                float dy = e->target.y - e->pos.y;
                float d = dist_vec(e->pos, e->target);
                int flyer = e->def->is_flyer;
                if (d < FLY_BIAS_MIN) {
                    e->state = WALKING;
                    e->dir = compute_dir8(dx, dy);
                } else if (d < FLY_THRESHOLD) {
                    if (flyer && randf(0.0f, 1.0f) < FLY_BIAS_WALK_CHANCE) {
                        e->state = WALKING;
                        e->dir = compute_dir8(dx, dy);
                    } else {
                        e->state = FLYING;
                        e->dir = compute_dir8(dx, dy);
                    }
                } else {
                    e->state = FLYING;
                    e->dir = compute_dir8(dx, dy);
                }
                e->timer = 0.0f;
                e->frame = 0;
            }
            break;
        case WALKING: {
            float dx = e->target.x - e->pos.x;
            float dy = e->target.y - e->pos.y;
            float d = sqrtf(dx * dx + dy * dy);
            if (d < ARRIVE_THRESHOLD) {
                e->pos = e->target;
                e->state = IDLE;
                e->idle_time = randf(IDLE_MIN, IDLE_MAX);
                e->timer = e->idle_time;
                e->frame = 0;
            } else {
                float move = e->def->speed * dt;
                if (move > d) move = d;
                e->pos.x += (dx / d) * move;
                e->pos.y += (dy / d) * move;
                e->dir = compute_dir8(dx, dy);
                advance_animation(e, dt, 0, 0, e->def->walk_frames);
            }
            break;
        }
        case FLYING: {
            float dx = e->target.x - e->pos.x;
            float dy = e->target.y - e->pos.y;
            float d = sqrtf(dx * dx + dy * dy);
            if (d < ARRIVE_THRESHOLD) {
                e->pos = e->target;
                e->state = IDLE;
                e->idle_time = randf(IDLE_MIN, IDLE_MAX);
                e->timer = e->idle_time;
                e->frame = 0;
            } else {
                float move = FLY_SPEED * dt;
                if (move > d) move = d;
                e->pos.x += (dx / d) * move;
                e->pos.y += (dy / d) * move;
                e->dir = compute_dir8(dx, dy);
                advance_animation(e, dt, 1, 0, e->def->is_flyer ? e->def->fly_frames : 2);
            }
            break;
        }
    }
    clamp_to_room(e);
}

static Texture2D tex_walk[16];
static Texture2D tex_fly[16];

static void draw_entity(Entity *e) {
    const CreatureDef *d = e->def;
    int ti = def_texture_index(d);
    Texture2D tex = tex_walk[ti];
    int frame_w = d->frame_w;
    int frame_h = d->frame_h;
    int col = e->frame % d->walk_frames;
    int row = (int)e->dir;
    if (row >= d->dirs) row = d->dirs - 1;
    int fly = (e->state == FLYING && d->is_flyer) ? 1 : 0;
    if (fly) {
        tex = tex_fly[ti];
        frame_w = d->fly_frame_w;
        frame_h = d->fly_frame_h;
        col = e->frame % d->fly_frames;
        row = (int)e->dir;
        if (row >= d->fly_dirs) row = d->fly_dirs - 1;
    }
    int ci = def_texture_index(d);
    int frame = fly ? e->frame % d->fly_frames : e->frame % d->walk_frames;
    int oi = find_override(ci, (int)e->dir, frame, fly);
    int ox = oi >= 0 ? anchor_overrides[oi].ox : 0;
    int oy = oi >= 0 ? anchor_overrides[oi].oy : 0;
    Rectangle src = {(float)(col * frame_w), (float)(row * frame_h), (float)frame_w, (float)frame_h};
    float draw_x = e->pos.x - (d->anchor_x + ox) * d->scale;
    float draw_y = e->pos.y - (d->anchor_y + oy) * d->scale;
    Rectangle dest = {draw_x, draw_y, frame_w * d->scale, frame_h * d->scale};
    DrawTexturePro(tex, src, dest, (Vector2){0, 0}, 0.0f, WHITE);

    if (e->selected) {
        Rectangle b = {draw_x - 2, draw_y - 2, dest.width + 4, dest.height + 4};
        DrawRectangleLinesEx(b, 2.0f, YELLOW);
        DrawText(d->name, (int)draw_x, (int)(draw_y - 14), 12, YELLOW);
    }
}

static int entity_at(Vector2 mouse) {
    for (int i = entity_count - 1; i >= 0; i--) {
        Entity *e = &entities[i];
        const CreatureDef *d = e->def;
        float dw = d->frame_w * d->scale;
        float dh = d->frame_h * d->scale;
        float dx = e->pos.x - d->anchor_x * d->scale;
        float dy = e->pos.y - d->anchor_y * d->scale;
        if (mouse.x >= dx && mouse.x <= dx + dw && mouse.y >= dy && mouse.y <= dy + dh) return i;
    }
    return -1;
}

static const char *dir8_name(Dir8 d) {
    switch (d) {
        case D_DOWN: return "DOWN";
        case D_DOWN_RIGHT: return "DOWN-RIGHT";
        case D_RIGHT: return "RIGHT";
        case D_UP_RIGHT: return "UP-RIGHT";
        case D_UP: return "UP";
        case D_UP_LEFT: return "UP-LEFT";
        case D_LEFT: return "LEFT";
        case D_DOWN_LEFT: return "DOWN-LEFT";
        default: return "?";
    }
}

static void draw_hud(int edit_mode, int paused) {
    DrawText("Crow Demo", 10, 10, 20, RAYWHITE);
    DrawText(TextFormat("Entities: %d | Selected: %s", entity_count,
                        selected_index >= 0 ? entities[selected_index].def->name : "none"),
             10, 34, 16, GRAY);
    if (selected_index >= 0) {
        Entity *e = &entities[selected_index];
        DrawText(TextFormat("%s | %s | %s | frame %d",
                            e->def->name,
                            e->state == IDLE ? "IDLE" : (e->state == WALKING ? "WALK" : "FLY"),
                            dir8_name(e->dir), e->frame), 10, 54, 16, RAYWHITE);
    }
    DrawText("[Click] Select entity   [E] Edit selected   [N] Spawn random", 10, WINDOW_HEIGHT - 30, 14, GRAY);
    if (edit_mode) {
        DrawText("EDIT MODE", 10, 74, 20, RED);
        DrawText(TextFormat("Editing: %s | [Tab] next frame/dir   [P] print anchors",
                            selected_index >= 0 ? entities[selected_index].def->name : "none"),
                 10, 98, 16, RAYWHITE);
        DrawText("[Arrows] nudge anchor   [Shift] x10   [E] exit", 10, 116, 14, GRAY);
        if (paused) DrawText("PAUSED", 10, 134, 18, YELLOW);
    }
}

static int edit_mode = 0;
static int paused = 0;

int main(void) {
    srand((unsigned int)time(NULL));
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
    SetTargetFPS(TARGET_FPS);

    for (int i = 0; i < (int)CREATURE_COUNT; i++) {
        tex_walk[i] = LoadTexture(creature_defs[i].sheet);
        if (tex_walk[i].id != 0) SetTextureFilter(tex_walk[i], TEXTURE_FILTER_POINT);
        if (creature_defs[i].is_flyer && creature_defs[i].fly_sheet) {
            tex_fly[i] = LoadTexture(creature_defs[i].fly_sheet);
            if (tex_fly[i].id != 0) SetTextureFilter(tex_fly[i], TEXTURE_FILTER_POINT);
        }
    }

    for (int i = 1; i < (int)CREATURE_COUNT; i++) {
        for (int j = 0; j < 2; j++) spawn_entity(&creature_defs[i]);
    }
    spawn_entity(&creature_defs[0]); /* the crow */

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        Vector2 mouse = GetMousePosition();

        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            int hit = entity_at(mouse);
            if (hit >= 0) {
                for (int i = 0; i < entity_count; i++) entities[i].selected = (i == hit);
                selected_index = hit;
                edit_mode = 0;
            } else {
                for (int i = 0; i < entity_count; i++) entities[i].selected = 0;
                selected_index = -1;
                edit_mode = 0;
            }
        }

        if (IsKeyPressed(KEY_N)) {
            spawn_entity(&creature_defs[1 + (rand() % (CREATURE_COUNT - 1))]);
        }

        if (IsKeyPressed(KEY_E)) {
            if (selected_index >= 0) {
                edit_mode = !edit_mode;
                if (edit_mode) {
                    Entity *e = &entities[selected_index];
                    e->state = (e->def->is_flyer && (rand() % 2)) ? FLYING : WALKING;
                    e->frame = 0;
                    e->timer = 0.0f;
                }
            }
        }

        if (edit_mode && selected_index >= 0) {
            Entity *e = &entities[selected_index];
            if (IsKeyPressed(KEY_SPACE)) paused = !paused;

            if (IsKeyPressed(KEY_TAB)) {
                int fly = (e->state == FLYING && e->def->is_flyer) ? 1 : 0;
                int fc = fly ? e->def->fly_frames : e->def->walk_frames;
                e->frame++;
                if (e->frame >= fc) {
                    e->frame = 0;
                    e->dir = (Dir8)(((int)e->dir + 1) % e->def->dirs);
                    if ((int)e->dir == 0) e->state = (e->state == WALKING) ? IDLE : WALKING;
                }
                e->timer = 0.0f;
            }

            int step = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 10 : 1;
            int fly = (e->state == FLYING && e->def->is_flyer) ? 1 : 0;
            int ci = def_texture_index(e->def);
            int frame = fly ? e->frame % e->def->fly_frames : e->frame % e->def->walk_frames;
            int idx = find_override(ci, (int)e->dir, frame, fly);
            if (idx < 0) {
                idx = anchor_override_count++;
                anchor_overrides[idx] = (AnchorOverride){ci, (int)e->dir, frame, fly, 0, 0};
            }
            if (IsKeyDown(KEY_LEFT)) anchor_overrides[idx].ox += step;
            if (IsKeyDown(KEY_RIGHT)) anchor_overrides[idx].ox -= step;
            if (IsKeyDown(KEY_UP)) anchor_overrides[idx].oy += step;
            if (IsKeyDown(KEY_DOWN)) anchor_overrides[idx].oy -= step;

            if (IsKeyPressed(KEY_P)) {
                printf("// Anchor overrides\n");
                for (int i = 0; i < anchor_override_count; i++) {
                    AnchorOverride *o = &anchor_overrides[i];
                    printf("{%d, %d, %d, %d, %d, %d},\n",
                           o->creature_index, o->dir, o->frame, o->fly, o->ox, o->oy);
                }
            }
        }

        for (int i = 0; i < entity_count; i++) {
            update_entity(&entities[i], dt, edit_mode && i == selected_index, paused);
        }

        BeginDrawing();
        ClearBackground((Color){20, 20, 20, 255});
        DrawRectangle(ROOM_X, ROOM_Y, ROOM_W, ROOM_H, (Color){50, 45, 40, 255});
        DrawRectangleLinesEx((Rectangle){(float)ROOM_X, (float)ROOM_Y, (float)ROOM_W, (float)ROOM_H}, 2.0f, (Color){15, 15, 15, 255});

        for (int i = 0; i < entity_count; i++) draw_entity(&entities[i]);

        draw_hud(edit_mode, paused);
        EndDrawing();
    }

    for (int i = 0; i < (int)CREATURE_COUNT; i++) {
        if (tex_walk[i].id != 0) UnloadTexture(tex_walk[i]);
        if (tex_fly[i].id != 0) UnloadTexture(tex_fly[i]);
    }
    CloseWindow();
    return 0;
}
