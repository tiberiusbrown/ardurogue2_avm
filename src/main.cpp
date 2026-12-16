#include "spells.hpp"
#include "companions.hpp"
#include <avm.h>
#include "app_state.hpp"
#include "game.hpp"
#include "persistence.hpp"
#include "render.hpp"
#include "status.hpp"
#include "ui.hpp"
#if defined(ARDUROGUE2_BENCH)
#include "../bench/bench.hpp"
#endif

using namespace rogue;

extern "C" int main()
{
    avm_set_text_font(AVM_FONT_BR5D);
#if defined(ARDUROGUE2_BENCH)
    bench_select();
    bench_setup();
    ui = {};
    ui.mode = PLAY;
#else
    ui.has_save = load_saved_game();
    ui.mode = TITLE;
    session.repeat_slot = NONE;
#endif
    ui.dirty = true;
    render();
#if !defined(ARDUROGUE2_BENCH)
    // The A press that launched the game from the bootloader is not input:
    // wait until the button has stayed up long enough to have settled.
    for(uint16_t released = static_cast<uint16_t>(avm_millis());
        static_cast<uint16_t>(avm_millis() - released) < 20;) {
        if(avm_buttons() & AVM_BUTTON_A) released = static_cast<uint16_t>(avm_millis());
        avm_idle();
    }
#endif

    for(;;) {
        // Sleep until an interrupt, then process button edges or a held repeat.
        avm_idle();
        uint8_t buttons = avm_buttons();
        if((studying() && static_cast<int16_t>(avm_millis() - ui.next_repeat_ms) >= 0) || buttons != ui.previous_buttons ||
           (ui.held_direction && !ui.repeat_suppressed &&
            static_cast<int16_t>(avm_millis() -
               ui.next_repeat_ms) >= 0)) {
            InputAction input = resolve_move_input(handle_input(buttons));
            if(input == INPUT_DROP || input == INPUT_DISCARD) drop_inventory(ui.selection, input == INPUT_DISCARD);
            if(input == INPUT_WAIT_SEARCH) wait_search();
            if(input == INPUT_CLOSE_DOOR) close_door_toward(ui.selection);
            if(input == INPUT_WAIT) end_turn();
            if(input == INPUT_DISMISS_PET) dismiss_pet(ui.use_target);
            if(input == INPUT_STUDY_TURN) { status_clear(); advance_study(); }
            if(input >= INPUT_CAST_UP && input <= INPUT_CAST_IMMEDIATE) {
                int8_t dx = input == INPUT_CAST_RIGHT ? 1 : input == INPUT_CAST_LEFT ? -1 : 0;
                int8_t dy = input == INPUT_CAST_UP ? -1 : input == INPUT_CAST_DOWN ? 1 : 0;
                cast_spell(ui.selection, dx, dy, ui.use_target);
            }
            if(input == INPUT_USE_INVENTORY) {
                use_inventory(ui.selection, ui.use_target);
                if(studying()) status_clear();
            }
            if(input == INPUT_FEED_DOG) prompt_dog_feeding();
            Position pickup_position{NONE, NONE};
            if(session.pending_pickups) {
                pickup_position = game.player;
                prompt_ground_items();
                // Newly created feature gifts still deserve their normal offer.
                if(item_at(game.player) == NONE) pickup_position = {NONE, NONE};
                complete_ground_pickups();
            }
            if(session.pending_move) {
                FeatureChoice choice = prompt_feature();
                complete_player_move(choice);
            }
            if(input == INPUT_MOVED && !session.ended) {
                if(game.player != pickup_position) prompt_ground_items();
                prompt_stairs();
            } else if(input >= INPUT_PROJECTILE_UP && input <= INPUT_PROJECTILE_LEFT) {
                int8_t dx = input == INPUT_PROJECTILE_RIGHT ? 1 : input == INPUT_PROJECTILE_LEFT ? -1 : 0;
                int8_t dy = input == INPUT_PROJECTILE_UP ? -1 : input == INPUT_PROJECTILE_DOWN ? 1 : 0;
                if(!throw_or_shoot(ui.selection, dx, dy)) ui.mode = PROJECTILE_DIRECTION;
            } else if(input >= INPUT_WAND_UP &&
                      input <= INPUT_WAND_IMMEDIATE) {
                int8_t dx = input == INPUT_WAND_RIGHT ? 1 :
                            input == INPUT_WAND_LEFT ? -1 : 0;
                int8_t dy = input == INPUT_WAND_UP ? -1 :
                            input == INPUT_WAND_DOWN ? 1 : 0;
                if(!use_wand(ui.selection, dx, dy) &&
                   input != INPUT_WAND_IMMEDIATE)
                    ui.mode = WAND_DIRECTION;
            }
        }
        if(session.object_detection) {
            session.object_detection = false;
            ui.mode = OBJECT_MAP;
            ui.dirty = true;
        }
        if(session.ended) {
            // Said here so that it follows everything else the turn reported.
            if(run_result(session.end_cause) == DEATH) status(F("You die..."));
            save_finished_game();
            ui.has_save = false;
            ui.mode = END_PENDING; // Keep the final play frame until the next press.
            session.ended = false;
            ui.dirty = true;
        }
        if(ui.dirty)
            render();
    }
}
