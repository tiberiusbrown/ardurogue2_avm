#include "game.hpp"
#include "game_internal.hpp"
#include "world.hpp"
#include "inventory_view.hpp"
#include "world_gen.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <cmath>

using namespace rogue;
void require(bool condition, const char* reason);
static constexpr unsigned SAMPLES = 100000;

struct WeaponCase { uint8_t type, minimum, maximum; };
static constexpr WeaponCase weapons[] = {
    {DAGGER, 1, 2}, {SPEAR, 2, 5}, {LONG_SWORD, 3, 6},
    {MACE, 3, 5}, {TWO_HANDED_SWORD, 4, 8}, {SHORT_BOW, 1, 2}, {LONG_BOW, 1, 2},
    {STORMBRINGER, 5, 8}, {GLASS_SWORD, 10, 14}, {HAMMER_OF_RUIN, 6, 9}
};
struct ArmorCase { uint8_t type, defense; int8_t dodge; };
static constexpr ArmorCase armors[] = {
    {LEATHER_ARMOR, 1, 2}, {RING_MAIL, 2, 1}, {SCALE_MAIL, 3, 0}, {CHAIN_MAIL, 3, 1},
    {SPLINT_MAIL, 4, 0}, {PLATE_MAIL, 5, -2}, {DRAGONHIDE, 4, 1}, {TITAN_PLATE, 7, -2}
};
static constexpr uint8_t equipment_types[] = {
    DAGGER, SPEAR, LONG_SWORD, MACE, TWO_HANDED_SWORD, SHORT_BOW, LONG_BOW,
    LEATHER_ARMOR, RING_MAIL, SCALE_MAIL, CHAIN_MAIL, SPLINT_MAIL, PLATE_MAIL
};

static bool expected_weapon(uint8_t type)
{
    for(const auto& weapon : weapons) if(weapon.type == type) return true;
    return false;
}

static bool expected_armor(uint8_t type)
{
    for(const auto& armor : armors) if(armor.type == type) return true;
    return false;
}

static uint8_t expected_defense(uint8_t type)
{
    for(const auto& armor : armors) if(armor.type == type) return armor.defense;
    return 0;
}

static void check_equipment_definitions_and_ranges()
{
    static_assert(LONG_SWORD == POTION_LAST + 1 && WEAPON_LAST - WEAPON_FIRST + 1 == 10 &&
                  PLATE_MAIL - CHAIN_MAIL + 1 == 6 && HELM_LAST - HELM_FIRST + 1 == 5 &&
                  BOOTS_LAST - BOOTS_FIRST + 1 == 5 && RELIC_LAST - RELIC_FIRST + 1 == 6 &&
                  POTION_COUNT == 20 && RING_COUNT == 11 && AMULET_COUNT == 12 &&
                  SCROLL_COUNT == 16 && WAND_COUNT == 9,
                  "item groups are no longer contiguous or changed size");
    for(const auto& weapon : weapons) {
        WeaponDefinition definition = weapon_definition(weapon.type);
        require(definition.minimum_damage == weapon.minimum &&
                definition.maximum_damage == weapon.maximum,
                "weapon definition differs from the roster");
    }
    for(const auto& armor : armors) {
        const GearDefinition definition = gear_definition(armor.type);
        require(definition.defense == armor.defense && definition.dodge == armor.dodge,
                "armor definition differs from the roster");
    }
}

static void check_weapon_math()
{
    for(unsigned i = 0; i < 10000; ++i) {
        uint8_t unarmed = weapon_damage_roll(UNARMED_MIN_DAMAGE, UNARMED_MAX_DAMAGE);
        require(unarmed >= 1 && unarmed <= 3, "unarmed roll escaped its range");
        require(weapon_damage_roll(1, 255) >= 1, "widest weapon range failed");
        require(weapon_damage_roll(250, 255) >= 250, "high damage range wrapped");
    }
    require(weapon_damage_roll(20, 12) == 12 && weapon_damage_roll(255, 255) == 255,
            "invalid or constant damage range handling changed");
    for(unsigned damage = 0; damage <= 255; ++damage) {
        for(unsigned strength = 0; strength <= 255; ++strength) {
            for(int8_t enchant : {-3, 0, 3}) {
                int expected = static_cast<int>(damage) + strength_damage_bonus(strength) + enchant;
                if(expected < 1) expected = 1;
                if(expected > 255) expected = 255;
                uint16_t state = game.random_state;
                require(physical_raw_damage(damage, strength, enchant) == expected &&
                        game.random_state == state,
                        "STR and enchantment are not flat additions to the weapon roll");
            }
        }
    }
}

static void check_equipment_encoding()
{
    for(unsigned type = 0; type <= 255; ++type) {
        require(is_weapon(type) == expected_weapon(type) && is_armor(type) == expected_armor(type) &&
                is_equipment(type) == (expected_weapon(type) || expected_armor(type) || is_shield(type) ||
                                       is_helm(type) || is_boots(type)),
                "equipment predicates classify unrelated item types");
        if(is_equipment(type))
            require(inventory_group(type) == (is_weapon(type) ? WEAPONS : is_shield(type) ? OFFHANDS : ARMORS),
                    "equipment does not use its generic inventory group");
    }
    // The same info byte must decode and update identically for either type,
    // including unused codes, without escaping the cap or changing flags.
    for(unsigned info = 0; info <= 255; ++info) {
        for(int8_t enchant : {-128, -5, -2, 0, 2, 5, 127}) {
            Item sword{LONG_SWORD, static_cast<uint8_t>(info)};
            Item armor{CHAIN_MAIL, static_cast<uint8_t>(info)};
            int8_t decoded = equipment_enchant(sword);
            require(decoded == equipment_enchant(armor) &&
                    decoded >= -MAX_EQUIPMENT_ENCHANT && decoded <= MAX_EQUIPMENT_ENCHANT,
                    "equipment types decode enchantment differently or outside the cap");
            require(gear_definition(armor.type).defense == 3 && gear_definition(sword.type).defense == 0,
                    "instance info changed inherent armor capability");
            WeaponDefinition definition = weapon_definition(sword.type);
            require(definition.minimum_damage == 3 && definition.maximum_damage == 6,
                    "instance info changed inherent weapon capability");
            set_equipment_enchant(sword, enchant);
            set_equipment_enchant(armor, enchant);
            int8_t expected = enchant < -MAX_EQUIPMENT_ENCHANT ? -MAX_EQUIPMENT_ENCHANT :
                enchant > MAX_EQUIPMENT_ENCHANT ? MAX_EQUIPMENT_ENCHANT : enchant;
            require(sword.info == armor.info && equipment_enchant(sword) == expected &&
                    (sword.info & ITEM_VALUE_MASK) == expected + MAX_EQUIPMENT_ENCHANT &&
                    (sword.info & ~ITEM_VALUE_MASK) == (info & ~ITEM_VALUE_MASK),
                    "equipment types update enchantment differently or change flags");
        }
    }
    for(uint8_t type : equipment_types) {
        for(unsigned info = 0; info <= 255; ++info) {
            Item item{type, static_cast<uint8_t>(info)};
            Item baseline{LONG_SWORD, static_cast<uint8_t>(info)};
            require(equipment_enchant(item) == equipment_enchant(baseline),
                    "equipment subtype changed enchantment decoding");
            set_equipment_enchant(item, -2);
            set_equipment_enchant(baseline, -2);
            require(item.type == type && item.info == baseline.info,
                    "equipment subtype changed instance encoding or flags");
        }
        for(int8_t enchant = -3; enchant <= 3; ++enchant) {
            for(uint8_t flags : {uint8_t(0), ITEM_CURSED, ITEM_IDENTIFIED,
                                 uint8_t(ITEM_CURSED | ITEM_IDENTIFIED)}) {
                Item item = make_equipment(type, enchant);
                item.info |= flags;
                require(equipment_enchant(item) == enchant &&
                        (item.info & ~ITEM_VALUE_MASK) == flags &&
                        gear_definition(item.type).defense == expected_defense(type),
                        "equipment enchantment/flags changed inherent capability");
                set_equipment_enchant(item, -128);
                require(equipment_enchant(item) == -3 &&
                        (item.info & ~ITEM_VALUE_MASK) == flags,
                        "negative enchant cap changed equipment flags");
                set_equipment_enchant(item, 127);
                require(equipment_enchant(item) == 3 &&
                        (item.info & ~ITEM_VALUE_MASK) == flags &&
                        gear_definition(item.type).defense == expected_defense(type),
                        "positive enchant cap changed equipment capability or flags");
            }
        }
    }
    WeaponDefinition sword = weapon_definition(LONG_SWORD);
    WeaponDefinition unarmed = weapon_definition(NO_ITEM);
    require(sword.minimum_damage == 3 && sword.maximum_damage == 6 &&
            unarmed.minimum_damage == 1 && unarmed.maximum_damage == 3,
            "weapon type definitions lost inherent damage");
    require(gear_definition(FOOD).defense == 0 && equipment_enchant({FOOD, 63}) == 0,
            "non-equipment acquired combat stats");
}

static void equipment_fixture()
{
    start_new(0x1234);
    std::memset(game.monsters, 0, sizeof game.monsters);
    std::memset(game.inventory, 0, sizeof game.inventory); game.offhand_slot = game.helm_slot = game.boots_slot = NONE;
    std::memset(game.ground, 0, sizeof game.ground);
    game.hunger = 255;
}

static void check_equipment_actions()
{
    for(const auto& weapon : weapons) {
        equipment_fixture();
        game.level = 7;
        game.inventory[1] = {RING_ATTACK, 3};
        game.inventory[2] = {RING_DEXTERITY, 2};
        game.ring_slots[0] = 1;
        game.ring_slots[1] = 2;
        game.weapon_slot = 0;
        for(int8_t enchant = -3; enchant <= 3; ++enchant) {
            game.inventory[0] = make_equipment(weapon.type, enchant);
            require(player_accuracy() == game.dexterity + 2 + 2 + 3,
                    "live accuracy depended on the weapon or its enchantment");
            game.inventory[0].info |= ITEM_CURSED;
            require(player_accuracy() == game.dexterity + 2 + 2 + 3,
                    "weapon curse changed accuracy");
        }
    }
    for(const auto& armor : armors) {
        equipment_fixture();
        game.armor_slot = 0;
        for(int8_t enchant = -3; enchant <= 3; ++enchant) {
            game.inventory[0] = make_equipment(armor.type, enchant);
            const int expected = armor.defense + enchant;
            require(player_defense() == (expected < 0 ? 0 : expected) &&
                    player_dodge() == game.dexterity + armor.dodge,
                    "live Defense or Dodge ignored the armor definition");
        }
    }
    for(uint8_t type : equipment_types) {
        equipment_fixture();
        game.inventory[0] = make_equipment(type, -2);
        game.inventory[1] = make_equipment(type, -1);
        require(use_inventory(0) && (is_weapon(type) ? game.weapon_slot : game.armor_slot) == 0,
                "generic equipment did not use its designated slot");
        action();
        require(session.repeat_slot == 0 && equipment_enchant(game.inventory[0]) == -2,
                "repeat action failed for negative non-cursed equipment");
        require(use_inventory(1) && drop_inventory(0),
                "negative non-cursed equipment was not replaceable/removable");
    }
    for(uint8_t type : equipment_types) {
        for(int8_t enchant : {-3, 0, 3}) {
            equipment_fixture();
            game.inventory[0] = make_equipment(type, enchant);
            game.inventory[0].info |= ITEM_CURSED;
            require(use_inventory(0) && item_is_cursed(game.inventory[0]) &&
                    equipment_enchant(game.inventory[0]) == enchant,
                    "equipping cursed gear changed enchantment");
            game.inventory[2] = make_equipment(type, 0);
            require(!use_inventory(2) && !drop_inventory(0),
                    "cursed gear could be replaced or dropped");
            game.ground[0] = {game.player, make_equipment(type, -2)};
            require(!swap_ground_item(0, 0), "cursed gear could be exchanged");
            game.inventory[1] = {SCROLL_REMOVE_CURSE, 1};
            require(use_inventory(1, 0) && !item_is_cursed(game.inventory[0]) &&
                    game.inventory[0].type == type &&
                    equipment_enchant(game.inventory[0]) == enchant &&
                    (!is_armor(type) || gear_definition(game.inventory[0].type).defense == expected_defense(type)),
                    "remove curse changed positive, zero or negative enchantment");
            game.inventory[0].info |= ITEM_CURSED;
            for(unsigned scroll = 0; scroll < 12; ++scroll) {
                game.inventory[1] = {SCROLL_ENCHANT, 1};
                int8_t expected = enchant < 3 ? ++enchant : 3;
                require(use_inventory(1, 0) &&
                        game.inventory[0].type == type &&
                        game.inventory[1].type == NO_ITEM &&
                        equipment_enchant(game.inventory[0]) == expected &&
                        item_is_cursed(game.inventory[0]) &&
                        item_is_identified(game.inventory[0]) &&
                        (!is_armor(type) || gear_definition(game.inventory[0].type).defense == expected_defense(type)),
                        "enchant scroll changed capability/curse or failed to saturate");
            }
            game.inventory[1] = {SCROLL_REMOVE_CURSE, 1};
            require(use_inventory(1, 0) && !item_is_cursed(game.inventory[0]) &&
                    equipment_enchant(game.inventory[0]) == 3 &&
                    (!is_armor(type) || gear_definition(game.inventory[0].type).defense == expected_defense(type)),
                    "remove curse changed equipment enchantment or rating");
            require(use_inventory(2), "remove curse did not permit equipment replacement");
        }
    }
    // Raw info zero represents -MAX_EQUIPMENT_ENCHANT, not an empty stack.
    for(int8_t enchant : {-MAX_EQUIPMENT_ENCHANT, 0}) {
        equipment_fixture();
        game.inventory[0] = make_equipment(LONG_SWORD, enchant);
        require(drop_inventory(0) && game.ground[0].item.type == LONG_SWORD &&
                equipment_enchant(game.ground[0].item) == enchant,
                "dropping a zero-code or zero-enchant sword silently discarded it");
        require(take_item(0) == PICKUP_TAKEN && game.inventory[0].type == LONG_SWORD,
                "zero-code or zero-enchant sword could not be picked up");
    }

    for(uint8_t type : equipment_types) {
        for(int8_t enchant : {-3, 0, 3}) {
            equipment_fixture();
            Item item = make_equipment(type, enchant);
            item.info |= ITEM_CURSED | ITEM_IDENTIFIED;
            game.inventory[0] = item; // Cursed gear is removable before equipping.
            require(drop_inventory(0) && game.ground[0].item.type == type &&
                    game.ground[0].item.info == item.info &&
                    take_item(0) == PICKUP_TAKEN &&
                    game.inventory[0].type == type && game.inventory[0].info == item.info,
                    "equipment pickup/drop lost rating, enchantment or flags");
        }
    }

    // The same item can be cursed with negative enchantment or uncursed with it.
    equipment_fixture();
    game.inventory[0] = make_equipment(CHAIN_MAIL, -3);
    game.inventory[0].info |= ITEM_CURSED;
    game.inventory[1] = {SCROLL_REMOVE_CURSE, 1};
    require(use_inventory(1, 0) && !item_is_cursed(game.inventory[0]) &&
            equipment_enchant(game.inventory[0]) == -3 && gear_definition(game.inventory[0].type).defense == 3,
            "remove curse erased a negative enchantment");
}

static void check_generated_equipment()
{
    unsigned counts[2][5][2] = {}, depth_counts[FLOORS][2][5] = {};
    unsigned subtype_counts[sizeof equipment_types][5][2] = {}, category_counts[INVENTORY_GROUPS] = {};
    unsigned depth_subtypes[FLOORS][sizeof equipment_types] = {};
    unsigned ring_counts[RING_COUNT] = {}, amulet_counts[AMULET_COUNT] = {};
    unsigned potion_counts[FLOORS][POTION_COUNT] = {};
    unsigned generated = 0;
    unsigned appearances[MIMIC_APPEARANCE_COUNT] = {};
    for(uint16_t seed = 1; seed <= 4096; ++seed) {
        start_new(seed);
        for(uint8_t floor = 0; floor < FLOORS; ++floor) {
            game.floor = floor;
            make_floor();
            for(const Monster& monster : game.monsters) {
                if(monster.type != MIMIC) continue;
                require((monster.state & ~MIMIC_APPEARANCE_MASK) == 0 &&
                        (monster.state >> MIMIC_APPEARANCE_SHIFT) < MIMIC_APPEARANCE_COUNT,
                        "generated mimic state is not a semantic appearance");
                ++appearances[mimic_appearance(monster)];
            }
            // Check the ordinary weighted source independently of later artifact,
            // spellbook and early-light substitutions. Those have paired tests.
            GroundItem finalized[GROUND_ITEMS];
            std::memcpy(finalized, game.ground, sizeof finalized);
            std::memset(game.ground, 0, sizeof game.ground);
            generation::populate_ordinary_items(generation::floor_seed(generation::SUPPLIES),
                                                generation::floor_seed(generation::EQUIPMENT));
            for(const GroundItem& ground : game.ground) if(ground.item.type != NO_ITEM) {
                ++generated;
                ++category_counts[inventory_group(ground.item.type)];
            }
            std::memcpy(game.ground, finalized, sizeof finalized);
            for(const GroundItem& ground : game.ground) {
                const Item& item = ground.item;
                if(item.type == NO_ITEM) continue;
                if(is_ring(item.type)) ++ring_counts[item.type - RING_SEE_INVISIBLE];
                if(is_amulet(item.type)) ++amulet_counts[item.type - AMULET_SPEED];
                if(is_potion(item.type)) ++potion_counts[floor][item.type - POTION_HEALING];
                if(!is_equipment(item.type)) continue;
                int8_t enchant = equipment_enchant(item);
                require(enchant >= -2 && enchant <= 2 && !item_is_identified(item) &&
                        (item.info & ITEM_VALUE_MASK) == enchant + MAX_EQUIPMENT_ENCHANT &&
                        (is_shield(item.type) || is_helm(item.type) || is_boots(item.type) ||
                         gear_definition(item.type).defense == expected_defense(item.type)),
                        "generated equipment violates instance state or type capability");
                ++counts[is_weapon(item.type) ? 0 : 1][enchant + 2][item_is_cursed(item) ? 1 : 0];
                ++depth_counts[floor][is_weapon(item.type) ? 0 : 1][enchant + 2];
                for(unsigned subtype = 0; subtype < sizeof equipment_types; ++subtype)
                    if(item.type == equipment_types[subtype]) {
                        ++subtype_counts[subtype][enchant + 2][item_is_cursed(item) ? 1 : 0];
                        ++depth_subtypes[floor][subtype];
                    }
            }
        }
    }
    const unsigned expected_percent[5] = {5, 10, 70, 10, 5};
    for(const auto& equipment : counts) {
        unsigned total = 0, cursed = 0;
        for(const auto& bucket : equipment) {
            total += bucket[0] + bucket[1];
            cursed += bucket[1];
        }
        require(total > 10000, "equipment generation sample is too small");
        require(cursed * 100 > total * 10 && cursed * 100 < total * 15,
                "equipment curse probability differs from one eighth");
        for(unsigned i = 0; i < 5; ++i) {
            unsigned bucket = equipment[i][0] + equipment[i][1];
            require(bucket * 100 > total * (expected_percent[i] - 2) &&
                    bucket * 100 < total * (expected_percent[i] + 2),
                    "equipment enchantment distribution differs from 5/10/70/10/5");
            require(equipment[i][1] * 100 > bucket * 8 &&
                    equipment[i][1] * 100 < bucket * 17,
                    "equipment curse probability depends on enchantment");
        }
    }
    // Category weights out of 91 before postprocessing; books are replacements.
    // The armor group is body armor 6, helms 3 and boots 3.
    const unsigned category_weights[] = {8, generation::AMMO_WEIGHT, 12, 15, 2, 2, 4, 20, 8, 0, generation::FOOD_WEIGHT};
    require(!category_counts[SPELLBOOKS], "ordinary item source generated spellbooks");
    for(unsigned category = 0; category < sizeof category_weights / sizeof category_weights[0]; ++category) {
        if(!category_weights[category]) continue;
        require(category_counts[category] * 9100 > generated * (category_weights[category] * 100 - 110) &&
                category_counts[category] * 9100 < generated * (category_weights[category] * 100 + 110),
                "subtype generation changed overall loot category probability");
    }
    for(unsigned subtype = 0; subtype < sizeof equipment_types; ++subtype) {
        unsigned total = 0, cursed = 0;
        for(const auto& bucket : subtype_counts[subtype]) {
            total += bucket[0] + bucket[1];
            cursed += bucket[1];
        }
        require(total > 500, "equipment generation omitted a tier");
        require(cursed * 100 > total * 8 && cursed * 100 < total * 17,
                "equipment curse probability depends on subtype");
        for(unsigned enchant = 0; enchant < 5; ++enchant) {
            const auto& bucket = subtype_counts[subtype][enchant];
            require((bucket[0] + bucket[1]) * 100 > total * (expected_percent[enchant] - 4) &&
                    (bucket[0] + bucket[1]) * 100 < total * (expected_percent[enchant] + 4) &&
                    bucket[0] && bucket[1],
                    "subtype determines enchantment or curse/enchantment combinations are missing");
            require(bucket[1] * 100 > (bucket[0] + bucket[1]) * 6 &&
                    bucket[1] * 100 < (bucket[0] + bucket[1]) * 20,
                    "equipment curse probability depends on subtype/enchantment together");
        }
    }
    unsigned early_armor = 0, late_armor = 0, early_plate = 0, late_plate = 0;
    unsigned early_weapons = 0, late_weapons = 0, early_heavy = 0, late_heavy = 0;
    for(unsigned floor = 0; floor < FLOORS; ++floor) {
        for(unsigned subtype = 0; subtype < sizeof equipment_types; ++subtype) {
            require(depth_subtypes[floor][subtype] != 0,
                    "equipment tier is locked out at a depth");
            if(is_weapon(equipment_types[subtype])) {
                if(floor < 4) early_weapons += depth_subtypes[floor][subtype];
                if(floor >= 12) late_weapons += depth_subtypes[floor][subtype];
                continue;
            }
            if(floor < 4) early_armor += depth_subtypes[floor][subtype];
            if(floor >= 12) late_armor += depth_subtypes[floor][subtype];
        }
        if(floor < 4) early_heavy += depth_subtypes[floor][4];
        if(floor >= 12) late_heavy += depth_subtypes[floor][4];
        if(floor < 4) early_plate += depth_subtypes[floor][sizeof equipment_types - 1];
        if(floor >= 12) late_plate += depth_subtypes[floor][sizeof equipment_types - 1];
    }
    require(early_plate * 100 < early_armor * 3 && late_plate * 100 > late_armor * 14,
            "plate availability no longer supports a depth-paced upgrade curve");
    require(early_heavy * 100 < early_weapons * 4 && late_heavy * 100 > late_weapons * 15,
            "top weapon availability no longer supports a depth-paced upgrade curve");
    for(const auto& depth : depth_counts) {
        for(const auto& equipment : depth) {
            unsigned total = 0;
            for(unsigned count : equipment) total += count;
            for(unsigned enchant = 0; enchant < 5; ++enchant)
                require(equipment[enchant] * 100 > total * (expected_percent[enchant] - 4) &&
                        equipment[enchant] * 100 < total * (expected_percent[enchant] + 4),
                        "enchantment distribution depends on floor number");
        }
    }
    for(unsigned count : appearances)
        require(count != 0, "generation omitted a mimic appearance category");
    unsigned rings = 0;
    for(unsigned count : ring_counts) {
        require(count != 0, "generation omitted a ring type");
        rings += count;
    }
    unsigned invisible = ring_counts[RING_INVISIBILITY - RING_SEE_INVISIBLE];
    unsigned immunity = ring_counts[RING_FIRE_IMMUNITY - RING_SEE_INVISIBLE];
    const double invisibility_expected = 4096.0 / rogue::generation::ARTIFACT_SELECTION_DENOMINATOR;
    const double invisibility_tolerance = 5 * std::sqrt(invisibility_expected *
        (1 - 1.0 / rogue::generation::ARTIFACT_SELECTION_DENOMINATOR)) + 1;
    require(std::abs(invisible - invisibility_expected) <= invisibility_tolerance &&
            immunity * 100 > rings * 11 && immunity * 100 < rings * 15,
            "invisibility artifact rarity or ordinary fire-immunity distribution changed");
    unsigned amulets = 0;
    for(unsigned count : amulet_counts) {
        require(count != 0, "generation omitted an amulet type");
        amulets += count;
    }
    unsigned meditation = amulet_counts[AMULET_MEDITATION-AMULET_SPEED];
    require(meditation*100>amulets*5 && meditation*100<amulets*11,"Meditation ordinary rarity");
    amulets -= meditation; // Preserve relative original amulet odds after the 8% replacement.
    unsigned speed = amulet_counts[0];
    unsigned vampire = amulet_counts[AMULET_VAMPIRE - AMULET_SPEED];
    if(!(speed * 100 > amulets * 5 && speed * 100 < amulets * 8 &&
         vampire * 100 > amulets * 14 && vampire * 100 < amulets * 21))
        std::printf("Amulet sample: speed=%u vampire=%u total=%u\n", speed, vampire, amulets);
    require(speed * 100 > amulets * 5 && speed * 100 < amulets * 8 &&
            vampire * 100 > amulets * 14 && vampire * 100 < amulets * 21,
            "speed is not rarer than its combat-healing comparator");
    for(uint8_t floor = 0; floor < FLOORS; ++floor) {
        unsigned potions = 0;
        for(uint8_t type = POTION_FIRST; type <= POTION_LAST; ++type) {
            unsigned count = potion_counts[floor][type - POTION_FIRST];
            if(type == POTION_RESTORE_VITALITY && floor < 5) require(!count, "early vitality restriction");
            else if(type == POTION_FIRE && floor > 0 && floor < 5) require(!count, "early fire restriction");
            else require(count != 0, "generation omitted a potion at a depth");
            potions += count;
        }
        unsigned mana=potion_counts[floor][POTION_MANA_RESTORATION-POTION_HEALING];
        require(mana*100>potions*5 && mana*100<potions*11,"mana potion first-floor/depth rarity");
        potions-=mana; // Conditional original-type distribution after mana replacement.
        unsigned experience = potion_counts[floor][POTION_EXPERIENCE - POTION_HEALING];
        unsigned replacement = potion_counts[floor][(floor == 0 || (floor >= 5 && floor < 10) ? POTION_SLOWING : POTION_HEALING) - POTION_HEALING];
        const double sight = (floor >= 2 && floor <= 4 ? SEE_INVISIBLE_EARLY_PERCENT : SEE_INVISIBLE_POTION_PERCENT) / 100.0;
        const double retained = (1 - sight) * .75;
        const bool replaced_by_slowing = floor == 0 || (floor >= 5 && floor < 10);
        const double expected_replacement = replaced_by_slowing ? 3.0 / 22 * retained :
            (floor < 5 ? 5.0 : 3.0) / 22 * retained +
                (floor > 0 && floor < 5 ? (1-sight)*.25/7 : 0);
        auto close_to_probability = [&](unsigned count, double probability) {
            return std::abs(count - potions * probability) <
                6 * std::sqrt(potions * probability * (1 - probability)) + potions * 0.005;
        };
        require(close_to_probability(experience, retained / 22) &&
                close_to_probability(replacement, expected_replacement) &&
                close_to_probability(potion_counts[floor][POTION_SEE_INVISIBLE - POTION_HEALING], sight),
                "selected potion rarity or healing distribution regressed");
    }
}

void check_weapon_and_equipment_rules()
{
    check_equipment_definitions_and_ranges();
    check_weapon_math();
    check_equipment_encoding();
    check_equipment_actions();
    check_generated_equipment();
}
