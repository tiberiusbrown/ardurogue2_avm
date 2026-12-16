#pragma once

#include <stdint.h>

namespace rogue {

constexpr uint8_t MAX_PHYSICAL_STAT = 84;
// Enchantment is a flat bonus to weapon damage or to Defense.
constexpr int8_t MAX_EQUIPMENT_ENCHANT = 3;
constexpr uint8_t UNARMED_MIN_DAMAGE = 1, UNARMED_MAX_DAMAGE = 3;
// Equal Aim and Dodge hit this often; each point of difference is five percent.
constexpr uint8_t BASE_HIT_PERCENT = 75, HIT_PERCENT_PER_POINT = 5;
constexpr uint8_t MIN_HIT_PERCENT = 25, MAX_HIT_PERCENT = 95;
uint8_t clamp_combat_stat(int16_t value);
uint8_t hit_percent(uint8_t aim, uint8_t dodge);
bool physical_attack_hits(uint8_t aim, uint8_t dodge);
int8_t strength_damage_bonus(uint8_t strength);
// A uniform roll of the listed damage.
uint8_t weapon_damage_roll(uint8_t minimum, uint8_t maximum);
// Roll plus enchantment plus strength, at least one.
uint8_t physical_raw_damage(uint8_t weapon_roll, uint8_t strength, int8_t enchant = 0);
// Defense is subtracted from each hit, which always deals at least one.
uint8_t physical_damage_after_defense(uint8_t raw, uint8_t defense);
bool magic_save(uint8_t resistance, uint8_t power);
uint8_t magic_damage_after_save(uint8_t damage, bool saved);
uint8_t saturating_double(uint8_t value);

} // namespace rogue
