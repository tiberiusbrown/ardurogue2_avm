#include "spells.hpp"
#include "game.hpp"
#include "game_internal.hpp"
#include "status.hpp"
#include "world.hpp"
#include "world_gen.hpp"
#include "sim_hooks.hpp"
#include <string.h>

namespace rogue {

#if defined(__AVM__)
Game game __attribute__((section(".saved"))) = {};
#endif
Session session = {NONE, CAUSE_NONE, false};

uint16_t next_random(uint16_t& state)
{
    uint16_t x = state ? state : 0xace1;
    x ^= static_cast<uint16_t>(x << 7);
    x ^= x >> 9;
    x ^= static_cast<uint16_t>(x << 8);
    state = x;
    return x;
}

int8_t ring_bonus(uint8_t type)
{
    int16_t bonus = 0;
    for(uint8_t i = 0; i < 2; ++i) {
        uint8_t slot = game.ring_slots[i];
        if(slot < INVENTORY) {
            const Item& item = game.inventory[slot];
            if(item.type == type)
                bonus += item_is_cursed(item)
                    ? -item_value(item) : item_value(item);
            else if(type == RING_PROTECTION &&
                    (item.type == RING_REPRISAL || item.type == RING_HUNT) && !item_is_cursed(item))
                bonus += 2;
        }
    }
    if(bonus > 127) bonus = 127;
    if(bonus < -127) bonus = -127;
    return static_cast<int8_t>(bonus);
}

int8_t amulet_bonus(uint8_t type)
{
    uint8_t slot = game.amulet_slot;
    if(slot >= INVENTORY)
        return 0;
    const Item& item = game.inventory[slot];
    if(item.type != type)
        return 0;
    return static_cast<int8_t>(item_is_cursed(item)
        ? -item_value(item) : item_value(item));
}

uint8_t player_max_hp()
{
    int16_t maximum = static_cast<int16_t>(game.max_hp) +
        static_cast<int16_t>(amulet_bonus(AMULET_VITALITY)) * 5 -
        game.vamp_drain;
    if(game.amulet_slot < INVENTORY &&
       game.inventory[game.amulet_slot].type == AMULET_HEART_OF_GIANT)
        maximum += item_is_cursed(game.inventory[game.amulet_slot]) ? -12 : 40;
    else if(game.amulet_slot < INVENTORY &&
            game.inventory[game.amulet_slot].type == AMULET_PHOENIX_HEART &&
            !item_is_cursed(game.inventory[game.amulet_slot])) maximum += 20;
    if(maximum < 1) maximum = 1;
    if(maximum > 255) maximum = 255;
    return static_cast<uint8_t>(maximum);
}

int8_t artifact_ring_bonus(uint8_t type, int8_t positive, int8_t negative)
{
    int8_t value = 0;
    for(uint8_t slot : game.ring_slots)
        if(slot < INVENTORY && game.inventory[slot].type == type)
            value += item_is_cursed(game.inventory[slot]) ? negative : positive;
    return value;
}

int8_t helm_light_bonus()
{
    // Checked first: this and sight run many times a turn, usually bareheaded.
    if(game.helm_slot >= INVENTORY) return 0;
    return gear_bonus(game.helm_slot, MINERS_HELM, 1, 1) + gear_bonus(game.helm_slot, SEEING_HELM, 0, -1);
}

bool player_levitating()
{
    return game.levitation || gear_bonus(game.boots_slot, WINGED_BOOTS, 1, 0);
}

uint8_t player_light_radius()
{
    if(game.blindness) return 0;
#if defined(ARDUROGUE2_SIM)
    if(sim::full_light()) return 6;
#endif
    int16_t radius = 1 + artifact_ring_bonus(RING_ILLUMINATION, 2, -1) + helm_light_bonus();
    if(game.offhand_slot < INVENTORY) {
        const Item& item = game.inventory[game.offhand_slot];
        if(item.type == GLOWING_ORB || (is_fueled_light(item.type) && item.info))
            radius += light_bonus(item.type);
    }
    if(game.amulet_slot < INVENTORY && game.inventory[game.amulet_slot].type == AMULET_BRILLIANCE)
        radius += item_is_cursed(game.inventory[game.amulet_slot]) ? -1 : 3;
    return radius < 0 ? 0 : radius > MAX_LIGHT_RADIUS ? MAX_LIGHT_RADIUS : static_cast<uint8_t>(radius);
}

uint8_t ground_item_capacity() { return BALANCE_VALUE("ground", GROUND_ITEM_CAPACITY); }
uint8_t yendor_ground_slot() { return ground_item_capacity() - 1; }

uint8_t inventory_capacity() { return BALANCE_VALUE("inventory", INVENTORY); }

bool player_is_invisible()
{
    int8_t bonus = ring_bonus(RING_INVISIBILITY);
    return bonus > 0 || (game.invisible && bonus >= 0);
}

static bool can_detect_monster(const Monster& monster, uint8_t index)
{
    if(!monster.type || game.blindness)
        return false;
    // A dose supplies reliable sight even while a cursed ring flickers.
    if(game.see_invisible ||
       (game.helm_slot < INVENTORY && gear_bonus(game.helm_slot, SEEING_HELM, 1, 0))) return true;
    int8_t sight = ring_bonus(RING_SEE_INVISIBLE);
    if(sight < 0 &&
       ((game.turns + index) & 1))
        return false;
    return (!naturally_invisible(monster.type) &&
            !monster_effect(monster, MON_INVISIBLE)) ||
           sight > 0;
}

bool player_can_see_monster(uint8_t index)
{
    return index < MONSTERS && can_detect_monster(game.monsters[index], index);
}

bool player_can_see_monster(const Monster& monster)
{
    // Cursed see-invisible flickers by slot. Preserve that rule for references;
    // a detached monster has the same phase as slot zero.
    uint8_t index = 0;
    if(ring_bonus(RING_SEE_INVISIBLE) < 0)
        for(uint8_t i = 0; i < MONSTERS; ++i)
            if(&game.monsters[i] == &monster) { index = i; break; }
    return can_detect_monster(monster, index);
}

void heal_player(uint8_t amount)
{
    if(amulet_bonus(AMULET_REGENERATION) < 0)
        amount = static_cast<uint8_t>((amount + 1) / 2);
    uint8_t maximum = player_max_hp();
    uint16_t hp = static_cast<uint16_t>(game.hp) + amount;
    game.hp = hp > maximum ? maximum : static_cast<uint8_t>(hp);
}

uint8_t extra_healing_amount(uint8_t maximum)
{
    uint8_t minimum = static_cast<uint8_t>((static_cast<uint16_t>(maximum) * 3 + 3) / 4);
    return static_cast<uint8_t>(minimum + roll(maximum - minimum + 1));
}

uint8_t roll(uint8_t limit)
{
    return static_cast<uint8_t>(next_random(game.random_state) % limit);
}

bool potion_identified(uint8_t type)
{
    return is_potion(type) && item_type_identified(type);
}

static uint8_t knowledge_index(uint8_t type)
{
    if(is_potion(type)) return static_cast<uint8_t>(type - POTION_FIRST);
    if(is_scroll(type)) return static_cast<uint8_t>(POTION_COUNT + type - SCROLL_FIRST);
    if(is_ring(type)) return static_cast<uint8_t>(POTION_COUNT + SCROLL_COUNT + type - RING_FIRST);
    if(is_amulet(type)) return static_cast<uint8_t>(POTION_COUNT + SCROLL_COUNT + RING_COUNT + type - AMULET_FIRST);
    if(is_wand(type)) return static_cast<uint8_t>(POTION_COUNT + SCROLL_COUNT + RING_COUNT + AMULET_COUNT + type - WAND_FIRST);
    return NONE;
}

bool item_type_identified(uint8_t type)
{
    uint8_t index = knowledge_index(type);
    return index != NONE && (game.identified_items[index >> 3] &
        (1u << (index & 7))) != 0;
}

constexpr uint8_t coprime_multiplier(uint8_t count, uint8_t candidate)
{
    for(;;) {
        uint8_t x = candidate, y = count;
        while(y) {
            uint8_t remainder = static_cast<uint8_t>(x % y);
            x = y;
            y = remainder;
        }
        if(x == 1) return candidate;
        candidate = static_cast<uint8_t>(candidate + 1);
        if(candidate == count) candidate = 1;
    }
}

template<uint8_t Count>
struct CoprimeMultipliers { uint8_t values[Count]; };

template<uint8_t Count>
constexpr CoprimeMultipliers<Count> make_coprime_multipliers()
{
    CoprimeMultipliers<Count> multipliers = {};
    for(uint8_t candidate = 0; candidate < Count; ++candidate)
        multipliers.values[candidate] = coprime_multiplier(Count, candidate);
    return multipliers;
}

static constexpr CoprimeMultipliers<POTION_COUNT> PROGMEM potion_multipliers =
    make_coprime_multipliers<POTION_COUNT>();
static constexpr CoprimeMultipliers<SCROLL_COUNT> PROGMEM scroll_multipliers =
    make_coprime_multipliers<SCROLL_COUNT>();
static constexpr CoprimeMultipliers<RING_COUNT> PROGMEM jewel_multipliers =
    make_coprime_multipliers<RING_COUNT>();
static constexpr CoprimeMultipliers<AMULET_COUNT> PROGMEM amulet_multipliers =
    make_coprime_multipliers<AMULET_COUNT>();
static constexpr CoprimeMultipliers<WAND_COUNT> PROGMEM wand_multipliers =
    make_coprime_multipliers<WAND_COUNT>();

static uint8_t permuted_appearance(uint8_t index, uint8_t count,
                                   uint8_t category,
                                   const uint8_t PROGMEM* multipliers)
{
    uint16_t state = static_cast<uint16_t>(game.run_seed ^
        static_cast<uint16_t>(category * 0x9e37u));
    uint8_t candidate = static_cast<uint8_t>(next_random(state) % count);
    uint8_t a = multipliers[candidate];
    uint8_t b = static_cast<uint8_t>(next_random(state) % count);
    return static_cast<uint8_t>((a * index + b) % count);
}

uint8_t item_appearance(uint8_t type)
{
    if(is_potion(type))
        return permuted_appearance(static_cast<uint8_t>(type - POTION_FIRST),
                                   POTION_COUNT, 1, potion_multipliers.values);
    if(is_scroll(type))
        return permuted_appearance(static_cast<uint8_t>(type - SCROLL_FIRST),
                                   SCROLL_COUNT, 2, scroll_multipliers.values);
    if(is_ring(type))
        return permuted_appearance(static_cast<uint8_t>(type - RING_FIRST),
                                   RING_COUNT, 3, jewel_multipliers.values);
    if(is_amulet(type))
        return permuted_appearance(static_cast<uint8_t>(type - AMULET_FIRST),
                                   AMULET_COUNT, 4, amulet_multipliers.values);
    if(is_wand(type))
        return permuted_appearance(static_cast<uint8_t>(type - WAND_FIRST),
                                   WAND_COUNT, 5, wand_multipliers.values);
    return NONE;
}

uint8_t potion_color(uint8_t type)
{
    return is_potion(type) ? item_appearance(type) : NONE;
}

void identify_type(uint8_t type)
{
    uint8_t index = knowledge_index(type);
    if(index == NONE) return;
    if(!item_type_identified(type)) SIM_EVENT(sim::EventKind::ItemIdentified, NONE, type);
    game.identified_items[index >> 3] |= static_cast<uint8_t>(1u << (index & 7));
    if(!is_potion(type) && !is_scroll(type)) return;
    for(Item& item : game.inventory)
        if(item.type == type)
            item.info |= ITEM_IDENTIFIED;
    for(GroundItem& ground : game.ground)
        if(ground.item.type == type)
            ground.item.info |= ITEM_IDENTIFIED;
}

void identify_item(uint8_t slot)
{
    if(slot >= INVENTORY || !game.inventory[slot].type) return;
    Item& item = game.inventory[slot];
    if(!uses_full_info(item.type)) item.info |= ITEM_IDENTIFIED;
    identify_type(item.type);
}

// Numeric level-up work unwinds before status pagination can render.
__attribute__((noinline)) static bool advance_level(uint16_t& total) {
    uint16_t threshold = level_xp(game.level);
    if(game.level >= MAX_LEVEL || total < threshold) return false;
        total -= threshold;
        ++game.level;
        game.max_hp = static_cast<uint8_t>(game.max_hp + 3);
        uint8_t recovery = static_cast<uint8_t>((static_cast<uint16_t>(player_max_hp()) + 3) / 4);
        if(recovery < 18) recovery = 18;
        uint16_t recovered = static_cast<uint16_t>(game.hp) + recovery;
        game.hp = recovered > player_max_hp() ? player_max_hp() : static_cast<uint8_t>(recovered);
        if(game.level % 4 == 0 && game.magic_resistance < 127)
            ++game.magic_resistance;
    return true;
}

void gain_xp(uint8_t amount)
{
    int8_t wisdom = amulet_bonus(AMULET_WISDOM);
    if(wisdom > 0)
        amount = static_cast<uint8_t>(amount + (amount + 1) / 2);
    else if(wisdom < 0)
        amount = static_cast<uint8_t>((amount + 1) / 2);
    SIM_EVENT(sim::EventKind::ExperienceAwarded, NONE, 0, amount);
    uint16_t total = static_cast<uint16_t>(game.xp) + amount;
    while(advance_level(total)) status(F("You gained a level!"));
    game.xp = static_cast<uint8_t>(total);
}

void start_new(uint16_t seed)
{
    memset(&game, 0, offsetof(Game, high_scores));
    game.magic = SAVE_MAGIC;
    game.version = SAVE_VERSION;
    game.valid = 1;
    game.run_seed = seed ? seed : 0xace1;
    game.random_state = game.run_seed;
    game.hp = game.max_hp = 18;
    game.level = 1;
    game.strength = 5;
    game.dexterity = 4;
    game.speed = 4;
    game.magic_resistance = 2;
    game.hunger = 220;
    game.mana = 6;
    game.known_spells = BALANCE_VALUE("magic", 1) ? spell_bit(MAGIC_DART) : 0;
    game.weapon_slot = game.armor_slot = NONE;
    game.amulet_slot = game.offhand_slot = NONE;
    game.ring_slots[0] = game.ring_slots[1] = NONE;
    game.helm_slot = game.boots_slot = NONE;
    game.inventory[0] = {TORCH, light_initial_fuel(TORCH)};
    game.offhand_slot = 0;
    make_floor();
    session = {NONE, CAUSE_NONE, false};
}

// A new run ranks above earlier runs with the same score.
static void record_high_score(uint16_t score, uint8_t cause)
{
    HighScores& board = game.high_scores;
    uint8_t row = 0;
    while(row < HIGH_SCORES && score < board.score[row]) ++row;
    if(row == HIGH_SCORES) return;
    for(uint8_t i = HIGH_SCORES - 1; i > row; --i) board.score[i] = board.score[i - 1];
    board.score[row] = score;
    // Open a six-bit gap at this row; the last row's cause falls off the top.
    const uint8_t shift = static_cast<uint8_t>(6 * row);
    const uint32_t causes = packed_causes(board);
    const uint32_t above = causes & ((static_cast<uint32_t>(1) << shift) - 1);
    const uint32_t packed = above | static_cast<uint32_t>(cause) << shift |
                            (causes >> shift) << (shift + 6);
    board.causes[0] = static_cast<uint8_t>(packed);
    board.causes[1] = static_cast<uint8_t>(packed >> 8);
    board.causes[2] = static_cast<uint8_t>(packed >> 16);
}

void finish(uint8_t cause)
{
    cancel_study(false);
    SIM_EVENT(sim::EventKind::Finished, NONE, run_result(cause));
    record_high_score(game.score, cause);
    game.valid = 0;
    session.ended = true;
    session.end_cause = cause;
}

static void announce_ascent();

void change_floor(int8_t delta)
{
    cancel_study(false);
    SIM_EVENT(sim::EventKind::FloorExited);
    game.floor = static_cast<uint8_t>(game.floor + delta);
    make_floor();
    status(F("You take the stairs."));
    if(generation::cave_floor()) status(F("You enter a cavern."));
    if(game.has_amulet) announce_ascent();
}

// Each stretch of the way up belongs to different hunters.
__attribute__((noinline)) static void announce_ascent()
{
    const char PROGMEM* message;
    switch(game.floor) {
    case 14: message = F("The Lord's guard hunts you."); break;
    case 12: message = F("You hear war drums."); break;
    case 10: message = F("The dead are rising."); break;
    case 8: message = F("Howls echo behind you."); break;
    case 6: message = F("The walls crawl with legs."); break;
    case 3: message = F("A rabble comes for your prize."); break;
    case 0: message = F("A dragon guards the way out!"); break;
    default: return;
    }
    status(message);
}

bool take_stairs()
{
    if(game.paralyzed || studying()) return false;
    if(game.player == game.up) {
        if(!game.has_amulet) {
            status(F("The way up is closed until you find"));
            status(Item{YENDOR_AMULET, 1}, '.');
            return false;
        }
        if(game.floor) change_floor(-1);
        else finish(CAUSE_ESCAPED);
        return true;
    }
    if(!game.has_amulet && game.floor < FLOORS - 1 &&
       game.player == game.down) {
        change_floor(1);
        return true;
    }
    if(game.has_amulet && game.player == game.down) {
        status_capitalize(); status(Item{YENDOR_AMULET, 1});
        status(F("calls you toward the surface."));
    }
    return false;
}

void action()
{
    if(studying()) return;
    if(game.paralyzed) {
        status(F("You cannot act!"));
        end_turn();
        return;
    }
    if(session.repeat_slot < INVENTORY &&
       (is_equipment(game.inventory[session.repeat_slot].type) ||
        is_offhand(game.inventory[session.repeat_slot].type) ||
        is_ring(game.inventory[session.repeat_slot].type) ||
        is_amulet(game.inventory[session.repeat_slot].type)) &&
       !wielded_or_worn(session.repeat_slot)) {
        use_inventory(session.repeat_slot);
    } else {
        if(!wielded_or_worn(session.repeat_slot)) session.repeat_slot = NONE;
        status(F("There is nothing here."));
        end_turn();
    }
}
} // namespace rogue
