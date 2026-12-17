#pragma once

#include <stdint.h>
#include <stddef.h>
#include "combat_math.hpp"

#if defined(__AVM__)
#include <avm/pgmspace.h>
#else
#include <string.h>
#define PROGMEM
#define F(s) s
#define memcpy_P(dst, src, size) memcpy((dst), (src), (size))
#endif

namespace rogue {

constexpr uint8_t MAP_W = 64;
constexpr uint8_t MAP_H = 32;
constexpr uint8_t MAX_LIGHT_RADIUS = 6;
constexpr uint8_t clamp_light_radius(uint8_t radius)
{
    return radius > MAX_LIGHT_RADIUS ? MAX_LIGHT_RADIUS : radius;
}
constexpr uint8_t FLOORS = 16;
constexpr uint8_t DOORS = 11;
constexpr uint8_t HOSTILE_MONSTERS = 12, PETS = 4;
constexpr uint8_t MONSTERS = HOSTILE_MONSTERS + PETS;
constexpr bool friendly_slot(uint8_t slot) { return slot >= HOSTILE_MONSTERS && slot < MONSTERS; }
static_assert(MONSTERS == 16, "creature masks require exactly sixteen slots");
constexpr uint8_t GROUND_ITEM_CAPACITY = 20;
// The simulator reserves the largest screening layout; firmware uses the selected capacity.
#if defined(ARDUROGUE2_SIM)
constexpr uint8_t GROUND_ITEMS = 24;
#else
constexpr uint8_t GROUND_ITEMS = GROUND_ITEM_CAPACITY;
#endif
constexpr uint8_t INVENTORY = 20;
constexpr uint8_t SEE_INVISIBLE_DURATION = 20; // Minimum; doses roll another 0..10.
constexpr uint8_t SEE_INVISIBLE_POTION_PERCENT = 6;
constexpr uint8_t SEE_INVISIBLE_EARLY_PERCENT = 18;
// Divides the saved eight-bit turn clock, so its wrap preserves the cadence.
constexpr uint8_t NATURAL_REGENERATION_INTERVAL = 128;
constexpr uint8_t HEALING_MIN_QUARTERS = 2;
constexpr uint8_t HEALING_RANDOM_QUARTERS = 2;
constexpr uint8_t LATE_STRENGTH_PERCENT = 140;
constexpr uint8_t LATE_HEALTH_PERCENT = 70;
// Carrying the amulet enrages the dungeon: every monster met on the way up
// strikes and endures at least this much.
constexpr uint8_t ASCENT_MIN_STRENGTH = 8, ASCENT_MIN_HEALTH = 18, ASCENT_MONSTERS = 8;
constexpr uint8_t PHANTOM_STRENGTH = 4;
constexpr uint8_t PHANTOM_DEXTERITY = 3;
constexpr uint8_t PHANTOM_HEALTH = 10;
// Dogs wander passively like bats until provoked; feeding one tames it.
constexpr uint8_t DOG_STRENGTH = 2;
constexpr uint8_t DOG_DEXTERITY = 4;
constexpr uint8_t DOG_SPEED = 4;
constexpr uint8_t DOG_ARMOR = 0;
constexpr uint8_t DOG_HEALTH = 4;
constexpr uint8_t DOG_XP = 3;
constexpr uint8_t NONE = 0xff;
// The A-button repeat is an inventory slot, REPEAT_SPELL | spell, or NONE.
constexpr uint8_t REPEAT_SPELL = 0x80;
static_assert(INVENTORY <= REPEAT_SPELL, "repeat slots and spells overlap");
constexpr uint8_t MAX_LEVEL = 50;
constexpr uint16_t level_xp(uint8_t level) { return static_cast<uint16_t>(4 + level * 3); }
constexpr uint8_t SAVE_MAGIC = 0xa7;
// Room descriptors are generation scratch, no longer part of the saved layout.
constexpr uint8_t SAVE_VERSION = 35;

enum ItemType : uint8_t {
    NO_ITEM, FOOD,
    AMMO_FIRST, ARROWS = AMMO_FIRST, AMMO_LAST = ARROWS,
    // Inclusive group boundaries alias real items without consuming IDs.
    POTION_FIRST,
    POTION_HEALING = POTION_FIRST, POTION_CONFUSION, POTION_POISON, POTION_HARMING,
    POTION_STRENGTH, POTION_DEXTERITY, POTION_PARALYSIS, POTION_SLOWING, POTION_EXPERIENCE,
    POTION_INVISIBILITY,
    POTION_BLINDNESS,
    POTION_SEE_INVISIBLE,
    POTION_EXTRA_HEALING, POTION_RESTORE_VITALITY, POTION_HASTE,
    POTION_LEVITATION, POTION_FIRE_RESISTANCE, POTION_FIRE,
    POTION_MANA_RESTORATION,
    POTION_FRIENDSHIP,
    POTION_LAST = POTION_FRIENDSHIP,
    WEAPON_FIRST,
    LONG_SWORD = WEAPON_FIRST, DAGGER, SPEAR, MACE, TWO_HANDED_SWORD, SHORT_BOW, LONG_BOW,
    STORMBRINGER, GLASS_SWORD, HAMMER_OF_RUIN,
    WEAPON_LAST = HAMMER_OF_RUIN,
    ARMOR_FIRST,
    CHAIN_MAIL = ARMOR_FIRST, LEATHER_ARMOR, RING_MAIL, SCALE_MAIL, SPLINT_MAIL, PLATE_MAIL,
    DRAGONHIDE, TITAN_PLATE,
    ARMOR_LAST = TITAN_PLATE,
    HELM_FIRST,
    LEATHER_CAP = HELM_FIRST, IRON_HELM, MINERS_HELM, HORNED_HELM, SEEING_HELM,
    HELM_LAST = SEEING_HELM,
    BOOTS_FIRST,
    LEATHER_BOOTS = BOOTS_FIRST, IRON_BOOTS, SOFT_BOOTS, SPEED_BOOTS, WINGED_BOOTS,
    BOOTS_LAST = WINGED_BOOTS,
    OFFHAND_FIRST,
    CANDLE = OFFHAND_FIRST, TORCH, LANTERN, GLOWING_ORB,
    BUCKLER, ROUND_SHIELD, TOWER_SHIELD,
    OFFHAND_LAST = TOWER_SHIELD,
    YENDOR_AMULET,
    RING_FIRST,
    RING_SEE_INVISIBLE = RING_FIRST, RING_STRENGTH, RING_DEXTERITY,
    RING_PROTECTION, RING_FIRE_IMMUNITY, RING_ATTACK,
    RING_SUSTENANCE, RING_INVISIBILITY,
    RING_REPRISAL, RING_HUNT,
    RING_ILLUMINATION,
    RING_LAST = RING_ILLUMINATION,
    AMULET_FIRST,
    AMULET_SPEED = AMULET_FIRST, AMULET_CLARITY, AMULET_CONSERVATION,
    AMULET_REGENERATION, AMULET_VAMPIRE, AMULET_IRONBLOOD,
    AMULET_VITALITY, AMULET_WISDOM,
    AMULET_PHOENIX_HEART, AMULET_HEART_OF_GIANT,
    AMULET_BRILLIANCE,
    AMULET_MEDITATION,
    AMULET_LAST = AMULET_MEDITATION,
    SCROLL_FIRST,
    SCROLL_IDENTIFY = SCROLL_FIRST, SCROLL_ENCHANT, SCROLL_REMOVE_CURSE,
    SCROLL_TELEPORT, SCROLL_MAPPING, SCROLL_FEAR,
    SCROLL_TORMENT, SCROLL_MASS_CONFUSE, SCROLL_MASS_POISON,
    SCROLL_HOLD_MONSTER, SCROLL_DETECT_TRAPS, SCROLL_SUMMONING,
    SCROLL_MASS_TELEPORT, SCROLL_FIRE, SCROLL_DETECT_OBJECTS,
    SCROLL_TAMING,
    SCROLL_LAST = SCROLL_TAMING,
    WAND_FIRST,
    WAND_FORCE = WAND_FIRST, WAND_TELEPORT, WAND_DIGGING, WAND_FIRE,
    WAND_STRIKING, WAND_ICE, WAND_POLYMORPH, WAND_LIGHTNING,
    WAND_DOMINATION,
    WAND_LAST = WAND_DOMINATION,
    SPELLBOOK,
    // Unique consumables. They are always known by name and never stack.
    RELIC_FIRST,
    ELIXIR_OF_LIFE = RELIC_FIRST, TITANS_BLOOD, SCROLL_ANNIHILATION, SCROLL_STASIS,
    WAND_DEATH, WAND_STORMS,
    RELIC_LAST = WAND_STORMS,
    ITEM_TYPE_COUNT
};
// Single source for IDs, costs, study, targeting, generation and flash text.
#define SPELL_DEFINITIONS(X) \
    X(MAGIC_DART, "Magic Dart", 2, 0, 40, Direction, None, 0, "Deals 2-4 damage to the first monster within 5 tiles.") \
    X(FROSTBIND, "Frostbind", 2, 0, 40, Direction, Basic, 3, "Slows the first monster within 5 tiles for 4-6 turns.") \
    X(REPULSION, "Repulsion", 2, 0, 40, Direction, Basic, 3, "Pushes the first monster within 5 tiles back by 1 or 2 tiles.") \
    X(CONFOUND, "Confound", 3, 0, 40, Direction, Basic, 3, "Confuses the first monster within 5 tiles for 4-6 turns.") \
    X(SENSE_TRAPS, "Sense Traps", 2, 0, 40, Self, Basic, 3, "Reveals hidden traps within 4 tiles, but does not disarm them.") \
    X(BLINK, "Blink", 4, 0, 60, Self, Intermediate, 3, "Teleports you to a random spot within 3 tiles, even through walls.") \
    X(SHOCKWAVE, "Shockwave", 4, 0, 60, Self, Intermediate, 3, "Pushes every adjacent monster back by 2 or 3 tiles.") \
    X(PIERCING_BOLT, "Piercing Bolt", 3, 0, 40, Direction, Intermediate, 3, "Deals 3-5 damage to each of the first two monsters within 5 tiles.") \
    X(BANISH, "Banish", 4, 0, 60, Direction, Intermediate, 3, "Teleports the first monster within 5 tiles to another part of the floor.") \
    X(EXCHANGE, "Exchange", 4, 0, 60, Monster, Advanced, 3, "Swaps your place with a monster that you can see within 3 tiles.") \
    X(CLEANSE, "Cleanse", 4, 0, 60, Self, Intermediate, 3, "Cures blindness, confusion, or slowness, one at a time.") \
    X(FIREBURST, "Fireburst", 4, 0, 60, Direction, Advanced, 1, "Deals 3-6 fire damage in a burst up to 5 tiles away. It can burn you.") \
    X(PHASE_STEP, "Phase Step", 4, 0, 60, Direction, Intermediate, 2, "Jumps you 3 tiles ahead, or 2 if need be. Passes monsters, but not walls.") \
    X(CHAIN_LIGHTNING, "Chain Lightning", 4, 0, 60, Direction, Advanced, 1, "Deals 3-5 damage to the first monster within 5 tiles, then 3-4 to another.") \
    X(SLUMBER, "Slumber", 4, 0, 60, Direction, Intermediate, 2, "Puts the first monster within 4 tiles to sleep for 3-4 turns.") \
    X(BLOOD_BOLT, "Blood Bolt", 2, 3, 60, Direction, Intermediate, 2, "Deals 6-9 damage to the first monster within 5 tiles. Costs 3 HP and can kill you.") \
    X(SUMMON_HOUND, "Summon Hound", 7, 0, 60, Self, Intermediate, 2, "Summons a swift hound to follow you.") \
    X(SUMMON_SPIDER, "Summon Spider", 8, 0, 60, Self, Intermediate, 2, "Summons a spider to follow you. Its bite slows and weakens.") \
    X(SUMMON_WISP, "Summon Wisp", 10, 0, 60, Self, Advanced, 1, "Summons a frail wisp to follow you. It attacks from up to 3 tiles away.") \
    X(SUMMON_GOLEM, "Summon Golem", 12, 0, 60, Self, Advanced, 1, "Summons a slow, armored golem to follow you. It sometimes stuns.")
enum class SpellTarget : uint8_t { Self, Direction, Monster };
enum class SpellCategory : uint8_t { None, Basic, Intermediate, Advanced };
enum Spell : uint8_t {
#define SPELL_ENUM(id, name, mp, hp, turns, target, category, weight, desc) id,
    SPELL_DEFINITIONS(SPELL_ENUM)
#undef SPELL_ENUM
    SPELL_COUNT
};
constexpr uint32_t spell_bit(uint8_t spell) { return spell < SPELL_COUNT ? (uint32_t(1) << spell) : 0; }
constexpr uint32_t ALL_SPELLS = (uint32_t(1) << SPELL_COUNT) - 1;
constexpr bool summon_spell(uint8_t spell) { return spell >= SUMMON_HOUND && spell <= SUMMON_GOLEM; }
struct SpellDefinition { uint8_t mana, health, study; SpellTarget target; SpellCategory category; uint8_t weight; };
constexpr SpellDefinition spell_definition(uint8_t spell) {
    switch(spell) {
#define SPELL_RULE(id, name, mp, hp, turns, target, category, weight, desc) \
    case id: return {mp, hp, turns, SpellTarget::target, SpellCategory::category, weight};
    SPELL_DEFINITIONS(SPELL_RULE)
#undef SPELL_RULE
    default: return {0, 0, 0, SpellTarget::Self, SpellCategory::None, 0};
    }
}
// The host comparator exposes its rule profile publicly to both agents.
// Firmware always uses the default metadata; unused legacy branches compile away.
constexpr uint8_t spell_cost(uint8_t spell, bool legacy = false) {
    if(legacy) switch(spell) {
    case FROSTBIND: case REPULSION: case SENSE_TRAPS: case BLOOD_BOLT: return 3;
    case SHOCKWAVE: case PIERCING_BOLT: case BANISH: case EXCHANGE: case CLEANSE: case PHASE_STEP: case SLUMBER: return 5;
    case FIREBURST: case CHAIN_LIGHTNING: return 6;
    default: break;
    }
    return spell_definition(spell).mana;
}
constexpr uint8_t spell_hp_cost(uint8_t spell) { return spell_definition(spell).health; }
constexpr uint8_t spell_study_turns(uint8_t spell, bool legacy = false) {
    if(legacy && spell == PIERCING_BOLT) return 60;
    if(legacy && (spell == EXCHANGE || spell == CHAIN_LIGHTNING || spell == FIREBURST)) return 80;
    return spell_definition(spell).study;
}
constexpr bool spell_directional(uint8_t spell) { return spell_definition(spell).target == SpellTarget::Direction; }
constexpr bool expansion_spell(uint8_t spell) {
    switch(spell) { case FIREBURST: case PHASE_STEP: case CHAIN_LIGHTNING: case SLUMBER: case BLOOD_BOLT: return true; default: return false; }
}
constexpr bool valid_spell_definitions() {
    for(uint8_t s=0; s<SPELL_COUNT; ++s)
        if(!spell_cost(s) || !spell_study_turns(s) || (s != MAGIC_DART && !spell_definition(s).weight)) return false;
    return true;
}
static_assert(SPELL_COUNT == 20 && SPELL_COUNT <= 32 && MAGIC_DART == 0 && CLEANSE == 10 &&
              FIREBURST == 11 && BLOOD_BOLT == 15 && spell_bit(BLOOD_BOLT) == 0x8000 &&
              valid_spell_definitions(), "spell definitions/known mask disagree");
// Hunger is 0..255; ordinary food consumption is at most one unit per turn.
// Reading stops below 60. Reserve covers the whole study even with cursed sustenance.
// The same threshold drives the hunger warning and the HUD's "Hungry".
constexpr uint8_t STUDY_HUNGRY = 60, STUDY_FOOD_MARGIN = 12;
constexpr uint8_t study_food_required(uint8_t spell, bool legacy = false) { return STUDY_HUNGRY + STUDY_FOOD_MARGIN + spell_study_turns(spell, legacy); }

enum Spellbook : uint8_t { BOOK_CONTROL, BOOK_DISPLACEMENT, BOOK_SURVIVAL, BOOK_DESTRUCTION, BOOK_COMPANIONS, BOOK_COUNT };
constexpr uint32_t spellbook_mask(uint8_t book) {
    switch(book) {
    case BOOK_CONTROL: return spell_bit(FROSTBIND) | spell_bit(CONFOUND) | spell_bit(SLUMBER) | spell_bit(BANISH);
    case BOOK_DISPLACEMENT: return spell_bit(REPULSION) | spell_bit(BLINK) | spell_bit(SHOCKWAVE) | spell_bit(PHASE_STEP);
    case BOOK_SURVIVAL: return spell_bit(SENSE_TRAPS) | spell_bit(CLEANSE) | spell_bit(EXCHANGE);
    case BOOK_COMPANIONS: return spell_bit(SUMMON_HOUND) | spell_bit(SUMMON_SPIDER) | spell_bit(SUMMON_WISP) | spell_bit(SUMMON_GOLEM);
    case BOOK_DESTRUCTION: return spell_bit(PIERCING_BOLT) | spell_bit(BLOOD_BOLT) | spell_bit(FIREBURST) | spell_bit(CHAIN_LIGHTNING);
    default:
#if defined(ARDUROGUE2_SIM)
        // Host-only comparator: legacy single-spell books have disjoint IDs.
        if(book > 0x80 && book < 0x80 + SPELL_COUNT) return spell_bit(book & 0x7f);
#endif
        return 0;
    }
}
constexpr uint32_t unknown_book_spells(uint8_t book, uint32_t known) {
    return spellbook_mask(book) & ~known;
}
constexpr uint8_t spellbook_for_spell(uint8_t spell) {
    for(uint8_t book = 0; book < BOOK_COUNT; ++book)
        if(spellbook_mask(book) & spell_bit(spell)) return book;
    return NONE;
}
constexpr uint8_t book_for_roll(uint8_t floor, uint8_t roll) {
    uint8_t control = floor < 3 ? 50 : floor < 7 ? 35 : floor < 11 ? 20 : 10;
    uint8_t displacement = floor < 7 ? 35 : floor < 11 ? 30 : 20;
    uint8_t survival = floor < 3 ? 12 : floor < 7 ? 22 : 30;
    return roll < control ? BOOK_CONTROL : roll < control + displacement ? BOOK_DISPLACEMENT :
           roll < control + displacement + survival ? BOOK_SURVIVAL : BOOK_DESTRUCTION;
}
constexpr bool valid_spellbooks() {
    uint32_t covered = 0;
    for(uint8_t book = 0; book < BOOK_COUNT; ++book) {
        uint32_t mask = spellbook_mask(book);
        if(mask & (covered | spell_bit(MAGIC_DART))) return false;
        uint8_t count = 0;
        for(uint8_t s = 0; s < SPELL_COUNT; ++s) if(mask & spell_bit(s)) ++count;
        if(count < 3 || count > 4) return false;
        covered |= mask;
    }
    return covered == (ALL_SPELLS & ~spell_bit(MAGIC_DART)) && !spellbook_mask(BOOK_COUNT);
}
static_assert(BOOK_COUNT == 5 && BOOK_COUNT < 8 && SPELL_COUNT == 20 && valid_spellbooks(),
              "books must cover each learnable spell exactly once within the known mask");
constexpr uint8_t MAX_BOW_RANGE = MAX_LIGHT_RADIUS;
constexpr bool is_ammo(uint8_t type) { return type >= AMMO_FIRST && type <= AMMO_LAST; }
constexpr bool is_bow(uint8_t type) { return type == SHORT_BOW || type == LONG_BOW; }
constexpr uint8_t POTION_COUNT = POTION_LAST - POTION_FIRST + 1;
constexpr uint8_t RING_COUNT = RING_LAST - RING_FIRST + 1;
constexpr uint8_t AMULET_COUNT = AMULET_LAST - AMULET_FIRST + 1;
constexpr uint8_t SCROLL_COUNT = SCROLL_LAST - SCROLL_FIRST + 1;
constexpr uint8_t WAND_COUNT = WAND_LAST - WAND_FIRST + 1;
constexpr bool is_weapon(uint8_t type)
{
    return type >= WEAPON_FIRST && type <= WEAPON_LAST;
}
constexpr bool is_armor(uint8_t type)
{
    return type >= ARMOR_FIRST && type <= ARMOR_LAST;
}
constexpr bool is_light(uint8_t type) { return type >= CANDLE && type <= GLOWING_ORB; }
constexpr bool is_fueled_light(uint8_t type) { return type >= CANDLE && type <= LANTERN; }
constexpr bool is_shield(uint8_t type) { return type >= BUCKLER && type <= TOWER_SHIELD; }
constexpr bool is_offhand(uint8_t type) { return type >= OFFHAND_FIRST && type <= OFFHAND_LAST; }
constexpr bool is_helm(uint8_t type) { return type >= HELM_FIRST && type <= HELM_LAST; }
constexpr bool is_boots(uint8_t type) { return type >= BOOTS_FIRST && type <= BOOTS_LAST; }
// Body armor, helms and boots.
constexpr bool is_worn(uint8_t type) { return is_armor(type) || is_helm(type) || is_boots(type); }
constexpr bool is_relic(uint8_t type) { return type >= RELIC_FIRST && type <= RELIC_LAST; }
constexpr bool is_relic_potion(uint8_t type) { return type == ELIXIR_OF_LIFE || type == TITANS_BLOOD; }
constexpr bool is_relic_scroll(uint8_t type) { return type == SCROLL_ANNIHILATION || type == SCROLL_STASIS; }
constexpr bool is_relic_wand(uint8_t type) { return type == WAND_DEATH || type == WAND_STORMS; }
constexpr uint8_t RELIC_WAND_CHARGES = 3;
constexpr uint8_t ELIXIR_HEALTH = 10, MAX_TITAN_STRENGTH = 14;
constexpr uint8_t STASIS_TURNS = 12, RELIC_LORD_DAMAGE = 40;
// Gear that carries an enchantment.
constexpr bool is_equipment(uint8_t type) { return is_weapon(type) || is_worn(type) || is_shield(type); }
constexpr bool uses_full_info(uint8_t type) { return is_ammo(type) || is_light(type) || type == SPELLBOOK; }
constexpr uint8_t light_bonus(uint8_t type) {
    return type == CANDLE ? 1 : type == TORCH || type == GLOWING_ORB ? 2 : type == LANTERN ? 3 : 0;
}
constexpr uint8_t light_initial_fuel(uint8_t type) {
    return type == CANDLE ? 125 : type == TORCH ? 175 : type == LANTERN ? 150 : 0;
}
constexpr uint8_t fuel_denominator(uint8_t type) {
    return type == LANTERN ? 6 : type == CANDLE || type == TORCH ? 2 : 0;
}
constexpr bool is_artifact(uint8_t type)
{
    return (type >= STORMBRINGER && type <= HAMMER_OF_RUIN) ||
           (type >= DRAGONHIDE && type <= TITAN_PLATE) ||
           (type >= HORNED_HELM && type <= SEEING_HELM) ||
           (type >= SPEED_BOOTS && type <= WINGED_BOOTS) || is_relic(type) ||
           (type >= RING_INVISIBILITY && type <= RING_HUNT) ||
           (type >= AMULET_PHOENIX_HEART && type <= AMULET_HEART_OF_GIANT);
}
constexpr uint8_t ARTIFACT_COUNT = 20;
constexpr bool is_potion(uint8_t type)
{
    return type >= POTION_FIRST && type <= POTION_LAST;
}
constexpr bool is_ring(uint8_t type)
{
    return type >= RING_FIRST && type <= RING_LAST;
}
constexpr bool is_amulet(uint8_t type)
{
    return type >= AMULET_FIRST && type <= AMULET_LAST;
}
constexpr bool is_scroll(uint8_t type)
{
    return type >= SCROLL_FIRST && type <= SCROLL_LAST;
}
constexpr bool is_wand(uint8_t type)
{
    return type >= WAND_FIRST && type <= WAND_LAST;
}

constexpr bool is_throwable_or_shootable(uint8_t type) { return is_potion(type) || is_ammo(type); }
constexpr bool is_stackable(uint8_t type) { return type == FOOD || is_ammo(type) || is_potion(type) || is_scroll(type); }

enum MonsterType : uint8_t {
    NO_MONSTER, BAT, SNAKE, RATTLESNAKE, ZOMBIE, GOBLIN,
    PHANTOM, ORC, TARANTULA, HOBGOBLIN, MIMIC, INCUBUS,
    TROLL, GRIFFIN, DRAGON, ANGEL, LORD, HOUND, SPIDER, WISP, GOLEM, DOG, MONSTER_TYPES
};
// Dogs are appended after the summoned species to keep saved IDs stable, so
// roster-order threat heuristics use this rank, which places dogs with bats.
constexpr uint8_t monster_rank(uint8_t type) { return type == DOG ? BAT : type; }

inline const char PROGMEM* monster_name(uint8_t type)
{
    switch(type) {
    case BAT: return F("bat");
    case SNAKE: return F("snake");
    case RATTLESNAKE: return F("rattlesnake");
    case ZOMBIE: return F("zombie");
    case GOBLIN: return F("goblin");
    case PHANTOM: return F("phantom");
    case ORC: return F("orc");
    case TARANTULA: return F("tarantula");
    case HOBGOBLIN: return F("hobgoblin");
    case MIMIC: return F("mimic");
    case INCUBUS: return F("incubus");
    case TROLL: return F("troll");
    case GRIFFIN: return F("griffin");
    case DRAGON: return F("dragon");
    case ANGEL: return F("fallen angel");
    case LORD: return F("Lord of Darkness");
    case HOUND: return F("hound"); case SPIDER: return F("spider");
    case WISP: return F("wisp"); case GOLEM: return F("golem");
    case DOG: return F("dog");
    default: return F("foe");
    }
}


constexpr uint8_t tame_resistance(uint8_t type) {
    switch(type) {
    case BAT: case SNAKE: case RATTLESNAKE: case GOBLIN: case ORC:
    case TARANTULA: case HOBGOBLIN: case DOG: return 0;
    case TROLL: case GRIFFIN: return 50;
    default: return 100;
    }
}

enum MonsterFlag : uint16_t {
    MON_MEAN = 1u << 0, MON_NOMOVE = 1u << 1,
    MON_REGENS = 1u << 2, MON_NATURAL_INVIS = 1u << 3,
    MON_POISON = 1u << 4, MON_VAMPIRE = 1u << 5,
    MON_CONFUSE_HIT = 1u << 6, MON_PARALYZE_HIT = 1u << 7,
    MON_FIRE_BREATH = 1u << 8, MON_OPENER = 1u << 9,
    MON_SEE_INVIS = 1u << 10,
    // Passive wanderers move randomly until an attack or item provokes them.
    MON_WANDERS = 1u << 11
};
struct MonsterInfo {
    uint16_t flags;
    uint8_t strength, dexterity, speed, armor, health, xp;
};
static_assert(sizeof(MonsterInfo) == 8 && offsetof(MonsterInfo, armor) == 5,
              "monster combat table layout changed");

struct Position {
    uint8_t x;
    uint8_t y;
};
constexpr bool operator==(Position a, Position b)
{
    return a.x == b.x && a.y == b.y;
}
constexpr bool operator!=(Position a, Position b)
{
    return !(a == b);
}
static_assert(sizeof(Position) == 2, "position layout changed");
static_assert(alignof(Position) == 1, "position alignment changed");
static_assert(offsetof(Position, x) == 0 && offsetof(Position, y) == 1,
              "position byte order changed");

// Map y uses only five bits. The high bit of a door's y records that it is open,
// and the next that it is hidden: a plain wall until something reveals it.
constexpr uint8_t DOOR_OPEN = 0x80, DOOR_HIDDEN = 0x40;
struct Door { Position pos; };
constexpr uint8_t MAP_FEATURES = 12;
constexpr uint8_t MAP_FEATURE_HIDDEN = 0x01;
enum MapFeatureType : uint8_t {
    FEATURE_NONE = 0, FEATURE_SPIKE_TRAP = 2, FEATURE_POISON_DART_TRAP = 4,
    FEATURE_FLAME_TRAP = 6, FEATURE_FROST_TRAP = 8, FEATURE_SNARE_TRAP = 10,
    FEATURE_TELEPORT_TRAP = 12, FEATURE_CONFUSION_TRAP = 14,
    FEATURE_MAGIC_DRAIN_TRAP = 16, FEATURE_SUMMONING_TRAP = 18,
    FEATURE_RUST_TRAP = 20, FEATURE_FOUNTAIN = 22, FEATURE_HEALING_SPRING = 24,
    FEATURE_ALTAR = 26, FEATURE_SACRIFICIAL_ALTAR = 28, FEATURE_ENCHANTED_FORGE = 30,
    FEATURE_STATUE = 32, FEATURE_SARCOPHAGUS = 34, FEATURE_RUNESTONE = 36,
    FEATURE_ALCHEMICAL_POOL = 38, FEATURE_HOLY_SYMBOL = 40
};
constexpr uint8_t FEATURE_TYPES = 20;
constexpr uint8_t feature_type(uint8_t id) { return id & ~MAP_FEATURE_HIDDEN; }
constexpr bool feature_is_trap(uint8_t id) {
    return feature_type(id) >= FEATURE_SPIKE_TRAP && feature_type(id) <= FEATURE_RUST_TRAP;
}
constexpr bool feature_is_hidden(uint8_t id) { return (id & MAP_FEATURE_HIDDEN) != 0; }
constexpr bool undead_or_demonic(uint8_t type) {
    return type == ZOMBIE || type == PHANTOM || type == INCUBUS || type == ANGEL || type == LORD;
}
struct MapFeature { Position pos; uint8_t id; };
static_assert(sizeof(MapFeature) == 3, "feature save layout changed");
// Four independent four-bit effects: confusion, slowing, invisibility, weakness.
// Paralysis uses stun. Two bytes per monster keep the image within AVM RAM.
struct Monster { Position pos; uint8_t type, hp, stun, effects[2], state; };
static_assert(sizeof(Monster) == 8, "monster save layout changed");
constexpr uint8_t MON_AGGRO = 1;
constexpr uint8_t MON_BLINDED = 0x10;
static_assert((MON_BLINDED & (MON_AGGRO | 0x0e | 0xc0)) == 0, "blindness overlaps state");
constexpr uint8_t MON_RECALL_GRACE = 0x20; // Saved displacement grace, used only in friendly slots.
constexpr uint8_t MON_AFRAID = 0x40;
constexpr uint8_t MON_SUMMONED = 0x80; // Trap/scroll summons grant neither score nor XP.
constexpr uint8_t MON_TRAP_SUMMONED = MON_SUMMONED; // Existing trap observers.
static_assert((MON_RECALL_GRACE & (MON_AGGRO | MON_BLINDED | MON_AFRAID | MON_SUMMONED | 0x0e)) == 0, "recall grace overlaps monster state");
enum MimicAppearance : uint8_t {
    MIMIC_SCROLL, MIMIC_POTION, MIMIC_AMULET, MIMIC_RING, MIMIC_WAND,
    MIMIC_APPEARANCE_COUNT
};
constexpr uint8_t MIMIC_APPEARANCE_SHIFT = 1;
constexpr uint8_t MIMIC_APPEARANCE_MASK = 0x0e;
static_assert((MIMIC_APPEARANCE_MASK & (MON_AGGRO | MON_AFRAID)) == 0 &&
              MIMIC_APPEARANCE_COUNT <= (MIMIC_APPEARANCE_MASK >> MIMIC_APPEARANCE_SHIFT) + 1,
              "mimic appearance overlaps monster state flags");
static_assert((MON_TRAP_SUMMONED & (MIMIC_APPEARANCE_MASK | MON_AGGRO | MON_AFRAID)) == 0,
              "summoned flag overlaps monster state");
constexpr MimicAppearance mimic_appearance(const Monster& monster)
{
    uint8_t appearance = (monster.state & MIMIC_APPEARANCE_MASK) >> MIMIC_APPEARANCE_SHIFT;
    return appearance < MIMIC_APPEARANCE_COUNT ? static_cast<MimicAppearance>(appearance) : MIMIC_SCROLL;
}
constexpr void set_mimic_appearance(Monster& monster, MimicAppearance appearance)
{
    if(appearance >= MIMIC_APPEARANCE_COUNT) appearance = MIMIC_SCROLL;
    monster.state = static_cast<uint8_t>((monster.state & ~MIMIC_APPEARANCE_MASK) |
        (static_cast<uint8_t>(appearance) << MIMIC_APPEARANCE_SHIFT));
}
enum MonsterEffect : uint8_t {
    MON_CONFUSED, MON_SLOWED, MON_INVISIBLE, MON_WEAKENED
};
// Natural invisibility belongs only to phantoms. These frequent visibility
// checks can avoid reading the entire ability word; the table is tested below.
constexpr bool naturally_invisible(uint8_t type) { return type == PHANTOM; }
struct Item { uint8_t type, info; };
constexpr uint8_t ITEM_VALUE_MASK = 0x3f;
constexpr uint8_t ITEM_CURSED = 0x40;
constexpr uint8_t ITEM_IDENTIFIED = 0x80;

// Inherent capability belongs to type definitions, never to instance info.
// A hit deals a weapon roll, plus enchantment and strength, minus Defense.
struct WeaponDefinition { uint8_t minimum_damage, maximum_damage; };
// Defense lowers each physical hit; Dodge makes the wearer harder to hit.
struct GearDefinition { uint8_t defense; int8_t dodge; };
struct RangedWeaponDefinition { uint8_t minimum_damage, maximum_damage, range; };
constexpr RangedWeaponDefinition ranged_weapon_definition(uint8_t type)
{
    return type == SHORT_BOW ? RangedWeaponDefinition{4, 7, 5} :
           type == LONG_BOW ? RangedWeaponDefinition{5, 8, MAX_BOW_RANGE} :
                             RangedWeaponDefinition{1, 2, 3};
}
static_assert(ranged_weapon_definition(SHORT_BOW).range <= MAX_BOW_RANGE &&
              ranged_weapon_definition(LONG_BOW).range <= MAX_BOW_RANGE, "bow exceeds viewport");
constexpr uint8_t maximum_stack(uint8_t type) { return uses_full_info(type) ? 255 : ITEM_VALUE_MASK; }
constexpr WeaponDefinition weapon_definition(uint8_t type)
{
    switch(type) {
    case SHORT_BOW: case LONG_BOW: return {1, 2};
    case DAGGER: return {1, 2};
    case SPEAR: return {2, 5};
    case LONG_SWORD: return {3, 6};
    case MACE: return {3, 5};
    case TWO_HANDED_SWORD: return {4, 8};
    case STORMBRINGER: return {5, 8};
    case GLASS_SWORD: return {10, 14};
    case HAMMER_OF_RUIN: return {6, 9};
    default: return {UNARMED_MIN_DAMAGE, UNARMED_MAX_DAMAGE};
    }
}
// The damage a weapon rolls before Defense, as shown to the player. A bow's
// numbers are those of its shot.
constexpr WeaponDefinition shown_damage(uint8_t type, int8_t enchant)
{
    WeaponDefinition roll = weapon_definition(type);
    if(is_bow(type)) {
        const RangedWeaponDefinition bow = ranged_weapon_definition(type);
        roll = {bow.minimum_damage, bow.maximum_damage};
    }
    const int low = roll.minimum_damage + enchant, high = roll.maximum_damage + enchant;
    return {static_cast<uint8_t>(low > 0 ? low : 1), static_cast<uint8_t>(high > 0 ? high : 1)};
}
// Each weapon family has one trait.
constexpr bool weapon_strikes_twice(uint8_t type) { return type == DAGGER; }
constexpr bool weapon_reaches(uint8_t type) { return type == SPEAR; }
constexpr bool weapon_sweeps(uint8_t type) { return type == TWO_HANDED_SWORD; }
constexpr bool weapon_crushes(uint8_t type) { return type == MACE || type == HAMMER_OF_RUIN; }
constexpr uint8_t weapon_parry(uint8_t type) { return type == LONG_SWORD ? 1 : 0; }
constexpr GearDefinition gear_definition(uint8_t type)
{
    switch(type) {
    case LEATHER_ARMOR: return {1, 2};
    case RING_MAIL: return {2, 1};
    case SCALE_MAIL: return {3, 0};
    case CHAIN_MAIL: return {3, 1};
    case SPLINT_MAIL: return {4, 0};
    case PLATE_MAIL: return {5, -2};
    case DRAGONHIDE: return {4, 1};
    case TITAN_PLATE: return {7, -2};
    case BUCKLER: return {1, 1};
    case ROUND_SHIELD: return {2, 0};
    case TOWER_SHIELD: return {3, -2};
    case LEATHER_CAP: return {1, 0};
    case IRON_HELM: return {2, -1};
    case MINERS_HELM: return {1, 0};
    case HORNED_HELM: return {2, 0};
    case SEEING_HELM: return {1, 0};
    case LEATHER_BOOTS: return {0, 1};
    case IRON_BOOTS: return {1, 0};
    case SPEED_BOOTS: case WINGED_BOOTS: return {0, 1};
    default: return {0, 0};
    }
}

// All equipment stores only enchant + MAX_EQUIPMENT_ENCHANT in value bits.
static_assert(2 * MAX_EQUIPMENT_ENCHANT <= ITEM_VALUE_MASK,
              "enchantment exceeds the item value bits");
constexpr int8_t equipment_enchant(const Item& item)
{
    if(!is_equipment(item.type)) return 0;
    uint8_t value = item.info & ITEM_VALUE_MASK;
    if(value > 2 * MAX_EQUIPMENT_ENCHANT) value = 2 * MAX_EQUIPMENT_ENCHANT;
    return static_cast<int8_t>(value - MAX_EQUIPMENT_ENCHANT);
}

constexpr void set_equipment_enchant(Item& item, int8_t enchant)
{
    if(!is_equipment(item.type)) return;
    if(enchant > MAX_EQUIPMENT_ENCHANT) enchant = MAX_EQUIPMENT_ENCHANT;
    if(enchant < -MAX_EQUIPMENT_ENCHANT) enchant = -MAX_EQUIPMENT_ENCHANT;
    uint8_t value = static_cast<uint8_t>(enchant + MAX_EQUIPMENT_ENCHANT);
    item.info = static_cast<uint8_t>((item.info & ~ITEM_VALUE_MASK) | value);
}

constexpr Item make_equipment(uint8_t type, int8_t enchant)
{
    Item item{type, 0};
    set_equipment_enchant(item, enchant);
    return item;
}
enum WandModifier : uint8_t {
    WAND_NORMAL, WAND_CURSED, WAND_UNRELIABLE,
    WAND_SPREADING, WAND_POWERFUL, WAND_OVERPOWERED
};
constexpr uint8_t WAND_CHARGE_MASK = 0x0f;
constexpr uint8_t WAND_MODIFIER_MASK = 0x70;
constexpr uint8_t WAND_MODIFIER_SHIFT = 4;
constexpr uint8_t wand_charges(const Item& item)
{
    return item.info & WAND_CHARGE_MASK;
}
constexpr void set_wand_charges(Item& item, uint8_t charges)
{
    item.info = static_cast<uint8_t>((item.info & ~WAND_CHARGE_MASK) |
                                     (charges & WAND_CHARGE_MASK));
}
constexpr WandModifier wand_modifier(const Item& item)
{
    return static_cast<WandModifier>((item.info & WAND_MODIFIER_MASK) >>
                                     WAND_MODIFIER_SHIFT);
}
constexpr void set_wand_modifier(Item& item, WandModifier modifier)
{
    item.info = static_cast<uint8_t>((item.info & ~WAND_MODIFIER_MASK) |
        ((static_cast<uint8_t>(modifier) << WAND_MODIFIER_SHIFT) &
         WAND_MODIFIER_MASK));
}
constexpr bool wand_spreads(const Item& item)
{
    return wand_modifier(item) == WAND_SPREADING ||
           wand_modifier(item) == WAND_OVERPOWERED;
}
constexpr bool wand_powerful(const Item& item)
{
    return wand_modifier(item) == WAND_POWERFUL ||
           wand_modifier(item) == WAND_OVERPOWERED;
}
constexpr bool wand_afflicted(const Item& item)
{
    return wand_modifier(item) == WAND_CURSED ||
           wand_modifier(item) == WAND_UNRELIABLE;
}
constexpr bool wand_needs_direction(const Item& item)
{
    return item.type != WAND_STORMS && (wand_modifier(item) == WAND_NORMAL ||
           wand_modifier(item) == WAND_POWERFUL);
}
// Quantities, accessory magnitudes and wand charges only. Equipment callers
// must use equipment_enchant/set_equipment_enchant; this is not a combat API.
constexpr uint8_t item_value(const Item& item)
{
    return uses_full_info(item.type) ? item.info : is_wand(item.type) ? wand_charges(item) :
           item.info & ITEM_VALUE_MASK;
}
constexpr void set_item_value(Item& item, uint8_t value)
{
    if(uses_full_info(item.type)) item.info = value;
    else if(is_wand(item.type)) set_wand_charges(item, value);
    else item.info = static_cast<uint8_t>((item.info & ~ITEM_VALUE_MASK) |
                                          (value & ITEM_VALUE_MASK));
}
constexpr bool item_is_cursed(const Item& item)
{
    if(uses_full_info(item.type)) return false;
    return is_wand(item.type) ? wand_modifier(item) == WAND_CURSED :
           (item.info & ITEM_CURSED) != 0;
}
constexpr bool item_is_identified(const Item& item)
{
    return uses_full_info(item.type) || (item.info & ITEM_IDENTIFIED) != 0;
}
static_assert(sizeof(Item) == 2, "Item must use two bytes");
struct GroundItem { Position pos; Item item; };
constexpr uint8_t HIGH_SCORES = 4;
// The best finished runs, highest first. A row is in use when it has a cause.
// The four six-bit DeathCause values are packed into three bytes to save RAM.
struct HighScores {
    uint16_t score[HIGH_SCORES];
    uint8_t causes[3];
};
struct Game {
    uint8_t walls[MAP_W * MAP_H / 8];
    uint8_t explored[MAP_W * MAP_H / 8]; // One bit per tile.
    Door doors[DOORS];
    Monster monsters[MONSTERS];
    GroundItem ground[GROUND_ITEMS];
    Item inventory[INVENTORY];
    uint16_t run_seed, random_state, score;
    uint8_t magic, version, valid, floor;
    Position player, up, down;
    uint8_t hp, max_hp, level, xp, strength, dexterity, speed;
    uint8_t magic_resistance, hunger, turns;
    uint8_t weakened, confused, paralyzed, slowed, invisible, vamp_drain;
    uint8_t has_amulet, door_count, weapon_slot, armor_slot;
    uint8_t amulet_slot, ring_slots[2];
    uint8_t identified_items[(POTION_COUNT + SCROLL_COUNT + RING_COUNT + AMULET_COUNT + WAND_COUNT + 7) / 8];
    MapFeature features[MAP_FEATURES];
    uint8_t offhand_slot, blindness;
    uint8_t see_invisible; // Remaining temporary sight turns; saved across floors/resume.
    uint8_t haste, levitation, fire_resistance; // Zero means inactive; append saved timers.
    uint8_t mana;
    uint32_t known_spells;
    uint8_t helm_slot, boots_slot;
    HighScores high_scores; // Kept by start_new, so it must stay last.
};

enum RunResult : uint8_t {
    DEATH = 0,
    ESCAPED = 1,
    ABANDONED = 2
};

// How a finished run ended: the type of the monster that struck the last blow,
// or one of these.
enum DeathCause : uint8_t {
    CAUSE_NONE = 0,
    CAUSE_STARVATION = MONSTER_TYPES,
    CAUSE_SPIKE_TRAP, CAUSE_DART_TRAP, CAUSE_FLAME_TRAP, CAUSE_FROST_TRAP,
    CAUSE_DRAIN_TRAP, CAUSE_RUST_TRAP, CAUSE_RUNESTONE,
    CAUSE_HARM_POTION, CAUSE_WAND, CAUSE_OWN_FIRE, CAUSE_BLOOD_MAGIC,
    CAUSE_CURSED_RING, CAUSE_CURSED_AMULET, CAUSE_STORMBRINGER,
    CAUSE_ESCAPED, CAUSE_QUIT,
    CAUSE_COUNT
};
static_assert(CAUSE_COUNT <= 64, "causes must fit the six bits of a high score row");

constexpr RunResult run_result(uint8_t cause)
{
    return cause == CAUSE_ESCAPED ? ESCAPED : cause == CAUSE_QUIT ? ABANDONED : DEATH;
}
inline uint32_t packed_causes(const HighScores& board)
{
    return board.causes[0] | static_cast<uint32_t>(board.causes[1]) << 8 |
           static_cast<uint32_t>(board.causes[2]) << 16;
}
inline uint8_t high_score_cause(const HighScores& board, uint8_t row)
{
    return static_cast<uint8_t>(packed_causes(board) >> (6 * row)) & 63;
}

struct Session {
    uint8_t repeat_slot;
    uint8_t end_cause; // DeathCause, once the run has ended.
    bool ended;
    uint8_t pending_feature = NONE;
    bool pending_move = false;
    bool forced_entry = false;
    bool pending_pickups = false;
    uint8_t pickup_turns = 0;
    bool object_detection = false; // One display request, never saved.
    uint8_t study_slot = NONE, study_spell = NONE, study_progress = 0, study_floor = 0;
    Position study_origin = {};
    bool study_message = false;
    Position pet_trail = {NONE, NONE};
    // Low nibble: failed follow turns; high nibble: displacement grace turns.
    uint8_t pet_leash[PETS] = {};
};

extern Game game;
extern Session session;

#if defined(__AVM__)
static_assert(sizeof(Game) == 866 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16), "Game saved layout changed");
static_assert(offsetof(Game, high_scores) == sizeof(Game) - 11, "high scores must stay last");
#endif
static_assert(sizeof(Monster) == 8, "monster layout changed");
static_assert(sizeof(GroundItem) == 4, "ground item layout changed");
static_assert(sizeof(Door) == 2, "door layout changed");
static_assert(offsetof(Door, pos) == 0, "door save offset changed");
static_assert(offsetof(Monster, pos) == 0 && offsetof(Monster, type) == 2 &&
              offsetof(Monster, state) == 7, "monster save offsets changed");
static_assert(offsetof(GroundItem, pos) == 0 &&
              offsetof(GroundItem, item) == 2, "ground save offsets changed");
static_assert(offsetof(Game, doors) == 512 &&
              offsetof(Game, monsters) == 534 &&
              offsetof(Game, ground) == 662 &&
              offsetof(Game, inventory) == 726 + 4 * (GROUND_ITEMS - 16) &&
              offsetof(Game, player) == 768 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16) &&
              offsetof(Game, up) == 770 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16) && offsetof(Game, down) == 772 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16) &&
              offsetof(Game, hp) == 774 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16) &&
              offsetof(Game, strength) == 778 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16) &&
              offsetof(Game, magic_resistance) == 781 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16) &&
              offsetof(Game, identified_items) == 797 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16),
              "game save offsets changed");
static_assert(offsetof(Game, features) == 806 + 4 * (GROUND_ITEMS - 16) + 2 * (INVENTORY - 16), "features follow expanded knowledge");
static_assert(offsetof(Game, haste) == offsetof(Game, see_invisible) + 1 &&
              offsetof(Game, fire_resistance) == offsetof(Game, haste) + 2,
              "new timers must append to saved layout");
#if defined(__AVM__)
static_assert(offsetof(Game, mana) == offsetof(Game, fire_resistance) + 1 &&
              offsetof(Game, known_spells) == offsetof(Game, mana) + 1,
              "magic must append exactly five saved bytes");
#endif
static_assert(POTION_COUNT == 20 && SCROLL_COUNT == 16 &&
              RING_COUNT == 11 && AMULET_COUNT == 12 && WAND_COUNT == 9,
              "item table counts changed");
static_assert(sizeof(Game::identified_items) == 9 &&
              POTION_COUNT + SCROLL_COUNT + RING_COUNT + AMULET_COUNT + WAND_COUNT == 68 &&
              POTION_COUNT + SCROLL_COUNT + RING_COUNT + AMULET_COUNT + WAND_COUNT <=
                  sizeof(Game::identified_items) * 8, "identification bitset capacity exceeded");

} // namespace rogue
