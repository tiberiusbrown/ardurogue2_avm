#include "spells.hpp"
#include "companions.hpp"
#include <avm.h>
#include "app_state.hpp"
#include "game.hpp"
#include "features.hpp"
#include "help.hpp"
#include "inventory_view.hpp"
#include "persistence.hpp"
#include "render.hpp"
#include "status.hpp"
#include "ui.hpp"

namespace rogue {

Ui ui = {};

static uint8_t directional_press(uint8_t buttons, uint8_t edges)
{
    uint8_t direction = buttons & static_cast<uint8_t>(
        AVM_BUTTON_U | AVM_BUTTON_D | AVM_BUTTON_L | AVM_BUTTON_R);
    if(!direction) {
        ui.held_direction = 0;
        ui.repeat_suppressed = false;
        return 0;
    }
    uint16_t now = avm_millis();
    if(direction != ui.held_direction) {
        ui.held_direction = direction;
        ui.next_repeat_ms = static_cast<uint16_t>(now + 300);
        if(!(edges & direction))
            return 0;
        ui.repeat_suppressed = false;
    } else {
        if(ui.repeat_suppressed ||
           static_cast<int16_t>(now - ui.next_repeat_ms) < 0)
            return 0;
        ui.next_repeat_ms = static_cast<uint16_t>(now + 100);
    }
    if(direction & AVM_BUTTON_U) return AVM_BUTTON_U;
    if(direction & AVM_BUTTON_D) return AVM_BUTTON_D;
    if(direction & AVM_BUTTON_L) return AVM_BUTTON_L;
    if(direction & AVM_BUTTON_R) return AVM_BUTTON_R;
    return 0;
}

// Modal choice: owns its rendering and button loop, returning a real slot only.
// Modal loops release their rendering temporaries before gameplay resumes.
__attribute__((noinline)) static uint8_t choose_item_modal(
    const char AVM_PROGMEM* prompt_text, ItemTypeFilter item_type_filter)
{
    InventoryView view(game, item_type_filter);
    const uint8_t total = view.count(); // Inventory stays unchanged until this modal returns.
    if(!total) {
        render_inventory(prompt_text, view, NONE, 0, total);
        avm_display(false);
        for(;;) {
            avm_idle();
            uint8_t buttons = avm_buttons();
            uint8_t edges = static_cast<uint8_t>(buttons & ~ui.previous_buttons);
            ui.previous_buttons = buttons;
            directional_press(buttons, edges);
            if(edges & (AVM_BUTTON_A | AVM_BUTTON_B)) return NONE;
        }
    }
    uint8_t selection = view.first_slot();
    uint8_t selected_row = 1; // First item follows the first nonempty group header.
    uint8_t top = 0;
    for(;;) {
        render_inventory(prompt_text, view, selection, top, total);
        avm_display(false);
        for(;;) {
            avm_idle();
            uint8_t buttons = avm_buttons();
            uint8_t edges = static_cast<uint8_t>(buttons & ~ui.previous_buttons);
            ui.previous_buttons = buttons;
            uint8_t direction = directional_press(buttons, edges);
            if(edges & AVM_BUTTON_B) return NONE;
            if(edges & AVM_BUTTON_A) return selection;
            if(direction == AVM_BUTTON_U || direction == AVM_BUTTON_D) {
                selection = view.move(selection,
                    direction == AVM_BUTTON_U ? -1 : 1, selected_row, total);
                view.keep_row_visible(selected_row, total, top);
                break;
            }
        }
    }
}

// The help library: categories, then topics, then a topic's pages. B steps back
// out one level, and reading takes no turn.
__attribute__((noinline)) static void help_modal()
{
    uint8_t depth = 0, category = 0, topic = 0, page = 0;
    for(;;) {
        const uint8_t pages = render_help(depth, category, topic, page);
        avm_display(false);
        uint8_t edges, direction;
        do {
            avm_idle();
            uint8_t buttons = avm_buttons();
            edges = static_cast<uint8_t>(buttons & ~ui.previous_buttons);
            ui.previous_buttons = buttons;
            direction = directional_press(buttons, edges);
        } while(!direction && !(edges & (AVM_BUTTON_A | AVM_BUTTON_B)));
        if(edges & AVM_BUTTON_B) {
            if(!depth) return;
            --depth;
            continue;
        }
        const HelpCategory AVM_PROGMEM& group = help_categories[category];
        uint8_t& cursor = depth == 0 ? category : depth == 1 ? topic : page;
        const uint8_t count = depth == 0 ? HELP_CATEGORIES : depth == 1 ? group.topic_count : pages;
        // Pages also turn with left and right.
        const bool previous = direction == AVM_BUTTON_U || (depth == 2 && direction == AVM_BUTTON_L);
        const bool next = direction == AVM_BUTTON_D || (depth == 2 && direction == AVM_BUTTON_R);
        if(edges & AVM_BUTTON_A) {
            if(depth == 2) {
                if(page + 1 < count) ++page;
            } else if(++depth == 1) topic = 0;
            else page = 0;
        } else if(previous && cursor) --cursor;
        else if(next && cursor + 1 < count) ++cursor;
    }
}

__attribute__((noinline)) static bool yesno_modal(
    const char AVM_PROGMEM* prompt_text, const Item* item)
{
    status_clear();
    render_yesno_prompt(prompt_text, item);
    for(;;) {
        avm_idle();
        uint8_t buttons = avm_buttons();
        uint8_t edges = static_cast<uint8_t>(buttons & ~ui.previous_buttons);
        ui.previous_buttons = buttons;
        directional_press(buttons, edges);
        if(edges & AVM_BUTTON_A) return true;
        if(edges & AVM_BUTTON_B) return false;
    }
}

static void show_pickup_rejection(const char AVM_PROGMEM* message)
{
    render_play();
    status_clear();
    status(message);
    avm_display(false);
    for(;;) {
        avm_idle();
        uint8_t buttons = avm_buttons();
        uint8_t edges = static_cast<uint8_t>(buttons & ~ui.previous_buttons);
        ui.previous_buttons = buttons;
        directional_press(buttons, edges);
        if(edges & (AVM_BUTTON_A | AVM_BUTTON_B)) break;
    }
    status_clear();
}

__attribute__((noinline)) static uint8_t confirmed_pickup_swap()
{
    show_pickup_rejection(F("Your pack is full."));
    for(;;) {
        uint8_t slot = choose_item(F("Leave which item?"), nullptr);
        if(slot == NONE) { status_clear(); return NONE; }
        Item item = game.inventory[slot];
        if(item.type == YENDOR_AMULET) {
            show_pickup_rejection(F("You cannot leave the amulet of Yendor."));
            continue;
        }
        if(!inventory_item_removable(slot)) {
            show_pickup_rejection(F("The cursed item cannot be removed."));
            continue;
        }
        render_play();
        if(!yesno(F("Leave"), item)) { status_clear(); continue; }
        status_clear();
        return slot;
    }
}
__attribute__((noinline)) static void resolve_full_pack_pickup(uint8_t ground_slot)
{
    uint8_t slot = confirmed_pickup_swap();
    if(slot != NONE) swap_ground_item(ground_slot, slot);
}

__attribute__((noinline)) void prompt_stairs()
{
    if(game.paralyzed || session.ended) return;
    const char AVM_PROGMEM* question = nullptr;
    if(game.player == game.up) {
        if(!game.has_amulet) {
            status(F("The way up is closed until you find"));
            status(Item{YENDOR_AMULET, 1}, '.');
            return;
        }
        question = game.floor ? F("Go upstairs?") :
                                F("Leave the dungeon?");
    } else if(game.floor < FLOORS - 1 &&
              game.player == game.down) {
        if(game.has_amulet) {
            status_capitalize(); status(Item{YENDOR_AMULET, 1});
            status(F("calls you toward the surface."));
            return;
        }
        question = F("Go downstairs?");
    }
    if(!question) return;
    render_play();
    bool confirmed = yesno(question);
    status_clear();
    if(confirmed) take_stairs();
}

// The last drawn ground slot is on top, as in ArduRogue.
__attribute__((noinline)) void prompt_ground_items()
{
    uint8_t before = GROUND_ITEMS;
    while(!session.ended && !game.paralyzed) {
        uint8_t slot = ground_item_before(game.player, before);
        if(slot == NONE) break;
        before = slot;
        Item item = ground_item_info(slot);
        render_play();
        if(yesno(F("Pick up"), item)) {
            status_clear();
            if(take_item(slot) == PICKUP_NEEDS_SWAP)
                resolve_full_pack_pickup(slot);
        } else {
            status_clear();
        }
    }
}

static void begin_new_game()
{
    if(ui.has_save) {
        invalidate_saved_game();
    }
    start_new(avm_generate_random_seed());
    ui.has_save = false;
    ui.mode = PLAY;
    status_clear();
    status(F("Welcome to the dungeon."));
}

static uint8_t next_known_spell(uint8_t from, int8_t step) {
    for(uint8_t n = 0; n < SPELL_COUNT; ++n) {
        from = from == NONE ? (step > 0 ? 0 : SPELL_COUNT - 1) :
            static_cast<uint8_t>((from + SPELL_COUNT + step) % SPELL_COUNT);
        if(game.known_spells & spell_bit(from)) return from;
    }
    return NONE;
}
static uint8_t next_exchange_target(uint8_t from, int8_t step) {
    for(uint8_t n = 0; n < MONSTERS; ++n) {
        from = from == NONE ? (step > 0 ? 0 : MONSTERS - 1) :
            static_cast<uint8_t>((from + MONSTERS + step) % MONSTERS);
        if(exchange_target(from)) return from;
    }
    return NONE;
}
static uint8_t next_taming_target(uint8_t from, int8_t step) {
    for(uint8_t n = 0; n < HOSTILE_MONSTERS; ++n) {
        from = from == NONE ? (step > 0 ? 0 : HOSTILE_MONSTERS - 1) :
            static_cast<uint8_t>((from + HOSTILE_MONSTERS + step) % HOSTILE_MONSTERS);
        if(taming_target(from)) return from;
    }
    return NONE;
}
static uint8_t next_pet(uint8_t from, int8_t step) {
    for(uint8_t n = 0; n < PETS; ++n) {
        from = from == NONE ? (step > 0 ? HOSTILE_MONSTERS : MONSTERS - 1) :
            static_cast<uint8_t>(HOSTILE_MONSTERS + (from - HOSTILE_MONSTERS + PETS + step) % PETS);
        if(game.monsters[from].type) return from;
    }
    return NONE;
}
// Pick a direction or target for the known spell in ui.selection, or cast it now.
__attribute__((noinline)) static InputAction cast_selected()
{
    status_clear();
    defer_play_render();
    ui.dirty = true;
    if(game.paralyzed) {
        ui.mode = PLAY;
        status(F("You cannot cast now."));
    } else if(game.mana < spell_cost(ui.selection)) {
        ui.mode = PLAY;
        status(F("Not enough mana."));
    } else if(ui.mode == SPELL_TARGET) {
        ui.mode = PLAY;
        return INPUT_CAST_IMMEDIATE;
    } else if(spell_directional(ui.selection)) {
        ui.mode = SPELL_DIRECTION;
    } else if(ui.selection == EXCHANGE) {
        ui.use_target = next_exchange_target(NONE, 1);
        ui.mode = ui.use_target == NONE ? PLAY : SPELL_TARGET;
        if(ui.use_target == NONE) status(F("No visible target in range."));
    } else {
        ui.use_target = NONE;
        ui.mode = PLAY;
        return INPUT_CAST_IMMEDIATE;
    }
    return INPUT_NONE;
}

static InputAction aim_wand(uint8_t slot)
{
    defer_play_render();
    ui.selection = slot;
    if(!wand_needs_direction(game.inventory[slot])) return INPUT_WAND_IMMEDIATE;
    ui.mode = WAND_DIRECTION;
    return INPUT_NONE;
}

// A in the dungeon repeats the last spell, wand, throw/shot or equipment action.
__attribute__((noinline)) static InputAction repeat_last_action()
{
    if(game.paralyzed) {
        status(F("You cannot act!"));
        return INPUT_WAIT;
    }
    const uint8_t repeat = session.repeat_slot;
    if(repeat < INVENTORY) {
        const Item& item = game.inventory[repeat];
        ui.selection = repeat;
        ui.use_target = NONE;
        if((is_equipment(item.type) || is_offhand(item.type) ||
            is_ring(item.type) || is_amulet(item.type)) && !wielded_or_worn(repeat))
            return INPUT_USE_INVENTORY;
        // Cursed and unreliable wands fire without asking, so A never repeats them.
        if(is_wand(item.type) && !wand_afflicted(item)) return aim_wand(repeat);
        if(is_throwable_or_shootable(item.type)) {
            ui.mode = PROJECTILE_DIRECTION;
            return INPUT_NONE;
        }
    } else if(repeat != NONE) {
        ui.selection = static_cast<uint8_t>(repeat & ~REPEAT_SPELL);
        if(game.known_spells & spell_bit(ui.selection)) return cast_selected();
    }
    session.repeat_slot = NONE;
    status(F("There is nothing here."));
    return INPUT_WAIT;
}

// Defer wand/projectile activation to the main loop so this UI frame unwinds first.
__attribute__((noinline)) InputAction begin_close_door()
{
    ui.mode = PLAY;
    ui.dirty = true;
    status_clear();
    if(game.paralyzed) {
        status(F("You cannot act!"));
        return INPUT_WAIT;
    }
    uint8_t doors = 0, direction = 0;
    for(uint8_t i = 0; i < 4; ++i)
        if(open_door_beside(i)) {
            ++doors;
            direction = i;
        }
    if(!doors) status(F("There is no open door next to you."));
    else if(doors > 1) ui.mode = CLOSE_DIRECTION;
    else {
        ui.selection = direction;
        defer_play_render();
        return INPUT_CLOSE_DOOR;
    }
    return INPUT_NONE;
}

// Kept out of the main loop, whose frame would otherwise sit below every turn.
__attribute__((noinline)) InputAction handle_input(uint8_t buttons)
{
    bool moved = false;
    InputAction pending = INPUT_NONE;
    uint8_t edges = static_cast<uint8_t>(buttons & ~ui.previous_buttons);
    ui.previous_buttons = buttons;
    if(ui.mode == END_PENDING) {
        if(edges & (AVM_BUTTON_A | AVM_BUTTON_B)) {
            ui.mode = END;
            ui.dirty = true;
        }
        return INPUT_NONE;
    }
    if(ui.mode == PLAY && studying()) {
        if(edges & AVM_BUTTON_B) {
            status_clear(); cancel_study(); ui.dirty = true;
        } else if(static_cast<int16_t>(avm_millis() - ui.next_repeat_ms) >= 0) {
            ui.next_repeat_ms = static_cast<uint16_t>(avm_millis() + 90);
            ui.dirty = true;
            return INPUT_STUDY_TURN;
        }
        return INPUT_NONE;
    }
    uint8_t direction = directional_press(buttons, edges);
    if(ui.mode == COMPANIONS || ui.mode == DISMISS_CONFIRM) {
        if(edges & AVM_BUTTON_B) {
            if(ui.mode == COMPANIONS) status_clear(); // Erase the list from the status pane.
            ui.mode = ui.mode == COMPANIONS ? PLAY : COMPANIONS;
            ui.dirty = true;
        }
        else if(direction && ui.mode == COMPANIONS) {
            ui.selection = next_pet(ui.selection, direction == AVM_BUTTON_U || direction == AVM_BUTTON_L ? -1 : 1);
            ui.dirty = true;
        } else if(edges & AVM_BUTTON_A) {
            if(ui.mode == DISMISS_CONFIRM) { status_clear(); ui.use_target = ui.selection; ui.mode = PLAY; ui.dirty = true; return INPUT_DISMISS_PET; }
            if(ui.selection != NONE) ui.mode = DISMISS_CONFIRM;
            ui.dirty = true;
        }
        return INPUT_NONE;
    }
    if(ui.mode == TAMING_TARGET) {
        if(edges & AVM_BUTTON_B) { ui.mode = PLAY; status_clear(); ui.dirty = true; }
        else if(direction) { ui.use_target = next_taming_target(ui.use_target, direction == AVM_BUTTON_U || direction == AVM_BUTTON_L ? -1 : 1); ui.dirty = true; }
        else if(edges & AVM_BUTTON_A) { ui.mode = PLAY; status_clear(); defer_play_render(); ui.dirty = true; return INPUT_USE_INVENTORY; }
        return INPUT_NONE;
    }
    if(ui.mode == SPELL_MENU || ui.mode == SPELL_TARGET) {
        if(edges & AVM_BUTTON_B) {
            ui.mode = PLAY; status_clear(); ui.dirty = true;
        } else if(direction) {
            int8_t step = direction == AVM_BUTTON_U || direction == AVM_BUTTON_L ? -1 : 1;
            if(ui.mode == SPELL_MENU) ui.selection = next_known_spell(ui.selection, step);
            else ui.use_target = next_exchange_target(ui.use_target, step);
            ui.dirty = true;
        } else if(edges & AVM_BUTTON_A) {
            if(ui.mode == SPELL_MENU)
                session.repeat_slot = static_cast<uint8_t>(REPEAT_SPELL | ui.selection);
            return cast_selected();
        }
        return INPUT_NONE;
    }
    if(ui.mode == TITLE) {
        if(edges & AVM_BUTTON_A) {
            if(ui.has_save) {
                resume_saved_game();
                ui.mode = PLAY;
                ui.has_save = false;
                status_clear();
                status(F("Welcome back to the dungeon."));
            } else {
                begin_new_game();
            }
            ui.dirty = true;
        } else if(ui.has_save && (edges & AVM_BUTTON_B)) {
            begin_new_game();
            ui.dirty = true;
        }
        return INPUT_NONE;
    }
    if(ui.mode == END) {
        if(edges & (AVM_BUTTON_A | AVM_BUTTON_B)) {
            ui.mode = TITLE;
            ui.dirty = true;
        }
        return INPUT_NONE;
    }
    if(ui.mode == FULL_MAP || ui.mode == OBJECT_MAP || ui.mode == CHARACTER) {
        if(edges & (AVM_BUTTON_A | AVM_BUTTON_B)) {
            ui.mode = PLAY;
            status_clear();
            ui.dirty = true;
        }
        return INPUT_NONE;
    }
    if(ui.mode == CLOSE_DIRECTION) {
        if(!(edges & AVM_BUTTON_B) && !direction) return INPUT_NONE;
        ui.mode = PLAY;
        status_clear();
        ui.dirty = true;
        if(edges & AVM_BUTTON_B) return INPUT_NONE;
        ui.selection = direction == AVM_BUTTON_U ? 0 : direction == AVM_BUTTON_R ? 1 :
                       direction == AVM_BUTTON_D ? 2 : 3;
        defer_play_render();
        return INPUT_CLOSE_DOOR;
    }
    if(ui.mode == PROJECTILE_DIRECTION || ui.mode == WAND_DIRECTION || ui.mode == SPELL_DIRECTION) {
        if(edges & AVM_BUTTON_B) {
            ui.mode = PLAY;
            status_clear();
            ui.dirty = true;
        } else if(direction) {
            bool wand_direction = ui.mode == WAND_DIRECTION;
            bool spell_direction = ui.mode == SPELL_DIRECTION;
            ui.mode = PLAY;
            status_clear();
            defer_play_render();
            if(spell_direction) {
                ui.dirty = true;
                return direction == AVM_BUTTON_U ? INPUT_CAST_UP : direction == AVM_BUTTON_R ? INPUT_CAST_RIGHT :
                       direction == AVM_BUTTON_D ? INPUT_CAST_DOWN : INPUT_CAST_LEFT;
            } else if(wand_direction) {
                ui.dirty = true;
                return direction == AVM_BUTTON_U ? INPUT_WAND_UP :
                       direction == AVM_BUTTON_R ? INPUT_WAND_RIGHT :
                       direction == AVM_BUTTON_D ? INPUT_WAND_DOWN :
                                                   INPUT_WAND_LEFT;
            } else {
                ui.dirty = true;
                return direction == AVM_BUTTON_U ? INPUT_PROJECTILE_UP :
                       direction == AVM_BUTTON_R ? INPUT_PROJECTILE_RIGHT :
                       direction == AVM_BUTTON_D ? INPUT_PROJECTILE_DOWN : INPUT_PROJECTILE_LEFT;
            }
        }
        return INPUT_NONE;
    }
    if(ui.mode == MENU) {
        const bool game_page = menu_game_page(ui.selection);
        const uint8_t first = game_page ? MENU_ACTIONS : 0;
        const uint8_t last = (game_page ? MENU_ENTRIES : MENU_ACTIONS) - 1;
        if(direction == AVM_BUTTON_U && ui.selection > first) {
            --ui.selection;
            ui.dirty = true;
        } else if(direction == AVM_BUTTON_D && ui.selection < last) {
            ++ui.selection;
            ui.dirty = true;
        } else if(edges & (AVM_BUTTON_L | AVM_BUTTON_R)) {
            // Only a fresh press turns the page, so holding it does not flicker.
            ui.selection = game_page ? 0 : MENU_ACTIONS;
            ui.dirty = true;
        } else if(edges & AVM_BUTTON_B) {
            ui.mode = PLAY;
            status_clear();
            ui.dirty = true;
        } else if(edges & AVM_BUTTON_A) {
            switch(ui.selection) {
            case MENU_WAIT:
                ui.mode = PLAY;
                status_clear();
                status(F("You wait and search."));
                pending = INPUT_WAIT_SEARCH;
                break;
            case MENU_USE: {
                ui.mode = PLAY;
                uint8_t slot = choose_item(F("Use which item?"), nullptr);
                if(slot != NONE) {
                    uint8_t type = game.inventory[slot].type;
                    uint8_t target = NONE;
                    if(is_wand(type) || is_relic_wand(type)) {
                        status_clear();
                        // A never repeats a relic's precious charges.
                        if(is_wand(type)) session.repeat_slot = slot;
                        pending = aim_wand(slot);
                    } else if(type == SCROLL_TAMING) {
                        ui.selection = slot;
                        ui.use_target = next_taming_target(NONE, 1);
                        status_clear();
                        if(free_pet_slot() == NONE) status(F("You already have four companions."));
                        else if(ui.use_target == NONE) status(F("No visible target in range."));
                        else ui.mode = TAMING_TARGET;
                        break;
                    } else if(type == SPELLBOOK) {
                        target = choose_book_spell(slot);
                        if(target == NONE) { status_clear(); break; }
                    } else if(type == SCROLL_IDENTIFY)
                        target = choose_item(F("Identify which item?"), nullptr);
                    else if(type == SCROLL_ENCHANT)
                        target = choose_item(F("Enchant which item?"), nullptr);
                    else if(type == SCROLL_REMOVE_CURSE)
                        target = choose_item(F("Uncurse which item?"), nullptr);
                    if(!is_wand(type) && !is_relic_wand(type) && ui.mode != WAND_DIRECTION) {
                        status_clear();
                        // Pagination restores the background if needed; the
                        // main loop otherwise draws only the completed turn.
                        defer_play_render();
                        if((type == SCROLL_IDENTIFY || type == SCROLL_ENCHANT ||
                            type == SCROLL_REMOVE_CURSE) && target == NONE) break;
                        ui.selection = slot;
                        ui.use_target = target;
                        pending = INPUT_USE_INVENTORY;
                    }
                } else status_clear();
                break;
            }
            case MENU_DROP: {
                ui.mode = PLAY;
                uint8_t slot = choose_item(F("Drop which item?"), nullptr);
                if(slot != NONE) {
                    status_clear();
                    defer_play_render();
                    DropDisposition disposition = drop_disposition(slot);
                    if(disposition == DROP_DISCARD_ALL ||
                       disposition == DROP_DISCARD_REST) {
                        bool confirmed = disposition == DROP_DISCARD_REST
                            ? yesno(F("Discard the rest?"))
                            : (is_stackable(game.inventory[slot].type)
                                ? yesno(F("Discard this item?"))
                                : yesno(F("Discard"), game.inventory[slot]));
                        status_clear();
                        if(confirmed) { ui.selection = slot; pending = INPUT_DISCARD; }
                    } else {
                        ui.selection = slot; pending = INPUT_DROP;
                    }
                } else status_clear();
                break;
            }
            case MENU_THROW: {
                ui.mode = PLAY;
                uint8_t slot = choose_item(F("Throw/Shoot what?"), is_throwable_or_shootable);
                if(slot != NONE) {
                    ui.selection = slot;
                    session.repeat_slot = slot;
                    ui.mode = PROJECTILE_DIRECTION;
                } else {
                    status_clear();
                    InventoryView projectiles(game, is_throwable_or_shootable);
                    if(!projectiles.count()) {
                        status(F("You have nothing to throw or shoot."));
                    }
                }
                break;
            }
            case MENU_CLOSE_DOOR: pending = begin_close_door(); break;
            case MENU_CHARACTER: ui.mode = CHARACTER; status_clear(); break;
            case MENU_HELP:
                help_modal();
                render_play(); // The menu reopens beside the dungeon.
                break;
            case MENU_MAP: ui.mode = FULL_MAP; break;
            case MENU_SAVE:
                save_resumable_game();
                ui.has_save = true;
                ui.mode = TITLE;
                break;
            case MENU_COMPANIONS: ui.mode = COMPANIONS; ui.selection = next_pet(NONE, 1); status_clear(); break;
            case MENU_CAST:
                status_clear();
                ui.mode = SPELL_MENU;
                ui.selection = next_known_spell(NONE, 1);
                if(ui.selection == NONE) { ui.mode = PLAY; status(F("You know no spells.")); }
                break;
            case MENU_ABANDON:
                render_play();
                if(yesno(F("Abandon this game?"))) {
                    status_clear(); // The answered prompt would stay on the last frame.
                    finish(CAUSE_QUIT);
                }
                break;
            }
            ui.dirty = true;
        }
        return pending;
    }
    if(edges & AVM_BUTTON_B) {
        ui.mode = MENU;
        ui.selection = 0;
    } else if(direction) {
        status_clear();
        int8_t dx = direction == AVM_BUTTON_L ? -1 :
                    direction == AVM_BUTTON_R ? 1 : 0;
        int8_t dy = direction == AVM_BUTTON_U ? -1 :
                    direction == AVM_BUTTON_D ? 1 : 0;
        pending = dx > 0 ? INPUT_MOVE_RIGHT : dx < 0 ? INPUT_MOVE_LEFT : dy > 0 ? INPUT_MOVE_DOWN : INPUT_MOVE_UP;
    } else if(edges & AVM_BUTTON_A) {
        status_clear();
        pending = repeat_last_action();
    } else {
        return INPUT_NONE;
    }
    ui.dirty = true;
    return moved ? INPUT_MOVED : pending;
}

__attribute__((noinline)) InputAction resolve_move_input(InputAction input)
{
    if(input < INPUT_MOVE_UP || input > INPUT_MOVE_LEFT) return input;
    Position old = game.player;
    int8_t dx = input == INPUT_MOVE_RIGHT ? 1 : input == INPUT_MOVE_LEFT ? -1 : 0;
    int8_t dy = input == INPUT_MOVE_DOWN ? 1 : input == INPUT_MOVE_UP ? -1 : 0;
    uint8_t dog = begin_player_move(dx, dy);
    if(dog != NONE) { ui.use_target = dog; return INPUT_FEED_DOG; }
    return !session.ended && game.player != old ? INPUT_MOVED : INPUT_NONE;
}

uint8_t choose_item(const char AVM_PROGMEM* prompt_text,
                           ItemTypeFilter item_type_filter)
{
    return choose_item_modal(prompt_text, item_type_filter);
}

__attribute__((noinline)) uint8_t choose_book_spell(uint8_t slot)
{
    if(slot >= INVENTORY || game.inventory[slot].type != SPELLBOOK) return NONE;
    uint8_t book = game.inventory[slot].info;
    SpellbookView view{spellbook_mask(book), game.known_spells};
    uint8_t selection = view.move(NONE, 1), top = 0;
    if(selection == NONE) return NONE;
    for(;;) {
        InventoryView::keep_row_visible(view.position(selection), view.count(), top,
                                        SPELLBOOK_VISIBLE_ROWS);
        render_spellbook(book, view, selection, top);
        avm_display(false);
        for(;;) {
            avm_idle();
            uint8_t buttons = avm_buttons();
            uint8_t edges = static_cast<uint8_t>(buttons & ~ui.previous_buttons);
            ui.previous_buttons = buttons;
            uint8_t direction = directional_press(buttons, edges);
            if(edges & AVM_BUTTON_B) return NONE;
            if(edges & AVM_BUTTON_A) return selection;
            if(direction == AVM_BUTTON_U || direction == AVM_BUTTON_D) {
                selection = view.move(selection, direction == AVM_BUTTON_U ? -1 : 1);
                break;
            }
        }
    }
}

bool yesno(const char AVM_PROGMEM* prompt_text)
{
    return yesno_modal(prompt_text, nullptr);
}

__attribute__((noinline)) bool yesno(const char AVM_PROGMEM* prompt_text, Item item)
{
    return yesno_modal(prompt_text, &item);
}
} // namespace rogue

namespace rogue {
static const char PROGMEM* feature_prompt(uint8_t type) {
    switch(type) {
    case FEATURE_FOUNTAIN: return F("Drink from the fountain?");
    case FEATURE_HEALING_SPRING: return F("Drink from the healing spring?");
    case FEATURE_ALTAR: return F("Pray at the altar?");
    case FEATURE_SACRIFICIAL_ALTAR: return F("Make an offering?");
    case FEATURE_ENCHANTED_FORGE: return F("Use the enchanted forge?");
    case FEATURE_STATUE: return F("Investigate the statue?");
    case FEATURE_SARCOPHAGUS: return F("Open the sarcophagus?");
    case FEATURE_RUNESTONE: return F("Touch the runestone?");
    default: return F("Dip an item into the pool?");
    }
}
// Feeding a dog is a yes/no choice resolved after the move frame unwinds. The
// bumped dog's slot travels in ui.use_target from resolve_move_input.
__attribute__((noinline)) void prompt_dog_feeding()
{
    uint8_t dog = ui.use_target;
    ui.use_target = NONE;
    if(dog >= HOSTILE_MONSTERS || session.ended) return;
    render_play();
    bool accepted = yesno(F("Give the dog some food?"));
    status_clear();
    complete_dog_feeding(dog, accepted);
}
static bool sacrifice_filter(uint8_t type) { return type != YENDOR_AMULET; }
static bool pool_filter(uint8_t type) { return is_equipment(type) || is_wand(type) || is_ring(type) || is_amulet(type); }
__attribute__((noinline)) FeatureChoice prompt_feature() {
    FeatureChoice choice;
    uint8_t index = session.pending_feature;
    if(!session.pending_move || index >= MAP_FEATURES || session.ended) return choice;
    uint8_t type = feature_type(game.features[index].id);
    // Show the completed step before asking, as for ground items and stairs.
    render_play();
    choice.accept = yesno(feature_prompt(type));
    status_clear();
    if(choice.accept && (type == FEATURE_SACRIFICIAL_ALTAR || type == FEATURE_ENCHANTED_FORGE || type == FEATURE_ALCHEMICAL_POOL)) {
        choice.slot = choose_item(F("Choose an item:"), type == FEATURE_ENCHANTED_FORGE ? is_equipment :
            type == FEATURE_ALCHEMICAL_POOL ? pool_filter : sacrifice_filter);
        // Results may paginate before the main loop redraws the completed turn.
        status_clear();
        defer_play_render();
        if(choice.slot != NONE && !feature_accepts_item(type, choice.slot)) {
            status(F("That item cannot be offered.")); choice.slot = NONE;
        }
    }
    return choice;
}
}
