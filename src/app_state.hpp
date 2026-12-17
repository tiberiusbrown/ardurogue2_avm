#pragma once

#include <stdint.h>

namespace rogue {

enum Mode : uint8_t {
    TITLE, PLAY, MENU, PROJECTILE_DIRECTION, WAND_DIRECTION, FULL_MAP, END, OBJECT_MAP, SPELL_MENU, SPELL_DIRECTION, SPELL_TARGET, TAMING_TARGET, COMPANIONS, DISMISS_CONFIRM, END_PENDING, CHARACTER, CLOSE_DIRECTION
};

// Menu rows in display order. The first MENU_ACTIONS form the actions page and
// the rest the game page; left and right switch between them.
enum MenuEntry : uint8_t {
    MENU_WAIT, MENU_USE, MENU_CAST, MENU_THROW, MENU_DROP, MENU_CLOSE_DOOR,
    MENU_CHARACTER, MENU_MAP, MENU_COMPANIONS, MENU_HELP, MENU_SAVE, MENU_ABANDON, MENU_ENTRIES
};
constexpr uint8_t MENU_ACTIONS = MENU_CHARACTER;
constexpr bool menu_game_page(uint8_t entry) { return entry >= MENU_ACTIONS; }

struct Ui {
    Mode mode;
    uint8_t selection, previous_buttons, held_direction;
    uint16_t next_repeat_ms;
    bool has_save, dirty, repeat_suppressed;
    uint8_t use_target = 0xff;
};

extern Ui ui;

} // namespace rogue
