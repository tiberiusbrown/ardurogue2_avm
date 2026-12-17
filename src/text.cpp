#include "text.hpp"
#include "model.hpp"
#if !defined(__AVM__)
#include "status_advances.hpp"
#endif

namespace rogue {

namespace {

constexpr uint8_t LINE_HEIGHT = 7, SPACE_WIDTH = 2, INDENT = 5, RIGHT_EDGE = 128;
constexpr uint8_t BUFFER_SIZE = 24; // A word and the breaks before it.

// Where the next line goes: `row` counts the lines used on page `page`.
struct Pager {
    uint8_t target, rows, baseline;
    uint8_t page, row;

    void next_line()
    {
        if(row == rows) {
            ++page;
            row = 0;
        }
        ++row;
    }
};

uint8_t word_width(const char* word)
{
#if defined(__AVM__)
    return static_cast<uint8_t>(avm_text_width(word));
#else
    uint8_t width = 0;
    while(*word) width = static_cast<uint8_t>(width + STATUS_ADVANCES[static_cast<uint8_t>(*word++)]);
    return width;
#endif
}

// Wraps one block, leaving `text` at the next, and returns its height in lines.
__attribute__((noinline)) uint8_t wrap_block(const char AVM_PROGMEM*& text, Pager& pager,
                                             uint8_t left, bool listing)
{
    char buffer[BUFFER_SIZE];
    buffer[BUFFER_SIZE - 1] = 0;
    uint8_t lines = 0;
    uint8_t x = 0; // Zero until the current line has its first word.
    for(;;) {
        // Flash is slow to read a byte at a time, so one call copies whatever
        // comes next to RAM, and it is picked apart there.
#if defined(__AVM__)
        strncpy_P(buffer, text, BUFFER_SIZE - 1);
#else
        strncpy(buffer, text, BUFFER_SIZE - 1);
#endif
        uint8_t start = 0, breaks = 0;
        while(buffer[start] == ' ' || buffer[start] == '\n')
            if(buffer[start++] == '\n') ++breaks;
        if(!buffer[start] || breaks > 1) { // The end, or the next block.
            text += start;
            break;
        }
        if(breaks) x = 0;
        uint8_t end = start;
        while(static_cast<uint8_t>(buffer[end]) > ' ') ++end;
        buffer[end] = 0;
        text += end;
        const char* word = buffer + start;
        const uint8_t width = word_width(word);
        if(x && x + SPACE_WIDTH + width <= RIGHT_EDGE) x = static_cast<uint8_t>(x + SPACE_WIDTH);
        else {
            x = static_cast<uint8_t>(x && listing ? left + INDENT : left);
            ++lines;
            pager.next_line();
        }
        if(pager.page == pager.target)
            avm_draw_text(x, pager.baseline + LINE_HEIGHT * (pager.row - 1), word);
        x = static_cast<uint8_t>(x + width);
    }
    return lines;
}

} // namespace

__attribute__((noinline)) uint8_t draw_wrapped_text(const char AVM_PROGMEM* text, uint8_t page,
                                                    uint8_t x, uint8_t baseline, uint8_t rows)
{
    Pager pager{page, rows, baseline, 0, 0};
    while(*text) {
#if defined(__AVM__)
        const char AVM_PROGMEM* line_end = strchr_P(text, '\n');
#else
        const char* line_end = strchr(text, '\n');
#endif
        const bool listing = line_end && line_end[1] && line_end[1] != '\n';
        // An empty line separates this block from the one above.
        if(pager.row && pager.row < rows) ++pager.row;
        const Pager above = pager;
        const char AVM_PROGMEM* const block = text;
        const uint8_t height = wrap_block(text, pager, x, listing);
        // Only its height tells whether a block should have gone to a new page
        // whole, so it is drawn as it is measured. One that should have is erased,
        // and wrapped again only if the new page is the one being drawn.
        if(pager.page != above.page && above.row && height <= rows) {
            if(above.page == page || above.page + 1 == page) {
                const uint8_t row = above.page == page ? above.row : 0;
                const uint8_t top = static_cast<uint8_t>(baseline - 5 + LINE_HEIGHT * row);
                if(top < 64) avm_draw_filled_rect_black(0, top, 128, static_cast<uint8_t>(64 - top));
            }
            pager.page = static_cast<uint8_t>(above.page + 1);
            pager.row = height;
            if(pager.page == page) {
                pager.row = 0;
                text = block;
                wrap_block(text, pager, x, listing);
            }
        }
    }
    return static_cast<uint8_t>(pager.page + 1);
}

} // namespace rogue
