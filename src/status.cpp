#include "spells.hpp"
#include <avm.h>
#include "app_state.hpp"
#include "game.hpp"
#include "render.hpp"
#include "status.hpp"
#include "status_advances.hpp"
#include "world.hpp"
#include <stdio.h>
#include <string.h>

using namespace rogue;

namespace {

static uint8_t status_x = 67, status_y = 28;

bool has_status_message() { return status_x != 67 || status_y != 28; }

int16_t status_character_width(char c)
{
#if defined(__AVM__)
    // main.cpp fixes the gameplay font to BR5D. Read its public x-advance
    // table instead of invoking the text renderer just to measure one word.
    return STATUS_ADVANCES[static_cast<uint8_t>(c)];
#else
    char word[2] = {c, 0};
    return avm_draw_text(128, 0, word).x - 128;
#endif
}

static char pending_suffix = 0;
static bool pending_capitalize = false;

void status_next_line(uint8_t& x, uint8_t& y)
{
    x = 67;
    y = static_cast<uint8_t>(y + 7);
    if(y <= 56)
        return;
    restore_play_render();
    int16_t more_width = avm_draw_text_P(128, 0, F("[more]")).x - 128;
    avm_draw_text_P(static_cast<int16_t>(128 - more_width), 63, F("[more]"));
    avm_display(false);
    // A that initiated this turn must be released before it can advance a page.
    while(avm_buttons() & AVM_BUTTON_A)
        avm_idle();
    while(!(avm_buttons() & AVM_BUTTON_A))
        avm_idle();
    ui.previous_buttons = avm_buttons();
    ui.held_direction = 0;
    status_clear();
    x = 67;
    y = 28;
}

char capitalized(char c)
{
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

// RAM words copy natively; program-space words need the explicit *_P copy.
static void copy_status_text(char* dst, const char* src, uint8_t count)
{
    memcpy(dst, src, count);
}

#if defined(__AVM__)
static void copy_status_text(char* dst, const char AVM_PROGMEM* src, uint8_t count)
{
    memcpy_P(dst, src, count);
}
#endif

// Cache each character once, especially for program-space strings. Scratch
// belongs to these shallow helpers and is gone before status paging redraws.
template<typename Pointer>
__attribute__((noinline)) int16_t status_word_width(Pointer word, bool capitalize, char suffix, uint16_t& length)
{
    Pointer start = word;
    char c = *word;
    int16_t width = status_character_width(capitalize ? capitalized(c) : c);
    while((c = *++word) && c != ' ') width += status_character_width(c);
    length = static_cast<uint16_t>(word - start);
    if(suffix) width += status_character_width(suffix);
    return width;
}

#if defined(__AVM__)
// Flash reads are slow one character at a time, so program-space words are
// copied once and measured by the text renderer in one call. A word too long
// for the buffer is measured in place.
__attribute__((noinline)) int16_t status_word_width(const char AVM_PROGMEM* word, bool capitalize,
                                                    char suffix, uint16_t& length)
{
    char copy[18];
    constexpr uint8_t LONGEST = sizeof copy - 2; // room for the suffix and NUL
    strncpy_P(copy, word, LONGEST + 1);
    uint8_t n = 0;
    while(n <= LONGEST && copy[n] && copy[n] != ' ') ++n;
    if(n > LONGEST)
        return status_word_width<const char AVM_PROGMEM*>(word, capitalize, suffix, length);
    length = n;
    if(capitalize) copy[0] = capitalized(copy[0]);
    copy[n] = suffix;
    copy[n + 1] = 0;
    return static_cast<int16_t>(avm_text_width(copy));
}
#endif

template<typename Pointer>
__attribute__((noinline)) Pointer draw_status_word(Pointer word, bool capitalize,
                                                  char suffix, uint8_t& x, uint8_t y, uint16_t length)
{
    char buf[25];
    Pointer scan = word;
    while(length) {
        uint8_t count = length > 24 ? 24 : static_cast<uint8_t>(length);
        // Width measurement already found the word boundary. The native copy
        // preserves RAM/program address spaces and avoids a second VM scan.
        copy_status_text(buf, scan, count);
        buf[count] = 0;
        if(capitalize && scan == word) buf[0] = capitalized(buf[0]);
        x = static_cast<uint8_t>(avm_draw_text(x, y, buf).x);
        scan += count;
        length -= count;
    }
    if(suffix) {
        buf[0] = suffix; buf[1] = 0;
        x = static_cast<uint8_t>(avm_draw_text(x, y, buf).x);
    }
    return scan;
}

// Pointer retains its address space: RAM loads for AS0, program loads for AS1.
template<typename Pointer>
Pointer stream_status_word(Pointer word)
{
    uint8_t x = status_x, y = status_y;
    bool capitalize = pending_capitalize;
    char suffix = pending_suffix;
    while(*word == ' ') ++word;
    if(!*word) return nullptr;
    if(study_status_output()) status_clear();

    uint16_t length;
    int16_t width = status_word_width(word, capitalize, suffix, length);
    if(x != 67) {
        int16_t space_width = status_character_width(' ');
        width += space_width;
        if(x + width > 128) status_next_line(x, y);
        else x = static_cast<uint8_t>(x + space_width);
    }

    ui.repeat_suppressed = true;
    Pointer scan = draw_status_word(word, capitalize, suffix, x, y, length);
    status_x = x;
    status_y = y;
    pending_capitalize = false;
    pending_suffix = 0;
    while(*scan == ' ') ++scan;
    return *scan ? scan : nullptr;
}

// A phrase suffix belongs to its last lexical word, including multiword names.
void status_final_words(const char AVM_PROGMEM* words, char suffix)
{
    while(*words == ' ') ++words;
    while(*words) {
#if defined(__AVM__)
        const char AVM_PROGMEM* next = strchr_P(words, ' ');
#else
        const char* next = strchr(words, ' ');
#endif
        if(next) while(*next == ' ') ++next;
        if(!next || !*next) status_suffix(suffix);
        words = status_word(words);
        if(!words) return;
    }
}

void status_formatted_number(uint8_t value, char sign)
{
    // At most '+255' or '-255', followed by NUL.
    char buf[5];
    snprintf_P(buf, sizeof buf, sign ? F("%+d") : F("%d"),
             sign == '-' ? -static_cast<int>(value) : static_cast<int>(value));
    status_word(buf);
}


void status_entity(const Monster& monster, char punctuation = 0)
{
    if(can_see(monster.pos) && player_can_see_monster(monster)) {
        status_words(F("the"));
        status_final_words(monster_name(monster.type), punctuation);
    } else status_final_words(F("something"), punctuation);
}

static const char PROGMEM* const PROGMEM potion_effect_names[] = {
    F("healing"), F("confusion"), F("poison"), F("harming"),
    F("strength"), F("dexterity"), F("paralysis"), F("slowing"),
    F("experience"), F("invisibility"), F("blindness"), F("see invisible"),
    F("extra healing"), F("restore vitality"), F("haste"), F("levitation"), F("fire resistance"), F("fire"), F("mana restoration"), F("friendship")
};
static const char PROGMEM* const PROGMEM potion_color_names[] = {
    F("red"), F("clear"), F("orange"), F("green"), F("blue"),
    F("white"), F("yellow"), F("violet"), F("black"), F("pink"), F("brown"), F("silver"),
    F("amber"), F("cyan"), F("golden"), F("crimson"), F("indigo"), F("turquoise"), F("lavender"), F("peach")
};
static const char PROGMEM* const PROGMEM ring_names[] = {
    F("see invisible"), F("strength"), F("dexterity"), F("protection"),
    F("fire immunity"), F("attack"), F("sustenance"), F("Invisibility"),
    F("Reprisal"), F("the Hunt"), F("illumination")
};
static const char PROGMEM* const PROGMEM amulet_names[] = {
    F("speed"), F("clarity"), F("conservation"), F("regeneration"),
    F("the vampire"), F("ironblood"), F("vitality"), F("wisdom"),
    F("Phoenix Heart"), F("Heart of the Giant"), F("brilliance"), F("meditation")
};
static const char PROGMEM* const PROGMEM scroll_names[] = {
    F("identify"), F("enchanting"), F("remove curse"),
    F("teleportation"), F("magic mapping"), F("fear"),
    F("torment"), F("mass confusion"), F("mass poison"), F("hold monster"),
    F("detect traps"), F("summoning"), F("mass teleportation"), F("fire"), F("detect objects"), F("taming")
};
static const char PROGMEM* const PROGMEM scroll_descriptors[] = {
    F("faded"), F("yellowed"), F("tattered"), F("glowing"),
    F("shimmering"), F("humming"), F("dark"), F("bright"),
    F("brilliant"), F("smoky"), F("crisp"), F("creased"), F("speckled"), F("silky"), F("rune-covered"), F("velvety")
};
static const char PROGMEM* const PROGMEM jewel_descriptors[] = {
    F("diamond"), F("ruby"), F("emerald"), F("topaz"),
    F("gold"), F("silver"), F("platinum"), F("iron"),
    F("sapphire"), F("opal"), F("copper"), F("amethyst")
};
static const char PROGMEM* const PROGMEM wand_names[] = {
    F("force"), F("teleportation"), F("digging"), F("fire"),
    F("striking"), F("ice"), F("polymorph"), F("lightning"), F("domination")
};
static const char PROGMEM* const PROGMEM wand_modifier_names[] = {
    F(""), F("cursed"), F("unreliable"), F("spreading"),
    F("powerful"), F("overpowered")
};
static const char PROGMEM* const PROGMEM wand_descriptors[] = {
    F("long"), F("short"), F("slender"), F("thick"),
    F("twisted"), F("curved"), F("glossy"), F("forked"), F("knotted")
};

static_assert(sizeof(potion_effect_names) / sizeof(*potion_effect_names) == POTION_COUNT &&
              sizeof(potion_color_names) / sizeof(*potion_color_names) == POTION_COUNT,
              "potion naming tables changed");

static_assert(sizeof(ring_names) / sizeof(*ring_names) == RING_COUNT &&
              sizeof(amulet_names) / sizeof(*amulet_names) == AMULET_COUNT &&
              sizeof(jewel_descriptors) / sizeof(*jewel_descriptors) >= RING_COUNT &&
              sizeof(jewel_descriptors) / sizeof(*jewel_descriptors) >= AMULET_COUNT,
              "jewelry naming tables too small");

static_assert(sizeof(wand_names)/sizeof(*wand_names) == WAND_COUNT &&
              sizeof(wand_descriptors)/sizeof(*wand_descriptors) == WAND_COUNT,
              "wand naming tables changed");

const char PROGMEM* ring_name(uint8_t type)
{
    return is_ring(type) ? ring_names[type - RING_FIRST] : F("unknown");
}

const char PROGMEM* amulet_name(uint8_t type)
{
    return is_amulet(type) ? amulet_names[type - AMULET_FIRST] : F("unknown");
}

struct BufferedItemText {
    char* out;
    uint8_t length = 0;

    void append(const char AVM_PROGMEM* words)
    {
        while(*words && length < ITEM_TEXT_CAPACITY - 1)
            out[length++] = *words++;
        out[length] = 0;
    }

    void word(const char AVM_PROGMEM* words)
    {
        if(length) append(F(" "));
        append(words);
    }

    void number(uint16_t value)
    {
        if(length) append(F(" "));
        snprintf_P(out + length, ITEM_TEXT_CAPACITY - length, F("%u"), value);
        length = static_cast<uint8_t>(strlen(out));
    }

    void bonus(int8_t value)
    {
        if(length) append(F(" "));
        snprintf_P(out + length, ITEM_TEXT_CAPACITY - length,
                   F("%+d"), static_cast<int>(value));
        length = static_cast<uint8_t>(strlen(out));
    }

    void words(const char AVM_PROGMEM* words) { word(words); }
    void final_word(const char AVM_PROGMEM* words, char) { word(words); }
    void final_bonus(int8_t value, char) { bonus(value); }
    void final_number(uint8_t value, char) { number(value); }
    void ram_words(const char* words)
    {
        if(length) append(F(" "));
        while(*words && length < ITEM_TEXT_CAPACITY - 1)
            out[length++] = *words++;
        out[length] = 0;
    }
    static constexpr bool spells_curse = false;
    static constexpr bool shows_numbers = true;
};

struct DrawItemText {
    int16_t x;
    int16_t y;
    bool has_text = false;

    void space()
    {
        if(has_text)
            x = avm_draw_text_P(x, y, F(" ")).x;
        has_text = true;
    }

    void word(const char AVM_PROGMEM* words)
    {
        space();
        x = avm_draw_text_P(x, y, words).x;
    }

#if defined(__AVM__)
    void word(const char* words)
    {
        space();
        x = avm_draw_text(x, y, words).x;
    }
#endif

    void number(uint16_t value)
    {
        space();
        x = avm_draw_textf_P(x, y, F("%u"), value).x;
    }

    void bonus(int8_t value)
    {
        space();
        x = avm_draw_textf_P(x, y, F("%+d"), static_cast<int>(value)).x;
    }

    void words(const char AVM_PROGMEM* words) { word(words); }
    void final_word(const char AVM_PROGMEM* words, char) { word(words); }
    void final_bonus(int8_t value, char) { bonus(value); }
    void final_number(uint8_t value, char) { number(value); }
    void ram_words(const char* words)
    {
        space();
        x = avm_draw_text(x, y, words).x;
    }
    // The inventory marks a curse with "!" in the indent.
    static constexpr bool spells_curse = false;
    static constexpr bool shows_numbers = true;
};

enum ItemTextStyle : uint8_t { STATUS_ITEM, INVENTORY_ITEM, PROMPT_ITEM, PLURAL_ITEM };

const char AVM_PROGMEM* article_for(const char AVM_PROGMEM* word)
{
    switch(*word) {
    case 'a': case 'e': case 'i': case 'o': case 'u':
    case 'A': case 'E': case 'I': case 'O': case 'U':
        return F("an");
    default:
        return F("a");
    }
}

struct StatusItemText {
    void word(const char AVM_PROGMEM* word) { status_word(word); }
    void words(const char AVM_PROGMEM* words) { status_words(words); }
    void final_word(const char AVM_PROGMEM* words, char suffix)
    {
        status_final_words(words, suffix);
    }
    void number(uint8_t value) { status_formatted_number(value, false); }
    void bonus(int8_t value) {
        status_formatted_number(static_cast<uint8_t>(value < 0 ? -value : value),
                                value < 0 ? '-' : '+');
    }
    void final_bonus(int8_t value, char suffix)
    {
        status_suffix(suffix);
        bonus(value);
    }
    void ram_words(const char* words) { status_words(words); }
    static constexpr bool spells_curse = true;
    // Off for narration such as a light going out.
    bool shows_numbers = true;
    void final_number(uint8_t value, char suffix)
    {
        status_suffix(suffix);
        number(value);
    }
};

__attribute__((noinline)) const char AVM_PROGMEM* equipment_name(uint8_t type)
{
    switch(type) {
    case CANDLE: return F("candle");
    case TORCH: return F("torch");
    case LANTERN: return F("lantern");
    case GLOWING_ORB: return F("glowing orb");
    case BUCKLER: return F("buckler");
    case ROUND_SHIELD: return F("round shield");
    case TOWER_SHIELD: return F("tower shield");
    case SHORT_BOW: return F("short bow");
    case LONG_BOW: return F("long bow");
    case DAGGER: return F("dagger");
    case SPEAR: return F("spear");
    case LONG_SWORD: return F("long sword");
    case MACE: return F("mace");
    case TWO_HANDED_SWORD: return F("two-handed sword");
    case LEATHER_ARMOR: return F("leather armor");
    case RING_MAIL: return F("ring mail");
    case SCALE_MAIL: return F("scale mail");
    case CHAIN_MAIL: return F("chain mail");
    case SPLINT_MAIL: return F("splint mail");
    case PLATE_MAIL: return F("plate mail");
    case LEATHER_CAP: return F("leather cap");
    case IRON_HELM: return F("iron helm");
    case MINERS_HELM: return F("miner's helm");
    case HORNED_HELM: return F("Horned Helm");
    case SEEING_HELM: return F("Helm of Seeing");
    case LEATHER_BOOTS: return F("leather boots");
    case IRON_BOOTS: return F("iron boots");
    case SOFT_BOOTS: return F("soft boots");
    case SPEED_BOOTS: return F("Boots of Speed");
    case WINGED_BOOTS: return F("Winged Boots");
    case ELIXIR_OF_LIFE: return F("Elixir of Life");
    case TITANS_BLOOD: return F("Titan's Blood");
    case SCROLL_ANNIHILATION: return F("Scroll of Annihilation");
    case SCROLL_STASIS: return F("Scroll of Stasis");
    case WAND_DEATH: return F("Wand of Death");
    case WAND_STORMS: return F("Wand of Storms");
    case STORMBRINGER: return F("Stormbringer");
    case GLASS_SWORD: return F("Glass Sword");
    case HAMMER_OF_RUIN: return F("Hammer of Ruin");
    case DRAGONHIDE: return F("Dragonhide");
    case TITAN_PLATE: return F("Titan Plate");
    default: return F("equipment");
    }
}

template<typename Output>
__attribute__((noinline)) void emit_amulet(Item item, ItemTextStyle style, Output& text, char suffix)
{
    bool known = item_type_identified(item.type);
    bool cursed = Output::spells_curse && item_is_identified(item) && item_is_cursed(item);
    const char AVM_PROGMEM* first_word = known
        ? (is_artifact(item.type) ? amulet_name(item.type) : F("amulet"))
        : jewel_descriptors[item_appearance(item.type)];
    if(style == PROMPT_ITEM) text.word(F("the"));
    else if(style == STATUS_ITEM)
        text.word(cursed ? F("a") : article_for(first_word));
    if(cursed) text.word(F("cursed"));
    if(known) {
        if(!is_artifact(item.type)) {
            text.word(first_word);
            text.word(F("of"));
        }
        text.final_word(amulet_name(item.type), suffix);
    } else {
        text.word(first_word);
        text.final_word(F("amulet"), suffix);
    }
    return;
}

// Longest: "(+1 speed +1 dodge)." and its terminator.
constexpr uint8_t GEAR_NUMBERS_CAPACITY = 22;

// The numbers that matter on identified gear and lights: "(3-6)" is a weapon's
// damage, "(4 def +1 dodge)" what worn gear or a shield adds, "(+2 light)" a
// light's reach. They follow the combat rules.
__attribute__((noinline)) void format_gear_numbers(Item item, char (&out)[GEAR_NUMBERS_CAPACITY], char suffix)
{
    const uint8_t type = item.type;
    if(is_light(type)) {
        snprintf_P(out, sizeof out, F("(+%u light)%c"), light_bonus(type), suffix);
        return;
    }
    const bool cursed = item_is_cursed(item);
    const int8_t enchant = equipment_enchant(item);
    if(is_weapon(type)) {
        const WeaponDefinition roll = shown_damage(type, enchant);
        snprintf_P(out, sizeof out, weapon_parry(type) ? F("(%u-%u +1 def)%c") : F("(%u-%u)%c"),
                   roll.minimum_damage, roll.maximum_damage, suffix);
        return;
    }
    const GearDefinition gear = gear_definition(type);
    const int8_t defense = static_cast<int8_t>(gear.defense + enchant);
    const int8_t dodge = type == WINGED_BOOTS && cursed ? -2 : gear.dodge;
    const char AVM_PROGMEM* extra = nullptr;
    int8_t amount = 0;
    switch(type) {
    case MINERS_HELM: extra = F("%+d light"); amount = 1; break;
    case SEEING_HELM: if(cursed) { extra = F("%+d light"); amount = -1; } break;
    case HORNED_HELM: extra = F("%+d str"); amount = cursed ? -2 : 2; break;
    case SPEED_BOOTS: extra = F("%+d speed"); amount = cursed ? -1 : 1; break;
    default: break;
    }
    uint8_t length = 0;
    const auto add = [&](const char AVM_PROGMEM* format, int8_t value) {
        out[length] = length ? ' ' : '(';
        ++length;
        length = static_cast<uint8_t>(length + snprintf_P(out + length,
            static_cast<uint8_t>(sizeof out - length), format, static_cast<int>(value)));
    };
    if(!is_boots(type) || defense) add(F("%d def"), defense);
    if(extra) add(extra, amount);
    if(dodge) add(F("%+d dodge"), dodge);
    out[length++] = ')';
    out[length++] = suffix;
    out[length] = 0;
}

template<typename Output>
__attribute__((noinline)) void emit_gear_numbers(Item item, Output& text, char suffix)
{
    char numbers[GEAR_NUMBERS_CAPACITY];
    format_gear_numbers(item, numbers, suffix);
    text.ram_words(numbers);
}

template<typename Output>
__attribute__((noinline)) void emit_equipment(Item item, ItemTextStyle style, Output& text, char suffix)
{
    const bool identified = item_is_identified(item);
    const bool cursed = Output::spells_curse && identified && item_is_cursed(item);
    const char AVM_PROGMEM* name = equipment_name(item.type);
    const bool has_bonus = identified && equipment_enchant(item);
    if(style == PROMPT_ITEM) text.word(F("the"));
    else if(style == STATUS_ITEM && (is_weapon(item.type) || is_offhand(item.type) || is_helm(item.type)))
        text.word(article_for(cursed ? F("cursed") : name));
    if(cursed) text.word(F("cursed"));
    text.final_word(name, has_bonus ? 0 : suffix);
    if(has_bonus) text.final_bonus(equipment_enchant(item), suffix);
}

// Relics are named on sight; wands also show their remaining charges.
template<typename Output>
__attribute__((noinline)) void emit_relic(Item item, ItemTextStyle style, Output& text, char suffix)
{
    if(style == STATUS_ITEM || style == PROMPT_ITEM) text.word(F("the"));
    if(style == INVENTORY_ITEM && is_relic_wand(item.type)) {
        text.words(equipment_name(item.type));
        text.final_number(item_value(item), suffix);
    } else text.final_word(equipment_name(item.type), suffix);
}

template<typename Output>
__attribute__((noinline)) void emit_light(Item item, ItemTextStyle style, Output& text, char suffix)
{
    const char AVM_PROGMEM* name = equipment_name(item.type);
    const bool numbered = text.shows_numbers;
    if(style == PROMPT_ITEM) text.word(F("the"));
    else if(style == STATUS_ITEM) text.word(article_for(name));
    text.final_word(name, numbered ? 0 : suffix);
    if(numbered) emit_gear_numbers(item, text, suffix);
    if(style == INVENTORY_ITEM && is_fueled_light(item.type)) {
        text.word(F("~"));
        text.number(static_cast<uint16_t>(item.info) * fuel_denominator(item.type));
        text.word(F("t"));
    }
}

template<>
__attribute__((noinline)) void emit_light<StatusItemText>(Item item, ItemTextStyle, StatusItemText& text, char suffix)
{
    text.word(F("a"));
    text.final_word(equipment_name(item.type), suffix);
}

template<typename Output>
__attribute__((noinline)) void emit_consumable(Item item, ItemTextStyle style, Output& text, char suffix)
{
    bool known = item_type_identified(item.type);
    const char AVM_PROGMEM* first_word = known
        ? (is_scroll(item.type) ? F("scroll") : F("potion"))
        : (is_scroll(item.type)
            ? scroll_descriptors[item_appearance(item.type)]
            : potion_color_names[item_appearance(item.type)]);
    uint8_t quantity = item_value(item);
    bool plural = (quantity > 1 || style == PLURAL_ITEM) && style != PROMPT_ITEM;
    if(plural && style != PLURAL_ITEM) text.number(quantity);
    else if(style == PROMPT_ITEM) text.word(F("the"));
    else if(style == STATUS_ITEM) text.word(article_for(first_word));
    if(known) {
        text.word(is_scroll(item.type)
            ? (plural ? F("scrolls") : F("scroll"))
            : (plural ? F("potions") : F("potion")));
        text.word(F("of"));
        text.final_word(is_scroll(item.type)
            ? scroll_names[item.type - SCROLL_FIRST]
            : potion_effect_names[item.type - POTION_FIRST], suffix);
    } else {
        text.word(first_word);
        text.final_word(is_scroll(item.type)
            ? (plural ? F("scrolls") : F("scroll"))
            : (plural ? F("potions") : F("potion")), suffix);
    }
    return;
}

template<typename Output>
__attribute__((noinline)) void emit_ring(Item item, ItemTextStyle style, Output& text, char suffix)
{
    bool known = item_type_identified(item.type);
    bool cursed = Output::spells_curse && item_is_identified(item) && item_is_cursed(item);
    const char AVM_PROGMEM* first_word = known
        ? F("ring") : jewel_descriptors[item_appearance(item.type)];
    if(style == PROMPT_ITEM) text.word(F("the"));
    else if(style == STATUS_ITEM)
        text.word(cursed ? F("a") : article_for(first_word));
    if(cursed) text.word(F("cursed"));
    if(known) {
        text.word(is_artifact(item.type) ? F("Ring") : first_word);
        text.word(F("of"));
        text.final_word(ring_name(item.type), suffix);
    } else {
        text.word(first_word);
        text.final_word(F("ring"), suffix);
    }
    return;
}

template<typename Output>
__attribute__((noinline)) void emit_wand(Item item, ItemTextStyle style, Output& text, char suffix)
{
    bool known = item_type_identified(item.type);
    bool individual = known && item_is_identified(item);
    WandModifier modifier = individual ? wand_modifier(item) : WAND_NORMAL;
    const char AVM_PROGMEM* first_word = !known
        ? wand_descriptors[item_appearance(item.type)]
        : modifier == WAND_NORMAL ? F("wand") :
          wand_modifier_names[modifier];
    if(style == PROMPT_ITEM) text.word(F("the"));
    else if(style == STATUS_ITEM) text.word(article_for(first_word));
    if(known) {
        if(modifier != WAND_NORMAL) text.word(first_word);
        text.word(F("wand"));
        text.word(F("of"));
        if(individual && style == INVENTORY_ITEM) {
            text.words(wand_names[item.type - WAND_FIRST]);
            text.final_number(wand_charges(item), suffix);
        } else text.final_word(wand_names[item.type - WAND_FIRST], suffix);
    } else {
        text.word(first_word);
        text.final_word(F("wand"), suffix);
    }
    return;
}

template<typename Output>
void emit_other_item(Item item, ItemTextStyle style, Output& text, char suffix)
{
    switch(item.type) {
    case ARROWS:
        if(style == PROMPT_ITEM) text.word(F("the"));
        if(style != PLURAL_ITEM) text.number(item_value(item));
        text.final_word(item_value(item) == 1 && style != PLURAL_ITEM ? F("arrow") : F("arrows"), suffix);
        break;
    case FOOD:
        if(item_value(item) > 1 || style == PLURAL_ITEM) {
            if(style == PROMPT_ITEM) text.word(F("the"));
            if(style != PLURAL_ITEM) text.number(item_value(item));
            text.final_word(F("food rations"), suffix);
        } else {
            if(style == PROMPT_ITEM) text.word(F("the"));
            else if(style == STATUS_ITEM) text.word(F("some"));
            text.final_word(F("food"), suffix);
        }
        break;
    case SPELLBOOK:
        if(style != INVENTORY_ITEM) text.word(style == PROMPT_ITEM ? F("the") : F("a"));
        text.final_word(spellbook_name(item.info), suffix);
        break;
    case YENDOR_AMULET:
        if(style != INVENTORY_ITEM) text.word(F("the"));
        text.final_word(F("amulet"), suffix);
        break;
    default:
        if(style == PROMPT_ITEM) text.word(F("the"));
        text.final_word(F("item"), suffix);
        break;
    }
}

template<typename Output>
__attribute__((always_inline)) inline void emit_item(Item item, ItemTextStyle style, Output& text, char suffix = 0)
{
    if(is_amulet(item.type)) emit_amulet(item, style, text, suffix);
    else if(is_light(item.type)) emit_light(item, style, text, suffix);
    else if(is_equipment(item.type)) {
        // The numbers are a second call rather than a nested one, which keeps
        // their buffer out from under the name's frame. Plain soft boots have none.
        const bool numbered = text.shows_numbers && item_is_identified(item) &&
            (item.type != SOFT_BOOTS || equipment_enchant(item));
        emit_equipment(item, style, text, numbered ? 0 : suffix);
        if(numbered) emit_gear_numbers(item, text, suffix);
    }
    else if(is_relic(item.type)) emit_relic(item, style, text, suffix);
    else if(is_ring(item.type)) emit_ring(item, style, text, suffix);
    else if(is_wand(item.type)) emit_wand(item, style, text, suffix);
    else if(is_potion(item.type) || is_scroll(item.type)) emit_consumable(item, style, text, suffix);
    else emit_other_item(item, style, text, suffix);
}

} // namespace

void rogue::format_item(Item item, char (&buffer)[ITEM_TEXT_CAPACITY])
{
    buffer[0] = 0;
    BufferedItemText text{buffer};
    emit_item(item, INVENTORY_ITEM, text);
}

void rogue::draw_item_text(int16_t x, int16_t y, Item item)
{
    DrawItemText text{x, y};
    emit_item(item, INVENTORY_ITEM, text);
}

void rogue::reset_status_position()
{
    status_x = 67;
    status_y = 28;
}

bool rogue::status_has_message() { return has_status_message(); }

uint8_t rogue::status_baseline()
{
    return status_y;
}

void rogue::status_suffix(char c) { pending_suffix = c; }
void rogue::status_capitalize() { pending_capitalize = true; }

const char* rogue::status_word(const char* word)
{
    return stream_status_word(word);
}

void rogue::status_words(const char* words)
{
    while(words) words = status_word(words);
}

#if defined(__AVM__)
const char AVM_PROGMEM* rogue::status_word(const char AVM_PROGMEM* word)
{
    return stream_status_word(word);
}

void rogue::status_words(const char AVM_PROGMEM* words)
{
    while(words) words = status_word(words);
}
#endif

void rogue::status(const char PROGMEM* words)
{
    status_words(words);
}

void rogue::status(const char PROGMEM* words, char punctuation)
{
    status_final_words(words, punctuation);
}

void rogue::status(Item item)
{
    // This common combat form has a fixed style/suffix. Specializing the shared
    // emitter here keeps its frame shallow when an item effect pages status.
    StatusItemText text;
    emit_item(item, STATUS_ITEM, text, 0);
}

void rogue::status(Item item, char punctuation)
{
    StatusItemText text;
    emit_item(item, punctuation == '?' ? PROMPT_ITEM : STATUS_ITEM,
              text, punctuation);
}

void rogue::status_bare(Item item)
{
    StatusItemText text;
    text.shows_numbers = false;
    emit_item(item, STATUS_ITEM, text, 0);
}

void rogue::status_the(Item item, char punctuation)
{
    StatusItemText text;
    emit_item(item, PROMPT_ITEM, text, punctuation);
}

void rogue::status_plural(Item item, char punctuation)
{
    StatusItemText text;
    emit_item(item, PLURAL_ITEM, text, punctuation);
}

void rogue::status(const Monster& monster)
{
    status_entity(monster);
}
void rogue::status_visible_monster(const Monster& monster)
{
    status_words(F("the"));
    status_final_words(monster_name(monster.type), 0);
}

void rogue::status(const Monster& monster, char punctuation)
{
    status_entity(monster, punctuation);
}

void rogue::status_number(uint8_t value)
{
    status_number(value, 0);
}

void rogue::status_number(uint8_t value, char punctuation)
{
    status_suffix(punctuation);
    status_formatted_number(value, false);
}
