#pragma once

#include "model.hpp"

namespace rogue {
// Caller has just established both geometric sight and monster visibility.
// No movement/status/equipment mutation may intervene before this call.
void status_visible_monster(const Monster& monster);

constexpr uint8_t ITEM_TEXT_CAPACITY = 40;
void format_item(Item item, char (&buffer)[ITEM_TEXT_CAPACITY]);
void draw_item_text(int16_t x, int16_t y, Item item);
void reset_status_position();
uint8_t status_baseline();
bool status_has_message();
// One-shot modifiers survive empty input and leading spaces.
void status_suffix(char c);
void status_capitalize();
// Emit one complete word; return the next nonempty word, or nullptr.
const char* status_word(const char* word);
void status_words(const char* words);
#if defined(__AVM__)
const char AVM_PROGMEM* status_word(const char AVM_PROGMEM* word);
void status_words(const char AVM_PROGMEM* words);
#endif
void status(const char PROGMEM* words);
void status(const char PROGMEM* words, char punctuation);
void status(Item item);
void status(Item item, char punctuation);
// "a <item>" without its numbers, for narration.
void status_bare(Item item);
// "the <item>", for naming gear the player is changing.
void status_the(Item item, char punctuation);
// Item name in the plural, without a quantity or article.
void status_plural(Item item, char punctuation);
// Includes "the" only for a legitimately visible target, otherwise "something".
void status(const Monster& monster);
void status(const Monster& monster, char punctuation);
void status_number(uint8_t value);
void status_number(uint8_t value, char punctuation);

} // namespace rogue
