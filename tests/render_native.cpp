#include "app_state.hpp"
#include "game.hpp"
#include "spells.hpp"
#include "features.hpp"
#include "feature_icons.hpp"
#include "game_internal.hpp"
#include "help.hpp"
#include "render.hpp"
#include "status.hpp"
#include "status_advances.hpp"
#include "text.hpp"
#include "ui.hpp"
#include "world.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

uint8_t __avm_framebuffer[1024] = {};
void (*avm_test_text_hook)(int16_t, int16_t, const char*) = nullptr;
uint8_t avm_test_buttons[16] = {};
uint8_t avm_test_button_count = 0, avm_test_button_index = 0;
unsigned avm_test_displays = 0;
uint16_t avm_test_millis = 0;
namespace rogue {
Game game = {};
void invalidate_saved_game() {}
void resume_saved_game() {}
void save_resumable_game() {}
}

static uint32_t hash_bytes(uint32_t hash, const uint8_t* bytes, size_t size)
{
    for(size_t i = 0; i < size; ++i)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

static std::string pickup_message;
static int16_t pickup_next_x, pickup_last_y;
static void capture_pickup_message(int16_t x, int16_t y, const char* text)
{
    if(x < 67 || x >= 128 || y < 23 || !std::strcmp(text, "[more]")) return;
    if(!pickup_message.empty() && (x != pickup_next_x || y != pickup_last_y)) pickup_message += ' ';
    pickup_message += text;
    pickup_next_x = int16_t(x + std::strlen(text) * 4); pickup_last_y = y;
}

static void pickup_fixture()
{
    using namespace rogue;
    game = {}; game.helm_slot = game.boots_slot = NONE; session = {NONE, DEATH, false}; ui = {}; ui.mode = PLAY;
    game.player = {10, 10}; game.up = {2, 2}; game.down = {40, 20};
    game.hp = game.max_hp = 100; game.hunger = 220; game.speed = 4; game.level = 1;
    game.random_state = 123;
    game.weapon_slot = game.armor_slot = game.amulet_slot = game.offhand_slot =
        game.helm_slot =
        game.boots_slot =
        game.ring_slots[0] = game.ring_slots[1] = NONE;
    status_clear(); pickup_message.clear();
}

static bool check_pickup_messages()
{
    using namespace rogue;
    struct Case {
        uint8_t type, carried, incoming; bool known; const char* expected;
        uint8_t left = 0; PickupResult result = PICKUP_TAKEN;
    };
    const Case cases[] = {
        {POTION_HEALING, 0, 1, false, "You picked up a red potion."},
        {POTION_HEALING, 0, 3, false, "You picked up 3 red potions."},
        {POTION_HEALING, 2, 1, false, "You have 3 red potions."},
        {POTION_HEALING, 62, 3, false, "You have 63 red potions.", 2},
        {POTION_HEALING, 63, 1, false, "You can't carry any more red potions.", 1, PICKUP_LIMIT},
        {POTION_HEALING, 63, 1, true, "You can't carry any more potions of healing.", 1, PICKUP_LIMIT},
        {POTION_HEALING, 2, 1, true, "You have 3 potions of healing."},
        {ARROWS, 0, 3, false, "You picked up 3 arrows."},
        {ARROWS, 10, 3, false, "You have 13 arrows."},
        {ARROWS, 254, 2, false, "You have 255 arrows.", 1},
        {ARROWS, 255, 3, false, "You can't carry any more arrows.", 3, PICKUP_LIMIT},
        {FOOD, 2, 1, false, "You have 3 food rations."},
        {SCROLL_MAPPING, 2, 1, false, "You have 3 faded scrolls."},
        {SCROLL_MAPPING, 2, 1, true, "You have 3 scrolls of magic mapping."},
        {LONG_SWORD, 1, 1, false, "You picked up a long sword."},
    };
    for(const Case& c : cases) {
        pickup_fixture();
        // Choose the run's red/faded appearance without revealing the item type.
        game.run_seed = 1;
        while((is_potion(c.type) || is_scroll(c.type)) && item_appearance(c.type) != 0)
            if(++game.run_seed == 0) return false;
        if(c.known) identify_type(c.type);
        uint16_t remaining = c.carried;
        for(Item& item : game.inventory) {
            if(!remaining) break;
            uint8_t quantity = remaining > maximum_stack(c.type) ? maximum_stack(c.type) : uint8_t(remaining);
            item = {c.type, quantity}; remaining -= quantity;
        }
        game.ground[5] = {game.player, {c.type, c.incoming}};
        avm_test_text_hook = capture_pickup_message;
        PickupResult result = take_item(5);
        avm_test_text_hook = nullptr;
        unsigned stacks = 0;
        for(Item item : game.inventory) stacks += item.type == c.type;
        if(result != c.result || pickup_message != c.expected ||
           bool(game.ground[5].item.type) != bool(c.left) ||
           (c.left && item_value(game.ground[5].item) != c.left) ||
           game.turns != (c.result == PICKUP_TAKEN ? 1 : 0) ||
           (is_stackable(c.type) && stacks != 1)) {
            std::fprintf(stderr, "Pickup message: %s != %s\n", pickup_message.c_str(), c.expected);
            return false;
        }
    }
    // Full-pack exchanges cannot bypass an existing stack's limit.
    for(uint8_t slot : {uint8_t(0), uint8_t(1)}) {
        pickup_fixture();
        for(Item& item : game.inventory) item = make_equipment(LONG_SWORD, 0);
        game.inventory[0] = {ARROWS, 255};
        game.ground[5] = {game.player, {ARROWS, 3}};
        if(take_item(5) != PICKUP_LIMIT || game.turns || swap_ground_item(5, slot)) return false;
        game.ground[5] = {game.player, {FOOD, 3}};
        if(take_item(5) != PICKUP_NEEDS_SWAP || game.turns) return false;
        status_clear();
        avm_test_text_hook = capture_pickup_message;
        bool swapped = swap_ground_item(5, slot);
        avm_test_text_hook = nullptr;
        const char* expected = slot == 0 ? "You picked up 3 food rations. You leave 255 arrows behind." :
            "You picked up 3 food rations. You leave a long sword behind.";
        if(!swapped || pickup_message != expected || game.turns != 1) return false;
    }
    return true;
}

static uint8_t arrow_frames[7][1024];
static unsigned arrow_frame_count;
static void capture_arrow_frame()
{
    if(arrow_frame_count < 7)
        std::memcpy(arrow_frames[arrow_frame_count], __avm_framebuffer, 1024);
    ++arrow_frame_count;
}

static bool check_arrow_animation()
{
    using namespace rogue;
    start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
    std::memset(game.walls, 0, sizeof game.walls);
    std::memset(game.monsters, 0, sizeof game.monsters);
    std::memset(game.ground, 0, sizeof game.ground);
    game.player = {20, 15}; game.door_count = 0;
    render_play();
    Game before = game;
    uint8_t base[1024], expected[1024];
    std::memcpy(base, __avm_framebuffer, 1024);
    const int8_t dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    const uint16_t sprites[] = {0x2f20, 0x44e4, 0x4f40, 0x4e44};
    for(unsigned direction = 0; direction < 4; ++direction) {
        arrow_frame_count = 0; avm_test_millis = 65500;
        avm_test_display_hook = capture_arrow_frame;
        animate_arrow(game.player, dx[direction], dy[direction], 6);
        avm_test_display_hook = nullptr;
        if(arrow_frame_count != 7 || avm_test_millis != uint16_t(65500 + 360) ||
           std::memcmp(&before, &game, sizeof game) ||
           std::memcmp(base, __avm_framebuffer, 1024)) return false;
        for(unsigned step = 1; step <= 6; ++step) {
            std::memcpy(expected, base, 1024);
            int x = 30 + dx[direction] * int(step) * 5;
            int y = 30 + dy[direction] * int(step) * 5;
            for(int col = 0; col < 4; ++col) for(int row = 0; row < 4; ++row) {
                auto& pixel = expected[((y + row) >> 3) * 128 + x + col];
                uint8_t mask = uint8_t(1u << ((y + row) & 7));
                bool lit = (sprites[direction] >> (12 - col * 4)) & (1u << row);
                pixel = lit ? pixel | mask : pixel & ~mask;
            }
            if(std::memcmp(expected, arrow_frames[step - 1], 1024)) return false;
        }
        if(std::memcmp(base, arrow_frames[6], 1024)) return false;
    }
    return item_icon(ARROWS) != item_icon(SHORT_BOW) && item_icon(ARROWS) != 0;
}

static bool check_effect_sprites()
{
    using namespace rogue;
    start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
    std::memset(game.walls, 0, sizeof game.walls);
    std::memset(game.monsters, 0, sizeof game.monsters);
    std::memset(game.ground, 0, sizeof game.ground);
    game.player = {20, 15}; game.door_count = 0;
    for(int x : {0, 30, 60}) for(int y : {0, 30, 60}) {
        render_play();
        uint8_t base[1024], expected[1024];
        std::memcpy(base, __avm_framebuffer, sizeof base);
        std::memcpy(expected, base, sizeof expected);
        for(int pass = 0; pass < 2; ++pass)
            for(int oy = -1; oy <= 1; ++oy)
                for(int ox = -1; ox <= 1; ++ox) {
                    if((pass == 0) == (!ox && !oy)) continue;
                    for(int col = 0; col < 4; ++col)
                        for(int row = 0; row < 4; ++row) {
                            int px = x + ox + col, py = y + oy + row;
                            if(px < 0 || px >= 64 || py < 0 || py >= 64 ||
                               !((0x0eae >> (12 - col * 4)) & (1u << row))) continue;
                            uint8_t& byte = expected[(py >> 3) * 128 + px];
                            uint8_t mask = uint8_t(1u << (py & 7));
                            byte = pass ? byte | mask : byte & ~mask;
                        }
                }
        arrow_frame_count = 0;
        avm_test_display_hook = capture_arrow_frame;
        animate_ray({uint8_t(game.player.x + x / 5 - 7),
                     uint8_t(game.player.y + y / 5 - 6)}, 1, 0, 1);
        avm_test_display_hook = nullptr;
        if(arrow_frame_count != 2 || std::memcmp(expected, arrow_frames[0], sizeof expected) ||
           std::memcmp(base, arrow_frames[1], sizeof base)) return false;
    }
    return true;
}

static char hidden_target_text[256];
static void capture_hidden_target_text(int16_t x, int16_t y, const char* text)
{
    if(x < 128 && x >= 65 && y >= 23) {
        size_t used = std::strlen(hidden_target_text), n = std::strlen(text);
        if(used + n < sizeof hidden_target_text)
            std::memcpy(hidden_target_text + used, text, n + 1);
    }
}
static bool check_hidden_arrow_status()
{
    using namespace rogue;
    for(bool hit : {false, true}) for(uint8_t hp : {uint8_t(1), uint8_t(100)}) {
        game = {}; game.offhand_slot = game.helm_slot = game.boots_slot = NONE; session = {NONE, DEATH, false}; ui = {};
        game.player = {20, 15}; game.hp = game.max_hp = 240; game.hunger = 240;
        game.strength = 5; game.dexterity = 4; game.speed = game.level = 1;
        game.weapon_slot = 0;
        game.armor_slot = game.amulet_slot = game.ring_slots[0] = game.ring_slots[1] = NONE;
        game.inventory[0] = make_equipment(LONG_BOW, 0);
        game.inventory[1] = {ARROWS, 4};
        game.monsters[0] = {{23, 15}, PHANTOM, hp, 15, {0, 0}, 0};
        for(unsigned seed = 1; seed <= 65535; ++seed) {
            game.random_state = uint16_t(seed);
            if(physical_attack_hits(player_ranged_accuracy(), monster_dexterity(PHANTOM)) == hit) {
                game.random_state = uint16_t(seed); break;
            }
        }
        status_clear(); hidden_target_text[0] = 0;
        avm_test_text_hook = capture_hidden_target_text;
        bool accepted = throw_or_shoot(1, 1, 0);
        avm_test_text_hook = nullptr;
        if(!accepted || std::strstr(hidden_target_text, "phantom") || std::strstr(hidden_target_text, "Phantom") ||
           !std::strstr(hidden_target_text, "something")) {
            std::fprintf(stderr, "Hidden target hit=%u hp=%u accepted=%u text=%s\n", hit, hp, accepted, hidden_target_text);
            return false;
        }
    }
    return true;
}

static bool check_monster_reference_status()
{
    using namespace rogue;
    game = {}; game.offhand_slot = game.helm_slot = game.boots_slot = NONE; ui = {}; session = {NONE, DEATH, false};
    game.player = {20, 15}; game.hp = game.max_hp = 100;
    game.offhand_slot = game.helm_slot = game.boots_slot = NONE;
    game.weapon_slot = game.armor_slot = game.amulet_slot = NONE;
    game.ring_slots[0] = game.ring_slots[1] = NONE;
    game.inventory[15] = {GLOWING_ORB, 0}; game.offhand_slot = 15;
    for(uint8_t ring : {uint8_t(NO_ITEM), uint8_t(RING_SEE_INVISIBLE)})
        for(bool cursed : {false, true}) for(uint16_t turns : {0, 1})
            for(uint8_t type : {uint8_t(ORC), uint8_t(PHANTOM)})
                for(bool temporary : {false, true}) for(bool distant : {false, true}) {
                    game.inventory[0] = {ring, uint8_t(1 | (cursed ? ITEM_CURSED : 0))};
                    game.ring_slots[0] = ring ? 0 : NONE; game.turns = turns;
                    for(uint8_t index = 0; index < MONSTERS; ++index) {
                        auto& monster = game.monsters[index];
                        monster = {{uint8_t(distant ? 40 : 23), 15}, type, 100, 0, {0, 0}, 0};
                        if(temporary) set_monster_effect(monster, MON_INVISIBLE, 5);
                        bool detected = player_can_see_monster(index);
                        if(detected != player_can_see_monster(monster)) return false;
                        bool visible = !distant && (!cursed || !ring || !((turns + index) & 1)) &&
                            ((!temporary && type != PHANTOM) || (ring && !cursed));
                        status_clear(); hidden_target_text[0] = 0;
                        avm_test_text_hook = capture_hidden_target_text;
                        status_capitalize(); status(monster, '!');
                        avm_test_text_hook = nullptr;
                        const char* expected = !visible ? "Something!" : type == PHANTOM ? "Thephantom!" : "Theorc!";
                        if(std::strcmp(hidden_target_text, expected)) return false;
                    }
                }
    return true;
}

static uint16_t reference_wall_row(uint8_t y, int16_t left)
{
    using namespace rogue;
    uint16_t bits = 0;
    for(uint8_t sx = 0; sx < 13; ++sx) {
        int x = static_cast<int>(left) + sx;
        if(y >= MAP_H || x < 0 || x >= MAP_W ||
           (game.walls[y * (MAP_W / 8) + (x >> 3)] & (1u << (x & 7))))
            bits |= static_cast<uint16_t>(1u << sx);
    }
    return bits;
}

static bool check_packed_wall_rows()
{
    using namespace rogue;
    uint32_t random = 0x4312;
    for(unsigned pattern = 0; pattern < 324; ++pattern) {
        for(uint8_t y = 0; y < MAP_H; ++y)
            for(uint8_t byte = 0; byte < MAP_W / 8; ++byte) {
                random = random * 1664525u + 1013904223u;
                uint8_t bits = static_cast<uint8_t>(random >> 24);
                if(pattern < 4)
                    bits = pattern == 0 ? 0 : pattern == 1 ? 0xff :
                        pattern == 2 ? 0x55 : 0xaa;
                else if(pattern < 68)
                    bits = byte == (pattern - 4) / 8
                        ? static_cast<uint8_t>(1u << ((pattern - 4) & 7)) : 0;
                game.walls[y * (MAP_W / 8) + byte] = bits;
            }
        // Every offset 0..7, two/three-byte runs, and clipping at both edges.
        // Include the first/last map rows to catch source-row overreads.
        for(uint8_t y = 0; y < MAP_H; ++y)
            for(int16_t left = -14; left <= MAP_W + 1; ++left) {
                uint16_t expected = reference_wall_row(y, left);
                uint16_t actual = wall_row_bits(y, left);
                if(actual != expected) {
                    std::fprintf(stderr, "Wall row pattern %u y %u left %d: %04x != %04x\n",
                                 pattern, unsigned(y), int(left), unsigned(actual), unsigned(expected));
                    return false;
                }
            }
    }
    for(uint8_t y : {uint8_t(0), uint8_t(MAP_H - 1), MAP_H, uint8_t(255)})
        for(int16_t left : {int16_t(-32768), int16_t(-13), int16_t(-6),
                           int16_t(0), int16_t(57), int16_t(63), int16_t(32767)})
            if(wall_row_bits(y, left) != reference_wall_row(y, left)) return false;
    return true;
}

// Compare every item/monster frame to the original column-nibble artwork,
// including tiles that cross framebuffer page boundaries.
static bool check_sprite_artwork()
{
    using namespace rogue;
    const uint8_t items[] = {ARROWS, FOOD, POTION_HEALING, LONG_SWORD, CHAIN_MAIL,
                             AMULET_SPEED, RING_STRENGTH, SCROLL_IDENTIFY, WAND_FORCE};
    const uint16_t item_shapes[] = {0x8421, 0x9429, 0x0bb0, 0x04f4, 0x0f90,
                                    0x0606, 0x0aaa, 0x01b3, 0x1248};
    const uint16_t monster_shapes[] = {0, 0x0fa4, 0x0bd0, 0x0f5a, 0x9db9,
        0x0bf0, 0x0f52, 0x0f9f, 0x07a0, 0x0f2c, 0x0f2f, 0x09f9,
        0x01f1, 0x069d, 0xf996, 0x0e5e, 0x0f88, 0xf44c, 0x8a51, 0x6cc6, 0x255e};
    start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
    std::memset(game.walls, 0, sizeof game.walls);
    std::memset(game.monsters, 0, sizeof game.monsters);
    std::memset(game.ground, 0, sizeof game.ground);
    game.player = {10, 10}; game.door_count = 0;
    game.up = game.down = {NONE, NONE};
    game.inventory[15] = {GLOWING_ORB,0}; game.offhand_slot = 15;
    game.inventory[0] = {RING_SEE_INVISIBLE, 1}; game.ring_slots[0] = 0;
    for(unsigned kind = 0; kind < 2; ++kind)
        for(unsigned index = kind ? 1 : 0;
            index < (kind ? sizeof monster_shapes / sizeof *monster_shapes : sizeof items); ++index)
            for(uint8_t sy : {uint8_t(6), uint8_t(7), uint8_t(8)}) {
                Position pos{11, uint8_t(10 + sy - 6)};
                game.ground[0] = {pos, {kind ? uint8_t(NO_ITEM) : items[index], 1}};
                game.monsters[0] = {pos, kind ? uint8_t(index) : uint8_t(NO_MONSTER),
                                    100, 0, {0, 0}, MON_AGGRO};
                render_play();
                uint16_t shape = kind ? monster_shapes[index] : item_shapes[index];
                for(unsigned col = 0; col < 4; ++col)
                    for(unsigned row = 0; row < 4; ++row) {
                        unsigned y = sy * 5 + row;
                        bool actual = __avm_framebuffer[(y >> 3) * 128 + 35 + col] &
                                      (1u << (y & 7));
                        bool lit = (shape >> (12 - col * 4)) & (1u << row);
                        if(actual != lit) return false;
                    }
            }
    return true;
}

static bool check_shared_icons()
{
    using namespace rogue;
    if(item_icon(LONG_SWORD) != 4 || item_icon(CHAIN_MAIL) != 5 ||
       item_icon(NO_ITEM) != 0 || item_icon(255) != 0) return false;
    for(unsigned type = 0; type <= 255; ++type) {
        if(is_weapon(type) && item_icon(type) != 4) return false;
        if(is_armor(type) && item_icon(type) != 5) return false;
    }
    const uint8_t representatives[MIMIC_APPEARANCE_COUNT] = {
        SCROLL_IDENTIFY, POTION_HEALING, AMULET_SPEED, RING_STRENGTH, WAND_FORCE
    };
    const uint16_t expected[MIMIC_APPEARANCE_COUNT] = {0x01b3, 0x0bb0, 0x0606, 0x0aaa, 0x1248};
    uint8_t disguised[sizeof __avm_framebuffer], revealed[sizeof __avm_framebuffer];
    start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
    std::memset(game.walls, 0, sizeof game.walls);
    std::memset(game.monsters, 0, sizeof game.monsters);
    std::memset(game.ground, 0, sizeof game.ground);
    game.door_count = 0;
    game.player = {10, 10};
    game.up = {0, 0};
    game.down = {63, 31};
    for(uint8_t appearance = 0; appearance < MIMIC_APPEARANCE_COUNT; ++appearance) {
        MimicAppearance category = static_cast<MimicAppearance>(appearance);
        if(mimic_icon(category) != item_icon(representatives[appearance])) return false;
        for(uint8_t flags : {uint8_t(0), MON_AGGRO, MON_AFRAID, uint8_t(MON_AGGRO | MON_AFRAID)}) {
            Monster monster{{11, 10}, MIMIC, 20, 0, {0, 0}, flags};
            set_mimic_appearance(monster, category);
            if(mimic_appearance(monster) != category ||
               (monster.state & ~MIMIC_APPEARANCE_MASK) != flags ||
               (monster.state & MIMIC_APPEARANCE_MASK) != (appearance << MIMIC_APPEARANCE_SHIFT))
                return false;
        }
        game.monsters[0] = {{11, 10}, MIMIC, 20, 0, {0, 0}, MON_AFRAID};
        set_mimic_appearance(game.monsters[0], category);
        render_play();
        std::memcpy(disguised, __avm_framebuffer, sizeof disguised);
        for(unsigned col = 0; col < 4; ++col)
            for(unsigned row = 0; row < 4; ++row) {
                bool actual = disguised[((30 + row) >> 3) * 128 + 35 + col] &
                              (1u << ((30 + row) & 7));
                bool lit = (expected[appearance] >> (12 - col * 4)) & (1u << row);
                if(actual != lit) return false;
            }
        game.monsters[0].type = NO_MONSTER;
        game.ground[0] = {{11, 10}, {representatives[appearance], 1}};
        render_play();
        if(std::memcmp(disguised, __avm_framebuffer, sizeof disguised)) return false;
        game.ground[0].item.type = NO_ITEM;
        game.monsters[0].type = MIMIC;
        game.monsters[0].state |= MON_AGGRO;
        render_play();
        if(appearance == 0) std::memcpy(revealed, __avm_framebuffer, sizeof revealed);
        else if(std::memcmp(revealed, __avm_framebuffer, sizeof revealed)) return false;
        game.monsters[0].state &= static_cast<uint8_t>(~MON_AFRAID);
        if(mimic_appearance(game.monsters[0]) != category) return false;
    }
    return true;
}

static void reference_pixel(uint8_t frame[1024], int x, int y)
{
    if(x >= 0 && x < 64 && y >= 0 && y < 64)
        frame[(y >> 3) * 128 + x] |= static_cast<uint8_t>(1u << (y & 7));
}

// Independent per-tile oracle: Bresenham visibility and the original wall
// drawing rules, rather than packed rows or batched framebuffer writes.
static void reference_terrain(uint8_t frame[1024])
{
    using namespace rogue;
    bool visible[13][13] = {};
    int left = int(game.player.x) - 6, top = int(game.player.y) - 6;
    for(int sy = 0; sy < 13; ++sy)
        for(int sx = 0; sx < 13; ++sx) {
            int x = left + sx, y = top + sy;
            if(x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) continue;
            visible[sy][sx] = can_see({uint8_t(x), uint8_t(y)});
        }
    for(int sy = 0; sy < 13; ++sy)
        for(int sx = 0; sx < 13; ++sx) {
            int x = left + sx, y = top + sy;
            if(x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) continue;
            if(wall_at(x, y) && in_light_radius(sx - 6, sy - 6, player_light_radius())) {
                const int dx[] = {-1, 1, 0, 0}, dy[] = {0, 0, -1, 1};
                for(unsigned n = 0; n < 4; ++n) {
                    int nx = sx + dx[n], ny = sy + dy[n];
                    if(nx >= 0 && nx < 13 && ny >= 0 && ny < 13 &&
                       visible[ny][nx] && !wall_at(left + nx, top + ny))
                        visible[sy][sx] = true;
                }
            }
            if(visible[sy][sx]) explore({uint8_t(x), uint8_t(y)});
        }
    for(int sy = 0; sy < 13; ++sy)
        for(int sx = 0; sx < 13; ++sx) {
            int x = left + sx, y = top + sy;
            if(x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) continue;
            if(!visible[sy][sx] && !explored({uint8_t(x), uint8_t(y)})) continue;
            if(wall_at(x, y)) {
                if(!wall_exposed(uint8_t(x), uint8_t(y))) continue;
                for(int row = 0; row < 4; ++row)
                    for(int col = 0; col < 4; ++col)
                        reference_pixel(frame, sx * 5 + col, sy * 5 + row);
                if(sx < 12 && x + 1 < MAP_W && wall_at(x + 1, y) &&
                   wall_exposed(uint8_t(x + 1), uint8_t(y)) &&
                   explored({uint8_t(x + 1), uint8_t(y)}))
                    for(int row = 0; row < 4; ++row)
                        reference_pixel(frame, sx * 5 + 4, sy * 5 + row);
                if(sy < 12 && y + 1 < MAP_H && wall_at(x, y + 1) &&
                   wall_exposed(uint8_t(x), uint8_t(y + 1)) &&
                   explored({uint8_t(x), uint8_t(y + 1)}))
                    for(int col = 0; col < 4; ++col)
                        reference_pixel(frame, sx * 5 + col, sy * 5 + 4);
            } else if(visible[sy][sx])
                reference_pixel(frame, sx * 5 + 2, sy * 5 + 2);
        }
}

static bool check_terrain_rows()
{
    using namespace rogue;
    const Position positions[] = {{0, 0}, {63, 0}, {0, 31}, {63, 31},
        {6, 6}, {7, 7}, {8, 8}, {9, 9}, {10, 10}, {11, 11}, {12, 12},
        {13, 13}, {57, 25}, {58, 26}, {1, 1}, {2, 2}, {3, 3}, {4, 4},
        {5, 5}, {59, 27}, {60, 28}, {61, 29}, {62, 30}};
    uint32_t random = 0x4312;
    for(unsigned pattern = 0; pattern < 24; ++pattern) {
        start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
        std::memset(game.monsters, 0, sizeof game.monsters);
        std::memset(game.ground, 0, sizeof game.ground);
        game.door_count = 0;
        game.up = game.down = {NONE, NONE};
        for(unsigned i = 0; i < sizeof game.walls; ++i) {
            random = random * 1664525u + 1013904223u;
            game.walls[i] = pattern == 0 ? 0 : pattern == 1 ? 0xff :
                pattern == 2 ? 0x55 : pattern == 3 ? 0xaa : uint8_t(random >> 24);
            random = random * 1664525u + 1013904223u;
            game.explored[i] = pattern % 3 == 0 ? 0 :
                pattern % 3 == 1 ? 0xff : uint8_t(random >> 24);
        }
        // Room cases contain open rectangles, as the floor generator creates.
        if(pattern == 20) std::memset(game.walls, 0, sizeof game.walls);
        for(uint8_t y = 0; y < MAP_H; ++y)
            for(uint8_t x = 0; x < MAP_W; ++x)
                if((pattern == 21 && ((x < 10 && y < 10) || (x >= 54 && y >= 22))) ||
                   (pattern == 22 && x >= 5 && x < 15 && y >= 5 && y < 15) ||
                   (pattern == 23 && ((x < 10 && y < 10) ||
                                     (x >= 5 && x < 15 && y >= 5 && y < 15))))
                    carve(x, y);
        Game initial = game;
        for(Position pos : positions) {
            game = initial;
            game.player = pos;
            carve(pos.x, pos.y);
            uint8_t before[sizeof game.explored], expected[sizeof game.explored];
            std::memcpy(before, game.explored, sizeof before);
            uint8_t frame[1024] = {};
            reference_terrain(frame);
            std::memcpy(expected, game.explored, sizeof expected);
            std::memcpy(game.explored, before, sizeof before);
            render_play();
            if(std::memcmp(expected, game.explored, sizeof expected)) {
                std::fprintf(stderr, "Exploration changed in terrain pattern %u at %u,%u\n",
                             pattern, unsigned(pos.x), unsigned(pos.y));
                return false;
            }
            for(int y = 0; y < 64; ++y)
                for(int x = 0; x < 64; ++x) {
                    // The player icon overwrites this terrain tile.
                    if(x >= 30 && x < 34 && y >= 30 && y < 34) continue;
                    unsigned index = (y >> 3) * 128 + x;
                    uint8_t bit = static_cast<uint8_t>(1u << (y & 7));
                    if((frame[index] & bit) != (__avm_framebuffer[index] & bit)) {
                        std::fprintf(stderr, "Terrain pattern %u at %u,%u differs at pixel %d,%d\n",
                                     pattern, unsigned(pos.x), unsigned(pos.y), x, y);
                        return false;
                    }
                }
        }
    }
    return true;
}

static uint8_t page_background[1024];
static unsigned restored_pages;
static bool page_background_ok;

static void capture_restored_page(int16_t x, int16_t, const char* text)
{
    if(x == 128 || std::strcmp(text, "[more]")) return;
    for(unsigned row = 0; row < 8; ++row)
        for(unsigned col = 0; col < 65; ++col)
            if(__avm_framebuffer[row * 128 + col] != page_background[row * 128 + col])
                page_background_ok = false;
    ++restored_pages;
    // A subsequent page must retain this already-rendered dungeon background.
    __avm_framebuffer[0] ^= 0x80;
    page_background[0] ^= 0x80;
}

static bool check_deferred_pages()
{
    using namespace rogue;
    start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
    ui = {};
    ui.mode = PLAY;
    render_play();
    std::memcpy(page_background, __avm_framebuffer, sizeof page_background);
    std::memset(__avm_framebuffer, 0xa5, sizeof __avm_framebuffer);
    status_clear();
    defer_play_render();
    restored_pages = 0;
    page_background_ok = true;
    avm_test_text_hook = capture_restored_page;
    for(uint8_t i = 0; i < 16; ++i) avm_test_buttons[i] = i & 1 ? AVM_BUTTON_A : 0;
    avm_test_button_count = 16;
    avm_test_button_index = 0;
    for(unsigned i = 0; i < 24; ++i) status_word("alpha");
    avm_test_text_hook = nullptr;
    avm_test_button_count = 0;
    __avm_framebuffer[0] ^= 0x40;
    page_background[0] ^= 0x40;
    restore_play_render();
    if(restored_pages != 2 || !page_background_ok ||
       __avm_framebuffer[0] != page_background[0]) return false;
    // Page clearing must affect only the status rectangle.
    for(int y = 23; y < 64; ++y)
        for(int x = 65; x < 128; ++x)
            if(__avm_framebuffer[(y >> 3) * 128 + x] & (1u << (y & 7))) return false;

    render_play();
    std::memcpy(page_background, __avm_framebuffer, sizeof page_background);
    std::memset(__avm_framebuffer, 0xa5, sizeof __avm_framebuffer);
    status_clear();
    defer_play_render();
    render_yesno_prompt(F("Confirm?"), nullptr);
    for(unsigned row = 0; row < 8; ++row)
        if(std::memcmp(__avm_framebuffer + row * 128,
                       page_background + row * 128, 65)) return false;
    return true;
}

static uint8_t feature_destination_frame[1024];
static unsigned feature_prompt_displays;
static bool feature_prompt_frame_ok;

static void capture_feature_prompt()
{
    using namespace rogue;
    if(feature_prompt_displays++ != 0) return;
    for(unsigned row = 0; row < 8; ++row)
        if(std::memcmp(__avm_framebuffer + row * 128,
                       feature_destination_frame + row * 128, 65))
            feature_prompt_frame_ok = false;
    if(game.player != Position{11, 10} || game.turns || game.hp != 20)
        feature_prompt_frame_ok = false;
}

static bool check_feature_prompts()
{
    using namespace rogue;
    for(uint8_t type : {uint8_t(FEATURE_FOUNTAIN), uint8_t(FEATURE_HEALING_SPRING),
            uint8_t(FEATURE_ALTAR), uint8_t(FEATURE_SACRIFICIAL_ALTAR),
            uint8_t(FEATURE_ENCHANTED_FORGE), uint8_t(FEATURE_STATUE),
            uint8_t(FEATURE_SARCOPHAGUS), uint8_t(FEATURE_RUNESTONE),
            uint8_t(FEATURE_ALCHEMICAL_POOL)}) {
        bool picks_item = type == FEATURE_SACRIFICIAL_ALTAR ||
            type == FEATURE_ENCHANTED_FORGE || type == FEATURE_ALCHEMICAL_POOL;
        for(unsigned response = 0; response < (picks_item ? 3u : 2u); ++response) {
            game = {}; game.helm_slot = game.boots_slot = NONE; session = {NONE, DEATH, false}; ui = {}; ui.mode = PLAY;
            game.player = {10, 10}; game.up = {2, 2}; game.down = {40, 20};
            game.hp = 20; game.max_hp = 100; game.hunger = 220;
            game.speed = 4; game.level = 1; game.random_state = 123;
            game.weapon_slot = game.armor_slot = game.amulet_slot = game.offhand_slot =
                game.helm_slot =
                game.boots_slot =
                game.ring_slots[0] = game.ring_slots[1] = NONE;
            game.inventory[0] = make_equipment(LONG_SWORD, 0);
            game.features[0] = {{11, 10}, type};
            unsigned wall = 9 * MAP_W + 10;
            game.walls[wall >> 3] |= uint8_t(1u << (wall & 7));
            status_clear(); render_play();
            uint8_t origin_frame[1024];
            std::memcpy(origin_frame, __avm_framebuffer, sizeof origin_frame);
            if(resolve_move_input(handle_input(AVM_BUTTON_R)) != INPUT_MOVED ||
               !session.pending_move || game.turns) return false;
            render_play();
            std::memcpy(feature_destination_frame, __avm_framebuffer, sizeof feature_destination_frame);
            if(!std::memcmp(origin_frame, feature_destination_frame, sizeof origin_frame)) return false;
            // Leave the old view on screen, just as main does before the modal.
            std::memcpy(__avm_framebuffer, origin_frame, sizeof origin_frame);
            const uint8_t buttons[] = {0, uint8_t(response ? AVM_BUTTON_A : AVM_BUTTON_B),
                                      0, uint8_t(response == 2 ? AVM_BUTTON_B : AVM_BUTTON_A)};
            std::memcpy(avm_test_buttons, buttons, sizeof buttons);
            avm_test_button_count = sizeof buttons; avm_test_button_index = 0;
            feature_prompt_displays = 0; feature_prompt_frame_ok = true;
            avm_test_display_hook = capture_feature_prompt;
            FeatureChoice choice = prompt_feature();
            avm_test_display_hook = nullptr;
            if(!feature_prompt_frame_ok || !feature_prompt_displays ||
               choice.accept != bool(response) ||
               choice.slot != (picks_item && response == 1 ? 0 : NONE) ||
               game.turns || game.features[0].id != type ||
               status_has_message() || status_baseline() != 28) return false;
            // Questions, button icons and picker text must not survive into results.
            for(int y = 23; y < 64; ++y) for(int x = 65; x < 128; ++x)
                if(__avm_framebuffer[(y >> 3) * 128 + x] & (1u << (y & 7))) return false;
            restore_play_render();
            if(std::memcmp(__avm_framebuffer, feature_destination_frame, sizeof feature_destination_frame))
                return false;
            // Healing's result must start at the top of the cleared status pane.
            if(type == FEATURE_HEALING_SPRING) {
                complete_player_move(choice);
                if(game.turns != 1 || (response && (!status_has_message() || game.hp <= 20)) ||
                   (!response && status_has_message())) return false;
            }
        }
    }
    avm_test_button_count = 0;
    return true;
}

static bool loading_text_in_pane, loading_stats_visible;

static void capture_loading_text(int16_t x, int16_t y, const char* text)
{
    if(!std::strcmp(text, "Generating..."))
        loading_text_in_pane = x >= 0 && x + 4 * std::strlen(text) <= 64 && y < 64;
    if(x == 67 && y == 5 && text[0] == 'D') loading_stats_visible = true;
}

static bool check_generation_loading()
{
    using namespace rogue;
    start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
    // The animation must be safe even while explored contains BFS scratch
    // and door coordinates contain the generator's temporary priority bits.
    std::memset(game.explored, 0xa5, sizeof game.explored);
    game.doors[0].pos.y = 255;
    Game before = game;
    ui = {};
    ui.mode = TITLE;
    avm_test_millis = 65500;
    avm_test_displays = 0;
    loading_text_in_pane = loading_stats_visible = false;
    avm_test_text_hook = capture_loading_text;
    begin_generation_render();
    avm_test_text_hook = nullptr;
    if(avm_test_displays != 1 || !loading_text_in_pane || !loading_stats_visible) return false;
    // Retained pixels elsewhere in the dungeon pane must survive updates too.
    __avm_framebuffer[2] |= 4;
    __avm_framebuffer[7 * 128 + 2] |= 16;
    uint8_t frame[1024];
    std::memcpy(frame, __avm_framebuffer, sizeof frame);
    avm_test_millis = static_cast<uint16_t>(65500 + 149);
    update_generation_render(55);
    if(avm_test_displays != 1 || std::memcmp(frame, __avm_framebuffer, sizeof frame)) return false;
    ++avm_test_millis;
    for(unsigned step = 0; step < 8; ++step) {
        update_generation_render();
        if(avm_test_displays != step + 2) return false;
        bool animated = false;
        for(unsigned row = 0; row < 8; ++row) {
            animated |= std::memcmp(frame + row * 128, __avm_framebuffer + row * 128, 64) != 0;
            if(std::memcmp(frame + row * 128 + 64, __avm_framebuffer + row * 128 + 64, 64)) return false;
        }
        if(!(__avm_framebuffer[2] & 4) || !(__avm_framebuffer[7 * 128 + 2] & 16)) return false;
        if(!animated || std::memcmp(&before, &game, sizeof game)) return false;
        std::memcpy(frame, __avm_framebuffer, sizeof frame);
        avm_test_millis = static_cast<uint16_t>(avm_test_millis + 150);
    }
    end_generation_render();
    return !std::memcmp(&before, &game, sizeof game) && ui.dirty &&
        !ui.held_direction && !ui.selection && ui.repeat_suppressed;
}

static bool check_full_map_pixels()
{
    using namespace rogue;
    const Position positions[] = {{0, 0}, {63, 0}, {0, 31}, {63, 31}, {32, 16}};
    for(Position pos : positions) for(uint8_t pattern : {uint8_t(0), uint8_t(0x55), uint8_t(0xff)}) {
        start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
        game.player = pos;
        std::memset(game.explored, pattern, sizeof game.explored);
        uint8_t expected[1024] = {};
        auto set_pixel = [&](unsigned x, unsigned y) {
            expected[(y >> 3) * 128 + x] |= uint8_t(1u << (y & 7));
        };
        for(uint8_t y = 0; y < MAP_H; ++y)
            for(uint8_t x = 0; x < MAP_W; ++x) {
                if(!explored({x, y})) continue;
                if(wall_exposed(x, y)) {
                    for(unsigned dy = 0; dy < 2; ++dy)
                        for(unsigned dx = 0; dx < 2; ++dx)
                            set_pixel(x * 2 + dx, y * 2 + dy);
                } else if(x + 6 >= pos.x && x <= pos.x + 6 &&
                          y + 6 >= pos.y && y <= pos.y + 6 && can_see({x, y}))
                    set_pixel(x * 2, y * 2);
            }
        set_pixel(pos.x * 2, pos.y * 2);
        set_pixel(pos.x * 2 + 1, pos.y * 2 + 1);
        ui.mode = FULL_MAP;
        std::memset(__avm_framebuffer, 0xa5, sizeof __avm_framebuffer);
        render();
        if(std::memcmp(expected, __avm_framebuffer, sizeof expected)) return false;
    }
    return true;
}

static bool check_object_map()
{
    using namespace rogue;
    game={}; game.helm_slot = game.boots_slot = NONE; session={NONE,DEATH,false}; ui={}; ui.mode=OBJECT_MAP;
    game.player={10,10}; game.weapon_slot=game.armor_slot=game.offhand_slot=game.helm_slot=game.boots_slot=game.amulet_slot=NONE;
    game.ring_slots[0]=game.ring_slots[1]=NONE;
    game.ground[0]={{0,0},{POTION_FIRE,1}};
    game.ground[GROUND_ITEMS-1]={{63,31},{SCROLL_SUMMONING,1}};
    game.monsters[0]={{20,20},MIMIC,10,0,{0,0},0};
    game.features[0]={{30,20},FEATURE_SPIKE_TRAP|MAP_FEATURE_HIDDEN};
    game.features[1]={{31,20},FEATURE_FOUNTAIN};
    Game before=game;
    render();
    auto pixel=[](unsigned x,unsigned y) { return (__avm_framebuffer[(y>>3)*128+x]>>(y&7))&1; };
    if(!pixel(1,0) || !pixel(0,1) || pixel(0,0) || pixel(1,1)) return false;
    if(!pixel(127,62) || !pixel(126,63) || pixel(126,62) || pixel(127,63)) return false;
    if(!pixel(20,20) || !pixel(21,21) || pixel(21,20) || pixel(20,21)) return false;
    if(pixel(40,40) || pixel(60,40) || pixel(62,40) || pixel(2,2)) return false;
    if(std::memcmp(&game,&before,sizeof game)) return false;
    game.ground[0].item.type=POTION_HEALING; // Identity cannot affect map pixels.
    uint8_t frame[1024]; std::memcpy(frame,__avm_framebuffer,sizeof frame); render();
    return !std::memcmp(frame,__avm_framebuffer,sizeof frame);
}

static bool check_direction_prompt()
{
    using namespace rogue;
    start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
    std::memset(game.walls, 0, sizeof game.walls);
    std::memset(game.monsters, 0, sizeof game.monsters);
    std::memset(game.ground, 0, sizeof game.ground);
    game.player = {20, 15};
    game.door_count = 0;
    game.monsters[0] = {{22, 15}, GOBLIN, 8, 0, {0, 0}, MON_AGGRO};
    render_play();
    uint8_t dungeon[1024];
    std::memcpy(dungeon, __avm_framebuffer, sizeof dungeon);
    game.inventory[15] = game.inventory[0]; game.offhand_slot = 15;
    const uint8_t types[] = {POTION_HARMING, ARROWS, WAND_FIRE};
    for(uint8_t type : types) {
        game.inventory[0] = {type, 3};
        ui.selection = 0;
        ui.mode = is_wand(type) ? WAND_DIRECTION : PROJECTILE_DIRECTION;
        Game before = game;
        unsigned displays = avm_test_displays;
        // The picker leaves a full-screen inventory behind; the prompt must
        // rebuild the dungeon, including the player and visible monsters.
        std::memset(__avm_framebuffer, 0xa5, sizeof __avm_framebuffer);
        render();
        for(unsigned page = 0; page < 8; ++page)
            if(std::memcmp(dungeon + page * 128,
                           __avm_framebuffer + page * 128, 65)) return false;
        if(std::memcmp(&game, &before, sizeof game) || ui.dirty ||
           avm_test_displays != displays + 1) return false;
        // The stats above the prompt remain the ordinary dungeon stats.
        for(unsigned y = 0; y < 23; ++y)
            for(unsigned x = 65; x < 128; ++x) {
                unsigned index = (y / 8) * 128 + x;
                if((dungeon[index] ^ __avm_framebuffer[index]) & (1u << (y % 8)))
                    return false;
            }
    }
    return true;
}

static bool check_feature_rendering()
{
    using namespace rogue;
    game={}; game.helm_slot = game.boots_slot = NONE; game.offhand_slot=game.helm_slot=game.boots_slot=NONE; session={NONE,DEATH,false}; ui={}; ui.mode=PLAY;
    game.player={20,15}; game.up={2,2}; game.down={50,25}; game.hp=game.max_hp=100;
    game.hunger=220; game.speed=4; game.random_state=123;
    game.weapon_slot=game.armor_slot=game.amulet_slot=game.ring_slots[0]=game.ring_slots[1]=NONE;
    game.inventory[15]={GLOWING_ORB,0}; game.offhand_slot=15;
    render_play(); uint8_t empty[1024]; std::memcpy(empty,__avm_framebuffer,sizeof empty);
    // Every hidden frame leaves terrain intact; all visible silhouettes draw.
    for(uint8_t type=2;type<=FEATURE_HOLY_SYMBOL;type+=2) {
        game.features[0]={{22,15},uint8_t(type+1)}; render_play();
        if(std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
        game.features[0].id=type; render_play();
        if(!std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
    }
    game.features[0]={{22,15},FEATURE_SPIKE_TRAP|MAP_FEATURE_HIDDEN};
    reveal_feature(0); render_play(); if(!std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
    remove_feature(0); render_play(); if(std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
    // Item and monster overwrite the feature's same four-by-four tile.
    for(bool monster : {false,true}) {
        if(monster) game.monsters[0]={{22,15},GOBLIN,100,0,{0,0},MON_AGGRO};
        else game.ground[0]={{22,15},{FOOD,1}};
        render_play(); uint8_t occupied[1024]; std::memcpy(occupied,__avm_framebuffer,sizeof occupied);
        game.features[0]={{22,15},FEATURE_FOUNTAIN}; render_play();
        if(std::memcmp(occupied,__avm_framebuffer,sizeof occupied)) return false;
        game.features[0]={}; game.monsters[0]={}; game.ground[0]={};
    }
    game.features[0]={game.player,FEATURE_FOUNTAIN}; render_play();
    if(std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
    game.features[0]={};
    // A previously explored feature persists beyond sight behind a wall.
    unsigned cell=15*MAP_W+21; game.walls[cell>>3]|=uint8_t(1u<<(cell&7));
    explore({23,15}); render_play(); std::memcpy(empty,__avm_framebuffer,sizeof empty);
    game.features[0]={{23,15},FEATURE_FOUNTAIN}; render_play();
    if(can_see({23,15}) || !std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
    game.features[0]={}; ui.mode=FULL_MAP; render(); std::memcpy(empty,__avm_framebuffer,sizeof empty);
    game.features[0]={{23,15},FEATURE_SPIKE_TRAP|MAP_FEATURE_HIDDEN}; render();
    if(std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
    reveal_feature(0); render(); if(!std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
    remove_feature(0); render(); if(std::memcmp(empty,__avm_framebuffer,sizeof empty)) return false;
    return true;
}

static bool check_study_render() {
    using namespace rogue;
    game={}; game.helm_slot = game.boots_slot = NONE; session={NONE,DEATH,false}; ui={}; ui.mode=PLAY;
    game.player={20,15}; game.up={2,2}; game.down={40,25}; game.hp=game.max_hp=100; game.hunger=255; game.level=1;
    game.run_seed=game.random_state=71; game.speed=1;
    game.weapon_slot=game.armor_slot=game.amulet_slot=game.offhand_slot=game.helm_slot=game.boots_slot=game.ring_slots[0]=game.ring_slots[1]=NONE;
    game.inventory[2]={SPELLBOOK,BOOK_CONTROL}; game.known_spells=1;
    if(!begin_study(2,FROSTBIND)) return false;
    unsigned start=avm_test_displays;
    uint32_t previous=0;
    for(unsigned turn=1;turn<=40;++turn) {
        status_clear(); advance_study(); render();
        if(game.turns!=turn || avm_test_displays!=start+turn) return false;
        if(turn<40) {
            uint32_t hash=hash_bytes(2166136261u,__avm_framebuffer,sizeof __avm_framebuffer);
            if(hash==previous || session.study_progress!=turn) return false;
            previous=hash;
        }
    }
    return !studying() && (game.known_spells & spell_bit(FROSTBIND));
}
static std::string book_text;
static void capture_book_text(int16_t, int16_t, const char* text) { book_text+=text; book_text+='|'; }
static bool check_book_render() {
    using namespace rogue;
    game={}; game.helm_slot = game.boots_slot = NONE; game.known_spells=spell_bit(CONFOUND); Game before=game;
    book_text.clear(); avm_test_text_hook=capture_book_text;
    SpellbookView view{spellbook_mask(BOOK_CONTROL),game.known_spells};
    render_spellbook(BOOK_CONTROL,view,FROSTBIND,0); avm_test_text_hook=nullptr;
    return book_text.find("Book of Control")!=std::string::npos && book_text.find("Known")!=std::string::npos &&
           book_text.find("40t")!=std::string::npos && book_text.find("60t")!=std::string::npos &&
           book_text.find("Slumber")!=std::string::npos && !std::memcmp(&before,&game,sizeof game);
}
static std::string screen_text;
static bool screen_in_bounds;
static int16_t screen_min_x;
// Width of one line in the gameplay font, whatever the shim's characters are.
static unsigned font_width(const std::string& line)
{
    unsigned width = 0;
    for(char c : line) width += rogue::STATUS_ADVANCES[static_cast<uint8_t>(c)];
    return width;
}

static void capture_screen_text(int16_t x, int16_t y, const char* text)
{
    if(x >= 128) return; // Offscreen width measurement.
    screen_text += text;
    screen_text += '|';
    screen_in_bounds = screen_in_bounds && x >= screen_min_x && y >= 5 && y <= 63 &&
        x + static_cast<int>(font_width(text)) <= 128;
}
static std::string capture_screen(int16_t min_x)
{
    screen_text.clear(); screen_in_bounds = true; screen_min_x = min_x;
    avm_test_text_hook = capture_screen_text;
    rogue::render();
    avm_test_text_hook = nullptr;
    return screen_text;
}

static bool check_action_menu()
{
    using namespace rogue;
    start_new(0x4312);
    ui = {}; ui.mode = PLAY;
    render_play();
    uint8_t dungeon[1024];
    std::memcpy(dungeon, __avm_framebuffer, sizeof dungeon);
    ui.mode = MENU; ui.selection = MENU_WAIT;
    Game before = game;
    // Each page fits the right pane, without scrolling or all-caps labels, and
    // only its selected row is inverted.
    auto only_bar = [](int selected_row) {
        for(int row = 0; row < MENU_ACTIONS; ++row) {
            const int y = 10 + 8 * row;
            const bool lit = (__avm_framebuffer[(y >> 3) * 128 + 66] >> (y & 7)) & 1;
            if(lit != (row == selected_row)) return false;
        }
        return true;
    };
    if(capture_screen(65) != "<|Actions|>|Wait/Search|Use Item|Cast Spell|Throw/Shoot|Drop Item|"
       "Close Door|" || !screen_in_bounds || !only_bar(0)) return false;
    for(unsigned page = 0; page < 8; ++page)
        if(std::memcmp(dungeon + page * 128, __avm_framebuffer + page * 128, 65)) return false;
    ui.selection = MENU_ABANDON;
    return capture_screen(65) == "<|Game|>|Character|Full Map|Companions|Help|Save & Exit|Abandon Game|" &&
        screen_in_bounds && only_bar(MENU_ABANDON - MENU_ACTIONS) &&
        !std::memcmp(&before, &game, sizeof game);
}

// The words drawn on a screen, in order.
struct DrawnWord {
    int x, y;
    std::string text;
};
static std::vector<DrawnWord> drawn_words;
static void capture_word(int16_t x, int16_t y, const char* text)
{
    drawn_words.push_back({x, y, text});
}
// A black rectangle erases the words on the lines it covers.
static void erase_words(int16_t, int16_t top, bool white)
{
    if(white || !top) return; // A screen clear precedes the words.
    drawn_words.erase(std::remove_if(drawn_words.begin(), drawn_words.end(),
        [top](const DrawnWord& word) { return word.y - 5 >= top; }), drawn_words.end());
}
static void capture_words(bool on)
{
    avm_test_text_hook = on ? capture_word : nullptr;
    avm_test_rect_hook = on ? erase_words : nullptr;
}

// Draws one page of a flash string and lists where its words went, as "x,y word|".
static std::string wrapped(const char* text, uint8_t page, uint8_t rows, uint8_t& pages)
{
    drawn_words.clear();
    capture_words(true);
    pages = rogue::draw_wrapped_text(text, page, 1, 15, rows);
    capture_words(false);
    std::string result;
    for(const DrawnWord& word : drawn_words)
        result += std::to_string(word.x) + "," + std::to_string(word.y) + " " + word.text + "|";
    return result;
}

// Lines, pages, blocks that stay whole and the indent under list entries.
static bool check_wrapping()
{
    const std::string wide(14, 'W'); // Two do not fit on one line.
    const std::string after = std::to_string(1 + font_width("a") + 2);
    bool passed = true;
    const auto expect = [&](const std::string& text, uint8_t page, uint8_t rows,
                            uint8_t pages, const std::string& words) {
        uint8_t count = 0;
        const std::string result = wrapped(text.c_str(), page, rows, count);
        if(count == pages && result == words) return;
        std::fprintf(stderr, "wrapping \"%s\" page %u of %u drew %s\n", text.c_str(),
                     static_cast<unsigned>(page), static_cast<unsigned>(count), result.c_str());
        passed = false;
    };
    expect("a  b", 0, 7, 1, "1,15 a|" + after + ",15 b|");
    expect(wide + " " + wide, 0, 7, 1, "1,15 " + wide + "|1,22 " + wide + "|");
    expect(wide + " " + wide + "\nb", 0, 7, 1,
           "1,15 " + wide + "|6,22 " + wide + "|1,29 b|");
    expect("a\n\nb\nc", 0, 4, 1, "1,15 a|1,29 b|1,36 c|");
    // The second block moves to a new page whole, with no empty line above it.
    expect("a\nb\n\nc\nd", 0, 4, 2, "1,15 a|1,22 b|");
    expect("a\nb\n\nc\nd", 1, 4, 2, "1,15 c|1,22 d|");
    // A block that spills onto the page asked for leaves nothing behind there.
    expect("a\nb\nc\n\nd\ne\nf", 1, 5, 2, "1,15 d|1,22 e|1,29 f|");
    // One too tall for any page runs on.
    expect("a\nb\nc", 1, 2, 2, "1,15 c|");
    return passed;
}

// Every help screen fits and loses no words.
static bool check_help()
{
    using namespace rogue;
    bool fits = check_wrapping();
    const auto check = [&](const char* what, const std::string& line, unsigned limit) {
        const unsigned width = font_width(line);
        if(width <= limit) return;
        std::fprintf(stderr, "help %s is %u px, over %u: %s\n", what, width, limit, line.c_str());
        fits = false;
    };
    const auto words_of = [](const std::string& text) {
        std::string words, word;
        for(char c : text + " ") {
            if(c != ' ' && c != '\n') word += c;
            else if(!word.empty()) {
                words += word + " ";
                word.clear();
            }
        }
        return words;
    };
    for(uint8_t c = 0; c < HELP_CATEGORIES; ++c) {
        const HelpCategory& category = help_categories[c];
        check("category", category.title, 124);
        render_help(0, c, 0, 0);
        for(uint8_t t = 0; t < category.topic_count; ++t) {
            const HelpTopic& topic = category.topics[t];
            check("topic title", topic.title, 110); // The page number sits after it.
            render_help(1, c, t, 0);
            std::string shown;
            uint8_t pages = 1;
            for(uint8_t page = 0; page < pages && page < 9; ++page) {
                drawn_words.clear();
                capture_words(true);
                pages = render_help(2, c, t, page);
                capture_words(false);
                int right = 0, baseline = 0;
                for(const DrawnWord& word : drawn_words) {
                    if(word.y == 6) continue; // The title and page number.
                    shown += word.text + " ";
                    const int end = word.x + static_cast<int>(font_width(word.text));
                    if(word.y < 15 || word.y >= 15 + 7 * HELP_LINES || (word.y - 15) % 7 ||
                       word.y < baseline || word.x < 1 || end > 128 ||
                       (word.y == baseline && word.x < right + 2)) {
                        std::fprintf(stderr, "help %s misplaces \"%s\" at %d,%d\n", topic.title,
                                     word.text.c_str(), word.x, word.y);
                        fits = false;
                    }
                    baseline = word.y;
                    right = end;
                }
            }
            if(pages > 9 || shown != words_of(topic.text)) {
                std::fprintf(stderr, "help %s has %u pages or loses words\n", topic.title,
                             static_cast<unsigned>(pages));
                fits = false;
            }
        }
    }
    return fits;
}

static bool check_spell_list()
{
    using namespace rogue;
    start_new(0x4312);
    game.known_spells = (static_cast<uint32_t>(1) << SPELL_COUNT) - 1;
    ui = {}; ui.mode = SPELL_MENU;
    for(uint8_t spell = 0; spell < SPELL_COUNT; ++spell) {
        ui.selection = spell;
        const std::string text = capture_screen(0);
        // Every word of the selected spell's description appears, in at most
        // three lines.
        if(draw_wrapped_text(spell_description(spell), 0, 1, 49, 3) != 1) return false;
        std::string words = spell_description(spell);
        for(std::size_t start = 0; start < words.size();) {
            std::size_t end = words.find(' ', start);
            if(end == std::string::npos) end = words.size();
            if(text.find("|" + words.substr(start, end - start) + "|") == std::string::npos) return false;
            start = end + 1;
        }
        if(!screen_in_bounds || text.find(std::string(spell_name(spell)) + "|") == std::string::npos)
            return false;
        // One inverted row: the column left of the names is lit only there.
        unsigned lit = 0;
        for(int y = 9; y < 41; ++y) lit += (__avm_framebuffer[(y >> 3) * 128] >> (y & 7)) & 1;
        if(lit != 8) return false;
    }
    return true;
}

static bool check_character_screen()
{
    using namespace rogue;
    start_new(0x4312);
    ui = {}; ui.mode = CHARACTER;
    Game before = game;
    std::string text = capture_screen(0);
    if(text != "Level 1|XP 0/7|Food 86%|HP 18/18|MP 6/6|Strength 5|Dexterity 4|Damage 1-3|"
       "Defense 0|Aim 4|Dodge 4|Magic res. 2|Light 3|No active effects|" || !screen_in_bounds ||
       std::memcmp(&before, &game, sizeof game)) return false;
    game.hunger = 30; game.confused = game.slowed = game.weakened = game.haste = 4;
    game.paralyzed = game.invisible = game.see_invisible = game.levitation = game.fire_resistance = 4;
    text = capture_screen(0);
    for(const char* name : {"Hungry|", "Paralyzed|", "Confused|", "Slowed|", "Weakened|", "Invisible|",
                            "See invis.|", "Haste|", "Levitating|", "Fire resist|"})
        if(text.find(name) == std::string::npos) return false;
    if(!screen_in_bounds || text.find("No active effects") != std::string::npos) return false;
    game.level = MAX_LEVEL; game.hunger = 0;
    text = capture_screen(0);
    return text.find("XP Max|") != std::string::npos && text.find("Starving|") != std::string::npos;
}

// Text grouped by baseline, checked against the real font's advances.
static std::string score_lines[64];
static bool score_text_fits;
static void capture_score_text(int16_t x, int16_t y, const char* text)
{
    int width = 0;
    for(const char* c = text; *c; ++c) width += rogue::STATUS_ADVANCES[static_cast<uint8_t>(*c)];
    score_text_fits = score_text_fits && x >= 0 && x + width <= 128 && y >= 5 && y <= 63;
    if(y >= 0 && y < 64) score_lines[y] += text;
}

static void capture_scores(rogue::Mode mode, bool has_save = false)
{
    for(std::string& line : score_lines) line.clear();
    score_text_fits = true;
    rogue::ui = {}; rogue::ui.mode = mode; rogue::ui.has_save = has_save;
    avm_test_text_hook = capture_score_text;
    rogue::render();
    avm_test_text_hook = nullptr;
}

// The end screen inverts the row of the run that just ended.
static bool only_score_row_inverted(int inverted)
{
    for(int row = 0; row < rogue::HIGH_SCORES; ++row) {
        const int y = 32 + row * 8;
        if(((__avm_framebuffer[(y >> 3) * 128] >> (y & 7)) & 1) != (row == inverted)) return false;
    }
    return true;
}

static bool check_high_score_screens()
{
    using namespace rogue;
    auto finish_run = [](uint16_t score, uint8_t cause) {
        start_new(0x4312);
        game.score = score;
        finish(cause);
    };
    game = {}; game.helm_slot = game.boots_slot = NONE;
    capture_scores(TITLE);
    if(score_lines[13] != "ArduRogue 2" || score_lines[24] != "New Game" ||
       !score_lines[33].empty() || score_lines[58] != "The Amulet awaits...") return false;

    finish_run(412, CAUSE_STARVATION);
    finish_run(65535, CAUSE_ESCAPED);
    finish_run(640, DRAGON);
    finish_run(97, BAT);
    Game before = game;
    capture_scores(TITLE, true);
    if(score_lines[24] != "ContinueNew Game" || score_lines[33] != "High Scores" ||
       score_lines[41] != "65535Escaped with the Amulet!" ||
       score_lines[48] != "640Killed by a dragon" || score_lines[55] != "412Starved to death" ||
       score_lines[62] != "97Killed by a bat" || !score_text_fits) return false;
    capture_scores(END);
    if(score_lines[12] != "You Died" || score_lines[23] != "Killed by a bat" ||
       score_lines[30] != "Score 97Title" || score_lines[38] != "65535Escaped with the Amulet!" ||
       score_lines[62] != "97Killed by a bat" || !only_score_row_inverted(3) ||
       !score_text_fits || std::memcmp(&before, &game, sizeof game)) return false;

    // A run below the table still names its cause, and marks no row.
    finish_run(1, CAUSE_QUIT);
    capture_scores(END);
    if(score_lines[12] != "Farewell" || score_lines[23] != "Abandoned the quest" ||
       score_lines[62] != "97Killed by a bat" || !only_score_row_inverted(-1)) return false;

    for(auto [cause, text] : {std::pair<uint8_t, const char*>{ORC, "Killed by an orc"},
                              {INCUBUS, "Killed by an incubus"}, {ANGEL, "Killed by a fallen angel"},
                              {LORD, "Killed by Lord of Darkness"}, {CAUSE_ESCAPED, "Escaped with the Amulet!"}}) {
        game = {}; game.helm_slot = game.boots_slot = NONE;
        finish_run(5, cause);
        capture_scores(END);
        if(score_lines[23] != text) return false;
    }
    if(score_lines[12] != "Victory!") return false;

    // Every cause fits beside the widest score and under the heading.
    for(uint8_t cause = 1; cause < CAUSE_COUNT; ++cause) {
        game = {}; game.helm_slot = game.boots_slot = NONE;
        finish_run(65535, cause);
        capture_scores(END);
        const std::string& row = score_lines[38];
        if(!score_text_fits || !only_score_row_inverted(0) || row.size() <= 5 ||
           row.compare(0, 5, "65535") || row.compare(5, std::string::npos, score_lines[23]) ||
           row[5] < 'A' || row[5] > 'Z') return false;
        int width = 0;
        for(char c : score_lines[23]) width += STATUS_ADVANCES[static_cast<uint8_t>(c)];
        if(28 + width > 128) return false;
    }
    return true;
}

static bool check_hunger_hud()
{
    using namespace rogue;
    start_new(0x4312);
    ui = {}; ui.mode = PLAY;
    for(auto [hunger, word] : {std::pair<uint8_t, const char*>{STUDY_HUNGRY, ""},
                               {STUDY_HUNGRY - 1, "Hungry"}, {1, "Hungry"}, {0, "Starving"}}) {
        game.hunger = hunger;
        std::string text = capture_screen(0);
        if((text.find("Hungry|") != std::string::npos) != !std::strcmp(word, "Hungry") ||
           (text.find("Starving|") != std::string::npos) != !std::strcmp(word, "Starving")) return false;
    }
    return true;
}

// Full-screen lists must not leave pixels in the status pane behind.
static bool check_death_frame_messages()
{
    using namespace rogue;
    start_new(0x4312);
    ui = {}; ui.mode = PLAY;
    render_play();
    status_clear();
    status(F("You are starving!"));
    uint8_t frame[1024];
    std::memcpy(frame, __avm_framebuffer, sizeof frame);
    ui.mode = END_PENDING;
    render();
    return !std::memcmp(frame, __avm_framebuffer, sizeof frame);
}

static bool check_status_pane_restore()
{
    using namespace rogue;
    for(Mode mode : {COMPANIONS, DISMISS_CONFIRM, CHARACTER}) {
        start_new(0x4312);
        game.monsters[HOSTILE_MONSTERS] = {game.player, HOUND, 14, 0, {0, 0}, 0};
        ui = {}; ui.mode = mode; ui.selection = HOSTILE_MONSTERS;
        std::memset(__avm_framebuffer, 0xff, sizeof __avm_framebuffer);
        handle_input(mode == DISMISS_CONFIRM ? AVM_BUTTON_A : AVM_BUTTON_B);
        if(ui.mode != PLAY) return false;
        render();
        for(unsigned y = 23; y < 64; ++y)
            for(unsigned x = 65; x < 128; ++x)
                if(__avm_framebuffer[(y / 8) * 128 + x] & (1u << (y % 8))) return false;
    }
    return true;
}

int main()
{
    if(!check_action_menu()) { std::fprintf(stderr, "Action menu layout or dungeon pane failed\n"); return 1; }
    if(!check_help()) { std::fprintf(stderr, "Help text does not fit or is out of date\n"); return 1; }
    if(!check_spell_list()) { std::fprintf(stderr, "Spell list, selection bar or description failed\n"); return 1; }
    if(!check_character_screen()) { std::fprintf(stderr, "Character screen contents or bounds failed\n"); return 1; }
    if(!check_hunger_hud()) { std::fprintf(stderr, "HUD hunger word failed\n"); return 1; }
    if(!check_high_score_screens()) { std::fprintf(stderr, "High score screens failed\n"); return 1; }
    if(!check_death_frame_messages()) { std::fprintf(stderr, "Final frame lost its messages\n"); return 1; }
    if(!check_status_pane_restore()) { std::fprintf(stderr, "Status pane kept list pixels\n"); return 1; }
    if(!check_pickup_messages()) {
        std::fprintf(stderr, "New/existing pickup stack messages failed\n");
        return 1;
    }
    if(!check_feature_prompts()) {
        std::fprintf(stderr, "Feature prompt showed stale movement or left modal graphics in results\n");
        return 1;
    }
    if(!check_book_render()) { std::fprintf(stderr,"Book name/Known/duration rendering failed\n"); return 1; }
    if(!check_study_render()) { std::fprintf(stderr,"Study rendering cadence/rune failed\n"); return 1; }
    using namespace rogue;
    if(!check_feature_rendering()) { std::fprintf(stderr,"Feature visibility, atlas or rendering priority failed\n"); return 1; }
    if(!check_direction_prompt()) {
        std::fprintf(stderr, "Direction prompt hid the dungeon or changed game state\n");
        return 1;
    }
    if(!check_arrow_animation() || !check_effect_sprites()) {
        std::fprintf(stderr, "Arrow direction, cadence, restoration or state/RNG isolation failed\n");
        return 1;
    }
    if(!check_hidden_arrow_status()) {
        std::fprintf(stderr, "Hidden arrow hit/miss/defeat status revealed a monster\n");
        return 1;
    }
    if(!check_monster_reference_status()) {
        std::fprintf(stderr, "Monster reference visibility, article or punctuation failed\n");
        return 1;
    }
    if(!check_generation_loading()) {
        std::fprintf(stderr, "Generation loading cadence, pane bounds or scratch isolation failed\n");
        return 1;
    }
    if(!check_packed_wall_rows()) {
        std::fprintf(stderr, "Packed wall row extraction failed\n");
        return 1;
    }
    if(!check_shared_icons() || !check_sprite_artwork()) {
        std::fprintf(stderr, "Shared item/mimic icons or independent appearance flags failed\n");
        return 1;
    }
    if(!check_terrain_rows() || !check_deferred_pages() || !check_full_map_pixels() || !check_object_map()) {
        std::fprintf(stderr, "Terrain rows or deferred page/prompt restoration failed\n");
        return 1;
    }
    // Baseline snapshots cover viewport clipping, rooms, corridors and doors.
    // Hashes include the biased light circle, exploration and generated loot.
    const Position positions[] = {
        {0, 0}, {63, 0}, {0, 31}, {63, 31}, {10, 10}, {32, 16}
    };
    const uint32_t expected[] = {
        0xc0b79398u, 0xc7113a38u, 0x473d2b98u, 0x8bbf3a38u,
        0x139ce769u, 0x580d3d6bu, 0x12aebd80u, 0x7e79f8d6u,
        0xc23ea060u, 0xfda6b738u, 0xf0f1ec57u
    };
    bool failed = false;
    for(unsigned i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        start_new(0x4312);
    std::memset(game.features, 0, sizeof game.features);
        if(i < 6) game.player = positions[i];
        else if(i == 6) game.player = game.up;
        else if(i == 7) game.player = game.down;
        else {
            // A closed door stops sight down a corridor; opening it must
            // immediately reveal the items and monsters beyond it.
            std::memset(game.walls, 0xff, sizeof game.walls);
            std::memset(game.explored, i == 10 ? 0xff : 0, sizeof game.explored);
            std::memset(game.monsters, 0, sizeof game.monsters);
            std::memset(game.ground, 0, sizeof game.ground);
            for(uint8_t x = 4; x < 17; ++x) carve(x, 10);
            game.player = {10, 10};
            // Keep the synthetic corridor fixture independent of generation.
            game.up = {4, 10};
            game.down = {16, 10};
            game.door_count = 1;
            game.doors[0] = {{12, 10}};
            if(i > 8) open_door(0);
            game.ground[0] = {{13, 10}, {FOOD, 1}};
            game.monsters[0] = {{14, 10}, GOBLIN, 8, 0, {0, 0}, MON_AGGRO};
        }
        std::memset(__avm_framebuffer, 0xa5, sizeof __avm_framebuffer);
        render_play();
        uint32_t hash = hash_bytes(2166136261u, __avm_framebuffer,
                                  sizeof __avm_framebuffer);
        hash = hash_bytes(hash, game.explored, sizeof game.explored);
        if(hash != expected[i]) {
            std::fprintf(stderr, "Rendering case %u: expected %08x, got %08x\n",
                         i, static_cast<unsigned>(expected[i]),
                         static_cast<unsigned>(hash));
            failed = true;
        }
    }
    return failed ? 1 : 0;
}
