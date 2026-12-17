#pragma once

#include <avm.h>
#include <stdint.h>

namespace rogue {

// The in-game help library: categories of topics. A topic's text is one flash
// string in the form draw_wrapped_text takes, split into screens as it is drawn.
struct HelpTopic {
    const char AVM_PROGMEM* title;
    const char AVM_PROGMEM* text;
};

struct HelpCategory {
    const char AVM_PROGMEM* title;
    const HelpTopic AVM_PROGMEM* topics;
    uint8_t topic_count;
};

constexpr uint8_t HELP_CATEGORIES = 7;
constexpr uint8_t HELP_ROWS = 7; // Entries a list shows; no list has more.
constexpr uint8_t HELP_LINES = 7; // Lines of text on a screen.

extern const HelpCategory AVM_PROGMEM help_categories[HELP_CATEGORIES];

// Depth 0 lists the categories, 1 a category's topics, and 2 shows a page of a
// topic, returning how many pages that topic has.
uint8_t render_help(uint8_t depth, uint8_t category, uint8_t topic, uint8_t page);

} // namespace rogue
