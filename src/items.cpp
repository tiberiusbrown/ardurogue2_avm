#include "spells.hpp"
#include "companions.hpp"
#include "game.hpp"
#include "features.hpp"
#include "game_internal.hpp"
#include "status.hpp"
#include "world.hpp"
#include "sim_hooks.hpp"
#include <string.h>

namespace rogue {

uint8_t item_at(Position pos)
{
    for(uint8_t i = 0; i < ground_item_capacity(); ++i)
        if(game.ground[i].item.type && game.ground[i].pos == pos)
            return i;
    return NONE;
}

uint8_t ground_item_before(Position pos, uint8_t before)
{
    if(before > ground_item_capacity()) before = ground_item_capacity();
    while(before) {
        --before;
        if(game.ground[before].item.type && game.ground[before].pos == pos)
            return before;
    }
    return NONE;
}

Item ground_item_info(uint8_t index)
{
    return game.ground[index].item;
}

static bool stackable(uint8_t type)
{
    return is_stackable(type);
}

static bool compatible(Item a, Item b)
{
    return stackable(a.type) && a.type == b.type;
}

static uint8_t stack_space(Item item)
{
    return static_cast<uint8_t>(maximum_stack(item.type) - item_value(item));
}

static Item clean_stack(Item item)
{
    if(!is_ammo(item.type)) item.info &= static_cast<uint8_t>(ITEM_VALUE_MASK | ITEM_IDENTIFIED);
    return item;
}

static void merge_stack(Item& target, Item incoming, uint8_t amount)
{
    set_item_value(target, static_cast<uint8_t>(item_value(target) + amount));
    if(!is_ammo(target.type)) {
        target.info = static_cast<uint8_t>(target.info & ~ITEM_CURSED);
        target.info |= incoming.info & ITEM_IDENTIFIED;
    }
}

static uint8_t reusable_ground_slot()
{
    // The last slot must remain available for the Lord's Yendor drop.
    for(uint8_t i = 0; i < ground_item_capacity(); ++i)
        if(game.ground[i].item.type == NO_ITEM &&
           !(i == yendor_ground_slot() && game.floor == FLOORS - 1 && !game.has_amulet))
            return i;
    return NONE;
}

static uint16_t ground_capacity(Item item)
{
    uint16_t capacity = 0;
    if(!stackable(item.type)) return 0;
    for(const GroundItem& ground : game.ground)
        if(ground.pos == game.player &&
           compatible(ground.item, item))
            capacity += stack_space(ground.item);
    return capacity;
}

static uint8_t merge_ground(Item item, uint8_t amount)
{
    for(GroundItem& ground : game.ground) {
        if(!amount) break;
        if(ground.pos != game.player ||
           !compatible(ground.item, item)) continue;
        uint8_t moved = amount < stack_space(ground.item)
            ? amount : stack_space(ground.item);
        if(moved) merge_stack(ground.item, item, moved);
        amount = static_cast<uint8_t>(amount - moved);
    }
    return amount;
}

static uint8_t inventory_stack(Item incoming)
{
    if(!stackable(incoming.type)) return NONE;
    for(uint8_t i = 0; i < inventory_capacity(); ++i) {
        if(game.inventory[i].type == incoming.type) return i;
    }
    return NONE;
}

static bool add_inventory(Item& incoming, uint8_t stack)
{
    if(stack != NONE) {
        Item& target = game.inventory[stack];
        uint8_t amount = item_value(incoming);
        if(amount > stack_space(target)) amount = stack_space(target);
        merge_stack(target, incoming, amount);
        set_item_value(incoming, amount);
        return true;
    }
    for(uint8_t i = 0; i < inventory_capacity(); ++i) {
        if(game.inventory[i].type) continue;
        game.inventory[i] = stackable(incoming.type) ? clean_stack(incoming) : incoming;
        return true;
    }
    return false;
}

__attribute__((noinline)) static void pickup_status(Item item, uint8_t stack)
{
    if(stack != NONE) {
        status(F("You have"));
        status(game.inventory[stack], '.');
    } else {
        status(F("You picked up"));
        status(item, '.');
    }
}

__attribute__((noinline)) static PickupResult apply_pickup(uint8_t index)
{
    if(index >= GROUND_ITEMS || game.ground[index].item.type == NO_ITEM)
        return PICKUP_INVALID;
    GroundItem& ground = game.ground[index];
    Item item = ground.item;
    uint8_t stack = inventory_stack(item);
    if(stack != NONE && !stack_space(game.inventory[stack])) {
        status(F("You can't carry any more")); status_plural(item, '.');
        return PICKUP_LIMIT;
    }
    if(item.type == YENDOR_AMULET) {
        game.has_amulet = 1;
        game.score += 100;
        status(F("You found the amulet!"));
    } else if(add_inventory(item, stack)) {
        pickup_status(item, stack);
    } else {
        SIM_EVENT(sim::EventKind::InventoryFull, NONE, item.type);
        status(F("Your pack is full."));
        return PICKUP_NEEDS_SWAP;
    }
    if(stackable(item.type) && item_value(ground.item) > item_value(item))
        set_item_value(ground.item, static_cast<uint8_t>(item_value(ground.item) - item_value(item)));
    else ground.item.type = NO_ITEM;
    SIM_EVENT(sim::EventKind::Pickup, index, item.type,
              stackable(item.type) ? item_value(item) : 1, item.info);
    return PICKUP_TAKEN;
}
// Inventory and message temporaries unwind before retaliation/status rendering.
__attribute__((noinline)) PickupResult take_item(uint8_t index)
{
    if(studying()) return PICKUP_INVALID;
    PickupResult result = apply_pickup(index);
    if(result == PICKUP_TAKEN) finish_pickup_turn();
    return result;
}

// Says what putting on a piece of gear does. Plain protection and numbers that
// its name already shows are left out.
static __attribute__((noinline)) void status_effect(Item item)
{
    const bool cursed = item_is_cursed(item);
    const char PROGMEM* text = nullptr;
    switch(item.type) {
    case DAGGER: text = F("You can strike twice."); break;
    case SPEAR: text = F("You can strike two tiles ahead."); break;
    case MACE: text = F("Your blows ignore Defense."); break;
    case TWO_HANDED_SWORD: text = F("Your swings sweep wide."); break;
    case STORMBRINGER: text = F("The black blade hungers."); break;
    case GLASS_SWORD: text = F("The blade feels fragile."); break;
    case HAMMER_OF_RUIN:
        text = cursed ? F("The hammer drags at your arms.") : F("Your blows will shove foes back.");
        break;
    case DRAGONHIDE:
        text = cursed ? F("You feel flammable.") : F("You become immune to fire.");
        break;
    case TITAN_PLATE: if(cursed) text = F("You feel sluggish."); break;
    case MINERS_HELM: text = F("Your helm lights the way."); break;
    case HORNED_HELM: case RING_STRENGTH:
        text = cursed ? F("You feel weaker.") : F("You feel stronger.");
        break;
    case SEEING_HELM:
        text = cursed ? F("The world grows dim.") : F("You can see the unseen.");
        break;
    case SOFT_BOOTS: text = F("Your footsteps become softer."); break;
    case SPEED_BOOTS: case AMULET_SPEED:
        text = cursed ? F("You feel slower.") : F("You feel quicker.");
        break;
    case WINGED_BOOTS:
        text = cursed ? F("Your feet feel heavy.") : F("You rise off the ground.");
        break;
    case RING_SEE_INVISIBLE:
        text = cursed ? F("Your sight flickers.") : F("You can see the unseen.");
        break;
    case RING_DEXTERITY:
        text = cursed ? F("You feel clumsy.") : F("You feel more agile.");
        break;
    case RING_PROTECTION:
        text = cursed ? F("You feel exposed.") : F("You feel protected.");
        break;
    case RING_FIRE_IMMUNITY:
        text = cursed ? F("You feel flammable.") : F("You become immune to fire.");
        break;
    case RING_ATTACK:
        text = cursed ? F("Your aim falters.") : F("Your aim sharpens.");
        break;
    case RING_SUSTENANCE:
        text = cursed ? F("Your hunger grows.") : F("Your hunger slows.");
        break;
    case RING_REPRISAL:
        text = cursed ? F("The ring is eager to bite you.") : F("You are ready to strike back.");
        break;
    case RING_HUNT:
        text = cursed ? F("Your shots go astray.") : F("Your shots fly true.");
        break;
    case RING_ILLUMINATION: case AMULET_BRILLIANCE:
        text = cursed ? F("Your light dims.") : F("Your light brightens.");
        break;
    case AMULET_CLARITY:
        text = cursed ? F("Your thoughts grow muddy.") : F("Confusion cannot touch you.");
        break;
    case AMULET_CONSERVATION:
        text = cursed ? F("Your potions feel unsteady.") : F("Your potions may last longer.");
        break;
    case AMULET_REGENERATION:
        text = cursed ? F("Your wounds will heal poorly.") : F("Your wounds begin to close.");
        break;
    case AMULET_VAMPIRE:
        text = cursed ? F("The amulet thirsts for you.") : F("You thirst for blood.");
        break;
    case AMULET_IRONBLOOD:
        text = cursed ? F("Your limbs feel stiff.") : F("Paralysis cannot touch you.");
        break;
    case AMULET_VITALITY:
        text = cursed ? F("You feel frail.") : F("You feel hardier.");
        break;
    case AMULET_WISDOM:
        text = cursed ? F("You feel dull.") : F("You feel wiser.");
        break;
    case AMULET_PHOENIX_HEART:
        text = cursed ? F("The heart is cold and still.") : F("A second heart beats within you.");
        break;
    case AMULET_HEART_OF_GIANT:
        text = cursed ? F("You feel frail.") : F("You feel mighty and quick.");
        break;
    case AMULET_MEDITATION:
        text = cursed ? F("Your mind is restless.") : F("Your mana returns faster.");
        break;
    default: break;
    }
    if(text) status(text);
}

static bool item_is_equipped(uint8_t slot)
{
    return game.weapon_slot == slot || game.armor_slot == slot || game.offhand_slot == slot ||
        game.helm_slot == slot || game.boots_slot == slot ||
        game.amulet_slot == slot || game.ring_slots[0] == slot ||
        game.ring_slots[1] == slot;
}

static void clear_equipment_slot(uint8_t slot)
{
    if(game.offhand_slot == slot) game.offhand_slot = NONE;
    if(game.weapon_slot == slot)
        game.weapon_slot = NONE;
    if(game.armor_slot == slot)
        game.armor_slot = NONE;
    if(game.helm_slot == slot) game.helm_slot = NONE;
    if(game.boots_slot == slot) game.boots_slot = NONE;
    if(game.amulet_slot == slot)
        game.amulet_slot = NONE;
    if(game.ring_slots[0] == slot)
        game.ring_slots[0] = NONE;
    if(game.ring_slots[1] == slot)
        game.ring_slots[1] = NONE;
    uint8_t maximum = player_max_hp();
    if(game.hp > maximum)
        game.hp = maximum;
}

// Destruction/consumption may remove cursed equipment and never creates a ground item.
void destroy_inventory_item(uint8_t slot)
{
    if(slot >= INVENTORY) return;
    SIM_EVENT(sim::EventKind::Consumed, NONE, game.inventory[slot].type,
              is_stackable(game.inventory[slot].type) ? item_value(game.inventory[slot]) : 1);
    clear_equipment_slot(slot);
    game.inventory[slot] = {NO_ITEM, 0};
    if(session.repeat_slot == slot) session.repeat_slot = NONE;
}

__attribute__((noinline)) void burn_offhand_fuel()
{
    uint8_t slot = game.offhand_slot;
    if(slot >= INVENTORY) return;
    Item& item = game.inventory[slot];
    if(!is_fueled_light(item.type)) return;
    if(item.info && roll(fuel_denominator(item.type)) != 0) return;
    if(item.info) --item.info;
    if(item.info) return;
    SIM_EVENT(sim::EventKind::FuelExhausted, slot, item.type);
    Item exhausted = item;
    destroy_inventory_item(slot);
    status_capitalize(); status_bare(exhausted); status(F("goes out."));
}

static bool remove_equipment_slot(uint8_t slot)
{
    if(!item_is_equipped(slot)) return false;
    bool was_invisible = player_is_invisible();
    clear_equipment_slot(slot);
    return was_invisible && !player_is_invisible();
}

bool inventory_item_removable(uint8_t slot)
{
    if(slot >= INVENTORY || game.inventory[slot].type == NO_ITEM ||
       game.inventory[slot].type == YENDOR_AMULET) return false;
    return !item_is_equipped(slot) || !item_is_cursed(game.inventory[slot]);
}

__attribute__((noinline)) static bool apply_ground_swap(uint8_t index, uint8_t slot)
{
    if(index >= GROUND_ITEMS || slot >= inventory_capacity() ||
       game.ground[index].item.type == NO_ITEM ||
       game.ground[index].item.type == YENDOR_AMULET ||
       !inventory_item_removable(slot)) return false;
    Item incoming = game.ground[index].item;
    Item outgoing = game.inventory[slot];
    // Existing stacks merge through take_item; swaps cannot bypass their cap.
    if(inventory_stack(incoming) != NONE) return false;
    bool became_visible = remove_equipment_slot(slot);
    game.inventory[slot] = stackable(incoming.type) ? clean_stack(incoming) : incoming;
    // Keep the player's item in the slot being collected.
    game.ground[index].item = outgoing;
    SIM_EVENT(sim::EventKind::Pickup, index, incoming.type,
              stackable(incoming.type) ? item_value(incoming) : 1, incoming.info);
    SIM_EVENT(sim::EventKind::Dropped, index, outgoing.type,
              stackable(outgoing.type) ? item_value(outgoing) : 1);
    session.repeat_slot = NONE;
    pickup_status(incoming, NONE);
    status(F("You leave"));
    status(outgoing);
    status(F("behind."));
    if(became_visible) status(F("You become visible again."));
    return true;
}

__attribute__((noinline)) bool swap_ground_item(uint8_t index, uint8_t slot)
{
    if(studying()) return false;
    if(!apply_ground_swap(index, slot))
        return false;
    finish_pickup_turn();
    return true;
}

// Say that a piece of gear is no longer in use.
__attribute__((noinline)) static void status_unequipped(Item item)
{
    status(is_weapon(item.type) || is_offhand(item.type)
        ? F("You put away") : F("You take off"));
    status_the(item, '.');
}

static bool toggle_accessory(uint8_t slot)
{
    Item& item = game.inventory[slot];
    uint8_t* target;
    if(is_amulet(item.type)) {
        target = &game.amulet_slot;
    } else {
        if(game.ring_slots[0] >= INVENTORY)
            target = &game.ring_slots[0];
        else if(game.ring_slots[1] >= INVENTORY)
            target = &game.ring_slots[1];
        else if(item_is_cursed(game.inventory[game.ring_slots[1]]))
            target = &game.ring_slots[0];
        else
            target = &game.ring_slots[1];
    }

    if(item_is_equipped(slot)) {
        if(item_is_cursed(item)) {
            status(F("The cursed item cannot be removed."));
            return false;
        }
        bool was_invisible = player_is_invisible();
        clear_equipment_slot(slot);
        status_unequipped(item);
        if(was_invisible && !player_is_invisible())
            status(F("You become visible again."));
        return true;
    }

    if(*target < INVENTORY) {
        Item& replaced = game.inventory[*target];
        if(item_is_cursed(replaced)) {
            status(F("The cursed item cannot be removed."));
            return false;
        }
        bool hidden = player_is_invisible();
        clear_equipment_slot(*target);
        status_unequipped(replaced);
        if(hidden && !player_is_invisible())
            status(F("You become visible again."));
    }
    bool was_invisible = player_is_invisible();
    *target = slot;
    identify_item(slot);
    if(item.type == AMULET_CLARITY &&
       !item_is_cursed(item) && game.confused) {
        game.confused = 0;
        status(F("Your mind clears."));
    }
    if(item.type == RING_INVISIBILITY &&
       item_is_cursed(item) && game.invisible) {
        game.invisible = 0;
        status(F("The cursed ring makes you visible."));
    }
    uint8_t maximum = player_max_hp();
    if(game.hp > maximum)
        game.hp = maximum;
    status(F("You put on"));
    status_the(item, '.');
    status_effect(item);
    if(item_is_cursed(item)) {
        item.info |= ITEM_IDENTIFIED;
        status(F("It is cursed and cannot be removed."));
    }
    if(!was_invisible && player_is_invisible())
        status(F("You fade from sight."));
    return true;
}

static void consume_potion(Item& item)
{
    int8_t conservation = amulet_bonus(AMULET_CONSERVATION);
    if(conservation > 0 && roll(4) == 0) {
        status(F("The amulet preserves the potion."));
        return;
    }
    uint8_t amount = item_value(item);
    if(amount) {
        SIM_EVENT(sim::EventKind::Consumed, NONE, item.type);
        --amount;
        set_item_value(item, amount);
        if(!amount)
            item.type = NO_ITEM;
    }
    if(conservation < 0 && item.type != NO_ITEM && item_value(item) &&
       roll(4) == 0) {
        SIM_EVENT(sim::EventKind::Consumed, NONE, item.type);
        amount = static_cast<uint8_t>(item_value(item) - 1);
        set_item_value(item, amount);
        if(!amount)
            item.type = NO_ITEM;
        status(F("The cursed amulet consumes another potion."));
    }
}

// Keep this position check out of use_inventory's frame so nested status text fits
// within the 256-byte VM stack above the framebuffer.
__attribute__((noinline)) static bool legal_teleport_position(Position pos,
                                                              bool player)
{
    return !blocked(pos.x, pos.y) && monster_at(pos) == NONE &&
        (player || pos != game.player) &&
        pos != game.up && pos != game.down &&
        (!player || item_at(pos) == NONE);
}

bool teleport_player();

// The scroll of annihilation and the wand of storms strike everything in view.
__attribute__((noinline)) static void strike_visible_monsters(uint8_t type)
{
    uint16_t targets = 0;
    for(uint8_t i = 0; i < HOSTILE_MONSTERS; ++i)
        if(game.monsters[i].type && player_can_see_monster(i) && can_see(game.monsters[i].pos))
            targets |= static_cast<uint16_t>(1u << i);
    if(!targets) status(F("Nothing happens."));
    for(uint8_t i = 0; i < HOSTILE_MONSTERS; ++i) {
        const Monster& target = game.monsters[i];
        if(!(targets & (1u << i)) || !target.type) continue;
        SIM_EVENT(sim::EventKind::PlayerAttack, i, target.type);
        uint8_t damage = type == WAND_STORMS ? static_cast<uint8_t>(16 + roll(8)) :
            target.type == LORD ? RELIC_LORD_DAMAGE : 255;
        damage_monster(i, damage, true);
    }
}

__attribute__((noinline)) void apply_scroll_effect(uint8_t type, uint8_t target_slot)
{
    if(type == SCROLL_IDENTIFY || type == SCROLL_ENCHANT ||
       type == SCROLL_REMOVE_CURSE) {
        if(target_slot >= INVENTORY ||
           !game.inventory[target_slot].type) {
            status(F("Nothing happens."));
            return;
        }
        Item& target = game.inventory[target_slot];
        if(type == SCROLL_IDENTIFY) {
            identify_item(target_slot);
            status(F("You identify")); status(target, '.');
        } else if(type == SCROLL_ENCHANT) {
            if(!is_equipment(target.type) &&
               !is_ring(target.type) && !is_amulet(target.type) &&
               !is_wand(target.type)) {
                status(F("Nothing happens."));
            } else {
                if(is_equipment(target.type)) {
                    int8_t enchant = equipment_enchant(target);
                    if(enchant < MAX_EQUIPMENT_ENCHANT)
                        set_equipment_enchant(target, static_cast<int8_t>(enchant + 1));
                } else {
                    uint8_t value = item_value(target);
                    if(is_wand(target.type)) {
                        set_item_value(target, value > 11 ? 15 : value + 4);
                    } else if(item_is_cursed(target)) {
                        if(value) set_item_value(target, value - 1);
                    } else if(value < ITEM_VALUE_MASK) {
                        set_item_value(target, value + 1);
                    }
                }
                status(F("The")); status(target); status(F("glows blue."));
            }
        } else if(is_wand(target.type) && wand_afflicted(target)) {
            set_wand_modifier(target, WAND_NORMAL);
            status(F("The")); status(target); status(F("glows white."));
        } else if(!is_wand(target.type) && item_is_cursed(target)) {
            target.info &= static_cast<uint8_t>(~ITEM_CURSED);
            status(F("The")); status(target); status(F("glows white."));
        } else {
            status(F("Nothing happens."));
        }
        return;
    }
    if(type == SCROLL_TAMING) { tame_monster(target_slot, TamingMethod::Scroll); return; }
    if(type == SCROLL_ANNIHILATION) { strike_visible_monsters(type); return; }
    if(type == SCROLL_STASIS) {
        for(uint8_t i = 0; i < HOSTILE_MONSTERS; ++i) {
            Monster& target = game.monsters[i];
            if(!target.type) continue;
            uint8_t duration = target.type == LORD ? STASIS_TURNS / 3 : STASIS_TURNS;
            if(target.stun < duration) target.stun = duration;
        }
        status(F("Time stops for your enemies!"));
        return;
    }
    if(type == SCROLL_TELEPORT) {
        teleport_player();
        return;
    }
    if(type == SCROLL_MAPPING) {
        memset(game.explored, 0xff, sizeof(game.explored));
        for(uint8_t i = 0; i < game.door_count; ++i)
            if(door_hidden(i)) reveal_door(i);
        status(F("You become aware of your surroundings."));
        return;
    }
    if(type == SCROLL_DETECT_OBJECTS) {
        status(F("Ground objects shine on your map."));
        session.object_detection = true;
        return;
    }
    if(type == SCROLL_FIRE) {
        animate_fire_burst(game.player);
        fire_burst_damage(game.player, true);
        return;
    }
    if(type == SCROLL_SUMMONING) {
        status(summon_adjacent_monster() ? F("A hostile creature answers the call!") :
            F("No creature answers the call."));
        return;
    }
    if(type == SCROLL_DETECT_TRAPS) {
        bool found = false;
        for(uint8_t i = 0; i < MAP_FEATURES; ++i) {
            const MapFeature& f = game.features[i];
            if(!feature_is_trap(f.id) || !feature_is_hidden(f.id)) continue;
            reveal_feature(i);
            explore(f.pos);
            found = true;
        }
        status(found ? F("Hidden traps appear on your map.") : F("No hidden traps remain."));
        return;
    }
    if(type == SCROLL_MASS_TELEPORT) {
        uint16_t eligible = 0;
        for(uint8_t i = 0; i < MONSTERS; ++i)
            if(game.monsters[i].type && player_can_see_monster(i) && can_see(game.monsters[i].pos))
                eligible |= static_cast<uint16_t>(1u << i);
        if(!eligible) status(F("Nothing happens."));
        for(uint8_t i = 0; i < MONSTERS; ++i) if(eligible & (1u << i)) {
            SIM_EVENT(sim::EventKind::PlayerAttack, i, game.monsters[i].type);
            teleport_monster(i);
        }
        return;
    }
    bool found = false;
    for(uint8_t i = 0; i < MONSTERS; ++i) {
        Monster& target = game.monsters[i];
        if(!target.type || !player_can_see_monster(i) ||
           !can_see(target.pos)) continue;
        if(type == SCROLL_HOLD_MONSTER && !square_contains(game.player, target.pos, 3)) continue;
        found = true;
        target.state |= MON_AGGRO;
        SIM_EVENT(sim::EventKind::PlayerAttack, i, target.type);
        switch(type) {
        case SCROLL_HOLD_MONSTER: {
            uint8_t duration = static_cast<uint8_t>(3 + roll(3));
            if(target.stun < duration) target.stun = duration;
            monster_status(target, F("is held still!"));
            break;
        }
        case SCROLL_FEAR:
            target.state |= MON_AFRAID;
            monster_status(target, F("flees!"));
            break;
        case SCROLL_TORMENT:
#if defined(ARDUROGUE2_SIM)
            {
            uint8_t old_hp = target.hp;
#endif
            target.hp = static_cast<uint8_t>(target.hp / 2);
            if(!target.hp) target.hp = 1;
            SIM_EVENT(sim::EventKind::MonsterDamage, i, target.type,
                      old_hp - target.hp, true);
#if defined(ARDUROGUE2_SIM)
            }
#endif
            monster_status(target, F("is stricken!"));
            break;
        case SCROLL_MASS_CONFUSE:
            set_monster_effect(target, MON_CONFUSED, 15);
            monster_status(target, F("becomes confused."));
            break;
        case SCROLL_MASS_POISON:
            set_monster_effect(target, MON_WEAKENED, 15);
            monster_status(target, F("grows weaker."));
            break;
        default: break;
        }
    }
    if(!found) status(F("Nothing happens."));
}

bool teleport_player()
{
    for(uint8_t attempt = 0; attempt < 100; ++attempt) {
        Position pos = {
            static_cast<uint8_t>(next_random(game.random_state) % MAP_W),
            static_cast<uint8_t>(next_random(game.random_state) % MAP_H)};
        if(pos != game.player && legal_teleport_position(pos, true)) {
            game.player = pos;
            status(F("You teleport!"));
            return true;
        }
    }
    // Sparse custom floors must still teleport when an alternative exists.
    // Prefer the same prompt-free destinations; relax stairs/items only if needed.
    uint16_t start = static_cast<uint16_t>(game.player.y * MAP_W + game.player.x);
    for(uint8_t pass = 0; pass < 2; ++pass)
        for(uint16_t n = 1; n < MAP_W * MAP_H; ++n) {
            uint16_t cell = static_cast<uint16_t>((start + n) & 2047);
            Position pos{static_cast<uint8_t>(cell & 63), static_cast<uint8_t>(cell >> 6)};
            if(pass == 0 ? !legal_teleport_position(pos, true) :
               blocked(pos.x, pos.y) || monster_at(pos) != NONE) continue;
            game.player = pos;
            status(F("You teleport!"));
            return true;
        }
    status(F("Nothing happens."));
    return false;
}

// Release item-effect temporaries before running enemy turns and animations.
__attribute__((noinline)) static bool apply_inventory(uint8_t slot)
{
    if(slot >= INVENTORY || game.paralyzed)
        return false;
    Item& item = game.inventory[slot];
    if(item.type == NO_ITEM)
        return false;
#if defined(ARDUROGUE2_SIM)
    sim::DamageScope damage_source(sim::Cause::Item, item.type);
#endif
    if(is_offhand(item.type)) {
        uint8_t old = game.offhand_slot;
        if(old < INVENTORY && item_is_cursed(game.inventory[old])) {
            status(F("The cursed item cannot be removed."));
            return false;
        }
        if(is_fueled_light(item.type) && !item.info) return false;
        if(old != slot && is_shield(item.type) && weapon_sweeps(equipped_type(game.weapon_slot))) {
            status(F("Your sword needs both hands."));
            return false;
        }
        game.offhand_slot = old == slot ? NONE : slot;
        session.repeat_slot = slot;
        if(old < INVENTORY) status_unequipped(game.inventory[old]);
        if(old != slot) {
            identify_item(slot);
            status(F("You equip"));
            status_the(item, '.');
        }
        return true;
    }
    if(is_weapon(item.type) || is_worn(item.type)) {
        uint8_t& equipped_slot = is_weapon(item.type) ? game.weapon_slot :
            is_armor(item.type) ? game.armor_slot :
            is_helm(item.type) ? game.helm_slot : game.boots_slot;
        if(equipped_slot < INVENTORY && item_is_cursed(game.inventory[equipped_slot])) {
            status(F("The cursed item cannot be removed."));
            return false;
        }
        if(equipped_slot == slot) {
            equipped_slot = NONE;
            session.repeat_slot = slot;
            status_unequipped(item);
            return true;
        }
        if(weapon_sweeps(item.type) && is_shield(equipped_type(game.offhand_slot))) {
            Item shield = game.inventory[game.offhand_slot];
            if(item_is_cursed(shield)) {
                status(F("The cursed shield leaves no hand free."));
                return false;
            }
            game.offhand_slot = NONE;
            if(equipped_slot < INVENTORY) status_unequipped(game.inventory[equipped_slot]);
            status_unequipped(shield);
        } else if(equipped_slot < INVENTORY) {
            status_unequipped(game.inventory[equipped_slot]);
        }
        equipped_slot = slot;
        session.repeat_slot = slot;
        identify_item(slot);
        status(is_weapon(item.type) ? F("You equip") : F("You put on"));
        status_the(item, '.');
        status_effect(item);
        return true;
    }
    switch(item.type) {
    case SCROLL_IDENTIFY: case SCROLL_ENCHANT: case SCROLL_REMOVE_CURSE:
    case SCROLL_TELEPORT: case SCROLL_MAPPING: case SCROLL_FEAR:
    case SCROLL_TORMENT: case SCROLL_MASS_CONFUSE: case SCROLL_MASS_POISON:
    case SCROLL_HOLD_MONSTER: case SCROLL_DETECT_TRAPS: case SCROLL_SUMMONING:
    case SCROLL_MASS_TELEPORT: case SCROLL_FIRE: case SCROLL_DETECT_OBJECTS: case SCROLL_TAMING: {
        uint8_t type = item.type;
        bool known = item_type_identified(type);
        status(F("You read"));
        status(Item{type, 1}, '.');
        identify_type(type);
        if(!known) {
            status(F("It was"));
            status(Item{type, 1}, '.');
        }
        uint8_t count = item_value(item);
        SIM_EVENT(sim::EventKind::Consumed, NONE, type);
        if(count > 1) set_item_value(item, count - 1);
        else item.type = NO_ITEM;
        // Resolve after this consumption/status frame has unwound.
        break;
    }
    case FOOD:
        SIM_EVENT(sim::EventKind::Consumed, NONE, FOOD);
        game.hunger = game.hunger > 145 ? 255 : game.hunger + 110;
        status(F("You eat"));
        status(Item{item.type, 1}, '.');
        set_item_value(item, static_cast<uint8_t>(item_value(item) - 1));
        if(!item_value(item)) item.type = NO_ITEM;
        break;
    case ELIXIR_OF_LIFE: case TITANS_BLOOD:
        status(F("You drink"));
        status(item, '.');
        SIM_EVENT(sim::EventKind::Consumed, NONE, item.type);
        if(item.type == ELIXIR_OF_LIFE) {
            game.max_hp = game.max_hp > 255 - ELIXIR_HEALTH ? 255 : game.max_hp + ELIXIR_HEALTH;
            game.confused = game.paralyzed = game.slowed = 0;
            game.weakened = game.blindness = game.vamp_drain = 0;
            game.hp = player_max_hp();
            game.mana = player_max_mana();
            status(F("Life floods through you!"));
        } else {
            game.weakened = 0;
            game.strength = game.strength > MAX_TITAN_STRENGTH - 2 ? MAX_TITAN_STRENGTH : game.strength + 2;
            if(game.dexterity < 12) ++game.dexterity;
            status(F("You feel mighty!"));
        }
        item.type = NO_ITEM;
        break;
    case SCROLL_ANNIHILATION: case SCROLL_STASIS:
        status(F("You read"));
        status(item, '.');
        SIM_EVENT(sim::EventKind::Consumed, NONE, item.type);
        item.type = NO_ITEM;
        break;
    case POTION_HEALING: case POTION_CONFUSION: case POTION_POISON: case POTION_HARMING:
    case POTION_STRENGTH: case POTION_DEXTERITY: case POTION_PARALYSIS: case POTION_SLOWING:
    case POTION_EXPERIENCE: case POTION_INVISIBILITY: case POTION_BLINDNESS:
    case POTION_SEE_INVISIBLE: case POTION_EXTRA_HEALING: case POTION_RESTORE_VITALITY:
    case POTION_HASTE: case POTION_LEVITATION: case POTION_FIRE_RESISTANCE: case POTION_FIRE: case POTION_MANA_RESTORATION: case POTION_FRIENDSHIP: {
        uint8_t type = item.type;
        bool known = potion_identified(type);
        status(F("You drink"));
        status(Item{item.type, static_cast<uint8_t>(1 |
            (item.info & ITEM_IDENTIFIED))}, '.');
        consume_potion(item);
        identify_type(type);
        item.info |= ITEM_IDENTIFIED;
        if(!known) {
            status(F("It was"));
            status(Item{type, 1}, '.');
        }
        switch(type) {
        case POTION_FRIENDSHIP: status(F("You feel friendly, but nothing answers.")); break;
        case POTION_MANA_RESTORATION: {
            uint8_t maximum = player_max_mana();
            uint16_t restored = static_cast<uint16_t>(game.mana) + mana_restoration_amount(maximum);
            uint8_t before = game.mana;
            game.mana = static_cast<uint8_t>(restored > maximum ? maximum : restored);
            SIM_EVENT(sim::EventKind::ManaRestored, slot, type, game.mana > before ? game.mana - before : 0);
            (void)before;
            break;
        }
        case POTION_EXTRA_HEALING:
            heal_player(extra_healing_amount(player_max_hp()));
            game.confused = game.slowed = 0;
            status(F("You feel restored and clearheaded."));
            break;
        case POTION_RESTORE_VITALITY:
            game.vamp_drain = game.weakened = 0;
            status(F("Your vitality returns."));
            break;
        case POTION_HASTE: case POTION_LEVITATION: case POTION_FIRE_RESISTANCE: {
            uint8_t& timer = type == POTION_HASTE ? game.haste :
                type == POTION_LEVITATION ? game.levitation : game.fire_resistance;
            uint8_t duration = static_cast<uint8_t>((type == POTION_FIRE_RESISTANCE ? 20 : 15) + roll(11));
            if(timer < duration) timer = duration;
            status(type == POTION_HASTE ? F("You move with haste.") :
                type == POTION_LEVITATION ? F("You float above the floor.") : F("You resist the flames."));
            break;
        }
        case POTION_FIRE:
            player_take_fire_damage(static_cast<uint8_t>(3 + roll(4)), 6, CAUSE_OWN_FIRE);
            break;
        case POTION_HEALING: {
            uint8_t maximum = player_max_hp();
            uint8_t minimum = BALANCE_VALUE("healing-min-quarters", HEALING_MIN_QUARTERS);
            uint8_t spread = BALANCE_VALUE("healing-random-quarters", HEALING_RANDOM_QUARTERS);
            uint16_t healed = maximum * minimum / 4 +
                roll(static_cast<uint8_t>(maximum * spread / 4 + 1));
            heal_player(static_cast<uint8_t>(healed > maximum ? maximum : healed));
            if(game.weakened)
                status(F("Your strength returns."));
            game.weakened = 0;
            status(F("You feel better."));
            break;
        }
        case POTION_STRENGTH:
            if(game.weakened) {
                game.weakened = 0;
                status(F("Your strength returns."));
            } else if(game.strength < 12) {
                ++game.strength;
                status(F("You feel stronger."));
            }
            break;
        case POTION_DEXTERITY:
            if(game.dexterity < 12) ++game.dexterity;
            status(F("You feel more agile."));
            break;
        case POTION_EXPERIENCE:
            gain_xp(50);
            break;
        case POTION_SEE_INVISIBLE: {
            uint16_t rolled = static_cast<uint16_t>(BALANCE_VALUE("sight-duration", SEE_INVISIBLE_DURATION)) + roll(11);
            uint8_t duration = static_cast<uint8_t>(rolled > 255 ? 255 : rolled);
            if(game.see_invisible < duration) game.see_invisible = duration;
            status(F("You can see invisible creatures for a while."));
            break;
        }
        case POTION_INVISIBILITY:
            if(ring_bonus(RING_INVISIBILITY) < 0) {
                status(F("The cursed ring keeps you visible."));
            } else {
                if(!player_is_invisible())
                    status(F("You turn invisible."));
                game.invisible = static_cast<uint8_t>(12 + roll(16));
            }
            break;
        case POTION_HARMING: {
            uint8_t base = static_cast<uint8_t>(player_max_hp() / 8 + 1);
            uint8_t damage = static_cast<uint8_t>(base + roll(base * 2));
            if(damage > 10) damage = 10;
            status(F("The potion harms you!"));
            hurt_player(damage, CAUSE_HARM_POTION);
            break;
        }
        case POTION_POISON:
            if(!game.weakened)
                status(F("You feel weaker."));
            if(game.weakened < 3) ++game.weakened;
            break;
        case POTION_BLINDNESS:
            game.blindness = static_cast<uint8_t>(8 + roll(8));
            status(F("You are blinded!"));
            break;
        case POTION_CONFUSION:
            if(amulet_bonus(AMULET_CLARITY) > 0) {
                status(F("Your amulet protects you from confusion."));
            } else {
                if(!game.confused)
                    status(F("You feel confused."));
                game.confused = static_cast<uint8_t>(8 + roll(8));
            }
            break;
        case POTION_PARALYSIS:
            if(amulet_bonus(AMULET_IRONBLOOD) > 0) {
                status(F("Your amulet protects you from paralysis."));
            } else {
                if(!game.paralyzed)
                    status(F("You are paralyzed!"));
                game.paralyzed = static_cast<uint8_t>(3 + roll(4));
            }
            break;
        case POTION_SLOWING:
            if(!game.slowed)
                status(F("You feel sluggish."));
            game.slowed = static_cast<uint8_t>(8 + roll(8));
            break;
        default: break;
        }
        break;
    }
    default:
        if(is_ring(item.type) || is_amulet(item.type)) {
            if(!toggle_accessory(slot))
                return false;
            session.repeat_slot = slot;
            break;
        }
        return false;
    }
    return true;
}

__attribute__((noinline)) bool use_inventory(uint8_t slot, uint8_t target_slot)
{
    if(studying()) return false;
    if(slot < INVENTORY && game.inventory[slot].type == SPELLBOOK) return begin_study(slot, target_slot);
    uint8_t used_type = slot < INVENTORY ? game.inventory[slot].type : NO_ITEM;
    if(used_type == SCROLL_TAMING && (free_pet_slot() == NONE || !taming_target(target_slot))) {
        status(free_pet_slot() == NONE ? F("You already have four companions.") : F("No visible target in range."));
        return false;
    }
    if(!apply_inventory(slot))
        return false;
    if(is_scroll(used_type) || is_relic_scroll(used_type)) {
#if defined(ARDUROGUE2_SIM)
        sim::DamageScope damage_source(sim::Cause::Item, used_type);
#endif
        apply_scroll_effect(used_type, target_slot);
    }
    SIM_EVENT(sim::EventKind::ItemUsed, slot, used_type);
#if defined(ARDUROGUE2_SIM)
    if(item_is_equipped(slot)) {
        SIM_EVENT(sim::EventKind::Equipped, slot, used_type);
    }
#endif
    if(!session.ended)
        end_turn();
    if(game.inventory[slot].type == NO_ITEM && session.repeat_slot == slot)
        session.repeat_slot = NONE;
    return true;
}

__attribute__((noinline)) static bool apply_thrown_potion(uint8_t slot, int8_t dx, int8_t dy)
{
    if(slot >= INVENTORY || game.paralyzed ||
       !is_potion(game.inventory[slot].type) ||
       (dx == 0 && dy == 0) || (dx != 0 && dy != 0) ||
       dx < -1 || dx > 1 || dy < -1 || dy > 1)
        return false;
    Item& item = game.inventory[slot];
    uint8_t type = item.type;
#if defined(ARDUROGUE2_SIM)
    sim::DamageScope damage_source(sim::Cause::Item, type);
#endif
    status(F("You throw"));
    SIM_EVENT(sim::EventKind::PotionThrown, slot, type);
    SIM_EVENT(sim::EventKind::Consumed, NONE, type);
    status(Item{type, 1}, '.');
    set_item_value(item, static_cast<uint8_t>(item_value(item) - 1));
    if(!item_value(item)) item.type = NO_ITEM;

    RayResult ray = scan_ray(game.player, dx, dy, 8);
    if(type == POTION_FIRE) {
        bool known = potion_identified(type);
        identify_type(type);
        if(!known) { status(F("It was")); status(Item{type, 1}, '.'); }
        animate_ray(game.player, dx, dy, ray.steps);
        animate_fire_burst(ray.end);
        fire_burst_damage(ray.end, true, 1, 4, 5);
        return true;
    }
    uint8_t hit = ray.monster;
    if(hit != NONE) {
        status(F("It hits"));
        status(game.monsters[hit], '.');
        bool known = potion_identified(type);
        identify_type(type);
        if(!known) {
            status(F("It was"));
            status(Item{type, 1}, '.');
        }
        apply_monster_potion(type, hit);
    }
    if(type != POTION_BLINDNESS || hit == NONE) status(F("The potion shatters."));
    return true;
}

__attribute__((noinline)) bool throw_potion(uint8_t slot, int8_t dx, int8_t dy)
{
    if(!apply_thrown_potion(slot, dx, dy)) return false;
    if(!session.ended) end_turn();
    if(game.inventory[slot].type == NO_ITEM && session.repeat_slot == slot) session.repeat_slot = NONE;
    return true;
}

// Resolve only after the input/modal frame has unwound. Ammo has no instance flags.
__attribute__((noinline)) static bool apply_arrow(uint8_t slot, int8_t dx, int8_t dy)
{
    if(slot >= INVENTORY || game.paralyzed ||
       !is_ammo(game.inventory[slot].type) ||
       (!dx && !dy) || (dx && dy) || dx < -1 || dx > 1 || dy < -1 || dy > 1 ||
       !item_value(game.inventory[slot])) return false;
    Item& ammo = game.inventory[slot];
    uint8_t bow = game.weapon_slot < INVENTORY ? game.inventory[game.weapon_slot].type : NO_ITEM;
    if(!is_bow(bow)) bow = NO_ITEM;
    RangedWeaponDefinition ranged = ranged_weapon_definition(bow);
    set_item_value(ammo, static_cast<uint8_t>(item_value(ammo) - 1));
    if(!item_value(ammo)) ammo.type = NO_ITEM;
    RayResult ray = scan_ray(game.player, dx, dy, ranged.range);
    SIM_EVENT(sim::EventKind::ArrowFired, slot, bow, ray.steps);
    animate_arrow(game.player, dx, dy, ray.steps);
    if(ray.monster != NONE) {
        Monster& target = game.monsters[ray.monster];
        target.state |= MON_AGGRO;
        SIM_EVENT(sim::EventKind::PlayerAttack, ray.monster, target.type);
        bool hit = physical_attack_hits(player_ranged_accuracy(), monster_dexterity(target.type));
        status(hit ? F("The arrow hits") : F("The arrow misses"));
        status(target, '.');
        uint8_t damage = 0;
        if(hit) {
            int8_t enchant = bow == NO_ITEM ? 0 : equipment_enchant(game.inventory[game.weapon_slot]);
            uint8_t raw = physical_raw_damage(weapon_damage_roll(ranged.minimum_damage,
                ranged.maximum_damage), player_strength(), enchant);
            int16_t adjusted = static_cast<int16_t>(raw) + artifact_ring_bonus(RING_HUNT, 6, -4);
            raw = static_cast<uint8_t>(adjusted < 1 ? 1 : adjusted > 255 ? 255 : adjusted);
            damage = physical_damage_after_defense(raw, monster_armor(target.type));
        }
        SIM_EVENT(sim::EventKind::ArrowTarget, ray.monster, bow, damage,
                  static_cast<uint8_t>(ray.steps | (hit ? 0x80 : 0)));
        if(hit) damage_monster(ray.monster, damage, true);
    } else status(bow == NO_ITEM ? F("You throw an arrow.") : F("You shoot an arrow."));
    if(ammo.type == NO_ITEM && session.repeat_slot == slot) session.repeat_slot = NONE;
    return true;
}

__attribute__((noinline)) bool throw_or_shoot(uint8_t slot, int8_t dx, int8_t dy)
{
    if(studying()) return false;
    if(slot < INVENTORY && is_potion(game.inventory[slot].type)) return throw_potion(slot, dx, dy);
    if(!apply_arrow(slot, dx, dy)) return false;
    // Arrow/animation temporaries have unwound before the enemy/status chain.
    if(!session.ended) end_turn();
    return true;
}

__attribute__((noinline)) static bool relocate_monster(uint8_t index)
{
    if(index >= MONSTERS || !game.monsters[index].type) return false;
    Monster& target = game.monsters[index];
    Position destination{NONE, NONE};
    for(uint8_t attempt = 0; attempt < 100; ++attempt) {
        Position pos = {
            static_cast<uint8_t>(next_random(game.random_state) % MAP_W),
            static_cast<uint8_t>(next_random(game.random_state) % MAP_H)};
        if(legal_teleport_position(pos, false)) { destination = pos; break; }
    }
    if(destination.x == NONE) {
        // Bounded fallback, first preferring non-stair tiles. Occupancy rejects
        // the original tile as well as other monsters and the player.
        for(uint8_t y = 0; y < MAP_H; ++y) {
            for(uint8_t x = 0; x < MAP_W; ++x) {
                Position pos{x, y};
                if(blocked(x, y) || pos == game.player || monster_at(pos) != NONE) continue;
                if(pos != game.up && pos != game.down) { destination = pos; break; }
                if(destination.x == NONE) destination = pos;
            }
            if(destination.x != NONE && destination != game.up && destination != game.down) break;
        }
    }
    if(destination.x == NONE) return false;
    target.pos = destination;
    delay_pet_recall(index);
    return true;
}
// Placement work unwinds before wand feedback; traps use relocation alone.
bool teleport_monster(uint8_t index, bool wand)
{
    bool moved = relocate_monster(index);
    if(wand) {
        if(moved) {
            set_monster_effect(game.monsters[index], MON_CONFUSED, 8);
            monster_status(game.monsters[index], F("disappears!"));
        } else status(F("Nothing happens."));
    }
    return moved;
}

static bool in_wand_area(Position pos, Position center)
{
    return square_contains(center, pos, 1);
}

static void polymorph_monster(uint8_t index)
{
    Monster& target = game.monsters[index];
    if(target.type <= BAT || target.type >= LORD) {
        status(F("Nothing happens."));
        return;
    }
    target.state |= MON_AGGRO;
    monster_status(target, F("changes form!"));
    target.type = static_cast<uint8_t>(target.type +
        (target.type != ANGEL && roll(4) == 0 ? 1 : -1));
    // A newly polymorphed mimic is already revealed; its default appearance
    // is scroll. Other forms must not retain the old mimic's appearance bits.
    target.state &= static_cast<uint8_t>(~(MIMIC_APPEARANCE_MASK | MON_BLINDED));
    SIM_EVENT(sim::EventKind::MonsterChanged, index, target.type);
    target.hp = monster_max_health(target.type);
    target.stun = 0;
    target.effects[0] = target.effects[1] = 0;
}

static void dig_ray(int8_t dx, int8_t dy, bool powerful)
{
    for(uint8_t step = 1; step <= 6; ++step) {
        uint8_t lanes = powerful ? 3 : 1;
        for(uint8_t lane = 0; lane < lanes; ++lane) {
            int16_t side = powerful ? static_cast<int16_t>(lane) - 1 : 0;
            int16_t x = static_cast<int16_t>(game.player.x) + dx * step;
            int16_t y = static_cast<int16_t>(game.player.y) + dy * step;
            if(dx) y += side;
            else x += side;
            if(x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) continue;
            Position pos = {static_cast<uint8_t>(x), static_cast<uint8_t>(y)};
            carve(pos.x, pos.y);
            explore(pos);
            breach_door(pos);
        }
    }
}

static void resolve_wand_ray(uint8_t type, Position end, uint8_t hit,
                             bool powerful)
{
    if(type == WAND_DOMINATION && free_pet_slot() == NONE) return;
    if(powerful && (type == WAND_DOMINATION || type == WAND_TELEPORT || type == WAND_ICE ||
                    type == WAND_POLYMORPH)) {
        bool found = false;
        for(uint8_t i = 0; i < MONSTERS; ++i) {
            if(type == WAND_DOMINATION && free_pet_slot() == NONE) break;
            Monster& target = game.monsters[i];
            if(!target.type || !in_wand_area(target.pos, end) || (type == WAND_DOMINATION && friendly_slot(i))) continue;
            found = true;
            target.state |= MON_AGGRO;
            SIM_EVENT(sim::EventKind::PlayerAttack, i, target.type);
            if(type == WAND_DOMINATION) { tame_monster(i, TamingMethod::Wand); continue; }
            if(type == WAND_TELEPORT) teleport_monster(i);
            else if(type == WAND_POLYMORPH) polymorph_monster(i);
            else {
                set_monster_effect(target, MON_SLOWED, 15);
                monster_status(target, F("is frozen!"));
                damage_monster(i, static_cast<uint8_t>(8 + roll(8)), true);
                if(target.type) monster_status(target, F("slows down!"));
            }
        }
        if(!found) status(F("Nothing happens."));
        return;
    }
    if(hit == NONE) { status(F("Nothing happens.")); return; }
    Monster& target = game.monsters[hit];
    if(!target.type) return;
    target.state |= MON_AGGRO;
    SIM_EVENT(sim::EventKind::PlayerAttack, hit, target.type);
    switch(type) {
    case WAND_DOMINATION: tame_monster(hit, TamingMethod::Wand); break;
    case WAND_TELEPORT:
        teleport_monster(hit);
        break;
    case WAND_STRIKING:
        monster_status(target, F("is struck!"));
        damage_monster(hit, static_cast<uint8_t>(
            powerful ? 24 + roll(24) : 12 + roll(12)), true);
        break;
    case WAND_ICE:
        set_monster_effect(target, MON_SLOWED, 15);
        monster_status(target, F("is frozen!"));
        damage_monster(hit, static_cast<uint8_t>(8 + roll(8)), true);
        if(target.type) monster_status(target, F("slows down!"));
        break;
    case WAND_POLYMORPH:
        polymorph_monster(hit);
        break;
    default: break;
    }
    return;
}

static const int8_t PROGMEM wand_directions[] = {0, -1, 1, 0, 0, 1, -1, 0};

static void cursed_wand_effect(uint8_t type)
{
    switch(type) {
    case WAND_DOMINATION:
        if(amulet_bonus(AMULET_CLARITY)<=0) { game.confused=4; status(F("The wand clouds your thoughts!")); }
        else status(F("You resist the whisper."));
        break;
    case WAND_FORCE: {
        uint8_t direction = roll(4);
        force_player(wand_directions[direction * 2], wand_directions[direction * 2 + 1]);
        break;
    }
    case WAND_TELEPORT: teleport_player(); break;
    case WAND_DIGGING:
        status(F("The wand digs into you!"));
        player_take_magic_damage(static_cast<uint8_t>(12 + roll(12)), 12, CAUSE_WAND);
        break;
    case WAND_FIRE:
        animate_fire_burst(game.player);
        fire_burst_damage(game.player, true);
        break;
    case WAND_STRIKING:
        status(F("The wand strikes you!"));
        player_take_magic_damage(static_cast<uint8_t>(12 + roll(12)), 12, CAUSE_WAND);
        break;
    case WAND_ICE:
        status(F("The wand freezes you!"));
        game.slowed = static_cast<uint8_t>(8 + roll(8));
        player_take_magic_damage(static_cast<uint8_t>(8 + roll(8)), 8, CAUSE_WAND);
        break;
    case WAND_LIGHTNING:
        status(F("Lightning strikes you!"));
        player_take_magic_damage(static_cast<uint8_t>(8+roll(5)),8,CAUSE_WAND);
        break;
    case WAND_POLYMORPH:
        status(F("Your form twists!"));
        switch(roll(4)) {
        case 0: if(game.weakened < 3) ++game.weakened; break;
        case 1:
            if(amulet_bonus(AMULET_CLARITY) <= 0)
                game.confused = static_cast<uint8_t>(8 + roll(8));
            break;
        case 2: game.slowed = static_cast<uint8_t>(8 + roll(8)); break;
        case 3:
            if(amulet_bonus(AMULET_IRONBLOOD) <= 0)
                game.paralyzed = static_cast<uint8_t>(3 + roll(4));
            break;
        }
        break;
    default: break;
    }
}

__attribute__((noinline)) static void animate_all_wand_rays()
{
    uint8_t steps[4];
    for(uint8_t i = 0; i < 4; ++i)
        steps[i] = scan_ray(game.player, wand_directions[i * 2],
                            wand_directions[i * 2 + 1], 6).steps;
    animate_spreading_rays(game.player, steps);
}

__attribute__((noinline)) static void resolve_all_fire_rays(bool powerful)
{
    Position ends[4];
    for(uint8_t i = 0; i < 4; ++i)
        ends[i] = scan_ray(game.player, wand_directions[i * 2],
                           wand_directions[i * 2 + 1], 6).end;
    animate_fire_bursts(ends, 4, powerful);
    for(uint8_t i = 0; i < 4 && !session.ended; ++i)
        fire_burst_damage(ends[i], true, wand_fire_radius(powerful));
}

__attribute__((noinline)) static uint16_t resolve_all_force_rays(bool powerful)
{
    uint8_t hits[4];
    for(uint8_t i = 0; i < 4; ++i)
        hits[i] = scan_ray(game.player, wand_directions[i * 2], wand_directions[i * 2 + 1], 6).monster;
    uint16_t landings = 0;
    for(uint8_t i = 0; i < 4; ++i) {
        uint8_t hit = hits[i];
        if(hit == NONE || !game.monsters[hit].type) continue;
        SIM_EVENT(sim::EventKind::PlayerAttack, hit, game.monsters[hit].type);
        game.monsters[hit].state |= MON_AGGRO;
        if(force_monster_move(hit, wand_directions[i * 2], wand_directions[i * 2 + 1], powerful))
            landings |= uint16_t(1u << hit);
    }
    return landings;
}
__attribute__((noinline)) static void resolve_all_other_rays(uint8_t type, bool powerful)
{
    Position ends[4];
    uint8_t hits[4];
    for(uint8_t i = 0; i < 4; ++i) {
        RayResult ray = scan_ray(game.player, wand_directions[i * 2], wand_directions[i * 2 + 1], 6);
        ends[i] = ray.end;
        hits[i] = ray.monster;
    }
    for(uint8_t i = 0; i < 4 && !session.ended; ++i)
        resolve_wand_ray(type, ends[i], hits[i], powerful);
}

__attribute__((noinline)) static uint16_t single_wand_ray(
    uint8_t type, int8_t dx, int8_t dy, bool powerful)
{
    RayResult ray = scan_ray(game.player, dx, dy, 6);
    animate_ray(game.player, dx, dy, ray.steps);
    if(type == WAND_FIRE) {
        if(powerful) animate_fire_bursts(&ray.end, 1, true);
        else animate_fire_burst(ray.end);
        fire_burst_damage(ray.end, true, wand_fire_radius(powerful));
    } else if(type == WAND_FORCE && ray.monster != NONE) {
        uint8_t hit = ray.monster;
        SIM_EVENT(sim::EventKind::PlayerAttack, hit, game.monsters[hit].type);
        game.monsters[hit].state |= MON_AGGRO;
        return force_monster_move(hit, dx, dy, powerful) ? uint16_t(1u << hit) : 0;
    } else resolve_wand_ray(type, ray.end, ray.monster, powerful);
    return 0;
}

// Separate validation/identification, ray effects and turn resolution so their
// stack frames never overlap. Ray effects cannot change the firing wand.
__attribute__((noinline)) static bool prepare_wand(uint8_t slot, int8_t dx, int8_t dy)
{
    if(slot >= INVENTORY || game.paralyzed ||
       !is_wand(game.inventory[slot].type))
        return false;
    Item& item = game.inventory[slot];
    if(wand_needs_direction(item) &&
       ((dx == 0 && dy == 0) || (dx != 0 && dy != 0) ||
        dx < -1 || dx > 1 || dy < -1 || dy > 1))
        return false;
    if(item.type == WAND_DOMINATION && free_pet_slot() == NONE) { status(F("You already have four companions.")); return false; }
    if(!wand_charges(item)) {
        status(F("The wand has no charges."));
        return false;
    }
    uint8_t type = item.type;
    SIM_EVENT(sim::EventKind::ChargeUsed, slot, type);
    bool known = item_type_identified(type);
    bool individual = item_is_identified(item);
    status(F("You use"));
    status(Item{type, item.info}, '.');
    uint8_t remaining = static_cast<uint8_t>(wand_charges(item) - 1);
    set_wand_charges(item, remaining);
    identify_type(type);
    item.info |= ITEM_IDENTIFIED;
    if(!known || !individual) {
        status(F("It is"));
        status(Item{type, item.info}, '.');
    }
    return true;
}
__attribute__((noinline)) static uint16_t apply_wand_effect(uint8_t slot, int8_t dx, int8_t dy)
{
    const Item& item = game.inventory[slot];
    uint8_t type = item.type;
    WandModifier modifier = wand_modifier(item);
    bool spreading = wand_spreads(item);
    bool powerful = wand_powerful(item);
    if(modifier == WAND_CURSED) cursed_wand_effect(type);
    else {
        if(modifier == WAND_UNRELIABLE) {
            uint8_t direction = roll(4);
            dx = wand_directions[direction * 2];
            dy = wand_directions[direction * 2 + 1];
        }
        if(type == WAND_LIGHTNING) {
            uint16_t hit_mask=0;
            const LightningProfile PROGMEM* profile=powerful ? &LIGHTNING_POWERFUL : &LIGHTNING_WAND;
            if(spreading) {
                for(uint8_t i=0;i<4 && !session.ended;++i)
                    lightning_ray(wand_directions[i*2],wand_directions[i*2+1],profile,hit_mask);
            } else lightning_ray(dx,dy,profile,hit_mask);
            if(!hit_mask) status(F("Nothing happens."));
        } else if(type == WAND_DIGGING) {
            if(spreading) {
                for(uint8_t i = 0; i < 4; ++i)
                    dig_ray(wand_directions[i * 2],
                            wand_directions[i * 2 + 1], powerful);
            } else dig_ray(dx, dy, powerful);
            status(F("The stone gives way."));
        } else if(spreading) {
            animate_all_wand_rays();
            if(type == WAND_FIRE) resolve_all_fire_rays(powerful);
            else if(type == WAND_FORCE) return resolve_all_force_rays(powerful);
            else resolve_all_other_rays(type, powerful);
        } else return single_wand_ray(type, dx, dy, powerful);
    }
    return 0;
}
__attribute__((noinline)) static void finish_wand(uint8_t slot)
{
    Item& item = game.inventory[slot];
#if defined(ARDUROGUE2_SIM)
    uint8_t type = item.type;
#endif
    if(!wand_charges(item)) {
        SIM_EVENT(sim::EventKind::Consumed, NONE, type);
        item.type = NO_ITEM;
        status(F("The wand crumbles to dust."));
        if(session.repeat_slot == slot) session.repeat_slot = NONE;
    }
}
// Relic wands never misfire: death takes one foe, storms take all in view.
__attribute__((noinline)) static bool apply_relic_wand(uint8_t slot, int8_t dx, int8_t dy)
{
    Item& item = game.inventory[slot];
    const uint8_t type = item.type;
    if(game.paralyzed || !item_value(item) ||
       (type == WAND_DEATH && ((!dx && !dy) || (dx && dy)))) return false;
    status(F("You use"));
    status(item, '.');
    SIM_EVENT(sim::EventKind::ChargeUsed, slot, type);
    set_item_value(item, static_cast<uint8_t>(item_value(item) - 1));
    if(type == WAND_STORMS) strike_visible_monsters(type);
    else {
        RayResult ray = scan_ray(game.player, dx, dy, 6);
        animate_ray(game.player, dx, dy, ray.steps);
        if(ray.monster == NONE || friendly_slot(ray.monster)) status(F("Nothing happens."));
        else {
            Monster& target = game.monsters[ray.monster];
            SIM_EVENT(sim::EventKind::PlayerAttack, ray.monster, target.type);
            damage_monster(ray.monster, target.type == LORD ? RELIC_LORD_DAMAGE : 255, true);
        }
    }
    if(!item_value(item)) {
        status(F("The wand crumbles to dust."));
        destroy_inventory_item(slot);
    }
    return true;
}

__attribute__((noinline)) bool use_wand(uint8_t slot, int8_t dx, int8_t dy)
{
    if(studying()) return false;
    if(slot < INVENTORY && is_relic_wand(game.inventory[slot].type)) {
#if defined(ARDUROGUE2_SIM)
        sim::DamageScope relic_source(sim::Cause::Item, game.inventory[slot].type);
#endif
        if(!apply_relic_wand(slot, dx, dy)) return false;
        if(!session.ended) end_turn();
        return true;
    }
#if defined(ARDUROGUE2_SIM)
    sim::DamageScope damage_source(sim::Cause::Item, slot < INVENTORY ? game.inventory[slot].type : NO_ITEM);
#endif
    if(!prepare_wand(slot, dx, dy)) return false;
    uint16_t landings = apply_wand_effect(slot, dx, dy);
    for(uint8_t i = 0; i < MONSTERS; ++i)
        if(landings & (1u << i)) activate_monster_trap(i);
    finish_wand(slot);
    if(!session.ended) end_turn();
    return true;
}

DropDisposition drop_disposition(uint8_t slot)
{
    if(slot >= INVENTORY || game.paralyzed ||
       !inventory_item_removable(slot)) return DROP_INVALID;
    Item item = game.inventory[slot];
    uint16_t capacity = ground_capacity(item);
    if(stackable(item.type) && capacity >= item_value(item))
        return DROP_GROUND;
    if(reusable_ground_slot() != NONE) return DROP_GROUND;
    return capacity ? DROP_DISCARD_REST : DROP_DISCARD_ALL;
}

__attribute__((noinline)) static bool apply_drop(uint8_t slot, bool discard)
{
    if(slot >= INVENTORY || game.paralyzed)
        return false;
    Item& item = game.inventory[slot];
    if(item.type == YENDOR_AMULET) {
        status(F("You cannot drop")); status(item, '.');
        return false;
    }
    if(item.type == NO_ITEM)
        return false;
    if(item_is_equipped(slot) && item_is_cursed(item)) {
        status(F("The cursed item cannot be removed."));
        return false;
    }
    DropDisposition disposition = drop_disposition(slot);
    if(disposition == DROP_INVALID ||
       (disposition != DROP_GROUND && !discard)) return false;
    uint8_t ground_slot = reusable_ground_slot();
    Item dropped = item;
    uint8_t remaining = stackable(item.type)
        ? merge_ground(item, item_value(item)) : 1;
    if(remaining && ground_slot != NONE) {
        Item ground_item = stackable(item.type) ? clean_stack(item) : item;
        if(stackable(item.type)) set_item_value(ground_item, remaining);
        game.ground[ground_slot] = {game.player, ground_item};
    }
    bool became_visible = remove_equipment_slot(slot);
    if(session.repeat_slot == slot)
        session.repeat_slot = NONE;
    item.type = NO_ITEM;
    SIM_EVENT(sim::EventKind::Dropped, ground_slot, dropped.type,
              (stackable(dropped.type) ? item_value(dropped) : 1) -
              (ground_slot == NONE ? remaining : 0));
    SIM_EVENT(sim::EventKind::Discarded, NONE, dropped.type,
              ground_slot == NONE ? remaining : 0);
    if(disposition == DROP_GROUND || disposition == DROP_DISCARD_REST) {
        status(F("You dropped"));
        status(dropped, '.');
        if(disposition == DROP_DISCARD_REST)
            status(F("The rest is discarded."));
    } else {
        status(F("You discard"));
        status(dropped, '.');
    }
    if(became_visible) status(F("You become visible again."));
    return true;
}

bool drop_inventory(uint8_t slot, bool discard)
{
    if(studying()) return false;
    if(!apply_drop(slot, discard))
        return false;
    end_turn();
    return true;
}
} // namespace rogue
