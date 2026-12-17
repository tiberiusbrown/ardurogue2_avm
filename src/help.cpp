#include "help.hpp"
#include "model.hpp"
#include "text.hpp"

namespace rogue {

namespace {

#define HELP_TOPICS(name) const HelpTopic AVM_PROGMEM name[] =

// Basics

HELP_TOPICS(basics) {
    {F("Your Goal"), F(
        "Go down through the dungeon, slay the Lord of Darkness at the bottom, and "
        "take the Amulet he drops. Then climb back out to win.\n"
        "\n"
        "Death ends the run.\n"
        "\n"
        "Each floor is new when you reach it. Once you leave, it is gone.\n"
        "\n"
        "Stairs only lead down until you hold the Amulet, and then only up.")},
    {F("Controls"), F(
        "In the dungeon:\n"
        "D-pad: move, attack, or open a door\n"
        "A: repeat your last spell, shot, or gear change, or wait if there is none\n"
        "B: open the menu\n"
        "\n"
        "In menus and lists:\n"
        "Up/Down: choose\n"
        "A: select\n"
        "B: back\n"
        "Left/Right: switch between the Actions and Game pages\n"
        "At [more], press A to go on.\n"
        "\n"
        "Actions:\n"
        "Wait/Search: pass a turn and search next to you\n"
        "Use Item: eat, drink, read, zap, wear, or study\n"
        "Cast Spell, Throw/Shoot, Drop Item, and Close Door")},
    {F("The Screen"), F(
        "To the right of the map:\n"
        "D4 LV3: depth 4, level 3\n"
        "HP: health\n"
        "MP: mana\n"
        "Hungry or Starving: eat\n"
        "Messages appear below.\n"
        "\n"
        "Walk onto an item to be asked to pick it up, or onto stairs to take them.\n"
        "\n"
        "Full Map shows what you have explored. Character shows your stats and "
        "conditions.")},
    {F("Saving"), F(
        "Save & Exit keeps your run. Continuing uses up the save, so death is "
        "final.\n"
        "\n"
        "Abandon Game ends the run for good.\n"
        "\n"
        "The best scores are listed on the title screen, with how each run ended.")},
};

// Survival

HELP_TOPICS(survival) {
    {F("Health & Mana"), F(
        "Health and mana return as turns pass, mana faster, but neither while you "
        "are starving.\n"
        "\n"
        "Potions, springs, and new levels restore much more. You can hold more mana "
        "as you level up.")},
    {F("Food & Hunger"), F(
        "You grow hungry as turns pass. Eat food rations with Use Item.\n"
        "\n"
        "Heed the word \"Hungry\". Starving drains your health.\n"
        "\n"
        "The Character screen shows how full you are.\n"
        "\n"
        "You must be well enough fed to study a spell.")},
    {F("Light & Sight"), F(
        "You see little without a light. Carry one to see farther. Some gear "
        "brightens your view too.\n"
        "\n"
        "Many lights burn out in time, so keep a spare. The number beside one tells "
        "about how long it has left.\n"
        "\n"
        "Foes can see your light: a brighter one is noticed from farther away.")},
    {F("Special Effects"), F(
        "Harmful effects:\n"
        "Weakened: less Strength\n"
        "Confused: you may stray off course\n"
        "Blind: you can barely see\n"
        "Paralyzed: you cannot act\n"
        "Slowed or Sluggish: you act less often\n"
        "\n"
        "Helpful effects:\n"
        "Invisible: most foes lose sight of you\n"
        "See invis.: reveals unseen foes\n"
        "Haste or Fast: you act more often\n"
        "Levitating: you float over traps\n"
        "Fire resist: flames cannot hurt you\n"
        "\n"
        "Most effects wear off in time, but weakness stays until cured.\n"
        "\n"
        "Some gear grants an effect while you wear it.\n"
        "\n"
        "Character lists your effects.")},
    {F("Experience"), F(
        "Slaying foes earns XP. Each new level makes you hardier, and in time "
        "sharpens your Aim and your resistance to magic.\n"
        "\n"
        "Levels do not raise Strength or Dexterity. Look to potions, gear, and the "
        "wonders of the dungeon for that.")},
};

// Combat

HELP_TOPICS(combat) {
    {F("Attacking"), F(
        "Walk into a foe to attack.\n"
        "\n"
        "Your Aim is weighed against the foe's Dodge. The better your Aim, the more "
        "often you hit, but no blow is certain.\n"
        "\n"
        "Damage comes from your weapon, its enchantment, and your Strength. The "
        "foe's Defense soaks up some of it, but a hit always hurts.\n"
        "\n"
        "Dexterity improves both your Aim and your Dodge.")},
    {F("Weapons"), F(
        "Dagger: strikes twice, giving two chances to hit. Poor against armored "
        "foes.\n"
        "Long sword: hits well and parries, adding to your Defense.\n"
        "\n"
        "Spear: reaches farther. Press toward a foe you can see two squares ahead to "
        "strike before it reaches you. Carry a light to see that far. It will not "
        "lunge at creatures that ignore you.\n"
        "\n"
        "Mace: ignores Defense, so use it on armored foes.\n"
        "Two-handed sword: strikes every foe beside you at once, but leaves no hand "
        "for a shield.\n"
        "\n"
        "Short bow: shoots from afar, but is weak up close.\n"
        "Long bow: shoots farther and hits harder.")},
    {F("Bows & Throwing"), F(
        "A bow shoots arrows from a distance. Wield it, choose Throw/Shoot, and pick "
        "arrows. It is poor in close combat.\n"
        "\n"
        "Arrows can be thrown without a bow, but weakly.\n"
        "\n"
        "Potions can be thrown too. A foe that is hit feels the effect.\n"
        "\n"
        "Shots stop at foes, walls, and closed doors.")},
    {F("Dangerous Foes"), F(
        "Some foes do more than bite. They may weaken, confuse, or paralyze you, so "
        "strike from afar when you can.\n"
        "\n"
        "Some creatures leave you alone until you strike them.\n"
        "\n"
        "Some foes, especially the mightiest, have thick hides that blunt your "
        "blows.\n"
        "\n"
        "Others are unseen, disguised, quick to heal, or able to attack from a "
        "distance.")},
};

// Gear

HELP_TOPICS(gear) {
    {F("Gear Slots"), F(
        "You can use:\n"
        "A weapon\n"
        "A shield or a light\n"
        "Body armor, a helm, and boots\n"
        "Two rings and an amulet\n"
        "\n"
        "Use Item puts gear on, or takes off gear already in use.\n"
        "\n"
        "Using a piece of gear identifies it, and its name then tells what it does.")},
    {F("Armor"), F(
        "Defense weakens each blow against you. Dodge makes you harder to hit.\n"
        "\n"
        "Heavy gear tends to trade Dodge for Defense. Some pieces have other powers "
        "too.")},
    {F("Enchants & Curses"), F(
        "Gear can be enchanted, making it better than usual, or worse.\n"
        "\n"
        "Some magic and places raise an enchantment. Some traps wear it away.\n"
        "\n"
        "Cursed gear cannot be taken off, and a curse often turns a special power "
        "against you. \"!\" marks a known curse.\n"
        "\n"
        "Magic that removes curses will free you.")},
    {F("Rings & Amulets"), F(
        "Rings and amulets grant special powers. Their looks change each run, and "
        "putting one on shows what it is.\n"
        "\n"
        "A cursed one stays on and often works in reverse, so be wary.")},
};

// Items

HELP_TOPICS(items) {
    {F("Inventory"), F(
        "Your pack has limited room. Food, potions, scrolls, and arrows of a kind "
        "stack together.\n"
        "\n"
        "In lists, a square marks gear in use and \"!\" marks a known curse.\n"
        "\n"
        "Use Item on gear you are using puts it away. Drop Item frees a slot.\n"
        "\n"
        "The line under the list tells what the chosen item does.")},
    {F("Potions"), F(
        "A potion's color tells nothing until you drink it or hit a foe with it. "
        "Colors change each run.\n"
        "\n"
        "Some help and some harm. Throw the harmful ones at foes.")},
    {F("Scrolls"), F(
        "You learn what a scroll does by reading it. Some help you explore, some "
        "improve gear, and some strike at foes. A few can backfire.\n"
        "\n"
        "Some ask you to choose an item. Canceling still uses up the scroll.")},
    {F("Wands"), F(
        "A wand works a number of times, then crumbles. Aim it with the D-pad.\n"
        "\n"
        "Some are flawed and may misfire. Magic can repair or recharge them.")},
    {F("Artifacts"), F(
        "Rare treasures wait deep in the dungeon: gear, rings, amulets, and one-use "
        "relics with great powers.\n"
        "\n"
        "The mightiest foes resist the worst of them.")},
};

// Magic and companions

HELP_TOPICS(magic) {
    {F("Casting"), F(
        "Choose Cast Spell, pick a spell, then a direction or target if asked. A "
        "repeats it later.\n"
        "\n"
        "Spells cost MP, and \"!\" marks one you cannot afford. Some dark magic "
        "costs health too.\n"
        "\n"
        "Walls and closed doors stop bolts. You cannot cast while paralyzed.")},
    {F("Spellbooks"), F(
        "You start out knowing one spell. Books teach more.\n"
        "\n"
        "Use Item on a spellbook and pick a spell to study. It takes many turns, so "
        "eat first and find a quiet spot.\n"
        "\n"
        "Any message breaks your concentration, and so does pressing B.\n"
        "\n"
        "A book lasts until you have learned all of its spells.")},
    {F("Companions"), F(
        "Creatures can join you and fight at your side. Some answer your spells, and "
        "some wild ones can be tamed.\n"
        "\n"
        "Walking into a friend swaps places with it. Friends follow you on the "
        "stairs.\n"
        "\n"
        "Companions in the menu shows their health and lets you dismiss one.")},
};

// The dungeon

HELP_TOPICS(dungeon) {
    {F("Doors"), F(
        "Walk into a closed door to open it. Close Door shuts an open one beside "
        "you.\n"
        "\n"
        "Closed doors block sight and shots, but many foes can open them.\n"
        "\n"
        "Some doors are hidden and look like wall. Searching beside them, or magic, "
        "can reveal them.")},
    {F("Caves"), F(
        "Some floors are open caverns with no doors.")},
    {F("Traps"), F(
        "Traps are hidden until someone springs them, or you find them with "
        "Wait/Search or magic.\n"
        "\n"
        "They hurt, hinder, or move you, though levitating floats you over them. "
        "Foes can spring them too.")},
    {F("Shrines & Objects"), F(
        "You will come across shrines and other curiosities. Walk onto one to use "
        "it.\n"
        "\n"
        "Some heal, some improve gear, and some offer power at a price. Not all are "
        "kind.")},
    {F("The Way Back"), F(
        "With the Amulet the stairs lead up. Every floor is new, with no fresh loot, "
        "so keep your supplies.\n"
        "\n"
        "New threats await on the climb.")},
};

} // namespace

#define CATEGORY(title, topics) {F(title), topics, sizeof(topics) / sizeof((topics)[0])}

const HelpCategory AVM_PROGMEM help_categories[HELP_CATEGORIES] = {
    CATEGORY("Basics", basics),
    CATEGORY("Survival", survival),
    CATEGORY("Combat", combat),
    CATEGORY("Gear", gear),
    CATEGORY("Items", items),
    CATEGORY("Magic & Friends", magic),
    CATEGORY("The Dungeon", dungeon),
};

static_assert(sizeof(basics) / sizeof(*basics) <= HELP_ROWS && sizeof(survival) / sizeof(*survival) <= HELP_ROWS &&
              sizeof(combat) / sizeof(*combat) <= HELP_ROWS && sizeof(gear) / sizeof(*gear) <= HELP_ROWS &&
              sizeof(items) / sizeof(*items) <= HELP_ROWS && sizeof(magic) / sizeof(*magic) <= HELP_ROWS &&
              sizeof(dungeon) / sizeof(*dungeon) <= HELP_ROWS && HELP_CATEGORIES <= HELP_ROWS,
              "a help list does not fit on the screen");

__attribute__((noinline)) uint8_t render_help(uint8_t depth, uint8_t category,
                                              uint8_t topic, uint8_t page)
{
    const HelpCategory AVM_PROGMEM& group = help_categories[category];
    avm_draw_filled_rect_black(0, 0, 128, 64);
    avm_draw_filled_rect_white(0, 7, 128, 1);
    if(depth == 2) {
        const HelpTopic AVM_PROGMEM& entry = group.topics[topic];
        const uint8_t pages = draw_wrapped_text(entry.text, page, 1, 15, HELP_LINES);
        avm_draw_text_P(1, 6, entry.title);
        if(pages > 1)
            avm_draw_textf_P(114, 6, F("%u/%u"), static_cast<unsigned>(page + 1),
                             static_cast<unsigned>(pages));
        return pages;
    }
    avm_draw_text_P(1, 6, depth ? group.title : F("Help"));
    const uint8_t count = depth ? group.topic_count : HELP_CATEGORIES;
    const uint8_t selected = depth ? topic : category;
    // Rows are eight apart so the selection bar clears its neighbors' letters.
    for(uint8_t i = 0, y = 15; i < count; ++i, y += 8) {
        if(i == selected) {
            avm_draw_filled_rect_white(0, y - 6, 128, 8);
            avm_set_text_mode(AVM_TEXT_BLACK_TRANSPARENT);
        }
        avm_draw_text_P(3, y, depth ? group.topics[i].title : help_categories[i].title);
        avm_set_text_mode(AVM_TEXT_OVERWRITE);
    }
    return 0;
}

} // namespace rogue
