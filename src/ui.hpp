#pragma once

#include <avm.h>
#include "inventory_view.hpp"
#include "features.hpp"

namespace rogue {

// Return wand/projectile actions so the main loop activates them after this UI frame
// unwinds, leaving room for dungeon rendering on the 256-byte VM stack.
enum InputAction : uint8_t {
    INPUT_NONE, INPUT_MOVED, INPUT_WAND_UP, INPUT_WAND_RIGHT,
    INPUT_WAND_DOWN, INPUT_WAND_LEFT, INPUT_WAND_IMMEDIATE,
    INPUT_PROJECTILE_UP, INPUT_PROJECTILE_RIGHT, INPUT_PROJECTILE_DOWN, INPUT_PROJECTILE_LEFT,
    INPUT_USE_INVENTORY, INPUT_CAST_UP, INPUT_CAST_RIGHT, INPUT_CAST_DOWN, INPUT_CAST_LEFT, INPUT_CAST_IMMEDIATE, INPUT_STUDY_TURN, INPUT_DISMISS_PET, INPUT_MOVE_UP, INPUT_MOVE_RIGHT, INPUT_MOVE_DOWN, INPUT_MOVE_LEFT, INPUT_WAIT_SEARCH, INPUT_WAIT, INPUT_DROP, INPUT_DISCARD, INPUT_FEED_DOG,
    INPUT_CLOSE_DOOR // ui.selection holds the direction.
};
InputAction handle_input(uint8_t buttons);
InputAction resolve_move_input(InputAction input);
void prompt_ground_items();
void prompt_stairs();
FeatureChoice prompt_feature();
// Asks whether to give food to the dog that the last move bumped into.
void prompt_dog_feeding();
// Closes the one open door beside the player, or asks which if there are more.
InputAction begin_close_door();

// Returns an inventory slot, or NONE when canceled or no item matches.
uint8_t choose_item(const char AVM_PROGMEM* prompt_text,
                    ItemTypeFilter item_type_filter);
uint8_t choose_book_spell(uint8_t slot);

// A confirms; B cancels. The optional item is formatted like status(Item).
bool yesno(const char AVM_PROGMEM* prompt_text);
bool yesno(const char AVM_PROGMEM* prompt_text, Item item);

} // namespace rogue
