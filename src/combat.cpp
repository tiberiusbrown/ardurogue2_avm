#include "spells.hpp"
#include "companions.hpp"
#include "game.hpp"
#include "features.hpp"
#include "game_internal.hpp"
#include "status.hpp"
#include "world.hpp"
#include "sim_hooks.hpp"

namespace rogue {

constexpr uint8_t screening_base(uint8_t selected, uint8_t original) {
#if defined(ARDUROGUE2_SIM)
    (void)selected; return original;
#else
    (void)original; return selected;
#endif
}
// Firmware precomputes selected later stats in flash. Native screening retains
// the original table and applies explicit same-executable controls at access.
constexpr uint8_t later_stat(uint8_t value, uint8_t percent) {
#if defined(ARDUROGUE2_SIM)
    (void)percent; return value;
#else
    return static_cast<uint8_t>((uint16_t(value) * percent + 99) / 100);
#endif
}
static const MonsterInfo PROGMEM monster_table[] = {
    {0, 0, 0, 0, 0, 0, 0},
    {MON_WANDERS, 1, 6, 8, 0, 1, 1},               // bat
    {MON_MEAN, 2, 3, 3, 0, 3, 2},                // snake
    {MON_MEAN | MON_POISON, 3, 3, 3, 0, 4, 3}, // rattlesnake
    {MON_MEAN | MON_OPENER, 3, 2, 2, 0, 6, 5}, // zombie
    {MON_MEAN | MON_OPENER, 5, 4, 4, 1, 10, 6}, // goblin
    {MON_MEAN | MON_NATURAL_INVIS | MON_OPENER | MON_SEE_INVIS,
        screening_base(PHANTOM_STRENGTH, 6), screening_base(PHANTOM_DEXTERITY, 4),
        4, 1, screening_base(PHANTOM_HEALTH, 12), 7}, // phantom
    {MON_MEAN | MON_OPENER, later_stat(7, LATE_STRENGTH_PERCENT), 4, 4, 2, later_stat(16, LATE_HEALTH_PERCENT), 8}, // orc
    {MON_MEAN | MON_PARALYZE_HIT, later_stat(5, LATE_STRENGTH_PERCENT), 4, 4, 0, later_stat(12, LATE_HEALTH_PERCENT), 9}, // tarantula
    {MON_MEAN | MON_OPENER, later_stat(8, LATE_STRENGTH_PERCENT), 4, 4, 1, later_stat(20, LATE_HEALTH_PERCENT), 11}, // hobgoblin
    {MON_MEAN | MON_NOMOVE, later_stat(7, LATE_STRENGTH_PERCENT), 4, 4, 2, later_stat(20, LATE_HEALTH_PERCENT), 11}, // mimic
    {MON_MEAN | MON_CONFUSE_HIT | MON_OPENER | MON_SEE_INVIS,
        later_stat(9, LATE_STRENGTH_PERCENT), 4, 4, 2, later_stat(24, LATE_HEALTH_PERCENT), 14},                    // incubus
    {MON_MEAN | MON_REGENS | MON_OPENER, later_stat(9, LATE_STRENGTH_PERCENT), 3, 3, 3, later_stat(32, LATE_HEALTH_PERCENT), 18}, // troll
    {MON_MEAN, later_stat(7, LATE_STRENGTH_PERCENT), 6, 6, 1, later_stat(24, LATE_HEALTH_PERCENT), 18},            // griffin
    {MON_MEAN | MON_FIRE_BREATH, later_stat(12, LATE_STRENGTH_PERCENT), 4, 4, 5, later_stat(48, LATE_HEALTH_PERCENT), 25}, // dragon
    {MON_MEAN | MON_CONFUSE_HIT | MON_PARALYZE_HIT |
         MON_OPENER | MON_SEE_INVIS, later_stat(10, LATE_STRENGTH_PERCENT), 6, 6, 2, later_stat(24, LATE_HEALTH_PERCENT), 35}, // angel
    {MON_MEAN | MON_REGENS | MON_POISON | MON_CONFUSE_HIT |
         MON_PARALYZE_HIT | MON_SEE_INVIS, later_stat(16, LATE_STRENGTH_PERCENT), 6, 8, 5, later_stat(112, LATE_HEALTH_PERCENT), 90} // Lord
    ,{MON_SEE_INVIS, 4, 5, 3, 1, 14, 0}, // hound
    {MON_POISON, 4, 4, 4, 1, 18, 0}, // spider
    {MON_SEE_INVIS, 3, 4, 4, 0, 10, 0}, // wisp
    {MON_OPENER, 7, 3, 7, 4, 36, 0}, // golem
    {MON_WANDERS, DOG_STRENGTH, DOG_DEXTERITY, DOG_SPEED, DOG_ARMOR, DOG_HEALTH, DOG_XP} // dog
};

static_assert(sizeof(monster_table) == MONSTER_TYPES * sizeof(MonsterInfo), "monster roster/table disagree");

MonsterInfo monster_info(uint8_t type)
{
    MonsterInfo info = {};
    if(type < MONSTER_TYPES)
        memcpy_P(&info, &monster_table[type], sizeof(info));
#if defined(ARDUROGUE2_SIM)
    info.strength = monster_strength(type); info.dexterity = monster_dexterity(type);
    info.speed = monster_speed(type); info.armor = monster_armor(type); info.health = monster_health(type);
#endif
    return info;
}

// Require a compact flash read. Otherwise LTO turns individual flag tests into
// separate 32-bit species masks and expensive variable shifts.
uint16_t monster_flags(uint8_t type)
{
    const volatile uint16_t PROGMEM* flags = &monster_table[type < MONSTER_TYPES ? type : 0].flags;
    return *flags;
}

uint8_t monster_strength(uint8_t type)
{
    uint8_t value = type < MONSTER_TYPES ? monster_table[type].strength : 0;
    if(type == PHANTOM) return BALANCE_VALUE("phantom-strength", PHANTOM_STRENGTH);
    if(type == DOG) return BALANCE_VALUE("dog-strength", DOG_STRENGTH);
#if defined(ARDUROGUE2_SIM)
    if(type >= ORC && type <= LORD) value = static_cast<uint8_t>((value * BALANCE_VALUE("late-strength-percent", LATE_STRENGTH_PERCENT) + 99) / 100);
    if(game.has_amulet) value = static_cast<uint8_t>((value * BALANCE_VALUE("ascent-strength-percent", 100) + 99) / 100);
#endif
    return value;
}

uint8_t monster_dexterity(uint8_t type)
{
    uint8_t value = type < MONSTER_TYPES ? monster_table[type].dexterity : 0;
    if(type == PHANTOM) return BALANCE_VALUE("phantom-dexterity", PHANTOM_DEXTERITY);
    if(type == DOG) return BALANCE_VALUE("dog-dexterity", DOG_DEXTERITY);
#if defined(ARDUROGUE2_SIM)
    if(type >= ORC && type <= LORD) value = static_cast<uint8_t>((value * BALANCE_VALUE("late-dexterity-percent", 100) + 99) / 100);
#endif
    return value;
}

uint8_t monster_speed(uint8_t type)
{
    uint8_t value = type < MONSTER_TYPES ? monster_table[type].speed : 0;
    if(type == PHANTOM) return BALANCE_VALUE("phantom-speed", value);
    if(type == DOG) return BALANCE_VALUE("dog-speed", DOG_SPEED);
    return value;
}

uint8_t monster_armor(uint8_t type)
{
    uint8_t value = type < MONSTER_TYPES ? monster_table[type].armor : 0;
    if(type == PHANTOM) return BALANCE_VALUE("phantom-armor", value);
    if(type == DOG) return BALANCE_VALUE("dog-armor", DOG_ARMOR);
    return value;
}

uint8_t monster_health(uint8_t type)
{
    uint8_t value = type < MONSTER_TYPES ? monster_table[type].health : 0;
    if(type == PHANTOM) return BALANCE_VALUE("phantom-health", PHANTOM_HEALTH);
    if(type == DOG) return BALANCE_VALUE("dog-health", DOG_HEALTH);
#if defined(ARDUROGUE2_SIM)
    if(type >= ORC && type <= LORD) value = static_cast<uint8_t>((value * BALANCE_VALUE("late-health-percent", LATE_HEALTH_PERCENT) + 99) / 100);
#endif
    return value;
}

uint8_t monster_max_health(uint8_t type)
{
    uint8_t health = monster_health(type);
    if(!game.has_amulet) return health;
    uint8_t floor = BALANCE_VALUE("ascent-min-health", ASCENT_MIN_HEALTH);
    return health < floor ? floor : health;
}

uint8_t monster_xp(uint8_t type)
{
    return type < MONSTER_TYPES ? monster_table[type].xp : 0;
}

// Passive monsters wait until something attacks them: wandering bats and dogs,
// and mimics that remain disguised. Companions neither approach nor strike them.
bool monster_passive(const Monster& monster)
{
    return !(monster.state & MON_AGGRO) &&
        ((monster_flags(monster.type) & MON_WANDERS) != 0 || monster.type == MIMIC);
}

uint8_t monster_effect(const Monster& monster, MonsterEffect effect)
{
    uint8_t packed = monster.effects[effect >> 1];
    return effect & 1 ? packed >> 4 : packed & 0x0f;
}

void set_monster_effect(Monster& monster, MonsterEffect effect,
                               uint8_t duration)
{
    if(effect == MON_CONFUSED) monster.state &= static_cast<uint8_t>(~MON_BLINDED);
    if(duration > 15) duration = 15;
    uint8_t& packed = monster.effects[effect >> 1];
    if(effect & 1)
        packed = static_cast<uint8_t>((packed & 0x0f) | (duration << 4));
    else
        packed = static_cast<uint8_t>((packed & 0xf0) | duration);
}

void blind_monster(Monster& monster, uint8_t duration)
{
    set_monster_effect(monster, MON_CONFUSED, duration);
    if(duration) monster.state |= MON_BLINDED;
}

void monster_status(const Monster& monster,
                           const char PROGMEM* message)
{
    status_capitalize();
    status(monster);
    status(message);
}

__attribute__((noinline)) static void age_monster_effects(Monster& monster)
{
    if(!monster.effects[0] && !(monster.effects[1] & 0x0f)) return;
    for(uint8_t i = MON_CONFUSED; i <= MON_INVISIBLE; ++i) {
        auto effect = static_cast<MonsterEffect>(i);
        uint8_t duration = monster_effect(monster, effect);
        if(duration) {
            bool blinded = effect == MON_CONFUSED && (monster.state & MON_BLINDED);
            set_monster_effect(monster, effect, static_cast<uint8_t>(duration - 1));
            if(blinded && duration > 1) monster.state |= MON_BLINDED;
            if(duration == 1) {
                switch(effect) {
                case MON_CONFUSED:
                    monster_status(monster, blinded ? F("can see again.") : F("is no longer confused."));
                    break;
                case MON_SLOWED:
                    monster_status(monster, F("moves normally again."));
                    break;
                case MON_INVISIBLE:
                    if(!(monster_flags(monster.type) & MON_NATURAL_INVIS))
                        monster_status(monster, F("becomes visible again."));
                    break;
                default: break;
                }
            }
        }
    }
}

static uint8_t distance(Position a, Position b)
{
    uint8_t dx = a.x > b.x ? a.x - b.x : b.x - a.x;
    uint8_t dy = a.y > b.y ? a.y - b.y : b.y - a.y;
    return dx + dy;
}

uint8_t monster_at(Position pos)
{
    uint16_t key;
    __builtin_memcpy(&key, &pos, sizeof key);
    for(uint8_t i = 0; i < MONSTERS; ++i) {
        uint16_t cell;
        __builtin_memcpy(&cell, &game.monsters[i].pos, sizeof cell);
        if(cell == key && game.monsters[i].type)
            return i;
    }
    return NONE;
}


void hurt_player(uint8_t damage, uint8_t cause)
{
    if(!game.hp) return;
    SIM_EVENT(sim::EventKind::PlayerDamage, NONE, 0,
              damage < game.hp ? damage : game.hp);
    game.hp = damage >= game.hp ? 0 : static_cast<uint8_t>(game.hp - damage);
    if(!game.hp) {
        uint8_t slot = game.amulet_slot;
        if(slot < INVENTORY && game.inventory[slot].type == AMULET_PHOENIX_HEART &&
           !item_is_cursed(game.inventory[slot])) {
            Item heart = game.inventory[slot];
            identify_type(heart.type);
            destroy_inventory_item(slot); // Consume before restoring life or resolving another event.
            game.hp = player_max_hp();
            status_capitalize(); status(heart); status(F("revives you!"));
        } else finish(cause);
    }
}

uint8_t equipped_type(uint8_t slot)
{
    return slot < INVENTORY ? game.inventory[slot].type : static_cast<uint8_t>(NO_ITEM);
}

// A fixed modifier of one worn item, inverted by its curse as listed.
int8_t gear_bonus(uint8_t slot, uint8_t type, int8_t blessed, int8_t cursed)
{
    if(equipped_type(slot) != type) return 0;
    return item_is_cursed(game.inventory[slot]) ? cursed : blessed;
}

uint8_t player_strength()
{
    int16_t value = static_cast<int16_t>(game.strength) +
        ring_bonus(RING_STRENGTH) + gear_bonus(game.helm_slot, HORNED_HELM, 2, -2) -
        game.weakened;
    if(value < 1) value = 1;
    if(value > 255) value = 255;
    return static_cast<uint8_t>(value);
}

uint8_t player_dexterity()
{
    return clamp_combat_stat(static_cast<int16_t>(game.dexterity) +
                             ring_bonus(RING_DEXTERITY));
}

static uint8_t aim_experience()
{
    return game.level ? (game.level - 1) / 3 : 0;
}

uint8_t player_accuracy()
{
    return clamp_combat_stat(static_cast<int16_t>(player_dexterity()) +
                             aim_experience() + ring_bonus(RING_ATTACK));
}

uint8_t player_ranged_accuracy()
{
    return clamp_combat_stat(static_cast<int16_t>(player_accuracy()) +
                             artifact_ring_bonus(RING_HUNT, 8, -6));
}

__attribute__((noinline)) uint8_t player_dodge()
{
    int16_t value = player_dexterity() + gear_bonus(game.boots_slot, WINGED_BOOTS, 0, -3);
    const uint8_t slots[] = {game.armor_slot, game.offhand_slot, game.helm_slot, game.boots_slot};
    for(uint8_t slot : slots)
        if(slot < INVENTORY) value += gear_definition(game.inventory[slot].type).dodge;
    return clamp_combat_stat(value);
}

__attribute__((noinline)) uint8_t player_defense()
{
    int16_t value = ring_bonus(RING_PROTECTION) + weapon_parry(equipped_type(game.weapon_slot));
    const uint8_t slots[] = {game.armor_slot, game.offhand_slot, game.helm_slot, game.boots_slot};
    for(uint8_t slot : slots) {
        if(slot >= INVENTORY) continue;
        const Item& item = game.inventory[slot];
        value += gear_definition(item.type).defense + equipment_enchant(item);
    }
    return value < 0 ? 0 : value > 255 ? 255 : static_cast<uint8_t>(value);
}

void player_take_magic_damage(uint8_t damage, uint8_t power, uint8_t cause)
{
    if(damage)
        hurt_player(magic_damage_after_save(damage,
            magic_save(game.magic_resistance, power)), cause);
}

// Positive immunity wins even when another equipped item is vulnerable.
int8_t player_fire_effect()
{
    if(game.fire_resistance) return 1;
    bool vulnerable = false;
    if(game.armor_slot < INVENTORY && game.inventory[game.armor_slot].type == DRAGONHIDE) {
        if(!item_is_cursed(game.inventory[game.armor_slot])) return 1;
        vulnerable = true;
    }
    for(uint8_t slot : game.ring_slots) {
        if(slot >= INVENTORY) continue;
        const Item& item = game.inventory[slot];
        if(item.type != RING_FIRE_IMMUNITY || !item_value(item)) continue;
        if(!item_is_cursed(item)) return 1;
        vulnerable = true;
    }
    return vulnerable ? -1 : 0;
}

void player_take_fire_damage(uint8_t damage, uint8_t power, uint8_t cause)
{
    int8_t fire = player_fire_effect();
    if(fire > 0) {
        status(F("The flames do not affect you."));
        return;
    }
    if(fire < 0) damage = saturating_double(damage);
    player_take_magic_damage(damage, power, cause);
}

static void leave_yendor(const Monster& monster)
{
    if(monster.type == LORD) {
        game.ground[yendor_ground_slot()] = {monster.pos, {YENDOR_AMULET, 1}};
        SIM_EVENT(sim::EventKind::GeneratedItem, yendor_ground_slot(), YENDOR_AMULET);
    }
}

void damage_monster(uint8_t index, uint8_t damage, bool player_attack)
{
    if(index >= MONSTERS) return;
    Monster& target = game.monsters[index];
    if(!target.type) return;
    if(friendly_slot(index)) {
        SIM_EVENT(sim::EventKind::PetDamage, index, game.monsters[index].type, damage < game.monsters[index].hp ? damage : game.monsters[index].hp, player_attack);
        if(game.monsters[index].type && damage >= game.monsters[index].hp) {
            SIM_EVENT(sim::EventKind::PetDied, index, game.monsters[index].type);
            monster_status(game.monsters[index], F("dies!"));
        }
    }
    SIM_EVENT(sim::EventKind::MonsterDamage, index, target.type,
              damage < target.hp ? damage : target.hp, player_attack);
    if(player_attack) target.state |= MON_AGGRO;
    if(damage >= target.hp) {
        if(player_attack) defeat_monster(index);
        else {
            SIM_EVENT(sim::EventKind::MonsterKilled, index, target.type);
            leave_yendor(target);
            target.type = NO_MONSTER;
            target.state &= static_cast<uint8_t>(~MON_BLINDED);
            set_monster_effect(target, MON_CONFUSED, 0);
        }
    } else
        target.hp = static_cast<uint8_t>(target.hp - damage);
}

__attribute__((noinline)) static void fire_burst_monsters(Position center, bool player_attack,
                       uint8_t radius, uint8_t minimum, uint8_t spread)
{
    for(uint8_t i = 0; i < MONSTERS; ++i) {
        Monster& target = game.monsters[i];
        if(!target.type || !square_contains(center, target.pos, radius))
            continue;
        if(target.type == DRAGON) {
            if(player_attack) monster_status(target, F("ignores the flames!"));
            continue;
        }
#if defined(ARDUROGUE2_SIM)
        if(player_attack) SIM_EVENT(sim::EventKind::PlayerAttack, i, target.type);
#endif
        uint8_t damage = static_cast<uint8_t>(minimum + (spread ? roll(spread) : 0));
        if(player_attack) monster_status(target, F("is burned!"));
        damage_monster(i, damage, player_attack);
    }
}

// Monster iteration unwinds before potentially lethal player damage/status paging.
void fire_burst_damage(Position center, bool player_attack, uint8_t radius,
                       uint8_t minimum, uint8_t spread)
{
    fire_burst_monsters(center, player_attack, radius, minimum, spread);
    if(player_attack && square_contains(center, game.player, radius)) {
        // Preserve the surrounding item scope for player-caused explosions.
        uint8_t damage = static_cast<uint8_t>(minimum + (spread ? roll(spread) : 0));
        uint8_t old_hp = game.hp;
        player_take_fire_damage(damage, 8, CAUSE_OWN_FIRE);
        if(game.hp < old_hp)
            status(F("You are caught in the flames!"));
    }
}

__attribute__((noinline)) static bool fire_line_clear(const Monster& monster)
{
    int8_t dx = monster.pos.x == game.player.x ? 0 :
        monster.pos.x < game.player.x ? 1 : -1;
    int8_t dy = monster.pos.y == game.player.y ? 0 :
        monster.pos.y < game.player.y ? 1 : -1;
    if(dx && dy)
        return false;
    uint8_t range = distance(monster.pos, game.player);
    if(!range || range > 5)
        return false;
    RayResult ray = scan_ray(monster.pos, dx, dy, range);
    return ray.steps == range && ray.monster == NONE && !ray.blocker;
}

__attribute__((always_inline)) static inline uint8_t monster_step(Monster& monster, Position next, uint8_t door, uint16_t flags, bool attack) {
    if(wall_at(next.x,next.y) || (door!=NONE && !door_open(door)) || next==game.player) return 0;
    uint8_t occupant=monster_at(next);
    if(friendly_slot(occupant) && attack && (!monster_effect(game.monsters[occupant],MON_INVISIBLE) || (flags & MON_SEE_INVIS)))
        return static_cast<uint8_t>(16+occupant);
    if(occupant==NONE) { monster.pos=next; return 3; }
    return 0;
}

// Movement's coordinate and door temporaries are not live during fire animation.
__attribute__((noinline)) static uint8_t move_monster(
    Monster& monster, uint16_t flags, bool afraid, bool confused,
    bool pursuing, uint8_t range)
{
    int8_t dx = 0, dy = 0;
    if(afraid) {
        dx = monster.pos.x < game.player.x ? -1 : monster.pos.x > game.player.x ? 1 : 0;
        dy = monster.pos.y < game.player.y ? -1 : monster.pos.y > game.player.y ? 1 : 0;
        if(!dx && !dy) dx = roll(2) ? 1 : -1;
    } else if(confused || !pursuing || range > 8) {
        uint8_t direction = roll(4);
        dx = direction == 0 ? 1 : direction == 1 ? -1 : 0;
        dy = direction == 2 ? 1 : direction == 3 ? -1 : 0;
    } else {
        dx = monster.pos.x < game.player.x ? 1 : monster.pos.x > game.player.x ? -1 : 0;
        dy = monster.pos.y < game.player.y ? 1 : monster.pos.y > game.player.y ? -1 : 0;
    }
    uint8_t nx = static_cast<uint8_t>(monster.pos.x + dx);
    uint8_t ny = static_cast<uint8_t>(monster.pos.y + dy);
    // Opening either door still precedes movement, with horizontal priority.
    // Reuse the indices in movement checks rather than searching via blocked().
    uint8_t xdoor = dx && nx < MAP_W ? door_at({nx, monster.pos.y}) : NONE;
    if((flags & MON_OPENER) && xdoor != NONE && !door_open(xdoor)) {
        open_door(xdoor);
        return false;
    }
    uint8_t ydoor = dy && ny < MAP_H ? door_at({monster.pos.x, ny}) : NONE;
    if((flags & MON_OPENER) && ydoor != NONE && !door_open(ydoor)) {
        open_door(ydoor);
        return false;
    }
    if(dx) {
        uint8_t action=monster_step(monster,{nx,monster.pos.y},xdoor,flags,pursuing && !afraid && !confused);
        if(action) return action;
    }
    if(dy) return monster_step(monster,{monster.pos.x,ny},ydoor,flags,pursuing && !afraid && !confused);
    return 0;
}

__attribute__((noinline)) static uint8_t force_monster_path(
    uint8_t index, int8_t dx, int8_t dy, bool powerful)
{
    Monster& target = game.monsters[index];
    RayResult path = scan_ray(target.pos, dx, dy, powerful ? 16 : 8);
    target.pos = path.monster != NONE ? path.before : path.end;
    return path.monster != NONE ? path.monster : path.blocker ? MONSTERS : NONE;
}

__attribute__((noinline)) bool force_monster_move(uint8_t index, int8_t dx, int8_t dy, bool powerful)
{
    if(index >= MONSTERS || !game.monsters[index].type) return false;
    Monster& target = game.monsters[index];
    Position origin = target.pos;
    monster_status(target, F("is blasted back!"));
    uint8_t collision = force_monster_path(index, dx, dy, powerful);
    delay_pet_recall(index);
    uint8_t stun = powerful ? 8 : 4;
    if(collision < MONSTERS) {
        monster_status(target, F("crashes into"));
        status(game.monsters[collision], '!');
        target.stun = stun;
        game.monsters[collision].stun = stun;
    } else if(collision == MONSTERS) {
        monster_status(target, F("hits a wall!"));
        target.stun = stun;
    }
    return target.pos != origin;
}

void force_monster(uint8_t index, int8_t dx, int8_t dy, bool powerful)
{
    if(force_monster_move(index, dx, dy, powerful)) activate_monster_trap(index);
}

void force_player(int8_t dx, int8_t dy)
{
    RayResult path = scan_ray(game.player, dx, dy, 8);
    Position origin = game.player;
    game.player = path.monster != NONE ? path.before : path.end;
    if(path.blocker || path.monster != NONE) {
        if(amulet_bonus(AMULET_IRONBLOOD) <= 0 && game.paralyzed < 4)
            game.paralyzed = 4;
        if(path.monster != NONE && game.monsters[path.monster].stun < 4)
            game.monsters[path.monster].stun = 4;
        status(F("You crash into an obstacle!"));
    } else status(F("You are blasted back!"));
    if(game.player != origin) session.forced_entry = true;
}

// Resolve breath after the movement/decision frame unwinds. Item-aware
// resurrection messages can page and redraw, so keep this damage path shallow.
__attribute__((noinline)) static void monster_fire(uint8_t index)
{
    Monster& monster = game.monsters[index];
    uint8_t range = distance(monster.pos, game.player);
    status_capitalize();
    status(monster);
    status(F("breathes fire!"));
    int8_t dx = monster.pos.x == game.player.x ? 0 :
        monster.pos.x < game.player.x ? 1 : -1;
    int8_t dy = monster.pos.y == game.player.y ? 0 :
        monster.pos.y < game.player.y ? 1 : -1;
    animate_ray(monster.pos, dx, dy, range);
    animate_fire_burst(game.player);
    uint8_t damage = static_cast<uint8_t>(6 + roll(8));
    SIM_EVENT(sim::EventKind::MonsterAttack, index, monster.type);
    SIM_EVENT(sim::EventKind::Special, index, monster.type, 1,
              static_cast<uint8_t>(sim::Special::Fire));
#if defined(ARDUROGUE2_SIM)
    sim::DamageScope fire_source(sim::Cause::Fire, monster.type);
#endif
    SIM_EVENT(sim::EventKind::MonsterHit, index, monster.type);
    player_take_fire_damage(damage, 12, monster.type);
    fire_burst_damage(game.player, false);
}

// Melee effects run after the action decision frame has unwound, like breath.
__attribute__((noinline)) static bool monster_melee(uint8_t index)
{
    Monster& monster = game.monsters[index];
    MonsterInfo info = monster_info(monster.type);
    bool melee_damage = false;
#if defined(ARDUROGUE2_SIM)
    sim::DamageScope damage_source(sim::Cause::Monster, monster.type);
#endif
    SIM_EVENT(sim::EventKind::MonsterAttack, index, monster.type);
    if(physical_attack_hits(info.dexterity, player_dodge())) {
        SIM_EVENT(sim::EventKind::MonsterHit, index, monster.type);
        uint8_t strength = info.strength;
        if(game.has_amulet) {
            uint8_t enraged = BALANCE_VALUE("ascent-min-strength", ASCENT_MIN_STRENGTH);
            if(strength < enraged) strength = enraged;
        }
        uint8_t raw = static_cast<uint8_t>(strength + roll(3));
        if(monster_effect(monster, MON_WEAKENED))
            raw = static_cast<uint8_t>((raw + 1) / 2);
        uint8_t damage = physical_damage_after_defense(raw, player_defense());
        melee_damage = damage && game.hp;
        hurt_player(damage, monster.type);
        status_capitalize();
        status(monster);
        status(F("hits you!"));
        if(info.flags & MON_VAMPIRE) {
            game.vamp_drain = static_cast<uint8_t>(game.vamp_drain + 3);
            if(game.vamp_drain >= game.max_hp)
                game.vamp_drain = static_cast<uint8_t>(game.max_hp - 1);
            if(game.hp > player_max_hp())
                game.hp = player_max_hp();
            uint8_t maximum = info.health;
            uint16_t healed = static_cast<uint16_t>(monster.hp) + 3;
            monster.hp = healed > maximum ? maximum :
                static_cast<uint8_t>(healed);
            status(F("Your life force drains away!"));
        }
        if(!session.ended && (info.flags & MON_CONFUSE_HIT) &&
           roll(4) == 0 && !game.confused &&
           amulet_bonus(AMULET_CLARITY) <= 0) {
            game.confused = static_cast<uint8_t>(4 + roll(4));
            SIM_EVENT(sim::EventKind::Special, index, monster.type, 1,
                      static_cast<uint8_t>(sim::Special::Confusion));
            status(F("You feel confused."));
        }
        if(!session.ended && (info.flags & MON_POISON) &&
           roll(4) == 0 && !game.weakened) {
            game.weakened = 1;
            SIM_EVENT(sim::EventKind::Special, index, monster.type, 1,
                      static_cast<uint8_t>(sim::Special::Poison));
            status(F("You feel weaker."));
        }
        if(!session.ended && (info.flags & MON_PARALYZE_HIT) &&
           roll(4) == 0 && !game.paralyzed &&
           amulet_bonus(AMULET_IRONBLOOD) <= 0) {
            game.paralyzed = static_cast<uint8_t>(3 + roll(4));
            SIM_EVENT(sim::EventKind::Special, index, monster.type, 1,
                      static_cast<uint8_t>(sim::Special::Paralysis));
            status(F("You are paralyzed!"));
        }

    }
    return melee_damage;
}

__attribute__((noinline)) bool monster_detects_player(const Monster& monster, uint16_t flags)
{
    // The beasts that serve as companions hunt whoever carries the amulet.
    const bool hunter = game.has_amulet && monster.type >= HOUND && monster.type <= GOLEM;
    if((!(flags & MON_MEAN) && !hunter) || (flags & MON_NOMOVE) ||
       (player_is_invisible() && !(flags & MON_SEE_INVIS))) return false;
    uint8_t illumination=player_light_radius();
    // Blindness hides the player's view; it does not extinguish worn sources.
    if(game.blindness) {
#if defined(ARDUROGUE2_SIM)
        if(sim::full_light()) illumination=6;
        else
#endif
        {
            int16_t light=1+artifact_ring_bonus(RING_ILLUMINATION,2,-1)+helm_light_bonus();
            if(game.offhand_slot<INVENTORY) {
                auto item=game.inventory[game.offhand_slot];
                if(item.type==GLOWING_ORB || (is_fueled_light(item.type) && item.info)) light+=light_bonus(item.type);
            }
            if(game.amulet_slot<INVENTORY && game.inventory[game.amulet_slot].type==AMULET_BRILLIANCE)
                light+=item_is_cursed(game.inventory[game.amulet_slot]) ? -1 : 3;
            illumination=light<0 ? 0 : light>6 ? 6 : uint8_t(light);
        }
    }
    uint8_t radius = static_cast<uint8_t>(illumination + 1);
    if(equipped_type(game.boots_slot) == SOFT_BOOTS) radius = radius > 2 ? radius - 2 : 0;
    if(radius < 2) radius = 2;
    // Supernatural sensing and major late enemies retain useful dark awareness.
    uint8_t minimum = monster.type == LORD ? 6 : monster.type == DRAGON ? 4 :
        monster.type == PHANTOM ? 3 : 2;
    if(radius < minimum) radius = minimum;
    int16_t x = game.player.x, y = game.player.y;
    int16_t dx = monster.pos.x > x ? monster.pos.x - x : x - monster.pos.x;
    int16_t dy = monster.pos.y > y ? monster.pos.y - y : y - monster.pos.y;
    if(dx * dx + dy * dy > radius * radius) return false;
    // One bounded ray for an unalerted enemy, never a whole visibility scan.
    int16_t sx = x < monster.pos.x ? 1 : -1;
    int16_t sy = y < monster.pos.y ? 1 : -1;
    int16_t error = dx - dy;
    while(x != monster.pos.x || y != monster.pos.y) {
        int16_t twice = 2 * error;
        if(twice > -dy) { error -= dy; x += sx; }
        if(twice < dx) { error += dx; y += sy; }
        if(blocked(x, y)) return false;
    }
    return true;
}

__attribute__((noinline)) static uint8_t advance_monster_action(uint8_t index)
{
    Monster& monster = game.monsters[index];
    if(!monster.type)
        return false;
    if(friendly_slot(index)) return pet_action(index);
#if defined(ARDUROGUE2_SIM)
    sim::DamageScope damage_source(sim::Cause::Monster, monster.type);
#endif
    uint16_t flags = monster_flags(monster.type);
    bool confused = monster_effect(monster, MON_CONFUSED) != 0;
    bool afraid = (monster.state & MON_AFRAID) != 0;
    if(afraid && roll(32) == 0)
        monster.state &= static_cast<uint8_t>(~MON_AFRAID);
    if(monster.stun) {
        --monster.stun;
        if(!monster.stun)
            monster_status(monster, F("can move again."));
    } else if(!(flags & MON_NOMOVE) || (monster.state & MON_AGGRO)) {
        uint8_t range = distance(monster.pos, game.player);
        bool pursuing;
#if defined(ARDUROGUE2_SIM)
        if(!sim::light_awareness()) pursuing = (flags & MON_MEAN) || (monster.state & MON_AGGRO);
        else
#endif
        {
            if(!(monster.state & MON_AGGRO) && monster_detects_player(monster, flags))
                monster.state |= MON_AGGRO;
            pursuing = (monster.state & MON_AGGRO) != 0;
        }
        if(player_is_invisible() && !(flags & MON_SEE_INVIS))
            pursuing = false;
        if(pursuing) SIM_EVENT(sim::EventKind::MonsterAware, index, monster.type, range, player_light_radius());
        if(!afraid && pursuing && !confused && (flags & MON_FIRE_BREATH) &&
           fire_line_clear(monster) && roll(3) == 0) {
            return 2;
        } else if(!afraid && pursuing && !confused && (flags & MON_FIRE_BREATH) &&
                  pet_fire_target(index) != NONE && !roll(3)) {
            return static_cast<uint8_t>(48 + pet_fire_target(index));
        } else if(range == 1 && pursuing && !confused && !afraid) {
            return 4;
        } else if(afraid || confused || (pursuing && range <= 8) ||
                  ((flags & MON_WANDERS) && !(monster.state & MON_AGGRO)) ||
                  roll(4) == 0) {
            // Passive wanderers (bats and dogs) try one random direction each turn,
            // as in ArduRogue. Movement rejects occupied tiles, including the player's.
            return move_monster(monster, flags, afraid, confused, pursuing, range);
        }
    }
    return 0;
}

__attribute__((noinline)) static void finish_monster_turn(uint8_t index)
{
    Monster& monster = game.monsters[index];
    if(!monster.type) return;
    uint8_t maximum = (monster.type == TROLL || monster.type == LORD) ? monster_max_health(monster.type) : 0;
    if(monster.hp < maximum && roll(8) == 0) {
        uint16_t healed = static_cast<uint16_t>(monster.hp) + 3;
        monster.hp = healed > maximum ? maximum :
            static_cast<uint8_t>(healed);
    }
    if(monster.effects[0] || (monster.effects[1] & 0x0f)) age_monster_effects(monster);
}

// Unwind movement/status temporaries before a turn-free player attack. This
// preserves hit status processing and keeps retaliation inside the AVM stack.
// Regeneration and effect aging follow retaliation only if the attacker survives.
__attribute__((noinline)) static void retaliate_ring(uint8_t index, uint8_t slot)
{
    if(!game.monsters[index].type || slot >= INVENTORY || game.inventory[slot].type != RING_REPRISAL) return;
    bool cursed = item_is_cursed(game.inventory[slot]);
    if(roll(cursed ? 4 : 2)) return;
    if(cursed) {
#if defined(ARDUROGUE2_SIM)
        sim::DamageScope recoil_source(sim::Cause::Item, RING_REPRISAL);
#endif
        hurt_player(1, CAUSE_CURSED_RING);
        status(F("Your cursed ring bites you!"));
    } else attack_monster(index);
}
__attribute__((noinline)) static bool retaliate_monster(uint8_t index)
{
    if(session.ended || !game.hp) return false;
    bool equipped = (game.ring_slots[0] < INVENTORY && game.inventory[game.ring_slots[0]].type == RING_REPRISAL) ||
                    (game.ring_slots[1] < INVENTORY && game.inventory[game.ring_slots[1]].type == RING_REPRISAL);
    if(!equipped) return false;
    retaliate_ring(index, game.ring_slots[0]);
    if(!session.ended) retaliate_ring(index, game.ring_slots[1]);
    return true;
}

// Only monsters present when the turn began are eligible. Clear killed slots
// before any summoning phase can reuse them; no identity state is saved.
__attribute__((noinline)) static uint16_t living_monsters()
{
    uint16_t mask = 0;
    for(uint8_t i = 0; i < MONSTERS; ++i)
        if(game.monsters[i].type) mask |= uint16_t(1u << i);
    return mask;
}
static void enemy_turn(uint8_t player_speed)
{
    uint16_t eligible = living_monsters();
    uint16_t actor_bit = 1;
    for(uint8_t i = 0; i < MONSTERS && !session.ended; ++i, actor_bit <<= 1) {
        if(!(eligible & actor_bit) || !game.monsters[i].type) continue;
        uint8_t speed = monster_speed(game.monsters[i].type);
        if(monster_effect(game.monsters[i], MON_SLOWED)) speed = static_cast<uint8_t>(speed * 2);
        if(!speed) speed = 1;
        if(friendly_slot(i)) begin_pet_turn(i);
        uint8_t budget = player_speed;
        while(budget >= speed && !session.ended && (eligible & actor_bit) && game.monsters[i].type) {
            uint8_t action = advance_monster_action(i);
            if(action >= 48) { creature_fire(i, static_cast<uint8_t>(action & 15)); eligible &= living_monsters(); }
            else if(action >= 16) { creature_attack(i, static_cast<uint8_t>(action & 15), action >= 32); if(!game.monsters[action & 15].type) eligible &= static_cast<uint16_t>(~(1u << (action & 15))); }
            else if(action == 3) activate_monster_trap(i);
            else if(action == 2) { monster_fire(i); eligible &= living_monsters(); }
            else if(action == 4) {
                if(monster_melee(i) && retaliate_monster(i)) eligible &= living_monsters();
            }
            if(!game.monsters[i].type) eligible &= static_cast<uint16_t>(~actor_bit);
            if(session.forced_entry) {
                resolve_forced_entry();
                eligible &= living_monsters();
            }
            if(eligible & actor_bit) finish_monster_turn(i);
            budget = static_cast<uint8_t>(budget - speed);
        }
        if(budget && !session.ended && (eligible & actor_bit) && game.monsters[i].type && roll(speed) < budget) {
            uint8_t action = advance_monster_action(i);
            if(action >= 48) { creature_fire(i, static_cast<uint8_t>(action & 15)); eligible &= living_monsters(); }
            else if(action >= 16) { creature_attack(i, static_cast<uint8_t>(action & 15), action >= 32); if(!game.monsters[action & 15].type) eligible &= static_cast<uint16_t>(~(1u << (action & 15))); }
            else if(action == 3) activate_monster_trap(i);
            else if(action == 2) { monster_fire(i); eligible &= living_monsters(); }
            else if(action == 4) {
                if(monster_melee(i) && retaliate_monster(i)) eligible &= living_monsters();
            }
            if(!game.monsters[i].type) eligible &= static_cast<uint16_t>(~actor_bit);
            if(session.forced_entry) {
                resolve_forced_entry();
                eligible &= living_monsters();
            }
            if(eligible & actor_bit) finish_monster_turn(i);
        }
        if(friendly_slot(i)) end_pet_turn();
    }
}

uint8_t player_speed_cost()
{
    int16_t cost = static_cast<int16_t>(game.speed) - amulet_bonus(AMULET_SPEED) -
        gear_bonus(game.boots_slot, SPEED_BOOTS, 1, -1);
    if(game.amulet_slot < INVENTORY &&
       (game.inventory[game.amulet_slot].type == AMULET_PHOENIX_HEART ||
        game.inventory[game.amulet_slot].type == AMULET_HEART_OF_GIANT) &&
       !item_is_cursed(game.inventory[game.amulet_slot])) cost -= 2;
    if(game.armor_slot < INVENTORY && game.inventory[game.armor_slot].type == TITAN_PLATE)
        cost += item_is_cursed(game.inventory[game.armor_slot]) ? 4 : 0;
    if(game.slowed) cost *= 2;
    // Equipment first, slowing doubles that cost, then Haste subtracts one.
    if(game.haste) --cost;
    return static_cast<uint8_t>(cost < 1 ? 1 : cost > 255 ? 255 : cost);
}

__attribute__((noinline)) static void age_player_effects()
{
    if(game.haste && !--game.haste) {
        SIM_EVENT(sim::EventKind::PlayerEffectExpired, NONE, POTION_HASTE);
        status(F("You are no longer hasted."));
    }
    if(game.levitation && !--game.levitation) {
        SIM_EVENT(sim::EventKind::PlayerEffectExpired, NONE, POTION_LEVITATION);
        status(F("You settle back to the floor."));
    }
    if(game.fire_resistance && !--game.fire_resistance) {
        SIM_EVENT(sim::EventKind::PlayerEffectExpired, NONE, POTION_FIRE_RESISTANCE);
        status(F("Your fire resistance fades."));
    }
    if(game.see_invisible && !--game.see_invisible) {
        SIM_EVENT(sim::EventKind::SeeInvisibleExpired);
        status(F("Your potion sight fades."));
    }
    if(game.blindness && !--game.blindness) status(F("You can see again."));
    if(game.confused && !--game.confused)
        status(F("You are no longer confused."));
    if(game.paralyzed && !--game.paralyzed)
        status(F("You can move again."));
    if(game.slowed && !--game.slowed)
        status(F("You are no longer slowed."));
    if(game.invisible && !--game.invisible && !player_is_invisible())
        status(F("You become visible again."));
    if(amulet_bonus(AMULET_REGENERATION) > 0 &&
       game.hp < player_max_hp() && roll(20) == 0) {
        heal_player(1);
        SIM_EVENT(sim::EventKind::AmuletHealthRegenerated);
#if defined(ARDUROGUE2_SIM)
        if(!BALANCE_VALUE("silent-regeneration", 1)) status(F("Your amulet restores a little health."));
#endif
    }
    // The clock persists across stairs and save/resume. Full health and
    // starvation forfeit this tick; recovery consumes no random draw.
    uint8_t regeneration = BALANCE_VALUE("natural-regen-interval", NATURAL_REGENERATION_INTERVAL);
    if(regeneration && game.turns % regeneration == 0 && game.hunger &&
       !session.ended && game.hp && game.hp < player_max_hp()) {
        heal_player(1);
    }
    if(!game.confused && amulet_bonus(AMULET_CLARITY) < 0 && roll(64) == 0) {
        game.confused = static_cast<uint8_t>(4 + roll(4));
        status(F("Your cursed amulet confuses you."));
    }
    if(!game.paralyzed && amulet_bonus(AMULET_IRONBLOOD) < 0 &&
       roll(64) == 0) {
        game.paralyzed = static_cast<uint8_t>(3 + roll(4));
        status(F("Your cursed amulet paralyzes you."));
    }
}

void end_turn()
{
    resolve_forced_entry();
    if(session.ended) return;
    SIM_EVENT(sim::EventKind::Turn);
    uint8_t player_speed = player_speed_cost();
    ++game.turns;
    burn_offhand_fuel();
    int8_t sustenance = ring_bonus(RING_SUSTENANCE);
    bool hunger_tick = sustenance > 0 ? game.turns % 6 == 0 :
        sustenance < 0 ? game.turns % 3 != 2 : game.turns % 3 == 0;
    if(hunger_tick && game.hunger && --game.hunger == STUDY_HUNGRY - 1)
        status(F("You are hungry."));
    if(game.hunger == 0 && game.turns % 4 == 0) {
#if defined(ARDUROGUE2_SIM)
        sim::DamageScope damage_source(sim::Cause::Starvation);
#endif
        status(F("You are starving!"));
        hurt_player(1, CAUSE_STARVATION);
        if(session.ended) return;
    }
    age_pet_leashes();
    begin_door_lookup();
    begin_feature_lookup();
    enemy_turn(player_speed);
    recover_pets();
    end_feature_lookup();
    end_door_lookup();
    session.pet_trail = game.player;
    age_player_effects();
    regenerate_mana();
}

void defeat_monster(uint8_t index)
{
    if(index >= MONSTERS || !game.monsters[index].type) return;
    Monster& target = game.monsters[index];
    SIM_EVENT(sim::EventKind::MonsterKilled, index, target.type);
    leave_yendor(target);
    bool summoned = friendly_slot(index) || (target.state & MON_SUMMONED) != 0;
    uint8_t xp = summoned ? 0 : monster_xp(target.type);
    if(!summoned) game.score += static_cast<uint16_t>(5 + xp * 3);
    status(F("You defeat"));
    status(target, '.');
    target.type = NO_MONSTER;
    target.state &= static_cast<uint8_t>(~MON_BLINDED);
    set_monster_effect(target, MON_CONFUSED, 0);
    if(xp) gain_xp(xp);
}

// Compute rolls in a shallow frame; none of these temporaries survive messages,
// resurrection, splash or knockback. Zero is a miss; the low byte is damage.
constexpr uint16_t MELEE_HIT = 0x100, MELEE_KNOCKBACK = 0x200, MELEE_TWICE = 0x400;
__attribute__((noinline)) static uint16_t melee_damage(uint8_t index, uint8_t type)
{
    const Monster& target = game.monsters[index];
    const uint8_t aim = player_accuracy(), dodge = monster_dexterity(target.type);
    const uint8_t defense = weapon_crushes(type) ? 0 : monster_armor(target.type);
    const WeaponDefinition weapon = weapon_definition(type);
    const int8_t enchant = type ? equipment_enchant(game.inventory[game.weapon_slot]) : 0;
    uint16_t total = 0;
    uint8_t hits = 0;
    for(uint8_t strike = weapon_strikes_twice(type) ? 2 : 1; strike; --strike) {
        if(!physical_attack_hits(aim, dodge)) continue;
        ++hits;
        total += physical_damage_after_defense(physical_raw_damage(weapon_damage_roll(
            weapon.minimum_damage, weapon.maximum_damage), player_strength(), enchant), defense);
    }
    if(!hits) return 0;
    uint16_t result = MELEE_HIT | (total > 255 ? 255 : total);
    if(hits > 1) result |= MELEE_TWICE;
    if(type == HAMMER_OF_RUIN && !roll(3)) result |= MELEE_KNOCKBACK;
    return result;
}

// The two-handed sword also strikes every other hostile monster beside you.
__attribute__((noinline)) static void sweep_attack(uint8_t primary, uint8_t type)
{
    for(uint8_t i = 0; i < HOSTILE_MONSTERS && !session.ended; ++i) {
        Monster& other = game.monsters[i];
        if(i == primary || !other.type || distance(game.player, other.pos) != 1 ||
           monster_passive(other)) continue;
        uint16_t result = melee_damage(i, type);
        if(!result) continue;
        SIM_EVENT(sim::EventKind::PlayerAttack, i, other.type);
        other.state |= MON_AGGRO;
        status(F("Your sweep hits"));
        status(other, '.');
        damage_monster(i, static_cast<uint8_t>(result), true);
    }
}

__attribute__((noinline)) static bool apply_monster_attack(uint8_t index)
{
    if(index >= MONSTERS || !game.monsters[index].type || !game.hp || session.ended) return false;
    Monster& target = game.monsters[index];
    SIM_EVENT(sim::EventKind::PlayerAttack, index, target.type);
    target.state |= MON_AGGRO;
    bool armed = game.weapon_slot < INVENTORY &&
        is_weapon(game.inventory[game.weapon_slot].type);
    uint8_t slot = game.weapon_slot;
    uint8_t type = armed ? game.inventory[slot].type : static_cast<uint8_t>(NO_ITEM);
    bool cursed = armed && item_is_cursed(game.inventory[slot]);
    Position origin = target.pos;
    int8_t dx = origin.x == game.player.x ? 0 : origin.x > game.player.x ? 1 : -1;
    int8_t dy = origin.y == game.player.y ? 0 : origin.y > game.player.y ? 1 : -1;
    uint16_t result = melee_damage(index, type);
    bool moved = false;
    if(!result) {
        status(F("You miss"));
        status(target, '.');
    } else {
        damage_monster(index, static_cast<uint8_t>(result), true);
        if(target.type) {
            status(F("You hit"));
            if(result & MELEE_TWICE) {
                status(target);
                status(F("twice."));
            } else status(target, '.');
            if(result & MELEE_KNOCKBACK) moved = force_monster_move(index, dx, dy);
        }
    }
    if(weapon_sweeps(type)) sweep_attack(index, type);
    if(!result) return false;
    // Primary resolution, splash/monster knockback, life drain, then weapon costs.
    // Splash bypasses melee resolution, so it cannot recurse into weapon effects.
    if(type == STORMBRINGER) {
        for(uint8_t i = 0; i < MONSTERS; ++i) {
            const Monster& other = game.monsters[i];
            if(i == index || !other.type || !other.hp || distance(origin, other.pos) != 1) continue;
            uint8_t splash = physical_damage_after_defense(static_cast<uint8_t>(3 + roll(4)),
                monster_armor(other.type));
            SIM_EVENT(sim::EventKind::PlayerAttack, i, other.type);
            damage_monster(i, splash, true);
        }
    }
    int8_t vampire_bonus = amulet_bonus(AMULET_VAMPIRE);
    if(vampire_bonus > 0 && game.hp < player_max_hp()) {
        heal_player(1);
        status(F("Your amulet drains a little life."));
    } else if(vampire_bonus < 0) {
#if defined(ARDUROGUE2_SIM)
        sim::DamageScope damage_source(sim::Cause::Item, AMULET_VAMPIRE);
#endif
        hurt_player(1, CAUSE_CURSED_AMULET);
        status(F("Your amulet drains your life."));
    }
#if defined(ARDUROGUE2_SIM)
    sim::DamageScope weapon_source(sim::Cause::Item, type);
#endif
    if(type == STORMBRINGER && (cursed || roll(16) == 0)) {
        hurt_player(cursed ? static_cast<uint8_t>(1 + roll(2)) : 1, CAUSE_STORMBRINGER);
        status_capitalize(); status_bare(game.inventory[slot]); status(F("drinks your life!"));
    } else if(type == GLASS_SWORD) {
        bool shattered = cursed ? roll(16) == 0 :
            static_cast<uint8_t>(next_random(game.random_state)) == 0;
        if(shattered) {
            Item sword = game.inventory[slot];
            destroy_inventory_item(slot);
            status_capitalize(); status(sword); status(F("shatters!"));
        }
    } else if(type == HAMMER_OF_RUIN && cursed && !session.ended && roll(4) == 0) {
        force_player(-dx, -dy);
    }
    return moved;
}

void attack_monster(uint8_t index)
{
    if(apply_monster_attack(index)) activate_monster_trap(index);
}

// Resolve movement and combat before entering the deeper enemy-turn stack.
// A hostile dog is never struck; its slot is reported for the feeding prompt.
__attribute__((noinline)) static bool apply_move(int8_t dx, int8_t dy, uint8_t& bumped_dog)
{
    if(game.paralyzed) {
        status(F("You cannot move!"));
        return true;
    }
    bool confused_direction = game.confused && roll(2) == 0;
    if(confused_direction) {
        uint8_t direction = roll(4);
        dx = direction == 0 ? 1 : direction == 1 ? -1 : 0;
        dy = direction == 2 ? 1 : direction == 3 ? -1 : 0;
    }
    int16_t x = static_cast<int16_t>(game.player.x) + dx;
    int16_t y = static_cast<int16_t>(game.player.y) + dy;
    if(wall_at(x, y)) {
        status(F("A wall blocks your way."));
        return confused_direction;
    }
    Position destination = {static_cast<uint8_t>(x), static_cast<uint8_t>(y)};
    uint8_t door = door_at(destination);
    if(door != NONE && !door_open(door)) {
        open_door(door);
        status(F("You open the door."));
        return true;
    }
    uint8_t monster = monster_at(destination);
    if(monster != NONE) {
        if(friendly_slot(monster)) {
            game.monsters[monster].pos = game.player;
            game.player = destination;
            activate_monster_trap(monster);
            return !session.ended;
        }
        // A passive dog is offered food instead of being struck. The yes/no answer
        // resolves after this move frame unwinds. A provoked dog fights normally.
        if(game.monsters[monster].type == DOG && monster_passive(game.monsters[monster])) {
            bumped_dog = monster;
            return false;
        }
        attack_monster(monster);
        return !session.ended;
    }
    // A spear strikes a foe two squares ahead instead of stepping toward it.
    if(weapon_reaches(equipped_type(game.weapon_slot)) && !wall_at(x + dx, y + dy)) {
        Position beyond = {static_cast<uint8_t>(x + dx), static_cast<uint8_t>(y + dy)};
        uint8_t target = monster_at(beyond);
        if(target != NONE && !friendly_slot(target) && !monster_passive(game.monsters[target]) &&
           player_can_see_monster(target)) {
            attack_monster(target);
            return !session.ended;
        }
    }
    game.player = destination;
    return true;
}

uint8_t begin_player_move(int8_t dx, int8_t dy)
{
    if(studying()) return NONE;
    if(session.pending_move || session.ended) return NONE;
    Position origin = game.player;
    uint8_t bumped_dog = NONE;
    if(!apply_move(dx, dy, bumped_dog)) return bumped_dog;
    if(game.player != origin) session.pet_trail = origin;
    bool forced = session.forced_entry;
    resolve_forced_entry();
    session.pending_feature = NONE;
    if(!forced && game.player != origin && item_at(game.player) != NONE &&
       feature_at(game.player) != NONE) {
        session.pending_pickups = session.pending_move = true;
        return NONE;
    }
    if(!forced && game.player != origin) activate_entry_feature(feature_at(game.player));
    if(session.ended) return NONE;
    if(session.pending_feature != NONE) session.pending_move = true;
    else end_turn();
    return NONE;
}

void move_player(int8_t dx, int8_t dy)
{
    begin_player_move(dx, dy);
    complete_ground_pickups();
    complete_player_move();
}

void apply_monster_potion(uint8_t type, uint8_t index)
{
    if(index >= MONSTERS || !game.monsters[index].type) return;
    // Player-only potions leave even aggression/attack telemetry unchanged.
    if(type == POTION_SEE_INVISIBLE || type == POTION_LEVITATION ||
       type == POTION_FIRE_RESISTANCE || type == POTION_MANA_RESTORATION) { status(F("It has no effect.")); return; }
    if(type == POTION_FRIENDSHIP) { tame_monster(index, TamingMethod::Potion); return; }
    Monster& target = game.monsters[index];
    SIM_EVENT(sim::EventKind::PlayerAttack, index, target.type);
    target.state |= MON_AGGRO;
    uint8_t maximum = monster_max_health(target.type);
    switch(type) {
    case POTION_EXTRA_HEALING: {
        uint16_t hp = static_cast<uint16_t>(target.hp) + extra_healing_amount(maximum);
        target.hp = hp > maximum ? maximum : static_cast<uint8_t>(hp);
        set_monster_effect(target, MON_CONFUSED, 0);
        set_monster_effect(target, MON_SLOWED, 0);
        monster_status(target, F("looks healthier."));
        break;
    }
    case POTION_RESTORE_VITALITY:
        set_monster_effect(target, MON_WEAKENED, 0);
        monster_status(target, F("regains its strength."));
        break;
    case POTION_HASTE:
        set_monster_effect(target, MON_SLOWED, 0);
        monster_status(target, F("is no longer slowed."));
        break;
    case POTION_HEALING: {
        uint8_t old_hp = target.hp;
        bool was_weakened = monster_effect(target, MON_WEAKENED) != 0;
        uint8_t healed = static_cast<uint8_t>(maximum / 4 +
            roll(static_cast<uint8_t>(maximum / 2 + 1)));
        uint16_t hp = static_cast<uint16_t>(target.hp) + healed;
        target.hp = hp > maximum ? maximum : static_cast<uint8_t>(hp);
        set_monster_effect(target, MON_WEAKENED, 0);
        if(target.hp > old_hp)
            monster_status(target, F("looks healthier."));
        if(was_weakened)
            monster_status(target, F("regains its strength."));
        break;
    }
    case POTION_STRENGTH:
        if(monster_effect(target, MON_WEAKENED))
            monster_status(target, F("regains its strength."));
        else
            status(F("It has no effect."));
        set_monster_effect(target, MON_WEAKENED, 0);
        break;
    case POTION_HARMING: {
        uint8_t base = static_cast<uint8_t>(maximum / 8 + 1);
        uint8_t damage = static_cast<uint8_t>(base + roll(base * 2));
        if(damage > 10) damage = 10;
        damage_monster(index, damage, true);
        if(target.type) monster_status(target, F("is hurt!"));
        break;
    }
    case POTION_POISON:
        if(!monster_effect(target, MON_WEAKENED))
            monster_status(target, F("grows weaker."));
        set_monster_effect(target, MON_WEAKENED, 15);
        break;
    case POTION_BLINDNESS:
        blind_monster(target, static_cast<uint8_t>(8 + roll(8)));
        monster_status(target, F("is blinded!"));
        break;
    case POTION_CONFUSION:
        if(!monster_effect(target, MON_CONFUSED) || (target.state & MON_BLINDED))
            monster_status(target, F("becomes confused."));
        set_monster_effect(target, MON_CONFUSED,
                           static_cast<uint8_t>(8 + roll(8)));
        break;
    case POTION_PARALYSIS:
        if(!target.stun)
            monster_status(target, F("is paralyzed!"));
        target.stun = static_cast<uint8_t>(3 + roll(4));
        break;
    case POTION_SLOWING:
        if(!monster_effect(target, MON_SLOWED))
            monster_status(target, F("slows down."));
        set_monster_effect(target, MON_SLOWED,
                           static_cast<uint8_t>(8 + roll(8)));
        break;
    case POTION_INVISIBILITY:
        if(!monster_effect(target, MON_INVISIBLE) &&
           !(monster_flags(target.type) & MON_NATURAL_INVIS))
            monster_status(target, F("vanishes."));
        set_monster_effect(target, MON_INVISIBLE,
                           static_cast<uint8_t>(12 + roll(4)));
        break;
    case POTION_DEXTERITY:
    case POTION_EXPERIENCE:
        status(F("It has no effect."));
        break;
    default:
        break;
    }
}

} // namespace rogue
