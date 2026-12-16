#include "spells.hpp"
#include "companions.hpp"
#include "game_internal.hpp"
#include <avm.h>
#include "app_state.hpp"
#include "game.hpp"
#include "feature_icons.hpp"
#include "render.hpp"
#include "status.hpp"
#include "world.hpp"

namespace rogue {

static bool play_render_pending = false;

void defer_play_render() { play_render_pending = true; }

void restore_play_render()
{
    if(play_render_pending) render_play();
}

void status_clear()
{
    avm_draw_filled_rect_black(65, 23, 63, 41);
    reset_status_position();
}

static const uint8_t PROGMEM monster_icons[] = {
    4, 4, // width, height; four vertical columns per frame
    0x00, 0x00, 0x00, 0x00, // none
    0x00, 0x0f, 0x0a, 0x04, // bat
    0x00, 0x0b, 0x0d, 0x00, // snake
    0x00, 0x0f, 0x05, 0x0a, // rattlesnake
    0x09, 0x0d, 0x0b, 0x09, // zombie
    0x00, 0x0b, 0x0f, 0x00, // goblin
    0x00, 0x0f, 0x05, 0x02, // phantom
    0x00, 0x0f, 0x09, 0x0f, // orc
    0x00, 0x07, 0x0a, 0x00, // tarantula
    0x00, 0x0f, 0x02, 0x0c, // hobgoblin
    0x00, 0x0f, 0x02, 0x0f, // mimic
    0x00, 0x09, 0x0f, 0x09, // incubus
    0x00, 0x01, 0x0f, 0x01, // troll
    0x00, 0x06, 0x09, 0x0d, // griffin
    0x0f, 0x09, 0x09, 0x06, // dragon
    0x00, 0x0e, 0x05, 0x0e, // fallen angel
    0x00, 0x0f, 0x08, 0x08, // Lord of Darkness
    0x0f, 0x04, 0x04, 0x0c, // h
    0x08, 0x0a, 0x05, 0x01, // s
    0x06, 0x0c, 0x0c, 0x06, // w
    0x02, 0x05, 0x05, 0x0e, // g
    0x00, 0x04, 0x0a, 0x0f, // dog
};
static_assert(sizeof(monster_icons) == 2 + 4 * MONSTER_TYPES,
              "monster icon roster changed");
// Shared visual categories are independent of ItemType ordering and roster size.
enum ItemIconCategory : uint8_t {
    ICON_NONE, ICON_AMMO, ICON_FOOD, ICON_POTION, ICON_WEAPON, ICON_ARMOR,
    ICON_AMULET, ICON_RING, ICON_SCROLL, ICON_WAND, ICON_LIGHT, ICON_SHIELD, ICON_SPELLBOOK, ITEM_ICON_CATEGORIES
};
static const uint8_t PROGMEM item_icons[] = {
    4, 4, // width, height; four vertical columns per frame
    0x00, 0x00, 0x00, 0x00, // none
    0x08, 0x04, 0x02, 0x01, // ammo
    0x09, 0x04, 0x02, 0x09, // food
    0x00, 0x0b, 0x0b, 0x00, // potion
    0x00, 0x04, 0x0f, 0x04, // weapon
    0x00, 0x0f, 0x09, 0x00, // armor
    0x00, 0x06, 0x00, 0x06, // amulet
    0x00, 0x0a, 0x0a, 0x0a, // ring
    0x00, 0x01, 0x0b, 0x03, // scroll
    0x01, 0x02, 0x04, 0x08, // wand
    0x00, 0x02, 0x0d, 0x02, // light
    0x03, 0x0d, 0x0d, 0x03, // shield
    0x00, 0x02, 0x07, 0x02, // spellbook
};
static_assert(sizeof(item_icons) == 2 + 4 * ITEM_ICON_CATEGORIES,
              "item icon categories changed");

uint8_t item_icon(uint8_t type)
{
    if(type == SPELLBOOK) return ICON_SPELLBOOK;
    if(is_light(type)) return ICON_LIGHT;
    if(is_shield(type)) return ICON_SHIELD;
    if(is_ammo(type)) return ICON_AMMO;
    if(is_weapon(type)) return ICON_WEAPON;
    if(is_worn(type)) return ICON_ARMOR;
    if(is_potion(type) || is_relic_potion(type)) return ICON_POTION;
    if(is_scroll(type) || is_relic_scroll(type)) return ICON_SCROLL;
    if(is_relic_wand(type)) return ICON_WAND;
    if(is_amulet(type) || type == YENDOR_AMULET) return ICON_AMULET;
    if(is_ring(type)) return ICON_RING;
    if(is_wand(type)) return ICON_WAND;
    return type == FOOD ? ICON_FOOD : ICON_NONE;
}

uint8_t mimic_icon(MimicAppearance appearance)
{
    switch(appearance) {
    case MIMIC_SCROLL: return ICON_SCROLL;
    case MIMIC_POTION: return ICON_POTION;
    case MIMIC_AMULET: return ICON_AMULET;
    case MIMIC_RING: return ICON_RING;
    case MIMIC_WAND: return ICON_WAND;
    default: return ICON_NONE;
    }
}
enum MapIconCategory : uint8_t {
    PLAYER_ICON, DOWN_STAIRS_ICON, UP_STAIRS_ICON, CLOSED_DOOR_ICON, OPEN_DOOR_ICON,
    MAP_ICON_CATEGORIES
};
static const uint8_t PROGMEM map_icons[] = {
    4, 4,
    0x06, 0x0f, 0x0f, 0x06, // player
    0x0f, 0x0e, 0x0c, 0x08, // down stairs
    0x08, 0x0c, 0x0e, 0x0f, // up stairs
    0x0e, 0x0f, 0x0b, 0x0e, // closed door
    0x0e, 0x01, 0x01, 0x0e, // open door
};
static_assert(sizeof(map_icons) == 2 + 4 * MAP_ICON_CATEGORIES,
              "map icon categories changed");

static bool screen_tile(Position pos, uint8_t& sx, uint8_t& sy)
{
    int16_t dx = static_cast<int16_t>(pos.x) - game.player.x + 6;
    int16_t dy = static_cast<int16_t>(pos.y) - game.player.y + 6;
    if(dx < 0 || dx >= 13 || dy < 0 || dy >= 13)
        return false;
    sx = static_cast<uint8_t>(dx);
    sy = static_cast<uint8_t>(dy);
    return true;
}

static void animation_wait()
{
    uint16_t until = static_cast<uint16_t>(avm_millis() + 100);
    while(static_cast<int16_t>(avm_millis() - until) < 0)
        avm_idle();
}

// Clear the effect's pixels in the eight neighboring positions, then draw
// its 4x4 sprite. The shortened erase sprite clips to the dungeon pane at x=64.
static void effect_sprite(uint8_t sx, uint8_t sy)
{
    static const uint8_t PROGMEM effect[] = {4, 4, 0x00, 0x0e, 0x0a, 0x0e};
    static const uint8_t PROGMEM edge_effect[] = {3, 4, 0x00, 0x0e, 0x0a};
    int16_t x = static_cast<int16_t>(sx) * 5;
    int16_t y = static_cast<int16_t>(sy) * 5;
    for(int8_t oy = -1; oy <= 1; ++oy)
        for(int8_t ox = -1; ox <= 1; ++ox) {
            if(!ox && !oy) continue;
            avm_draw_sprite_erase(x + ox, y + oy,
                                  x + ox > 60 ? edge_effect : effect, 0);
        }
    avm_draw_sprite_self_masked(x, y, effect, 0);
}

static void draw_effect_tile(int16_t x, int16_t y)
{
    if(x >= 0 && x < MAP_W && y >= 0 && y < MAP_H) {
        uint8_t sx, sy;
        if(screen_tile({static_cast<uint8_t>(x), static_cast<uint8_t>(y)}, sx, sy))
            effect_sprite(sx, sy);
    }
}

#if !defined(ARDUROGUE2_BENCH)
static void animation_tile(int16_t x, int16_t y)
{
    draw_effect_tile(x, y);
    avm_display(false);
    animation_wait();
}
#endif

__attribute__((noinline)) void animate_ray(Position origin, int8_t dx,
                                           int8_t dy, uint8_t steps)
{
#if defined(ARDUROGUE2_BENCH)
    (void)origin; (void)dx; (void)dy; (void)steps;
#else
    render_play();
    int16_t x = origin.x, y = origin.y;
    for(uint8_t step = 0; step < steps; ++step) {
        x += dx;
        y += dy;
        animation_tile(x, y);
    }
    render_play();
    avm_display(false);
#endif
}

// Four 4x4 arrow frames, one for each cardinal direction.
__attribute__((noinline)) void animate_arrow(Position origin, int8_t dx, int8_t dy, uint8_t steps)
{
#if defined(ARDUROGUE2_BENCH)
    // Benchmark contract excludes animation; retain production render setup.
    (void)origin; (void)dx; (void)dy; (void)steps;
    render_play(); avm_display(false);
#else
    static const uint8_t PROGMEM arrows[] = {
        4, 4,
        0x02, 0x0f, 0x02, 0x00,
        0x04, 0x04, 0x0e, 0x04,
        0x04, 0x0f, 0x04, 0x00,
        0x04, 0x0e, 0x04, 0x04,
    };
    uint8_t direction = dy < 0 ? 0 : dx > 0 ? 1 : dy > 0 ? 2 : 3;
    Position pos = origin;
    for(uint8_t step = 0; step < steps; ++step) {
        render_play();
        pos.x = static_cast<uint8_t>(pos.x + dx);
        pos.y = static_cast<uint8_t>(pos.y + dy);
        uint8_t sx, sy;
        if(screen_tile(pos, sx, sy))
            avm_draw_sprite_overwrite(sx * 5, sy * 5, arrows, direction);
        avm_display(false);
        uint16_t until = static_cast<uint16_t>(avm_millis() + 60);
        while(static_cast<int16_t>(avm_millis() - until) < 0) avm_idle();
    }
    render_play();
    avm_display(false);
#endif
}

#if !defined(ARDUROGUE2_BENCH)
__attribute__((noinline)) static void lightning_segment(int16_t x, int16_t y, int16_t tx, int16_t ty) {
    int16_t dx=tx>x ? tx-x : x-tx, dy=ty>y ? ty-y : y-ty;
    int8_t sx=x<tx ? 1 : -1, sy=y<ty ? 1 : -1;
    int16_t error=dx-dy;
    for(;;) {
        avm_draw_filled_rect_white(x,y,1,1);
        if(x==tx && y==ty) break;
        int16_t twice=error*2;
        if(twice>-dy) { error-=dy; x+=sx; }
        if(twice<dx) { error+=dx; y+=sy; }
    }
}
#endif
__attribute__((noinline)) void animate_lightning(Position from, Position to)
{
#if defined(ARDUROGUE2_BENCH)
    (void)from; (void)to;
#else
    render_play();
    // A single short zigzag flash, including the initial ray. No saved animation state.
    uint8_t x1,y1,x2,y2;
    if(screen_tile(from,x1,y1) && screen_tile(to,x2,y2)) {
        int16_t ax=x1*5+2, ay=y1*5+2, bx=x2*5+2, by=y2*5+2;
        int16_t mx=(ax+bx)/2, my=(ay+by)/2;
        lightning_segment(ax,ay,mx+1,my-1);
        lightning_segment(mx+1,my-1,bx,by);
        avm_display(false);
        animation_wait();
    }
    render_play(); avm_display(false);
#endif
}

__attribute__((noinline)) void animate_fire_burst(Position center)
{
#if defined(ARDUROGUE2_BENCH)
    // Turn benchmarks exclude the explosion's deliberate animation delays.
    (void)center;
#else
    static const int8_t PROGMEM offsets[] = {
        0, 0, -1, -1, 0, -1, 1, -1, 1, 0,
        1, 1, 0, 1, -1, 1, -1, 0
    };
    render_play();
    for(uint8_t i = 0; i < 18; i += 2)
        animation_tile(static_cast<int16_t>(center.x) + offsets[i],
                       static_cast<int16_t>(center.y) + offsets[i + 1]);
    render_play();
    avm_display(false);
#endif
}

#if !defined(ARDUROGUE2_BENCH)
__attribute__((noinline)) static void draw_spreading_rays(
    Position origin, const uint8_t steps[4])
{
    static const int8_t PROGMEM directions[] = {0, -1, 1, 0, 0, 1, -1, 0};
    uint8_t maximum = 0;
    for(uint8_t i = 0; i < 4; ++i)
        if(steps[i] > maximum) maximum = steps[i];
    for(uint8_t step = 1; step <= maximum; ++step) {
        for(uint8_t i = 0; i < 4; ++i)
            if(step <= steps[i])
                draw_effect_tile(static_cast<int16_t>(origin.x) +
                                     directions[i * 2] * step,
                                 static_cast<int16_t>(origin.y) +
                                     directions[i * 2 + 1] * step);
        avm_display(false);
        animation_wait();
    }
}

#endif

__attribute__((noinline)) void animate_spreading_rays(
    Position origin, const uint8_t steps[4])
{
#if defined(ARDUROGUE2_BENCH)
    (void)origin; (void)steps;
#else
    render_play();
    draw_spreading_rays(origin, steps);
    render_play();
    avm_display(false);
#endif
}

__attribute__((noinline)) static void draw_fire_bursts(
    const Position* centers, uint8_t count, bool powerful)
{
    static const int8_t PROGMEM offsets[] = {
        0, 0, -1, -1, 0, -1, 1, -1, 1, 0,
        1, 1, 0, 1, -1, 1, -1, 0
    };
    for(uint8_t i = 0; i < 18; i += 2) {
        for(uint8_t j = 0; j < count; ++j)
            draw_effect_tile(static_cast<int16_t>(centers[j].x) + offsets[i],
                             static_cast<int16_t>(centers[j].y) + offsets[i + 1]);
        avm_display(false);
        animation_wait();
    }
    if(powerful) {
        for(uint8_t frame = 0; frame < 4; ++frame) {
            for(uint8_t j = 0; j < count; ++j) {
                for(int8_t n = -2; n <= 2; ++n) {
                    int8_t ox = frame == 0 || frame == 2 ? n :
                        frame == 1 ? 2 : -2;
                    int8_t oy = frame == 0 ? -2 : frame == 2 ? 2 : n;
                    if((frame == 1 || frame == 3) && (n == -2 || n == 2))
                        continue;
                    draw_effect_tile(static_cast<int16_t>(centers[j].x) + ox,
                                     static_cast<int16_t>(centers[j].y) + oy);
                }
            }
            avm_display(false);
            animation_wait();
        }
    }
}

__attribute__((noinline)) void animate_fire_bursts(
    const Position* centers, uint8_t count, bool powerful)
{
    render_play();
    draw_fire_bursts(centers, count, powerful);
    render_play();
    avm_display(false);
}

static bool in_sight(Position pos, const uint16_t sight[13],
              uint8_t& sx, uint8_t& sy)
{
    return screen_tile(pos, sx, sy) && (sight[sy] & (1u << sx));
}

// Keep viewport bounds separate from the visibility masks so the temporary
// ray blockers can be released before drawing.
struct DungeonView {
    int16_t left, top;
    uint8_t first_sx, end_sx, first_sy, end_sy;
};

static uint16_t map_row_bits(const uint8_t* map, uint8_t y, int16_t left,
                             uint8_t width)
{
    // Callers extract only the 13-tile viewport or its 15-tile wall halo.
    uint16_t mask = width == 13 ? 0x1fff : 0x7fff;
    if(y >= MAP_H || left <= -static_cast<int16_t>(width) || left >= MAP_W)
        return mask;
    // Most viewport rows are wholly within the map. Avoid clipping arithmetic
    // on this measured hot path; the edge path retains solid outside cells.
    if(left >= 0 && left + width <= MAP_W) {
        const uint8_t* source = map + static_cast<uint16_t>(y) * (MAP_W / 8) + (left >> 3);
        uint8_t shift = left & 7;
        uint16_t bits = source[0];
        if(shift + width > 8) bits |= static_cast<uint16_t>(source[1]) << 8;
        bits >>= shift;
        if(shift + width > 16) bits |= static_cast<uint16_t>(source[2]) << (16 - shift);
        return bits & mask;
    }
    uint8_t first = left < 0 ? static_cast<uint8_t>(-left) : 0;
    uint8_t end = left + width > MAP_W
        ? static_cast<uint8_t>(MAP_W - left) : width;
    uint8_t x = static_cast<uint8_t>(left + first);
    uint8_t shift = x & 7;
    uint8_t count = end - first;
    const uint8_t* source = map + static_cast<uint16_t>(y) * (MAP_W / 8) +
        (x >> 3);
    // The clipped run determines which bytes exist in this map row. Keep
    // the third byte separate so extraction needs only a 16-bit temporary.
    uint16_t bits = source[0];
    if(shift + count > 8)
        bits |= static_cast<uint16_t>(source[1]) << 8;
    bits >>= shift;
    if(shift + count > 16)
        bits |= static_cast<uint16_t>(source[2]) << (16 - shift);
    uint16_t run = static_cast<uint16_t>((1u << count) - 1);
    uint16_t valid = static_cast<uint16_t>(run << first);
    return static_cast<uint16_t>((mask & ~valid) | ((bits & run) << first));
}

uint16_t wall_row_bits(uint8_t y, int16_t left)
{
    return map_row_bits(game.walls, y, left, 13);
}

__attribute__((noinline)) static void build_view_walls(
    const DungeonView& view, uint16_t walls[13])
{
    for(uint8_t sy = 0; sy < 13; ++sy)
        walls[sy] = 0x1fff;
    for(uint8_t sy = view.first_sy; sy < view.end_sy; ++sy)
        walls[sy] = wall_row_bits(static_cast<uint8_t>(view.top + sy), view.left);
    for(uint8_t i = 0; i < game.door_count; ++i) {
        Position door = door_position(i);
        uint8_t sx, sy;
        if(!door_open(i) && screen_tile(door, sx, sy))
            walls[sy] |= static_cast<uint16_t>(1u << sx);
    }
}

__attribute__((noinline)) static void reveal_view_floor(
    const DungeonView& view, uint16_t sight[13], uint8_t radius)
{
    uint16_t valid = static_cast<uint16_t>(((1u << view.end_sx) - 1) &
                                          ~((1u << view.first_sx) - 1));
    for(uint8_t sy = 0; sy < 13; ++sy) {
        if(sy < view.first_sy || sy >= view.end_sy) {
            sight[sy] = 0;
            continue;
        }
        sight[sy] &= static_cast<uint16_t>(valid & light_mask(radius, sy));
    }
}

__attribute__((noinline)) static void reveal_view_walls(
    const DungeonView& view, uint16_t sight[13], const uint16_t walls[13],
    uint8_t radius)
{
    // A ray to the center of a corridor wall can cross an earlier wall.
    // Reveal walls touching visible, non-opaque floor within the circular
    // light radius, without extending visibility through closed doors.
    uint16_t valid = static_cast<uint16_t>(((1u << view.end_sx) - 1) &
                                          ~((1u << view.first_sx) - 1));
    for(uint8_t sy = view.first_sy; sy < view.end_sy; ++sy) {
        uint16_t floor_sight = sight[sy] & ~walls[sy];
        uint16_t adjacent = static_cast<uint16_t>((floor_sight << 1) |
                                                   (floor_sight >> 1));
        if(sy > 0)
            adjacent |= sight[sy - 1] & ~walls[sy - 1];
        if(sy < 12)
            adjacent |= sight[sy + 1] & ~walls[sy + 1];
        sight[sy] |= static_cast<uint16_t>(adjacent & walls[sy] & valid &
                                          light_mask(radius, sy));
    }
}

__attribute__((noinline)) static void explore_view(
    const DungeonView& view, const uint16_t sight[13])
{
    uint8_t x = static_cast<uint8_t>(view.left + view.first_sx);
    uint8_t shift = x & 7;
    uint8_t count = view.end_sx - view.first_sx;
    uint8_t* row = game.explored + static_cast<uint16_t>(view.top + view.first_sy) *
                                      (MAP_W / 8);
    for(uint8_t sy = view.first_sy; sy < view.end_sy; ++sy, row += MAP_W / 8) {
        uint16_t bits = static_cast<uint16_t>(sight[sy] >> view.first_sx);
        uint8_t* output = row + (x >> 3);
        output[0] |= static_cast<uint8_t>(bits << shift);
        if(shift + count > 8)
            output[1] |= static_cast<uint8_t>(bits >> (8 - shift));
        if(shift + count > 16)
            output[2] |= static_cast<uint8_t>(bits >> (16 - shift));
    }
}

struct TerrainRow {
    uint16_t walls, shown_walls;
};

__attribute__((always_inline)) static inline uint16_t two_columns(uint8_t mask)
{
    uint16_t pair = static_cast<uint16_t>(mask | (uint16_t(mask) << 8));
    return pair;
}
__attribute__((always_inline)) static inline void or_two_columns(uint8_t* output, uint16_t mask)
{
    uint16_t pixels;
    __builtin_memcpy(&pixels,output,sizeof pixels);
    pixels |= mask;
    __builtin_memcpy(output,&pixels,sizeof pixels);
}

__attribute__((always_inline)) static inline void draw_terrain_row(
    uint16_t floor, uint16_t walls, uint16_t below, uint8_t sy)
{
    uint8_t y = static_cast<uint8_t>(sy * 5);
    uint8_t shift = y & 7;
    uint8_t* output = __avm_framebuffer + static_cast<uint16_t>(y >> 3) * 128;
    // Vertical masks depend only on the row, not each wall tile/column.
    uint8_t low_full = static_cast<uint8_t>(0x1f << shift);
    uint8_t low_short = static_cast<uint8_t>(0x0f << shift);
    uint8_t high_full = shift > 3 && y < 60 ? static_cast<uint8_t>(0x1f >> (8 - shift)) : 0;
    uint8_t high_short = shift > 4 && y < 60 ? static_cast<uint8_t>(0x0f >> (8 - shift)) : 0;
    uint16_t low_full_columns=two_columns(low_full), low_short_columns=two_columns(low_short);
    uint16_t high_full_columns=two_columns(high_full), high_short_columns=two_columns(high_short);
    uint8_t dot = static_cast<uint8_t>(1u << ((shift + 2) & 7));
    uint8_t* dots = output + (shift < 6 ? 2 : 130);
#if defined(__clang__)
#pragma clang loop unroll(full)
#endif
    for(uint8_t sx = 0; sx < 13; ++sx, output += 5, dots += 5,
        floor >>= 1, walls >>= 1, below >>= 1) {
        if(walls & 1) {
            uint16_t first=below & 1 ? low_full_columns : low_short_columns;
            or_two_columns(output,first); or_two_columns(output+2,first);
            uint8_t second = below & 1 ? high_full : high_short;
            if(second) {
                uint16_t second_pair=below & 1 ? high_full_columns : high_short_columns;
                or_two_columns(output+128,second_pair); or_two_columns(output+130,second_pair);
            }
            if(walls & 2) {
                output[4] |= low_short;
                if(high_short) output[132] |= high_short;
            }
        } else if(floor & 1) {
            *dots |= dot;
        }
    }
}

__attribute__((noinline)) static void build_view_terrain(
    const DungeonView& view, TerrainRow terrain[13])
{
    uint16_t valid = static_cast<uint16_t>(((1u << view.end_sx) - 1) &
                                          ~((1u << view.first_sx) - 1));
    // Adjacent terrain rows share their wall halo. Roll three scalar rows
    // instead of extracting the same map row three times per render.
    uint8_t y = static_cast<uint8_t>(view.top + view.first_sy);
    uint16_t above = map_row_bits(game.walls, static_cast<uint8_t>(y - 1), view.left - 1, 15);
    uint16_t center = map_row_bits(game.walls, y, view.left - 1, 15);
    for(uint8_t sy = view.first_sy; sy < view.end_sy; ++sy, ++y) {
        uint16_t below = map_row_bits(game.walls, static_cast<uint8_t>(y + 1), view.left - 1, 15);
        uint16_t solid = above & center & below;
        uint16_t exposed = static_cast<uint16_t>(center & ~(solid & (solid << 1) & (solid >> 1)));
        terrain[sy] = {static_cast<uint16_t>((center >> 1) & 0x1fff),
            static_cast<uint16_t>((exposed >> 1) & map_row_bits(game.explored, y, view.left, 13) & valid)};
        above = center; center = below;
    }
}

__attribute__((noinline)) static void draw_view_terrain(
    const DungeonView& view, const uint16_t sight[13], const TerrainRow terrain[13])
{
    // All exploration and wall exposure are complete before joining tiles.
    for(uint8_t sy = view.first_sy; sy < view.end_sy; ++sy)
        draw_terrain_row(static_cast<uint16_t>(sight[sy] & ~terrain[sy].walls),
                         terrain[sy].shown_walls,
                         sy + 1 < view.end_sy ? terrain[sy + 1].shown_walls : 0, sy);
}

__attribute__((noinline)) static void draw_view_objects(const uint16_t sight[13])
{
    for(uint8_t i = 0; i < game.door_count; ++i) {
        Position door = door_position(i);
        uint8_t sx, sy;
        if(!door_hidden(i) && screen_tile(door, sx, sy) && explored(door))
            avm_draw_sprite_overwrite(sx * 5, sy * 5, map_icons,
                                      door_open(i) ? OPEN_DOOR_ICON : CLOSED_DOOR_ICON);
    }
    uint8_t sx, sy;
    if(screen_tile(game.up, sx, sy) && explored(game.up))
        avm_draw_sprite_overwrite(sx * 5, sy * 5, map_icons, UP_STAIRS_ICON);
    if(game.floor < FLOORS - 1 &&
       screen_tile(game.down, sx, sy) && explored(game.down))
        avm_draw_sprite_overwrite(sx * 5, sy * 5, map_icons, DOWN_STAIRS_ICON);
    for(const MapFeature& feature : game.features)
        if(feature.id && screen_tile(feature.pos, sx, sy) && explored(feature.pos))
            avm_draw_sprite_self_masked(sx * 5, sy * 5, feature_icons, feature.id);
    for(const GroundItem& ground : game.ground)
        if(ground.item.type && in_sight(ground.pos, sight, sx, sy))
            avm_draw_sprite_overwrite(sx * 5, sy * 5, item_icons,
                                      item_icon(ground.item.type));
    for(uint8_t i = 0; i < MONSTERS; ++i) {
        const Monster& monster = game.monsters[i];
        if(player_can_see_monster(i) &&
           in_sight(monster.pos, sight, sx, sy)) {
            bool disguised = monster.type == MIMIC && !(monster.state & MON_AGGRO);
            avm_draw_sprite_overwrite(sx * 5, sy * 5,
                                      disguised ? item_icons : monster_icons,
                                      disguised ? mimic_icon(mimic_appearance(monster))
                                                : monster.type);
        }
    }
    avm_draw_sprite_overwrite(30, 30, map_icons, PLAYER_ICON);
}

__attribute__((noinline)) static void reveal_view(
    const DungeonView& view, uint16_t sight[13], uint16_t walls[13])
{
    uint8_t radius = player_light_radius();
    build_view_walls(view, walls);
    ray_sight(walls, sight);
    reveal_view_floor(view, sight, radius);
    reveal_view_walls(view, sight, walls, radius);
    explore_view(view, sight);
}

// The blockers' storage is reused for terrain rows after visibility.
union ViewScratch {
    uint16_t walls[13];
    TerrainRow terrain[13];
};

// The dungeon view takes no RAM of its own: its working buffers borrow the top
// two pages of the screen buffer right of the divider. The view's tiles end at
// column 64, so nothing else touches them until render_play clears that corner.
constexpr uint16_t VIEW_BUFFER = 66, VIEW_BUFFER_BYTES = 128 - VIEW_BUFFER;
constexpr uint16_t SIGHT_BYTES = 13 * sizeof(uint16_t);
static_assert(sizeof(DungeonView) + SIGHT_BYTES <= VIEW_BUFFER_BYTES &&
              sizeof(ViewScratch) <= VIEW_BUFFER_BYTES, "view buffers leave the corner");

__attribute__((noinline)) static void render_dungeon_view()
{
    // Rendering cannot reenter itself, so one set of buffers is enough.
    uint8_t* const page = __avm_framebuffer + VIEW_BUFFER;
    DungeonView& view = *reinterpret_cast<DungeonView*>(page);
    uint16_t* const sight = reinterpret_cast<uint16_t*>(page + sizeof(DungeonView));
    ViewScratch& scratch = *reinterpret_cast<ViewScratch*>(page + 128);
    view.left = static_cast<int16_t>(game.player.x) - 6;
    view.top = static_cast<int16_t>(game.player.y) - 6;
    view.first_sx = view.left < 0 ? static_cast<uint8_t>(-view.left) : 0;
    view.end_sx = view.left + 13 > MAP_W
        ? static_cast<uint8_t>(MAP_W - view.left) : 13;
    view.first_sy = view.top < 0 ? static_cast<uint8_t>(-view.top) : 0;
    view.end_sy = view.top + 13 > MAP_H
        ? static_cast<uint8_t>(MAP_H - view.top) : 13;
    reveal_view(view, sight, scratch.walls);
    build_view_terrain(view, scratch.terrain);
    draw_view_terrain(view, sight, scratch.terrain);
    draw_view_objects(sight);
}

__attribute__((noinline)) static void render_stats()
{
    avm_draw_textf_P(67, 5, F("D%u LV%u"), game.floor + 1, game.level);
    if(game.hunger < STUDY_HUNGRY) {
        if(game.hunger) avm_draw_text_P(104, 5, F("Hungry"));
        else avm_draw_text_P(99, 5, F("Starving"));
    }
    avm_draw_textf_P(67, 13, F("HP: %u/%u"), game.hp, player_max_hp());
    avm_draw_textf_P(67, 20, F("MP: %u/%u"), game.mana, player_max_mana());
}

__attribute__((noinline)) void render_play()
{
    play_render_pending = false;
    avm_draw_filled_rect_black(0, 0, 65, 64);
    render_dungeon_view();
    // Clear the corner only now: the view used it for its working buffers.
    avm_draw_filled_rect_black(65, 0, 63, 23);
    avm_draw_filled_rect_white(64, 0, 1, 64);
    render_stats();
    if(studying() && !session.study_message) render_study();
}

__attribute__((noinline)) void render_study()
{
    status_clear();
    avm_draw_text_P(67, 30, F("Studying"));
    avm_draw_text_P(67, 38, spell_name(session.study_spell));
    uint8_t duration = spell_study_turns(session.study_spell);
    avm_draw_filled_rect_white(68, 42, 56, 6);
    avm_draw_filled_rect_black(69, 43, 54, 4);
    avm_draw_filled_rect_white(70, 44, uint16_t(session.study_progress) * 52 / duration, 2);
    avm_draw_textf_P(68, 56, F("%u/%u"), session.study_progress, duration);
    // Four distinct rune phases, including turns without a bar-pixel change.
    uint8_t phase = session.study_progress & 3;
    avm_draw_filled_rect_white(114 + (phase & 1) * 5, 51 + (phase >> 1) * 5, 3, 3);
    avm_draw_text_P(67, 63, F("B: Cancel"));
}

__attribute__((noinline)) void update_generation_render(uint8_t percent)
{
    // Input is paused during make_floor, so reuse its repeat timer and menu
    // fields instead of allocating permanent loading state or map scratch.
    if(percent <= 100) ui.selection = percent;
    uint16_t now = avm_millis();
    if(static_cast<int16_t>(now - ui.next_repeat_ms) < 0) return;
    ui.next_repeat_ms = static_cast<uint16_t>(now + 150);

    static const uint8_t PROGMEM orbit[] = {
        30, 6, 40, 10, 44, 20, 40, 30, 30, 34, 20, 30, 16, 20, 20, 10
    };
    // Keep the display buffer intact between displays. Only repaint the two
    // moving regions; labels, divider, stats and status retain their pixels.
    avm_draw_filled_rect_black(16, 6, 32, 32);
    avm_draw_sprite_overwrite(30, 20, map_icons, PLAYER_ICON);
    for(uint8_t trail = 0; trail < 3; ++trail) {
        uint8_t at = static_cast<uint8_t>(((ui.held_direction - trail) & 7) * 2);
        avm_draw_filled_rect_white(orbit[at], orbit[at + 1],
                                  static_cast<uint8_t>(4 - trail),
                                  static_cast<uint8_t>(4 - trail));
    }
    avm_draw_filled_rect_black(8, 53, 48, 4);
    avm_draw_filled_rect_white(8, 53, static_cast<uint8_t>(ui.selection * 48u / 100), 4);
    // A moving glint keeps the bar alive even within a long generation phase.
    uint8_t glint = static_cast<uint8_t>(ui.held_direction * 3u % 44);
    avm_draw_filled_rect_white(static_cast<int16_t>(8 + glint), 54, 4, 2);
    ++ui.held_direction;
    avm_display(false);
}

__attribute__((noinline)) void begin_generation_render()
{
    play_render_pending = false;
    avm_draw_filled_rect_black(0, 0, 128, 64);
    avm_draw_filled_rect_white(64, 0, 1, 64);
    render_stats();
    status_clear();
    status(F("Preparing a new floor."));
    avm_draw_text_P(6, 46, F("Generating..."));
    avm_draw_filled_rect_white(7, 52, 50, 6);
    ui.selection = 0;
    ui.held_direction = 0;
    ui.next_repeat_ms = avm_millis();
    update_generation_render(0);
}

void end_generation_render()
{
    ui.next_repeat_ms = avm_millis();
    update_generation_render(100);
    status_clear();
    ui.selection = 0;
    ui.held_direction = 0;
    ui.repeat_suppressed = true;
    ui.dirty = true;
}


// Title and end-screen art. The end-screen frames follow RunResult.
static const uint8_t PROGMEM torch_art[] = {
    7, 14,
    0x00, 0x38, 0x6c, 0x47, 0x7e, 0x38, 0x00,
    0x01, 0x03, 0x1f, 0x3f, 0x1f, 0x03, 0x01,
};
static const uint8_t PROGMEM result_art[] = {
    11, 11,
    0x78, 0xfe, 0xce, 0x8f, 0xcf, 0x7f, 0xcf, 0x8f, 0xce, 0xfe, 0x78, // skull
    0x00, 0x00, 0x03, 0x05, 0x03, 0x05, 0x03, 0x05, 0x03, 0x00, 0x00,
    0x01, 0x03, 0xc4, 0xe8, 0x30, 0xb0, 0x30, 0xe8, 0xc4, 0x03, 0x01, // amulet
    0x00, 0x00, 0x01, 0x03, 0x06, 0x06, 0x06, 0x03, 0x01, 0x00, 0x00,
    0xf8, 0x06, 0x02, 0xf9, 0xfd, 0xfd, 0xfd, 0xb9, 0x42, 0x06, 0xf8, // door
    0x07, 0x04, 0x04, 0x07, 0x07, 0x07, 0x07, 0x07, 0x04, 0x04, 0x07,
};

static void draw_centered(int16_t y, const char AVM_PROGMEM* text)
{
    avm_draw_text_P((129 - avm_text_width_P(text)) / 2, y, text);
}

// A centered heading in the display font; returns its left edge.
static uint8_t draw_heading(int16_t y, const char AVM_PROGMEM* text)
{
    avm_set_text_font(AVM_FONT_BIRCHLEAF);
    avm_set_text_mode(AVM_TEXT_WHITE_TRANSPARENT);
    const uint8_t x = static_cast<uint8_t>((129 - avm_text_width_P(text)) / 2);
    avm_draw_text_P(x, y, text);
    avm_set_text_mode(AVM_TEXT_OVERWRITE);
    avm_set_text_font(AVM_FONT_BR5D);
    return x;
}

static const uint8_t AVM_PROGMEM yesno_buttons[] = {
    7, 7,
    0x1c, 0x3e, 0x43, 0x75, 0x43, 0x3e, 0x1c, // A
    0x1c, 0x3e, 0x41, 0x55, 0x6b, 0x3e, 0x1c, // B
};

static void draw_button(uint8_t x, uint8_t y, uint8_t button, const char AVM_PROGMEM* label)
{
    avm_draw_sprite_overwrite(x, y, yesno_buttons, button);
    avm_draw_text_P(x + 9, y + 6, label);
}

// How a run ended, in words. A monster's name follows its phrase.
static const char AVM_PROGMEM* cause_phrase(uint8_t cause)
{
    switch(cause) {
    case CAUSE_STARVATION: return F("Starved to death");
    case CAUSE_SPIKE_TRAP: return F("Impaled on spikes");
    case CAUSE_DART_TRAP: return F("Struck by a poison dart");
    case CAUSE_FLAME_TRAP: return F("Burned by a flame trap");
    case CAUSE_FROST_TRAP: return F("Frozen by a frost trap");
    case CAUSE_DRAIN_TRAP: return F("Drained by a magic trap");
    case CAUSE_RUST_TRAP: return F("Dissolved by a rust trap");
    case CAUSE_RUNESTONE: return F("Seared by a runestone");
    case CAUSE_HARM_POTION: return F("Drank a deadly potion");
    case CAUSE_WAND: return F("Felled by a wand backfire");
    case CAUSE_OWN_FIRE: return F("Went up in flames");
    case CAUSE_BLOOD_MAGIC: return F("Bled dry by blood magic");
    case CAUSE_CURSED_RING: return F("Bitten by a cursed ring");
    case CAUSE_CURSED_AMULET: return F("Drained by a cursed amulet");
    case CAUSE_STORMBRINGER: return F("Devoured by Stormbringer");
    case CAUSE_ESCAPED: return F("Escaped with the Amulet!");
    case CAUSE_QUIT: return F("Abandoned the quest");
    case LORD: return F("Killed by ");
    default: {
        const char first = *monster_name(cause);
        return first == 'a' || first == 'e' || first == 'i' || first == 'o'
            ? F("Killed by an ") : F("Killed by a ");
    }
    }
}

static uint8_t cause_width(uint8_t cause)
{
    uint8_t width = static_cast<uint8_t>(avm_text_width_P(cause_phrase(cause)));
    if(cause < MONSTER_TYPES)
        width += static_cast<uint8_t>(avm_text_width_P(monster_name(cause)));
    return width;
}

static void draw_cause(int16_t x, int16_t y, uint8_t cause)
{
    x = avm_draw_text_P(x, y, cause_phrase(cause)).x;
    if(cause < MONSTER_TYPES) avm_draw_text_P(x, y, monster_name(cause));
}

// One run per row: the score, right-aligned, then how it ended. The marked row
// is inverted, which needs a pitch of at least eight.
__attribute__((noinline)) static void render_high_scores(uint8_t y, uint8_t marked, uint8_t pitch)
{
    for(uint8_t row = 0; row < HIGH_SCORES; ++row, y += pitch) {
        const uint8_t cause = high_score_cause(game.high_scores, row);
        if(cause == CAUSE_NONE) break;
        const uint16_t score = game.high_scores.score[row];
        if(row == marked) {
            avm_draw_filled_rect_white(0, y - 6, 128, 8);
            avm_set_text_mode(AVM_TEXT_BLACK_TRANSPARENT);
        }
        uint8_t x = 20;
        for(uint16_t digits = score; digits >= 10; digits /= 10) x -= 4;
        avm_draw_textf_P(x, y, F("%u"), score);
        draw_cause(28, y, cause);
        avm_set_text_mode(AVM_TEXT_OVERWRITE);
    }
}

// Avoid carrying all screen renderers' locals into render_play's frame.
__attribute__((noinline)) static void render_title()
{
    avm_draw_sprite_overwrite(4, 2, torch_art, 0);
    avm_draw_sprite_overwrite(117, 2, torch_art, 0);
    draw_heading(13, F("ArduRogue 2"));
    if(ui.has_save) {
        draw_button(19, 18, 0, F("Continue"));
        draw_button(65, 18, 1, F("New Game"));
    } else {
        draw_button(42, 18, 0, F("New Game"));
    }
    if(high_score_cause(game.high_scores, 0) == CAUSE_NONE) {
        avm_draw_filled_rect_white(4, 30, 120, 1);
        avm_draw_sprite_overwrite(58, 36, result_art, ESCAPED);
        draw_centered(58, F("The Amulet awaits..."));
        return;
    }
    const char AVM_PROGMEM* title = F("High Scores");
    const uint8_t width = static_cast<uint8_t>(avm_text_width_P(title));
    const uint8_t x = static_cast<uint8_t>((129 - width) / 2);
    avm_draw_filled_rect_white(4, 30, x - 8, 1);
    avm_draw_filled_rect_white(x + width + 3, 30, 121 - x - width, 1);
    avm_draw_text_P(x, 33, title);
    render_high_scores(41, NONE, 7);
}

__attribute__((noinline)) static void render_menu()
{
    static const char AVM_PROGMEM* const AVM_PROGMEM names[] = {
        F("Wait/Search"), F("Use Item"), F("Cast Spell"), F("Throw/Shoot"), F("Drop Item"),
        F("Close Door"),
        F("Character"), F("Full Map"), F("Companions"), F("Save & Exit"), F("Abandon Game")
    };
    static_assert(sizeof names / sizeof names[0] == MENU_ENTRIES, "menu rows");
    // Only the right pane is replaced; the dungeon stays in the framebuffer.
    avm_draw_filled_rect_black(65, 0, 63, 64);
    const bool game_page = menu_game_page(ui.selection);
    const char AVM_PROGMEM* title = game_page ? F("Game") : F("Actions");
    avm_draw_text_P(67, 6, F("<"));
    avm_draw_text_P(97 - avm_text_width_P(title) / 2, 6, title);
    avm_draw_text_P(123, 6, F(">"));
    avm_draw_filled_rect_white(66, 8, 62, 1);
    const uint8_t end = game_page ? MENU_ENTRIES : MENU_ACTIONS;
    uint8_t y = 16;
    // Rows are eight apart so the selection bar clears its neighbors' letters.
    for(uint8_t i = game_page ? MENU_ACTIONS : 0; i < end; ++i, y += 8) {
        if(i == ui.selection) {
            avm_draw_filled_rect_white(66, y - 6, 62, 8);
            avm_set_text_mode(AVM_TEXT_BLACK_TRANSPARENT);
        }
        avm_draw_text_P(74, y, names[i]);
        avm_set_text_mode(AVM_TEXT_OVERWRITE);
    }
}

// Conditions on the character screen flow left to right and wrap.
static void draw_condition(bool active, const char AVM_PROGMEM* name, uint8_t& x, uint8_t& y)
{
    if(!active) return;
    const int16_t width = avm_draw_text_P(128, y, name).x - 128; // Measure offscreen.
    if(x > 1 && x + width > 128) {
        x = 1;
        y = static_cast<uint8_t>(y + 7);
    }
    x = static_cast<uint8_t>(avm_draw_text_P(x, y, name).x + 3);
}

__attribute__((noinline)) static void render_conditions()
{
    uint8_t x = 1, y = 49;
    draw_condition(!game.hunger, F("Starving"), x, y);
    draw_condition(game.hunger && game.hunger < STUDY_HUNGRY, F("Hungry"), x, y);
    draw_condition(game.paralyzed, F("Paralyzed"), x, y);
    draw_condition(game.confused, F("Confused"), x, y);
    draw_condition(game.blindness, F("Blind"), x, y);
    draw_condition(game.slowed, F("Slowed"), x, y);
    draw_condition(game.weakened, F("Weakened"), x, y);
    draw_condition(player_is_invisible(), F("Invisible"), x, y);
    draw_condition(game.see_invisible, F("See invis."), x, y);
    draw_condition(game.haste, F("Haste"), x, y);
    draw_condition(game.levitation, F("Levitating"), x, y);
    draw_condition(game.fire_resistance, F("Fire resist"), x, y);
    // Speed is a turn cost, so a lower value than the base is faster.
    const uint8_t cost = player_speed_cost();
    draw_condition(cost < game.speed && !game.haste, F("Fast"), x, y);
    draw_condition(cost > game.speed && !game.slowed, F("Sluggish"), x, y);
    if(x == 1) avm_draw_text_P(1, 49, F("No active effects"));
}

__attribute__((noinline)) static void render_character()
{
    avm_draw_textf_P(1, 7, F("Level %u"), game.level);
    if(game.level < MAX_LEVEL) avm_draw_textf_P(40, 7, F("XP %u/%u"), game.xp, level_xp(game.level));
    else avm_draw_text_P(40, 7, F("XP Max"));
    avm_draw_textf_P(90, 7, F("Food %u%%"), static_cast<uint8_t>(game.hunger * 100u / 255));
    avm_draw_textf_P(1, 14, F("HP %u/%u"), game.hp, player_max_hp());
    avm_draw_textf_P(66, 14, F("MP %u/%u"), game.mana, player_max_mana());
    const uint8_t strength = player_strength();
    avm_draw_textf_P(1, 21, F("Strength %u"), strength);
    avm_draw_textf_P(66, 21, F("Dexterity %u"), player_dexterity());
    // Damage before the target's Defense; a dagger deals it twice.
    const uint8_t type = equipped_type(game.weapon_slot);
    const WeaponDefinition weapon = weapon_definition(type);
    const int8_t enchant = type ? equipment_enchant(game.inventory[game.weapon_slot]) : 0;
    const auto cursor = avm_draw_textf_P(1, 28, F("Damage %u-%u"),
        physical_raw_damage(weapon.minimum_damage, strength, enchant),
        physical_raw_damage(weapon.maximum_damage, strength, enchant));
    if(weapon_strikes_twice(type)) avm_draw_text_P(cursor.x, 28, F(" x2"));
    avm_draw_textf_P(66, 28, F("Defense %u"), player_defense());
    avm_draw_textf_P(1, 35, F("Aim %u"), player_accuracy());
    avm_draw_textf_P(66, 35, F("Dodge %u"), player_dodge());
    avm_draw_textf_P(1, 42, F("Magic res. %u"), game.magic_resistance);
    avm_draw_textf_P(66, 42, F("Light %u"), player_light_radius());
    render_conditions();
}

// What the selected weapon, armor or relic does, in one line.
__attribute__((noinline)) static void render_item_summary(const Item& item)
{
    const uint8_t type = item.type;
    const bool known = item_is_identified(item);
    const bool cursed = known && item_is_cursed(item);
    const int8_t enchant = known ? equipment_enchant(item) : 0;
    const char AVM_PROGMEM* text = nullptr;
    int16_t x = 1;
    if(is_weapon(type)) {
        const WeaponDefinition roll = shown_damage(type, enchant);
        x = avm_draw_textf_P(1, 63, is_bow(type) ? F("Shoots %d-%d") : F("Damage %d-%d"),
            roll.minimum_damage, roll.maximum_damage).x;
        switch(type) {
        case SHORT_BOW: text = F("range 5"); break;
        case LONG_BOW: text = F("range 6"); break;
        case DAGGER: text = F("strikes twice"); break;
        case SPEAR: text = F("reaches 2 ahead"); break;
        case LONG_SWORD: text = F("Defense +1"); break;
        case MACE: text = F("ignores Defense"); break;
        case TWO_HANDED_SWORD: text = F("sweeps, no shield"); break;
        case STORMBRINGER: text = F("arcs, may bite"); break;
        case GLASS_SWORD: text = F("may shatter"); break;
        default: text = F("crushes, shoves"); break;
        }
    } else if(is_armor(type) || is_shield(type) || is_helm(type) || is_boots(type)) {
        const GearDefinition gear = gear_definition(type);
        const int8_t defense = static_cast<int8_t>(gear.defense + enchant);
        int8_t dodge = gear.dodge;
        if(type == WINGED_BOOTS && cursed) dodge = -2;
        if(defense) x = avm_draw_textf_P(1, 63, F("Defense %d"), defense).x;
        if(dodge) {
            if(x > 1) x = avm_draw_text_P(x, 63, F(", ")).x;
            x = avm_draw_textf_P(x, 63, F("Dodge %c%u"), dodge < 0 ? '-' : '+',
                static_cast<uint8_t>(dodge < 0 ? -dodge : dodge)).x;
        }
        switch(type) {
        case DRAGONHIDE: text = cursed ? F("burns") : F("fireproof"); break;
        case TITAN_PLATE: if(cursed) text = F("slow"); break;
        case MINERS_HELM: text = F("light +1"); break;
        case HORNED_HELM: text = cursed ? F("Strength -2") : F("Strength +2"); break;
        case SEEING_HELM: text = cursed ? F("light -1") : F("true sight"); break;
        case SOFT_BOOTS: text = F("Foes notice you late"); break;
        case SPEED_BOOTS: text = cursed ? F("you move slower") : F("you move faster"); break;
        case WINGED_BOOTS: if(!cursed) text = F("over traps"); break;
        default: break;
        }
    } else {
        switch(type) {
        case ARROWS: text = F("Shoot with a bow, or throw"); break;
        case ELIXIR_OF_LIFE: text = F("Full heal, max HP +10"); break;
        case TITANS_BLOOD: text = F("Strength +2, Dexterity +1"); break;
        case SCROLL_ANNIHILATION: text = F("Slays every foe you see"); break;
        case SCROLL_STASIS: text = F("Freezes every foe here"); break;
        case WAND_DEATH: text = F("Slays one foe"); break;
        case WAND_STORMS: text = F("Lightning hits all you see"); break;
        default: break;
        }
    }
    if(!text) return;
    if(x > 1) x = avm_draw_text_P(x, 63, F(", ")).x;
    avm_draw_text_P(x, 63, text);
}

// Keep the modal rendering boundary visible to complete-response profiling.
__attribute__((noinline)) void render_inventory(const char AVM_PROGMEM* prompt,
                      const InventoryView& view, uint8_t selection, uint8_t top,
                      uint8_t total)
{
    avm_draw_filled_rect_black(0, 0, 128, 64);
    avm_draw_text_P(1, 7, prompt);
    avm_draw_filled_rect_white(1, 9, 127, 1);
    if(!total) {
        avm_draw_text_P(8, 18, F("Empty"));
        return;
    }
    for(uint8_t row = 0; row < INVENTORY_VISIBLE_ROWS; ++row) {
        uint8_t index = static_cast<uint8_t>(top + row);
        if(index >= total) break;
        int16_t y = static_cast<int16_t>(18 + row * 7);
        uint8_t entry = view.entry_at(index);
        if(entry >= INVENTORY) {
            switch(entry - INVENTORY) {
            case WEAPONS: avm_draw_text_P(1, y, F("Weapons")); break;
            case AMMO: avm_draw_text_P(1, y, F("Ammo")); break;
            case ARMORS: avm_draw_text_P(1, y, F("Armor")); break;
            case OFFHANDS: avm_draw_text_P(1, y, F("Offhand")); break;
            case RINGS: avm_draw_text_P(1, y, F("Rings")); break;
            case AMULETS: avm_draw_text_P(1, y, F("Amulets")); break;
            case WANDS: avm_draw_text_P(1, y, F("Wands")); break;
            case POTIONS: avm_draw_text_P(1, y, F("Potions")); break;
            case SCROLLS: avm_draw_text_P(1, y, F("Scrolls")); break;
            case SPELLBOOKS: avm_draw_text_P(1, y, F("Spellbooks")); break;
            case FOODS: avm_draw_text_P(1, y, F("Food")); break;
            default: avm_draw_text_P(1, y, F("Quest")); break;
            }
            continue;
        }
        const Item& item = game.inventory[entry];
        if(entry == selection) {
            avm_draw_filled_rect_white(0, y - 6, 128, 7);
            avm_set_text_mode(AVM_TEXT_BLACK_TRANSPARENT);
        }
        // Marks share the indent, leaving the rest of the row for the name:
        // a small square for gear in use and "!" for a known curse.
        if(wielded_or_worn(entry) || game.offhand_slot == entry || game.amulet_slot == entry ||
           game.ring_slots[0] == entry || game.ring_slots[1] == entry) {
            if(entry == selection) avm_draw_filled_rect_black(1, y - 4, 3, 3);
            else avm_draw_filled_rect_white(1, y - 4, 3, 3);
        }
        if(item_is_identified(item) && item_is_cursed(item))
            avm_draw_text_P(5, y, F("!"));
        draw_item_text(8, y, item);
        avm_set_text_mode(AVM_TEXT_OVERWRITE);
    }
    if(selection < INVENTORY) {
        avm_draw_filled_rect_white(1, 55, 127, 1);
        render_item_summary(game.inventory[selection]);
    }
}

__attribute__((noinline)) void render_spellbook(uint8_t book, const SpellbookView& view,
                                               uint8_t selection, uint8_t top)
{
    avm_draw_filled_rect_black(0, 0, 128, 64);
    avm_draw_text(1, 7, spellbook_name(book));
    avm_draw_filled_rect_white(1, 9, 127, 1);
    for(uint8_t row = 0; row < SPELLBOOK_VISIBLE_ROWS; ++row) {
        uint8_t spell = view.entry_at(static_cast<uint8_t>(top + row));
        if(spell == NONE) break;
        int16_t y = static_cast<int16_t>(18 + row * 7);
        bool known = (view.known & spell_bit(spell)) != 0;
        if(spell == selection) {
            avm_draw_filled_rect_white(7, y - 6, 121, 7);
            avm_set_text_mode(AVM_TEXT_BLACK_TRANSPARENT);
        }
        avm_draw_text_P(8, y, spell_name(spell));
        if(known) avm_draw_text(98, y, F("Known"));
        else avm_draw_textf(108, y, F("%ut"), spell_study_turns(spell));
        avm_set_text_mode(AVM_TEXT_OVERWRITE);
    }
}

static const uint8_t AVM_PROGMEM dpad_art[] = {
    17, 17,
    0xc0, 0xe0, 0xe0, 0x60, 0x20, 0xfe, 0xef, 0xe7, 0x63, 0xe7, 0xef, 0xfe, 0x20, 0x60, 0xe0, 0xe0, 0xc0,
    0x07, 0x0f, 0x0e, 0x0c, 0x08, 0xff, 0xef, 0xce, 0x8c, 0xce, 0xef, 0xff, 0x08, 0x0c, 0x0e, 0x0f, 0x07,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Centered heading and rule over a prompt in the status pane.
static void draw_pane_title(const char AVM_PROGMEM* title)
{
    avm_draw_text_P(97 - avm_text_width_P(title) / 2, 30, title);
    avm_draw_filled_rect_white(66, 32, 62, 1);
}

// The question, with the pad that answers it on the right.
static void draw_dpad_question(const char AVM_PROGMEM* what)
{
    avm_draw_text_P(69, 42, F("Which"));
    avm_draw_text_P(69, 49, what);
    avm_draw_sprite_overwrite(108, 36, dpad_art, 0);
}

__attribute__((noinline)) static void render_direction_prompt()
{
    render_play();
    status_clear();
    draw_pane_title(ui.mode == CLOSE_DIRECTION ? F("Close Door") : ui.mode == WAND_DIRECTION
        ? F("Use Wand") : ui.mode == SPELL_DIRECTION ? spell_name(ui.selection) : F("Throw/Shoot"));
    draw_dpad_question(F("direction?"));
    draw_button(72, 57, 1, F("Back"));
}

// Word-wraps a flash string across the screen, seven pixels to a line.
static void draw_wrapped(uint8_t y, const char AVM_PROGMEM* text)
{
    uint8_t x = 1;
    char word[16];
    while(*text) {
        uint8_t n = 0;
        while(*text && *text != ' ' && n < sizeof word - 1) word[n++] = *text++;
        while(*text == ' ') ++text;
        word[n] = 0;
        const uint8_t width = static_cast<uint8_t>(avm_draw_text(128, y, word).x - 128); // Measure offscreen.
        if(x > 1 && x + width > 128) {
            x = 1;
            y = static_cast<uint8_t>(y + 7);
        }
        x = static_cast<uint8_t>(avm_draw_text(x, y, word).x + 3);
    }
}

constexpr uint8_t SPELL_ROWS = 4;

__attribute__((noinline)) static void render_spells()
{
    avm_draw_text_P(1, 6, F("Cast Spell"));
    avm_draw_textf_P(94, 6, F("MP %u/%u"), game.mana, player_max_mana());
    avm_draw_filled_rect_white(0, 7, 128, 1);
    uint8_t known = 0, selected_row = 0;
    for(uint8_t i = 0; i < SPELL_COUNT; ++i) {
        if(!(game.known_spells & spell_bit(i))) continue;
        if(i < ui.selection) ++selected_row;
        ++known;
    }
    const uint8_t top = selected_row < SPELL_ROWS ? 0 : selected_row - (SPELL_ROWS - 1);
    uint8_t row = 0, y = 15;
    for(uint8_t spell = 0; spell < SPELL_COUNT; ++spell) {
        if(!(game.known_spells & spell_bit(spell))) continue;
        if(row++ < top) continue;
        if(row > top + SPELL_ROWS) break;
        if(spell == ui.selection) {
            avm_draw_filled_rect_white(0, y - 6, 125, 8);
            avm_set_text_mode(AVM_TEXT_BLACK_TRANSPARENT);
        }
        avm_draw_text_P(3, y, spell_name(spell));
        avm_draw_textf_P(100, y, F("%u MP"), spell_cost(spell));
        if(game.mana < spell_cost(spell)) avm_draw_text_P(120, y, F("!"));
        avm_set_text_mode(AVM_TEXT_OVERWRITE);
        y = static_cast<uint8_t>(y + 8);
    }
    if(known > SPELL_ROWS) // Scroll position.
        avm_draw_filled_rect_white(126, static_cast<uint8_t>(9 + 32 * top / known), 2,
                                   32 * SPELL_ROWS / known);
    avm_draw_filled_rect_white(0, 42, 128, 1);
    draw_wrapped(49, spell_description(ui.selection)); // Three lines at most.
}

__attribute__((noinline)) static void render_spell_target()
{
    render_play(); status_clear();
    const bool taming = ui.mode == TAMING_TARGET;
    draw_pane_title(taming ? F("Taming") : F("Exchange"));
    draw_dpad_question(F("target?"));
    draw_button(68, 57, 0, taming ? F("Read") : F("Cast"));
    draw_button(100, 57, 1, F("Back"));
    if(taming ? taming_target(ui.use_target) : exchange_target(ui.use_target)) {
        const Position pos = game.monsters[ui.use_target].pos;
        avm_draw_filled_rect_white((int16_t(pos.x) - game.player.x + 6) * 5,
                                  (int16_t(pos.y) - game.player.y + 6) * 5 + 4, 4, 1);
    }
}

__attribute__((noinline)) static void render_companions()
{
    avm_draw_text_P(1, 7, ui.mode == DISMISS_CONFIRM ? F("DISMISS PERMANENTLY?") : F("COMPANIONS"));
    uint8_t row = 0;
    for(uint8_t i = HOSTILE_MONSTERS; i < MONSTERS; ++i) {
        const Monster& pet = game.monsters[i];
        if(!pet.type) continue;
        int16_t y = 17 + row++ * 7;
        if(i == ui.selection) avm_draw_text_P(1, y, F(">"));
        avm_draw_text_P(9, y, monster_name(pet.type));
        avm_draw_textf_P(87, y, F("%u/%u"), pet.hp, monster_health(pet.type));
    }
    if(!row) avm_draw_text_P(1, 22, F("No companions."));
    if(friendly_slot(ui.selection) && game.monsters[ui.selection].type) {
        const Monster& pet = game.monsters[ui.selection];
        avm_draw_text_P(1, 46, (pet.state & MON_SUMMONED) ? F("Summoned") : F("Tamed"));
        int16_t x = 47;
        if(pet.stun) x = avm_draw_text_P(x, 46, F("Stun ")).x;
        if(monster_effect(pet, MON_CONFUSED)) x = avm_draw_text_P(x, 46, (pet.state & MON_BLINDED) ? F("Blind ") : F("Conf ")).x;
        if(monster_effect(pet, MON_SLOWED)) x = avm_draw_text_P(x, 46, F("Slow ")).x;
        x=1;
        if(monster_effect(pet, MON_WEAKENED)) x=avm_draw_text_P(x,54,F("Weak ")).x;
        if(pet.state & MON_AFRAID) x=avm_draw_text_P(x,54,F("Afraid ")).x;
        if(monster_effect(pet, MON_INVISIBLE)) avm_draw_text_P(x,54,F("Invisible"));
    }
    avm_draw_text_P(38, 63, ui.mode == DISMISS_CONFIRM ? F("A:YES  B:CANCEL") : F("A:DISMISS B:BACK"));
}

static uint16_t full_map_wall_word(uint16_t index)
{
    return static_cast<uint16_t>(game.walls[index] | (uint16_t(game.walls[index + 1]) << 8));
}

static uint16_t full_map_solid_word(uint16_t index, uint8_t y)
{
    uint16_t solid = full_map_wall_word(index);
    if(y) solid &= full_map_wall_word(index - MAP_W / 8);
    if(y + 1 < MAP_H) solid &= full_map_wall_word(index + MAP_W / 8);
    return solid;
}

__attribute__((noinline)) static void draw_full_map_walls()
{
    for(uint8_t y = 0; y < MAP_H; ++y) {
        uint16_t row = static_cast<uint16_t>(y) * (MAP_W / 8);
        uint16_t left = 0xffff, solid = full_map_solid_word(row, y);
        uint8_t mask = static_cast<uint8_t>(3u << ((y & 3) * 2));
        uint8_t* pixels = __avm_framebuffer + static_cast<uint16_t>(y >> 2) * 128;
        for(uint8_t byte = 0; byte < MAP_W / 8; byte += 2) {
            uint16_t right = byte + 2 < MAP_W / 8 ? full_map_solid_word(row + byte + 2, y) : 0xffff;
            // Match wall_exposed's 3x3 neighborhood, sixteen cells at a time.
            uint16_t interior = solid & static_cast<uint16_t>((solid << 1) | (left >> 15)) &
                static_cast<uint16_t>((solid >> 1) | (right << 15));
            uint16_t known = game.explored[row + byte] | (uint16_t(game.explored[row + byte + 1]) << 8);
            uint16_t exposed = full_map_wall_word(row + byte) & static_cast<uint16_t>(~interior) & known;
            static const uint8_t PROGMEM first_bit[] = {0,0,1,0,2,0,1,0,3,0,1,0,2,0,1,0};
            uint16_t remaining = exposed;
            while(remaining) {
                uint16_t part = remaining;
                uint8_t bit = 0;
                if(!(part & 255)) { part >>= 8; bit = 8; }
                if(!(part & 15)) { part >>= 4; bit += 4; }
                bit += first_bit[part & 15];
                pixels[bit * 2] |= mask; pixels[bit * 2 + 1] |= mask;
                remaining &= static_cast<uint16_t>(remaining - 1);
            }
            pixels += 32;
            left = solid; solid = right;
        }
    }
}

__attribute__((noinline)) static void draw_full_map_floor()
{
    uint8_t radius = player_light_radius();
    if(radius <= 1) {
        for(int16_t y = int16_t(game.player.y) - radius; y <= game.player.y + radius; ++y)
            for(int16_t x = int16_t(game.player.x) - radius; x <= game.player.x + radius; ++x) {
                if(x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) continue;
                Position pos{static_cast<uint8_t>(x), static_cast<uint8_t>(y)};
                if(explored(pos) && !wall_exposed(pos.x,pos.y) && can_see(pos))
                    __avm_framebuffer[(y >> 2) * 128 + x * 2] |= static_cast<uint8_t>(1u << ((y & 3) * 2));
            }
        return;
    }
    DungeonView view;
    view.left = static_cast<int16_t>(game.player.x) - 6;
    view.top = static_cast<int16_t>(game.player.y) - 6;
    view.first_sx = view.left < 0 ? static_cast<uint8_t>(-view.left) : 0;
    view.end_sx = view.left + 13 > MAP_W ? static_cast<uint8_t>(MAP_W - view.left) : 13;
    view.first_sy = view.top < 0 ? static_cast<uint8_t>(-view.top) : 0;
    view.end_sy = view.top + 13 > MAP_H ? static_cast<uint8_t>(MAP_H - view.top) : 13;
    uint16_t walls[13], sight[13];
    build_view_walls(view, walls);
    ray_sight(walls, sight);
    reveal_view_floor(view, sight, radius);
    for(uint8_t sy = view.first_sy; sy < view.end_sy; ++sy)
        for(uint8_t sx = view.first_sx; sx < view.end_sx; ++sx) {
            if(!(sight[sy] & (1u << sx))) continue;
            Position pos{static_cast<uint8_t>(view.left + sx), static_cast<uint8_t>(view.top + sy)};
            if(explored(pos) && !wall_exposed(pos.x,pos.y))
                __avm_framebuffer[(pos.y >> 2) * 128 + pos.x * 2] |= static_cast<uint8_t>(1u << ((pos.y & 3) * 2));
        }
}

__attribute__((noinline)) static void render_full_map()
{
    draw_full_map_walls();
    draw_full_map_floor();
    if(ui.mode != OBJECT_MAP) for(const MapFeature& feature : game.features)
        if(feature.id && !feature_is_hidden(feature.id) && explored(feature.pos))
            avm_draw_filled_rect_white(feature.pos.x * 2, feature.pos.y * 2, 2, 2);
    if(ui.mode == OBJECT_MAP) for(const GroundItem& ground : game.ground) {
        if(!ground.item.type || ground.pos.x >= MAP_W || ground.pos.y >= MAP_H) continue;
        // Two off-diagonal pixels distinguish objects from the player's diagonal.
        avm_draw_filled_rect_black(ground.pos.x * 2, ground.pos.y * 2, 2, 2);
        avm_draw_filled_rect_white(ground.pos.x * 2 + 1, ground.pos.y * 2, 1, 1);
        avm_draw_filled_rect_white(ground.pos.x * 2, ground.pos.y * 2 + 1, 1, 1);
    }
    avm_draw_filled_rect_white(game.player.x * 2, game.player.y * 2, 1, 1);
    avm_draw_filled_rect_white(game.player.x * 2 + 1, game.player.y * 2 + 1, 1, 1);
}

__attribute__((noinline)) static void render_end()
{
    const RunResult result = run_result(session.end_cause);
    const uint8_t left = draw_heading(12, result == ESCAPED ? F("Victory!") :
        result == ABANDONED ? F("Farewell") : F("You Died"));
    avm_draw_sprite_overwrite(left - 16, 2, result_art, result);
    avm_draw_sprite_overwrite(132 - left, 2, result_art, result);
    draw_cause((129 - cause_width(session.end_cause)) / 2, 23, session.end_cause);
    avm_draw_textf_P(2, 30, F("Score %u"), game.score);
    draw_button(103, 24, 0, F("Title"));
    avm_draw_filled_rect_white(0, 31, 128, 1);
    // A new run ranks above equal scores, so its row is the first match.
    uint8_t marked = 0;
    while(marked < HIGH_SCORES && (game.high_scores.score[marked] != game.score ||
          high_score_cause(game.high_scores, marked) != session.end_cause))
        ++marked;
    render_high_scores(38, marked, 8);
}

__attribute__((noinline)) void render()
{
    play_render_pending = false;
    // The frame held after a run ends keeps the messages saying what happened.
    if(ui.mode != PLAY && ui.mode != MENU && ui.mode != END_PENDING)
        avm_draw_filled_rect_black(0, 0, 128, 64);
    switch(ui.mode) {
    case TITLE: render_title(); break;
    case PLAY: render_play(); break;
    case MENU: render_menu(); break;
    case PROJECTILE_DIRECTION: render_direction_prompt(); break;
    case WAND_DIRECTION: render_direction_prompt(); break;
    case SPELL_DIRECTION: case CLOSE_DIRECTION: render_direction_prompt(); break;
    case SPELL_MENU: render_spells(); break;
    case SPELL_TARGET: case TAMING_TARGET: render_spell_target(); break;
    case COMPANIONS: case DISMISS_CONFIRM: render_companions(); break;
    case FULL_MAP: render_full_map(); break;
    case OBJECT_MAP: render_full_map(); break;
    case END: render_end(); break;
    case END_PENDING: render_play(); break;
    case CHARACTER: render_character(); break;
    }
    avm_display(false);
    ui.dirty = false;
}

__attribute__((noinline)) void render_yesno_prompt(
    const char AVM_PROGMEM* prompt_text, const Item* item)
{
    restore_play_render();
    status(prompt_text);
    if(item) status(*item, '?');
    uint8_t buttons_y = static_cast<uint8_t>(status_baseline() + 3);
    if(buttons_y > 56) buttons_y = 56;
    avm_draw_sprite_overwrite(72, buttons_y, yesno_buttons, 0);
    avm_draw_sprite_overwrite(104, buttons_y, yesno_buttons, 1);
    avm_draw_text_P(83, buttons_y + 6, F("Yes"));
    avm_draw_text_P(115, buttons_y + 6, F("No"));
    avm_display(false);
}
} // namespace rogue
