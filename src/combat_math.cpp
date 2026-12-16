#include "combat_math.hpp"

namespace rogue {

// The only dependency of the combat arithmetic is the existing seeded RNG.
uint8_t roll(uint8_t limit);

uint8_t clamp_combat_stat(int16_t value)
{
    if(value < 0) return 0;
    if(value > MAX_PHYSICAL_STAT) return MAX_PHYSICAL_STAT;
    return static_cast<uint8_t>(value);
}

uint8_t hit_percent(uint8_t aim, uint8_t dodge)
{
    int16_t percent = BASE_HIT_PERCENT + HIT_PERCENT_PER_POINT *
        (static_cast<int16_t>(clamp_combat_stat(aim)) - clamp_combat_stat(dodge));
    return percent < MIN_HIT_PERCENT ? MIN_HIT_PERCENT :
        percent > MAX_HIT_PERCENT ? MAX_HIT_PERCENT : static_cast<uint8_t>(percent);
}

bool physical_attack_hits(uint8_t aim, uint8_t dodge)
{
    return roll(100) < hit_percent(aim, dodge);
}

int8_t strength_damage_bonus(uint8_t strength)
{
    if(strength <= 2) return -2;
    if(strength <= 4) return -1;
    if(strength <= 6) return 0;
    if(strength <= 8) return 1;
    if(strength <= 10) return 2;
    return 3;
}

uint8_t weapon_damage_roll(uint8_t minimum, uint8_t maximum)
{
    if(minimum >= maximum) return maximum;
    return static_cast<uint8_t>(minimum + roll(static_cast<uint8_t>(maximum - minimum + 1)));
}

uint8_t physical_raw_damage(uint8_t weapon_roll, uint8_t strength, int8_t enchant)
{
    int16_t damage = static_cast<int16_t>(weapon_roll) +
        strength_damage_bonus(strength) + enchant;
    if(damage < 1) return 1;
    if(damage > 255) return 255;
    return static_cast<uint8_t>(damage);
}

uint8_t physical_damage_after_defense(uint8_t raw, uint8_t defense)
{
    return raw > defense ? static_cast<uint8_t>(raw - defense) : 1;
}

bool magic_save(uint8_t resistance, uint8_t power)
{
    // Each side caps at 127: sum + 1 is at most 255 and never zero.
    if(resistance > 127) resistance = 127;
    if(power > 127) power = 127;
    return roll(static_cast<uint8_t>(resistance + power + 1u)) < resistance;
}

uint8_t magic_damage_after_save(uint8_t damage, bool saved)
{
    return saved ? static_cast<uint8_t>(damage / 2 + damage % 2) : damage;
}

uint8_t saturating_double(uint8_t value)
{
    return value > 127 ? 255 : static_cast<uint8_t>(value * 2u);
}

} // namespace rogue
