#pragma once

#include <avm.h>
#include <stdint.h>

namespace rogue {

// Word-wraps a flash string between x and the right edge of the screen, seven
// pixels to a line, and splits it into pages of `rows` lines. In the text, '\n'
// ends a line and an empty line separates blocks. A block that fits on a page is
// never split between two, and in a block of several lines the words that wrap
// are indented, so that each entry of a list stands out.
//
// Draws page `page`, counting from 0, with its first line on `baseline`, and
// returns how many pages the text needs.
uint8_t draw_wrapped_text(const char AVM_PROGMEM* text, uint8_t page,
                          uint8_t x, uint8_t baseline, uint8_t rows);

} // namespace rogue
