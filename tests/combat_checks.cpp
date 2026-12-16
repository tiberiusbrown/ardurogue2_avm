#include "game.hpp"
#include "game_internal.hpp"

#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace rogue;
void require(bool condition, const char* reason);

static constexpr unsigned SAMPLES = 100000;

static void check_arithmetic()
{
    // Hit chance is 75% plus 5% per point of Aim over Dodge, within 25..95.
    require(hit_percent(4, 4) == 75 && hit_percent(5, 4) == 80 &&
            hit_percent(4, 5) == 70 && hit_percent(8, 4) == 95 &&
            hit_percent(40, 0) == 95 && hit_percent(0, 10) == 25 &&
            hit_percent(0, 84) == 25 && hit_percent(255, 255) == 75,
            "hit chance rule changed");
    // Weapon rolls are uniform over the printed range.
    unsigned outcomes[5] = {};
    game.random_state = 0x1234;
    for(unsigned i = 0; i < SAMPLES; ++i) {
        const uint8_t value = weapon_damage_roll(2, 6);
        require(value >= 2 && value <= 6, "weapon roll left its range");
        ++outcomes[value - 2];
    }
    for(unsigned count : outcomes)
        require(count > 19000 && count < 21000, "weapon roll is not uniform");
    const uint16_t before = game.random_state;
    require(weapon_damage_roll(3, 3) == 3 && game.random_state == before,
            "fixed weapon damage consumed randomness");
    const int8_t bonuses[] = {-2, -2, -2, -1, -1, 0, 0, 1, 1, 2, 2, 3};
    for(unsigned strength = 0; strength <= 255; ++strength)
        require(strength_damage_bonus(strength) == bonuses[strength < 11 ? strength : 11],
                "STR damage modifier mapping changed");
    // Enchantment is a flat addition, Defense a flat subtraction.
    require(physical_raw_damage(4, 5) == 4 && physical_raw_damage(4, 5, 3) == 7 &&
            physical_raw_damage(4, 5, -3) == 1 && physical_raw_damage(1, 0, -3) == 1 &&
            physical_raw_damage(255, 11, 3) == 255, "raw damage arithmetic changed");
    for(unsigned raw = 0; raw <= 255; ++raw)
        for(unsigned defense = 0; defense <= 255; ++defense)
            require(physical_damage_after_defense(raw, defense) ==
                    (raw > defense ? raw - defense : 1),
                    "landed physical hit damage/minimum is incorrect");
    for(unsigned damage = 0; damage <= 255; ++damage) {
        require(magic_damage_after_save(damage, true) == (damage + 1) / 2 &&
                magic_damage_after_save(damage, false) == damage,
                "MR save failed to halve upward or retain full damage");
        require(saturating_double(damage) == (damage > 127 ? 255 : damage * 2),
                "cursed fire doubling overflowed");
    }
    unsigned even = 0, sharp = 0, dodged = 0;
    unsigned saves = 0, strong_saves = 0;
    game.random_state = 0x1234;
    for(unsigned i = 0; i < SAMPLES; ++i) {
        even += physical_attack_hits(4, 4);
        sharp += physical_attack_hits(6, 4);
        dodged += physical_attack_hits(4, 8);
        saves += magic_save(2, 8);
        strong_saves += magic_save(8, 8);
        require(!magic_save(0, 255), "zero MR saved against magic");
        magic_save(255, 255);
    }
    require(even > 74000 && even < 76000 && sharp > 84000 && sharp < 86000 &&
            dodged > 54000 && dodged < 56000, "observed hit rates differ from rule");
    require(saves > 17000 && saves < 19500 && strong_saves > saves,
            "opposed magic save probability changed");
    require(clamp_combat_stat(-127) == 0 && clamp_combat_stat(382) == 84,
            "physical stat clamp changed");
}

static void combat_fixture()
{
    start_new(0x1234);
    std::memset(game.monsters, 0, sizeof game.monsters);
    std::memset(game.inventory, 0, sizeof game.inventory); game.offhand_slot = game.helm_slot = game.boots_slot = NONE;
    std::memset(game.walls, 0, sizeof game.walls);
    game.door_count = 0;
    game.player = {10, 10};
    game.hp = game.max_hp = 240;
    game.hunger = 255;
}

static void check_level_recovery()
{
    combat_fixture();
    game.hp = 1;
    game.max_hp = 18;
    game.level = 1;
    game.xp = 0;
    gain_xp(7);
    require(game.level == 2 && game.max_hp == 21 && game.hp == 19 && game.xp == 0,
            "first level must grant the minimum recovery without filling HP");

    combat_fixture();
    game.hp = 1;
    game.max_hp = 78;
    game.level = 21;
    game.xp = 0;
    gain_xp(67);
    require(game.level == 22 && game.max_hp == 81 && game.hp == 22,
            "late level must recover a quarter of effective max HP, rounded up");

    combat_fixture();
    game.hp = 20;
    game.max_hp = 18;
    game.level = 1;
    game.xp = 0;
    game.inventory[0] = {AMULET_VITALITY, 2};
    game.amulet_slot = 0;
    game.vamp_drain = 5;
    gain_xp(7);
    require(player_max_hp() == 26 && game.hp == 26,
            "level recovery must clamp to effective vitality/drain maximum");

    combat_fixture();
    game.hp = 1;
    game.max_hp = 18;
    game.level = 1;
    game.xp = 0;
    gain_xp(17);
    require(game.level == 3 && game.max_hp == 24 && game.hp == 24 && game.xp == 0,
            "each level in a multi-level reward must recover HP separately");
}

static void check_player_pipeline()
{
    combat_fixture();
    uint8_t strength = game.strength;
    gain_xp(200);
    require(game.level >= 4 && game.strength == strength &&
            game.magic_resistance == 2 + game.level / 4 &&
            player_accuracy() == 4 + (game.level - 1) / 3,
            "levels changed damage or failed to grant modest accuracy/MR");
    combat_fixture();
    game.inventory[0] = make_equipment(CHAIN_MAIL, 0);
    game.armor_slot = 0;
    game.inventory[1] = {RING_PROTECTION, 2};
    game.ring_slots[0] = 1;
    require(player_defense() == 5, "positive protection did not add Defense");
    game.inventory[1].info |= ITEM_CURSED;
    require(player_defense() == 1, "cursed protection did not lower Defense");
    game.armor_slot = NONE;
    require(player_defense() == 0, "cursed protection underflowed Defense");
    game.inventory[1].info &= ~ITEM_CURSED;
    require(player_defense() == 2, "protection without armor lost its Defense");
    game.inventory[1] = {RING_STRENGTH, 3};
    require(player_strength() == 8, "strength ring did not modify STR");
    game.weakened = 2;
    require(player_strength() == 6, "weakness did not modify effective STR");
    game.inventory[1].info |= ITEM_CURSED;
    game.weakened = 255;
    require(player_strength() == 1, "effective STR underflowed");
    game.weakened = 0;
    game.strength = 255;
    game.inventory[1].info &= ~ITEM_CURSED;
    require(player_strength() == 255, "effective STR overflowed");
    game.inventory[1] = {RING_DEXTERITY, 3};
    require(player_dexterity() == 7 && player_accuracy() == 7,
            "DEX ring failed to affect accuracy/evasion");
    game.inventory[1].info |= ITEM_CURSED;
    require(player_dexterity() == 1 && player_accuracy() == 1,
            "cursed DEX ring failed to reduce accuracy/evasion");
    game.dexterity = 255;
    require(player_dexterity() == MAX_PHYSICAL_STAT, "DEX overflowed");
    combat_fixture();
    game.inventory[0] = {RING_ATTACK, 3};
    game.ring_slots[0] = 0;
    require(player_accuracy() == 7 && player_dexterity() == 4 &&
            player_strength() == 5, "attack ring changed stats beyond accuracy");
    game.inventory[0].info |= ITEM_CURSED;
    require(player_accuracy() == 1, "cursed attack ring did not lower accuracy");

    // Paired seeds verify actual player damage entry points, independent of
    // physical equipment and stats, for both successful and failed MR saves.
    bool saw_save = false, saw_failure = false;
    for(uint16_t seed = 1; seed <= 200; ++seed) {
        combat_fixture();
        game.random_state = seed;
        bool saved = magic_save(2, 8);
        saw_save |= saved;
        saw_failure |= !saved;
        uint8_t expected = saved ? 5 : 9;
        game.random_state = seed;
        player_take_magic_damage(9, 8, CAUSE_QUIT);
        require(game.hp == 240 - expected, "magic damage entry point ignored MR");
        game.hp = 240;
        game.dexterity = game.strength = 255;
        game.inventory[0] = make_equipment(CHAIN_MAIL, 3);
        game.armor_slot = 0;
        game.inventory[1] = {RING_PROTECTION, 63};
        game.inventory[2] = {RING_FIRE_IMMUNITY, 1};
        game.ring_slots[0] = 1;
        game.ring_slots[1] = 2;
        game.random_state = seed;
        player_take_magic_damage(9, 8, CAUSE_QUIT);
        require(game.hp == 240 - expected,
                "physical armor, protection, DEX, STR or fire immunity changed magic");
        game.hp = 240;
        game.random_state = seed;
        player_take_fire_damage(9, 8, CAUSE_QUIT);
        require(game.hp == 240 && game.random_state == seed,
                "fire immunity did not prevent damage before MR");
        game.inventory[2].info |= ITEM_CURSED;
        player_take_fire_damage(9, 8, CAUSE_QUIT);
        require(game.hp == 240 - (saved ? 9 : 18),
                "cursed fire vulnerability did not double before MR");
        game.hp = 240;
        game.random_state = seed;
        player_take_magic_damage(9, 8, CAUSE_QUIT);
        require(game.hp == 240 - expected, "cursed fire ring affected generic magic");
        game.hp = 240;
        game.random_state = seed;
        player_take_fire_damage(255, 8, CAUSE_QUIT);
        require(game.hp == (saved ? 112 : 0), "large fire damage wrapped");
    }
    require(saw_save && saw_failure, "magic pipeline test did not cover both saves");

    // Same seeded accuracy with other stats changed: raw damage changes only
    // with STR and weapon, and Defense only with gear.
    for(uint16_t seed = 1; seed <= 200; ++seed) {
        combat_fixture();
        game.inventory[0] = make_equipment(CHAIN_MAIL, 0);
        game.armor_slot = 0;
        const uint8_t block = player_defense();
        game.random_state = seed;
        uint8_t raw = physical_raw_damage(2, player_strength());
        game.random_state = seed;
        bool hit = physical_attack_hits(player_accuracy(), 4);
        game.strength = 11;
        game.random_state = seed;
        require(physical_attack_hits(player_accuracy(), 4) == hit,
                "STR affected physical accuracy");
        game.random_state = seed;
        require(physical_raw_damage(2, player_strength()) == raw + 3,
                "STR failed to affect raw physical damage");
        game.dexterity = 12;
        game.magic_resistance = 127;
        require(player_defense() == block, "DEX, STR or MR affected Defense");
        game.random_state = seed;
        uint8_t strong_raw = physical_raw_damage(2, player_strength());
        game.inventory[1] = {RING_ATTACK, 63};
        game.ring_slots[0] = 1;
        game.random_state = seed;
        require(physical_raw_damage(2, player_strength()) == strong_raw,
                "DEX, MR or attack ring affected raw damage");
    }
}

static void check_live_melee()
{
    // With zero-armor targets, the live unarmed path must expose 1..3,
    // and the -2 STR modifier must clamp every landed unarmed hit to 1.
    unsigned unarmed_outcomes[4] = {};
    for(uint16_t seed = 1; seed <= 1000; ++seed) {
        uint8_t damage[2];
        for(unsigned variant = 0; variant < 2; ++variant) {
            combat_fixture();
            game.monsters[0] = {{11, 10}, BAT, 100, 255, {0, 0}, 0};
            game.random_state = seed;
            if(variant) game.strength = 1;
            move_player(1, 0);
            damage[variant] = static_cast<uint8_t>(100 - game.monsters[0].hp);
        }
        require(damage[0] <= 3 && damage[1] == (damage[0] ? 1 : 0),
                "live unarmed range or weak-STR minimum changed");
        ++unarmed_outcomes[damage[0]];
    }
    require(unarmed_outcomes[1] && unarmed_outcomes[2] && unarmed_outcomes[3],
            "live unarmed damage did not expose its full inherent range");

    combat_fixture();
    game.inventory[0] = make_equipment(LONG_SWORD, 2);
    game.weapon_slot = 0;
    game.monsters[0] = {{11, 10}, ORC, 100, 255, {0, 0}, 0};
    Game fixture = game;
    unsigned hits[6] = {}, total_damage[6] = {};
    for(uint16_t seed = 1; seed <= 1000; ++seed) {
        uint8_t damage[6];
        for(unsigned variant = 0; variant < 6; ++variant) {
            game = fixture;
            session.ended = false;
            game.random_state = seed;
            if(variant == 1) game.strength = 11;
            if(variant == 2) game.dexterity = 12;
            if(variant == 3) {
                game.inventory[1] = {RING_ATTACK, 4};
                game.ring_slots[0] = 1;
            }
            if(variant == 4) set_equipment_enchant(game.inventory[0], 3);
            if(variant == 5) set_equipment_enchant(game.inventory[0], -3);
            move_player(1, 0);
            damage[variant] = static_cast<uint8_t>(100 - game.monsters[0].hp);
            hits[variant] += damage[variant] != 0;
            total_damage[variant] += damage[variant];
        }
        require((damage[0] != 0) == (damage[1] != 0),
                "live melee STR changed whether the player hit");
        require((damage[0] != 0) == (damage[4] != 0) &&
                (damage[0] != 0) == (damage[5] != 0),
                "weapon enchantment changed physical accuracy");
        if(damage[0])
            require(damage[1] > damage[0], "live melee STR failed to increase damage");
        if(damage[0] && damage[2])
            require(damage[0] == damage[2], "live melee DEX changed damage on a hit");
        if(damage[0] && damage[3])
            require(damage[0] == damage[3], "live attack ring added damage");
    }
    require(hits[2] > hits[0] && hits[3] > hits[0] &&
            total_damage[1] > total_damage[0], "live player combat stats failed");
    require(total_damage[4] > total_damage[0] && total_damage[0] > total_damage[5],
            "live melee ignored signed weapon enchantment");

    combat_fixture();
    game.monsters[0] = {{11, 10}, GOBLIN, 100, 0, {0, 0}, 0};
    fixture = game;
    unsigned unarmored_hits = 0, evasive_hits = 0;
    unsigned high_enchant_damage = 0, low_enchant_damage = 0;
    for(uint16_t seed = 1; seed <= 1000; ++seed) {
        uint8_t damage[6];
        for(unsigned variant = 0; variant < 6; ++variant) {
            game = fixture;
            session.ended = false;
            game.random_state = seed;
            if(variant == 1) {
                game.inventory[0] = make_equipment(CHAIN_MAIL, 3);
                game.inventory[1] = {RING_PROTECTION, 63};
                game.ring_slots[0] = 1;
                game.armor_slot = 0;
            }
            if(variant == 2) {
                game.inventory[0] = {RING_DEXTERITY, 8};
                game.ring_slots[0] = 0;
            }
            if(variant == 3) {
                game.strength = 255;
                game.magic_resistance = 127;
            }
            if(variant >= 4) {
                game.inventory[0] = make_equipment(CHAIN_MAIL, variant == 4 ? 3 : -3);
                game.armor_slot = 0;
                require(player_defense() == (variant == 4 ? 6 : 0),
                        "armor enchantment is not a flat change to Defense");
            }
            end_turn();
            damage[variant] = static_cast<uint8_t>(240 - game.hp);
        }
        unarmored_hits += damage[0] != 0;
        evasive_hits += damage[2] != 0;
        require(damage[0] == damage[3], "STR or MR changed incoming melee damage");
        // Chain mail also grants a point of Dodge, so compare the two enchants.
        require((damage[4] != 0) == (damage[5] != 0),
                "armor enchantment changed physical evasion");
        high_enchant_damage += damage[4];
        low_enchant_damage += damage[5];
        require(damage[1] <= (damage[0] ? 1 : 0),
                "heavy Defense failed to hold a landed hit to 1");
        if(damage[0] && damage[2])
            require(damage[0] == damage[2], "DEX ring changed incoming damage on a hit");
    }
    require(evasive_hits < unarmored_hits, "live DEX ring failed to improve evasion");
    require(high_enchant_damage < low_enchant_damage,
            "live monster damage ignored signed armor enchantment");
}

void check_combat_rules()
{
    check_arithmetic();
    check_level_recovery();
    check_player_pipeline();
    check_live_melee();
}
