// Weapon traits, helms, boots and relics.
#include "game.hpp"
#include "game_internal.hpp"
#include "world.hpp"

#include <cstring>
#include <initializer_list>
#include <string>

using namespace rogue;
void require(bool, const char*);
extern void reset_feature_status();
extern const std::string& feature_status_text();

namespace {

// An open, lit room with a strong player who rarely misses.
void arena()
{
    game = {}; session = {NONE, DEATH, false};
    game.weapon_slot = game.armor_slot = game.helm_slot = game.boots_slot = NONE;
    game.offhand_slot = game.amulet_slot = NONE;
    game.ring_slots[0] = game.ring_slots[1] = NONE;
    game.player = {20, 15}; game.up = {1, 1}; game.down = {60, 28};
    game.hp = game.max_hp = 200; game.hunger = 255;
    game.speed = 4; game.strength = 5; game.dexterity = 30; game.level = 1;
    game.random_state = 1;
    reset_feature_status();
}

uint8_t give(uint8_t slot, uint8_t type, bool cursed = false)
{
    game.inventory[slot] = is_equipment(type) ? make_equipment(type, 0) :
        Item{type, static_cast<uint8_t>(ITEM_IDENTIFIED |
            (is_relic_wand(type) ? RELIC_WAND_CHARGES : is_worn(type) ? 0 : 1))};
    if(cursed) game.inventory[slot].info |= ITEM_CURSED;
    return slot;
}

void foe(uint8_t index, uint8_t x, uint8_t y, uint8_t type = SNAKE, uint8_t hp = 100)
{
    game.monsters[index] = {{x, y}, type, hp, 15, {0, 0}, MON_AGGRO};
}

unsigned lost(uint8_t index, unsigned hp = 100) { return hp - game.monsters[index].hp; }

void dagger_and_mace()
{
    unsigned most = 0, mace_floor = 255;
    for(uint16_t seed = 1; seed <= 300; ++seed) {
        arena(); game.weapon_slot = give(0, DAGGER); foe(0, 21, 15);
        game.random_state = seed; attack_monster(0);
        if(lost(0) > most) most = lost(0);
        // The mace ignores even a Dragon's Defense.
        arena(); game.weapon_slot = give(0, MACE); foe(0, 21, 15, DRAGON);
        game.random_state = seed; attack_monster(0);
        if(lost(0) && lost(0) < mace_floor) mace_floor = lost(0);
    }
    require(most == 2u * weapon_definition(DAGGER).maximum_damage, "dagger did not strike twice");
    require(mace_floor == weapon_definition(MACE).minimum_damage, "mace did not ignore Defense");
}

void spear_and_sweep()
{
    arena(); game.weapon_slot = give(0, SPEAR); foe(0, 22, 15);
    require(player_can_see_monster(0), "spear fixture is not visible");
    move_player(1, 0);
    require(game.player == Position{20, 15} && lost(0), "spear did not reach two squares");
    arena(); game.weapon_slot = give(0, LONG_SWORD); foe(0, 22, 15);
    move_player(1, 0);
    require(game.player == Position{21, 15} && !lost(0), "only the spear reaches ahead");
    // A foe that is not hostile is walked up to instead of being skewered.
    arena(); game.weapon_slot = give(0, SPEAR); foe(0, 22, 15, BAT); game.monsters[0].state = 0;
    move_player(1, 0);
    require(game.player == Position{21, 15} && !lost(0), "spear struck a passive creature");

    unsigned both = 0;
    for(uint16_t seed = 1; seed <= 50; ++seed) {
        arena(); game.weapon_slot = give(0, TWO_HANDED_SWORD);
        foe(0, 21, 15); foe(1, 19, 15); foe(2, 20, 16); foe(3, 22, 15);
        game.random_state = seed; attack_monster(0);
        both += lost(1) && lost(2);
        require(!lost(3), "sweep reached beyond the adjacent squares");
    }
    require(both > 30, "two-handed sword did not sweep the other foes");

    arena(); give(0, ROUND_SHIELD); give(1, TWO_HANDED_SWORD);
    require(use_inventory(0) && use_inventory(1) && game.weapon_slot == 1 && game.offhand_slot == NONE,
            "raising the two-handed sword did not put the shield away");
    require(!use_inventory(0) && game.offhand_slot == NONE, "shield worn beside the two-handed sword");
    arena(); give(0, ROUND_SHIELD, true); give(1, TWO_HANDED_SWORD);
    require(use_inventory(0) && !use_inventory(1) && game.weapon_slot == NONE,
            "two-handed sword displaced a cursed shield");
    arena(); game.weapon_slot = give(0, LONG_SWORD);
    require(player_defense() == 1, "long sword did not parry");
}

void helms_and_boots()
{
    arena();
    for(uint8_t type = HELM_FIRST; type <= BOOTS_LAST; ++type) {
        arena(); give(0, type);
        const uint8_t& slot = is_helm(type) ? game.helm_slot : game.boots_slot;
        require(use_inventory(0) && slot == 0 && game.armor_slot == NONE,
                "helm or boots went to the wrong slot");
        require(player_defense() == gear_definition(type).defense &&
                player_dodge() == game.dexterity + gear_definition(type).dodge,
                "helm or boots values not applied");
        // Like body armor, worn gear is removed by swapping or dropping it.
        require(drop_inventory(0) && slot == NONE, "helm or boots could not be removed");
        arena(); give(0, type, true); give(1, type);
        require(use_inventory(0) && !use_inventory(1) && !drop_inventory(0) && slot == 0,
                "cursed helm or boots came off");
    }
    arena(); const uint8_t dark = player_light_radius();
    game.helm_slot = give(0, MINERS_HELM);
    require(player_light_radius() == dark + 1, "miner's helm gave no light");
    game.helm_slot = give(0, HORNED_HELM);
    require(player_strength() == 7, "Horned Helm gave no Strength");
    give(0, HORNED_HELM, true);
    require(player_strength() == 3, "cursed Horned Helm kept its Strength");
    arena(); foe(0, 21, 15, PHANTOM);
    require(!player_can_see_monster(0), "phantom fixture is visible unaided");
    game.helm_slot = give(0, SEEING_HELM);
    require(player_can_see_monster(0), "Helm of Seeing did not reveal a phantom");

    arena(); const uint8_t walk = player_speed_cost();
    game.boots_slot = give(0, SPEED_BOOTS);
    require(player_speed_cost() == walk - 1, "Boots of Speed did not speed you up");
    give(0, SPEED_BOOTS, true);
    require(player_speed_cost() == walk + 1, "cursed Boots of Speed did not slow you");
    arena(); require(!player_levitating(), "floating without boots");
    game.boots_slot = give(0, WINGED_BOOTS);
    require(player_levitating(), "Winged Boots did not lift you");
    give(0, WINGED_BOOTS, true);
    require(!player_levitating() && player_dodge() == game.dexterity - 2,
            "cursed Winged Boots are not clumsy");

    // Soft boots let a lantern bearer come closer before a foe notices.
    unsigned loud = 0, soft = 0;
    for(uint8_t distance = 2; distance <= 8; ++distance) {
        arena(); foe(0, static_cast<uint8_t>(20 + distance), 15, ORC);
        game.inventory[1] = {LANTERN, 150}; game.offhand_slot = 1;
        loud += monster_detects_player(game.monsters[0], monster_flags(ORC));
        game.boots_slot = give(0, SOFT_BOOTS);
        soft += monster_detects_player(game.monsters[0], monster_flags(ORC));
    }
    require(soft < loud, "soft boots did not delay detection");
}

void relics()
{
    arena(); give(0, ELIXIR_OF_LIFE);
    game.hp = 3; game.max_hp = 200; game.weakened = 4; game.vamp_drain = 9; game.blindness = 5;
    require(use_inventory(0) && game.max_hp == 200 + ELIXIR_HEALTH && game.hp == player_max_hp() &&
            !game.weakened && !game.vamp_drain && !game.blindness && !game.inventory[0].type,
            "Elixir of Life did not restore and strengthen");
    arena(); give(0, TITANS_BLOOD); game.dexterity = 4;
    require(use_inventory(0) && game.strength == 7 && game.dexterity == 5, "Titan's Blood gave no might");
    arena(); give(0, TITANS_BLOOD); game.strength = MAX_TITAN_STRENGTH - 1;
    require(use_inventory(0) && game.strength == MAX_TITAN_STRENGTH, "Titan's Blood passed its cap");

    arena(); give(0, SCROLL_ANNIHILATION);
    foe(0, 21, 15, DRAGON, 34); foe(1, 20, 16, TROLL, 23); foe(2, 40, 25, ORC, 12);
    require(use_inventory(0) && !game.monsters[0].type && !game.monsters[1].type &&
            game.monsters[2].hp == 12, "Annihilation did not destroy exactly the visible foes");
    arena(); give(0, SCROLL_ANNIHILATION); foe(0, 21, 15, LORD, 79);
    require(use_inventory(0) && game.monsters[0].hp == 79 - RELIC_LORD_DAMAGE,
            "Annihilation ignored the Lord's resistance");
    arena(); give(0, SCROLL_STASIS); foe(0, 21, 15, ORC); foe(1, 40, 25, LORD, 79);
    game.monsters[0].stun = game.monsters[1].stun = 0;
    require(use_inventory(0) && game.monsters[0].stun >= STASIS_TURNS - 1 &&
            game.monsters[1].stun && game.monsters[1].stun < STASIS_TURNS / 2,
            "Stasis did not stop enemies");

    arena(); give(0, WAND_DEATH); foe(0, 24, 15, DRAGON, 34);
    require(!use_wand(0, 1, 1) && item_value(game.inventory[0]) == RELIC_WAND_CHARGES,
            "Wand of Death fired diagonally");
    require(use_wand(0, 1, 0) && !game.monsters[0].type &&
            item_value(game.inventory[0]) == RELIC_WAND_CHARGES - 1, "Wand of Death did not kill");
    require(use_wand(0, 1, 0) && use_wand(0, 1, 0) && !game.inventory[0].type,
            "spent wand did not crumble");
    arena(); give(0, WAND_STORMS); foe(0, 21, 15, LORD, 79); foe(1, 19, 15, LORD, 79);
    require(use_wand(0, 0, 0) && lost(0, 79) >= 16 && lost(0, 79) <= 23 &&
            lost(1, 79) >= 16 && lost(1, 79) <= 23, "Wand of Storms did not strike all foes");
}

void removal()
{
    for(uint8_t type : {uint8_t(LONG_SWORD), uint8_t(TWO_HANDED_SWORD), uint8_t(CHAIN_MAIL),
                        uint8_t(LEATHER_CAP), uint8_t(LEATHER_BOOTS)}) {
        arena(); give(0, type);
        const uint8_t& slot = is_weapon(type) ? game.weapon_slot : is_armor(type) ? game.armor_slot :
            is_helm(type) ? game.helm_slot : game.boots_slot;
        require(use_inventory(0) && slot == 0, "gear was not equipped by use");
        // The repeat button spends the turn without stripping the gear.
        const uint8_t turns = game.turns;
        action();
        require(slot == 0 && game.turns == static_cast<uint8_t>(turns + 1),
                "repeat removed a weapon or worn gear");
        require(use_inventory(0) && slot == NONE && game.inventory[0].type == type,
                "using equipped gear did not remove it");
        action();
        require(slot == 0, "repeat did not put the removed gear back on");
        game.inventory[0].info |= ITEM_CURSED;
        require(!use_inventory(0) && slot == 0, "use removed cursed gear");
    }
}

std::string named(uint8_t type) { return "#" + std::to_string(type) + ". "; }

// Putting something on says what it replaced first.
void replacement_messages()
{
    const auto change = [](uint8_t slot) {
        reset_feature_status();
        require(use_inventory(slot), "gear change failed");
        return feature_status_text();
    };
    arena(); give(0, LEATHER_BOOTS); give(1, SOFT_BOOTS);
    require(change(0) == "You put on " + named(LEATHER_BOOTS), "boots message");
    require(change(1) == "You take off " + named(LEATHER_BOOTS) + "You put on " + named(SOFT_BOOTS) +
            "Your footsteps become softer. ",
            "replaced boots were not mentioned");
    require(change(1) == "You take off " + named(SOFT_BOOTS), "removed boots message");

    arena(); give(0, LONG_SWORD); give(1, ROUND_SHIELD); give(2, TWO_HANDED_SWORD); give(3, LANTERN);
    change(0);
    require(change(3) == "You equip " + named(LANTERN), "light message");
    require(change(1) == "You put away " + named(LANTERN) + "You equip " + named(ROUND_SHIELD),
            "replaced light was not mentioned");
    require(change(2) == "You put away " + named(LONG_SWORD) + "You put away " + named(ROUND_SHIELD) +
            "You equip " + named(TWO_HANDED_SWORD) +
            "Your swings sweep wide. ", "replaced sword and shield were not mentioned");

    arena(); give(0, RING_STRENGTH); give(1, RING_DEXTERITY); give(2, RING_PROTECTION);
    change(0); change(1);
    require(change(2) == "You take off " + named(RING_DEXTERITY) + "You put on " + named(RING_PROTECTION) +
            "You feel protected. ", "replaced ring was not mentioned");

    // Effects are described when gear goes on, inverted by a curse, and
    // enchantment counts toward Defense on every piece.
    arena(); give(0, DRAGONHIDE); give(1, SPEED_BOOTS, true); give(2, IRON_HELM); give(3, LEATHER_BOOTS);
    require(change(0) == "You put on " + named(DRAGONHIDE) + "You become immune to fire. ", "immunity message");
    require(change(1) == "You put on " + named(SPEED_BOOTS) + "You feel slower. ", "cursed boots message");
    arena(); give(0, IRON_HELM); give(1, LEATHER_BOOTS);
    change(0); change(1);
    const uint8_t plain = player_defense();
    set_equipment_enchant(game.inventory[0], 2);
    set_equipment_enchant(game.inventory[1], 1);
    require(player_defense() == plain + 3, "helm and boot enchantment ignored");
}

} // namespace

void check_gear()
{
    dagger_and_mace();
    spear_and_sweep();
    helms_and_boots();
    relics();
    removal();
    replacement_messages();
}
