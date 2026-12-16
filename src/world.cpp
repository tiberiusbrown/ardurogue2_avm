#include "world.hpp"
#include "game.hpp"
#include <string.h>

namespace rogue {

bool wall_at(int16_t x, int16_t y)
{
    if(x < 0 || x >= MAP_W || y < 0 || y >= MAP_H)
        return true;
    uint16_t index = static_cast<uint16_t>(y * MAP_W + x);
    return (game.walls[index >> 3] & (1u << (index & 7))) != 0;
}

bool wall_exposed(uint8_t x, uint8_t y)
{
    if(x >= MAP_W || y >= MAP_H)
        return false;
    const uint16_t index = static_cast<uint16_t>(y * (MAP_W / 8) + (x >> 3));
    const uint8_t bit = static_cast<uint8_t>(x & 7);
    const uint8_t center = static_cast<uint8_t>(1u << bit);
    if(!(game.walls[index] & center))
        return false;
    // A zero bit in any of the three rows means an adjacent floor tile.
    uint8_t solid = game.walls[index];
    if(y > 0)
        solid &= game.walls[index - MAP_W / 8];
    if(y + 1 < MAP_H)
        solid &= game.walls[index + MAP_W / 8];
    uint8_t neighbors = static_cast<uint8_t>(center | (center << 1) |
                                             (center >> 1));
    if((solid & neighbors) != neighbors)
        return true;
    if(bit == 0 && x > 0) {
        solid = game.walls[index - 1];
        if(y > 0)
            solid &= game.walls[index - MAP_W / 8 - 1];
        if(y + 1 < MAP_H)
            solid &= game.walls[index + MAP_W / 8 - 1];
        return !(solid & 0x80);
    }
    if(bit == 7 && x + 1 < MAP_W) {
        solid = game.walls[index + 1];
        if(y > 0)
            solid &= game.walls[index - MAP_W / 8 + 1];
        if(y + 1 < MAP_H)
            solid &= game.walls[index + MAP_W / 8 + 1];
        return !(solid & 1);
    }
    return false;
}

void carve(uint8_t x, uint8_t y)
{
    uint16_t index = static_cast<uint16_t>(y * MAP_W + x);
    game.walls[index >> 3] &= static_cast<uint8_t>(~(1u << (index & 7)));
}

void explore(Position pos)
{
    uint16_t index = static_cast<uint16_t>(pos.y * MAP_W + pos.x);
    game.explored[index >> 3] |= static_cast<uint8_t>(1u << (index & 7));
}

bool explored(Position pos)
{
    uint16_t index = static_cast<uint16_t>(pos.y * MAP_W + pos.x);
    return (game.explored[index >> 3] & (1u << (index & 7))) != 0;
}

static uint8_t door_rows[MAP_H / 8] = {255,255,255,255};
// Door positions remain fixed during creature actions; opening a door does
// not invalidate this conservative row filter.
void begin_door_lookup()
{
    for(auto& row:door_rows) row=0;
    for(uint8_t i=0;i<game.door_count;++i) {
        uint8_t y=door_position(i).y;
        if(y<MAP_H) door_rows[y>>3] |= static_cast<uint8_t>(1u<<(y&7));
    }
}
void end_door_lookup() { for(auto& row:door_rows) row=255; }

uint8_t door_at(Position pos)
{
    if(pos.y>=MAP_H || !(door_rows[pos.y>>3] & (1u<<(pos.y&7)))) return NONE;
    for(uint8_t i = 0; i < game.door_count; ++i)
        if(door_position(i) == pos)
            return door_hidden(i) ? NONE : i;
    return NONE;
}

bool door_open(uint8_t index)
{
    return (game.doors[index].pos.y & DOOR_OPEN) != 0;
}

void open_door(uint8_t index)
{
    game.doors[index].pos.y |= DOOR_OPEN;
}

void close_door(uint8_t index)
{
    game.doors[index].pos.y &= static_cast<uint8_t>(~DOOR_OPEN);
}

bool door_hidden(uint8_t index)
{
    return (game.doors[index].pos.y & DOOR_HIDDEN) != 0;
}

void reveal_door(uint8_t index)
{
    const Position pos = door_position(index);
    carve(pos.x, pos.y);
    game.doors[index].pos.y &= static_cast<uint8_t>(~DOOR_HIDDEN);
}

void breach_door(Position pos)
{
    for(uint8_t i = 0; i < game.door_count; ++i)
        if(door_position(i) == pos) {
            reveal_door(i);
            open_door(i);
        }
}

Position door_position(uint8_t index)
{
    Position pos = game.doors[index].pos;
    pos.y &= MAP_H - 1;
    return pos;
}

bool blocked(int16_t x, int16_t y)
{
    if(wall_at(x, y))
        return true;
    uint8_t door = door_at({static_cast<uint8_t>(x), static_cast<uint8_t>(y)});
    return door != NONE && !door_open(door);
}

RayResult scan_ray(Position origin, int8_t dx, int8_t dy, uint8_t range)
{
    RayResult result = {origin, origin, NONE, 0, false};
    int16_t x = origin.x, y = origin.y;
    for(uint8_t step = 0; step < range; ++step) {
        x += dx;
        y += dy;
        if(blocked(x, y)) {
            result.blocker = true;
            break;
        }
        result.before = result.end;
        result.end = {static_cast<uint8_t>(x), static_cast<uint8_t>(y)};
        ++result.steps;
        result.monster = monster_at(result.end);
        if(result.monster != NONE) break;
    }
    return result;
}

__attribute__((noinline)) bool line_of_effect(Position from, Position to)
{
    int16_t x=from.x, y=from.y;
    int16_t dx=to.x>x ? to.x-x : x-to.x, dy=to.y>y ? to.y-y : y-to.y;
    int8_t sx=x<to.x ? 1 : -1, sy=y<to.y ? 1 : -1;
    int16_t ix=0, iy=0;
    while(ix<dx || iy<dy) {
        int16_t a=(1+2*ix)*dy, b=(1+2*iy)*dx;
        if(a==b) {
            if(blocked(x+sx,y) || blocked(x,y+sy)) return false;
            x+=sx; y+=sy; ++ix; ++iy;
        } else if(a<b) { x+=sx; ++ix; }
        else { y+=sy; ++iy; }
        if(blocked(x,y)) return false;
    }
    return true;
}

bool can_see(Position pos)
{
    uint8_t tx = pos.x, ty = pos.y;
    int16_t x = game.player.x, y = game.player.y;
    int16_t dx = tx > x ? tx - x : x - tx;
    int16_t dy = ty > y ? ty - y : y - ty;
    if(!in_light_radius(dx, dy, clamp_light_radius(player_light_radius())))
        return false;
    int16_t sx = x < tx ? 1 : -1;
    int16_t sy = y < ty ? 1 : -1;
    int16_t error = dx - dy;
    for(;;) {
        if(x == tx && y == ty)
            return true;
        int16_t twice = 2 * error;
        if(twice > -dy) { error -= dy; x += sx; }
        if(twice < dx) { error += dx; y += sy; }
        if(x == tx && y == ty)
            return true;
        if(blocked(x, y))
            return false;
    }
}

struct LightMasks { uint16_t rows[MAX_LIGHT_RADIUS + 1][13]; };

constexpr LightMasks make_light_masks()
{
    LightMasks masks = {};
    for(uint8_t radius = 0; radius <= MAX_LIGHT_RADIUS; ++radius)
        for(uint8_t sy = 0; sy < 13; ++sy)
            for(uint8_t sx = 0; sx < 13; ++sx)
                if(in_light_radius(static_cast<int16_t>(sx) - 6,
                                   static_cast<int16_t>(sy) - 6, radius))
                    masks.rows[radius][sy] |= static_cast<uint16_t>(1u << sx);
    return masks;
}

static constexpr LightMasks PROGMEM light_masks = make_light_masks();

uint16_t light_mask(uint8_t radius, uint8_t sy)
{
    if(sy >= 13) return 0;
    // Fixed row bases avoid a runtime multiply and its AVM helper stack frame.
    switch(radius) {
    case 0: return light_masks.rows[0][sy];
    case 1: return light_masks.rows[1][sy];
    case 2: return light_masks.rows[2][sy];
    case 3: return light_masks.rows[3][sy];
    case 4: return light_masks.rows[4][sy];
    case 5: return light_masks.rows[5][sy];
    default: return light_masks.rows[6][sy];
    }
}

// Each local ray crosses at most five tiles before its target. Encode an
// intermediate tile as (row << 4) | column, leaving 0xff as the end marker.
// Generating the paths at compile time preserves can_see's Bresenham tie rules
// without repeating its coordinate arithmetic for every tile on every frame.
struct RayPaths { uint8_t steps[13 * 13 * 5]; };

constexpr RayPaths make_ray_paths()
{
    RayPaths paths = {};
    for(int ty = 0; ty < 13; ++ty)
        for(int tx = 0; tx < 13; ++tx) {
            uint8_t* steps = &paths.steps[(ty * 13 + tx) * 5];
            for(int i = 0; i < 5; ++i)
                steps[i] = 0xff;
            int x = 6, y = 6;
            int dx = tx > 6 ? tx - 6 : 6 - tx;
            int dy = ty > 6 ? ty - 6 : 6 - ty;
            int sx = tx > 6 ? 1 : -1;
            int sy = ty > 6 ? 1 : -1;
            int error = dx - dy;
            int count = 0;
            while(x != tx || y != ty) {
                int twice = 2 * error;
                if(twice > -dy) { error -= dy; x += sx; }
                if(twice < dx) { error += dx; y += sy; }
                if(x != tx || y != ty)
                    steps[count++] = static_cast<uint8_t>((y << 4) | x);
            }
        }
    return paths;
}

static constexpr RayPaths PROGMEM ray_paths = make_ray_paths();

// Fixed shared-prefix branches; the generator preserves Bresenham tie rules.
#include "ray_sight_generated.hpp"

bool ray_visible(uint8_t tx, uint8_t ty, const uint16_t opaque[13])
{
    if(tx >= 13 || !(light_mask(player_light_radius(), ty) & (1u << tx)))
        return false;
    return ray_unblocked(tx, ty, opaque);
}

bool ray_unblocked(uint8_t tx, uint8_t ty, const uint16_t opaque[13])
{
    uint8_t ray = static_cast<uint8_t>((ty << 3) + (ty << 2) + ty + tx);
    uint16_t offset = static_cast<uint16_t>((static_cast<uint16_t>(ray) << 2) + ray);
    // Read only traversed flash bytes instead of copying a ray onto the stack.
    for(uint8_t i = 0; i < 5; ++i) {
        uint8_t tile = ray_paths.steps[offset + i];
        if(tile == 0xff)
            return true;
        if(opaque[tile >> 4] & (1u << (tile & 0x0f)))
            return false;
    }
    return true;
}

} // namespace rogue
