#include "status.hpp"
#include "companions.hpp"
#include "spells.hpp"
#include "app_state.hpp"
#include "game.hpp"
#include "inventory_view.hpp"
#include "render.hpp"
#include "world.hpp"
#include "ui.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

// The help screens draw through the shim's real calls.
uint8_t __avm_framebuffer[1024] = {};
void (*avm_test_text_hook)(int16_t, int16_t, const char*) = nullptr;
uint8_t avm_test_buttons[16] = {};
uint8_t avm_test_button_count = 0;
uint8_t avm_test_button_index = 0;

static unsigned play_renders = 0;
static unsigned full_renders = 0;
static unsigned inventory_renders = 0;
static unsigned deferred_renders = 0;
static bool play_render_pending = false;
static uint8_t last_inventory_total = 0;
static void require(bool condition, const char* message);

namespace rogue {
Game game = {};
bool status_has_message() { return false; }
const char* status_word(const char*) { return nullptr; }
void status_words(const char*) { study_status_output();}
void status_suffix(char) {}
void status_capitalize() {}
void status(const char*) { study_status_output();}
void status(const char*, char) { study_status_output();}
void status(Item) { study_status_output();}
void status(Item, char) { study_status_output();}
void status_the(Item item, char punctuation) { status(item, punctuation); }
void status_bare(Item item) { status(item); }
void status_plural(Item item, char punctuation) { status(item, punctuation); }
void status_visible_monster(const Monster& m) { status(m); }
void status(const Monster&) { study_status_output();}
void status(const Monster&, char) { study_status_output();}
void status_number(uint8_t) { study_status_output();}
void status_number(uint8_t, char) { study_status_output();}
void status_clear() {}
void defer_play_render() { ++deferred_renders; play_render_pending = true; }
void render_play() { ++play_renders; play_render_pending = false; }
void restore_play_render() { if(play_render_pending) render_play(); }
void render_inventory(const char*, const InventoryView& view, uint8_t selection,
                      uint8_t top, uint8_t total)
{
    require(total == view.count(), "modal reused a stale inventory count");
    if(total) {
        uint8_t row = view.position(selection);
        require(row != NONE && row >= top && row < top + INVENTORY_VISIBLE_ROWS,
                "modal selection row left its viewport");
    } else require(selection == NONE && top == 0, "empty modal retained a selection");
    last_inventory_total = total;
    ++inventory_renders;
}
void render_spellbook(uint8_t, const SpellbookView&, uint8_t, uint8_t) {}
void render_yesno_prompt(const char*, const Item*) { restore_play_render(); }
void render() { ++full_renders; play_render_pending = false; }
void animate_arrow(Position, int8_t, int8_t, uint8_t) {}
void animate_lightning(Position, Position) {}
void animate_ray(Position, int8_t, int8_t, uint8_t) {}
void animate_fire_burst(Position) {}
void animate_spreading_rays(Position, const uint8_t[4]) {}
void animate_fire_bursts(const Position*, uint8_t, bool) {}
void invalidate_saved_game() {}
void resume_saved_game() {}
void save_resumable_game() {}
}

static void require(bool condition, const char* message)
{
    if(!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

static rogue::InputAction dispatch_input(uint8_t buttons)
{
    using namespace rogue;
    InputAction input = resolve_move_input(handle_input(buttons));
    if(input == INPUT_DROP || input == INPUT_DISCARD) drop_inventory(ui.selection, input == INPUT_DISCARD);
    if(input == INPUT_WAIT_SEARCH) wait_search();
    if(input == INPUT_WAIT) end_turn();
    if(input == INPUT_CLOSE_DOOR) close_door_toward(ui.selection);
    if(input == INPUT_DISMISS_PET) dismiss_pet(ui.use_target);
    if(input == INPUT_USE_INVENTORY) use_inventory(ui.selection, ui.use_target);
    if(session.object_detection) { session.object_detection=false; ui.mode=OBJECT_MAP; }
    if(input >= INPUT_PROJECTILE_UP && input <= INPUT_PROJECTILE_LEFT) {
        int8_t dx=input==INPUT_PROJECTILE_RIGHT ? 1 : input==INPUT_PROJECTILE_LEFT ? -1 : 0;
        int8_t dy=input==INPUT_PROJECTILE_UP ? -1 : input==INPUT_PROJECTILE_DOWN ? 1 : 0;
        if(!throw_or_shoot(ui.selection,dx,dy)) ui.mode=PROJECTILE_DIRECTION;
    }
    if(input >= INPUT_WAND_UP && input <= INPUT_WAND_IMMEDIATE) {
        int8_t dx = input == INPUT_WAND_RIGHT ? 1 :
                    input == INPUT_WAND_LEFT ? -1 : 0;
        int8_t dy = input == INPUT_WAND_UP ? -1 :
                    input == INPUT_WAND_DOWN ? 1 : 0;
        if(!use_wand(ui.selection, dx, dy) && input != INPUT_WAND_IMMEDIATE)
            ui.mode = WAND_DIRECTION;
    }
    return input;
}

// One adjacent open door closes at once; with two, a direction is asked for.
static void check_close_door_flow()
{
    using namespace rogue;
    auto setup = [](uint8_t doors) {
        start_new(71);
        std::memset(game.walls, 0, sizeof game.walls);
        std::memset(game.monsters, 0, sizeof game.monsters);
        std::memset(game.ground, 0, sizeof game.ground);
        std::memset(game.features, 0, sizeof game.features);
        game.player = {20, 15}; game.hp = game.max_hp = 100; game.hunger = 255;
        game.doors[0] = {{21, 15 | DOOR_OPEN}};
        game.doors[1] = {{20, 14 | DOOR_OPEN}};
        game.door_count = doors;
        ui = {}; ui.mode = PLAY;
    };
    setup(0);
    require(begin_close_door() == INPUT_NONE && ui.mode == PLAY, "closed a door that is not there");
    setup(1);
    require(begin_close_door() == INPUT_CLOSE_DOOR && ui.selection == 1 && ui.mode == PLAY,
            "one open door still asked for a direction");
    setup(2);
    require(begin_close_door() == INPUT_NONE && ui.mode == CLOSE_DIRECTION,
            "two open doors did not ask for a direction");
    require(dispatch_input(AVM_BUTTON_B) == INPUT_NONE && ui.mode == PLAY &&
            door_open(0) && door_open(1), "B did not cancel closing");
    setup(2);
    begin_close_door();
    require(dispatch_input(AVM_BUTTON_U) == INPUT_CLOSE_DOOR && ui.mode == PLAY &&
            door_open(0) && !door_open(1), "direction closed the wrong door");
    setup(1);
    game.paralyzed = 3;
    require(begin_close_door() == INPUT_WAIT && door_open(0), "a paralyzed player closed a door");
}

// Bumping a dog asks a yes/no question after the move frame: B declines with no
// effect, while A feeds it and spends the turn.
static void check_dog_feeding_prompt()
{
    using namespace rogue;
    for(bool accept : {false, true}) {
        start_new(71); std::memset(game.monsters,0,sizeof game.monsters); std::memset(game.inventory,0,sizeof game.inventory);
        std::memset(game.walls,0,sizeof game.walls);
        game.player={20,15}; game.hp=game.max_hp=100; game.hunger=255; game.speed=1;
        game.inventory[0]={FOOD,1};
        game.monsters[0]={{21,15},DOG,6,0,{0,0},0};
        ui={}; ui.mode=PLAY;
        const uint8_t answer[]={0,accept ? AVM_BUTTON_A : AVM_BUTTON_B};
        std::memcpy(avm_test_buttons,answer,sizeof answer);
        avm_test_button_count=sizeof answer; avm_test_button_index=0;
        uint8_t turns=game.turns;
        require(dispatch_input(AVM_BUTTON_R)==INPUT_FEED_DOG && ui.use_target==0 &&
                game.player==Position{20,15} && game.turns==turns && game.monsters[0].hp==6,
                "dog bump resolved before the move frame unwound");
        prompt_dog_feeding();
        require(ui.use_target==NONE, "dog prompt kept its target after answering");
        if(accept) {
            require(!game.inventory[0].type && game.monsters[0].type==NO_MONSTER &&
                    game.monsters[12].type==DOG && game.turns==uint8_t(turns+1),
                    "accepting the dog prompt did not feed the dog");
        } else {
            require(item_value(game.inventory[0])==1 && game.monsters[0].type==DOG &&
                    game.turns==turns && game.monsters[12].type==NO_MONSTER,
                    "declining the dog prompt changed the game");
        }
    }
}

// Press and release one button in the dungeon or a prompt.
static rogue::InputAction press(uint8_t button)
{
    using namespace rogue;
    InputAction input = handle_input(button);
    handle_input(0);
    return input;
}

static void repeat_fixture()
{
    using namespace rogue;
    start_new(71);
    std::memset(game.walls, 0, sizeof game.walls);
    std::memset(game.monsters, 0, sizeof game.monsters);
    std::memset(game.inventory, 0, sizeof game.inventory);
    game.offhand_slot = game.helm_slot = game.boots_slot = NONE;
    game.door_count = 0;
    game.player = {10, 10};
    game.hp = game.max_hp = 200;
    game.mana = 16;
    ui = {};
    ui.mode = PLAY;
    avm_test_button_count = avm_test_button_index = 0;
}

static void open_menu_row(uint8_t row)
{
    using namespace rogue;
    require(press(AVM_BUTTON_B) == INPUT_NONE && ui.mode == MENU && ui.selection == MENU_WAIT,
            "B did not open the menu at its first row");
    uint8_t first = 0;
    if(menu_game_page(row)) {
        press(AVM_BUTTON_R);
        first = MENU_ACTIONS;
    }
    for(uint8_t i = first; i < row; ++i) press(AVM_BUTTON_D);
    require(ui.selection == row, "menu navigation missed a row");
}

// A inside a modal list: release, then confirm its first entry.
static rogue::InputAction confirm_first_entry()
{
    avm_test_buttons[0] = 0;
    avm_test_buttons[1] = AVM_BUTTON_A;
    avm_test_button_count = 2;
    avm_test_button_index = 0;
    return press(AVM_BUTTON_A);
}

static void check_menu_and_character_screen()
{
    using namespace rogue;
    repeat_fixture();
    open_menu_row(MENU_ABANDON);
    press(AVM_BUTTON_D);
    require(ui.selection == MENU_ABANDON, "menu ran past its last row");
    press(AVM_BUTTON_B);
    // Each page keeps to its own rows; left or right turns to the other's top.
    open_menu_row(MENU_CLOSE_DOOR);
    press(AVM_BUTTON_D);
    require(ui.selection == MENU_CLOSE_DOOR, "actions page ran into the game page");
    press(AVM_BUTTON_L);
    require(ui.selection == MENU_CHARACTER, "left did not turn to the game page");
    press(AVM_BUTTON_U);
    require(ui.selection == MENU_CHARACTER, "game page ran into the actions page");
    press(AVM_BUTTON_D);
    press(AVM_BUTTON_R);
    require(ui.selection == MENU_WAIT, "right did not turn back to the actions page");
    press(AVM_BUTTON_B);
    {
        Game before = game;
        open_menu_row(MENU_CLOSE_DOOR);
        require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == PLAY &&
                !std::memcmp(&before, &game, sizeof game),
                "Close Door with no open door did not just report it");
    }
    {
        // Help runs its own loop: into a category and a topic, through its pages,
        // and back out one level per B to the same menu row. No turn passes.
        open_menu_row(MENU_HELP);
        const Game before = game;
        const uint8_t script[] = {0, AVM_BUTTON_A, 0, AVM_BUTTON_A, 0, AVM_BUTTON_A, 0,
                                  AVM_BUTTON_L, 0, AVM_BUTTON_B, 0, AVM_BUTTON_B, 0, AVM_BUTTON_B};
        static_assert(sizeof script <= sizeof avm_test_buttons, "button script too long");
        std::memcpy(avm_test_buttons, script, sizeof script);
        avm_test_button_count = sizeof script;
        avm_test_button_index = 0;
        const unsigned renders = play_renders;
        require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == MENU && ui.selection == MENU_HELP,
                "Help did not return to its menu row");
        require(avm_test_button_index == sizeof script, "Help did not take each level's B");
        require(play_renders == renders + 1 && !std::memcmp(&before, &game, sizeof game),
                "Help did not restore the dungeon or took a turn");
        press(AVM_BUTTON_B);
    }
    for(uint8_t dismiss : {uint8_t(AVM_BUTTON_A), uint8_t(AVM_BUTTON_B)}) {
        open_menu_row(MENU_CHARACTER);
        Game before = game;
        require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == CHARACTER,
                "Character row did not open the character screen");
        require(press(AVM_BUTTON_U) == INPUT_NONE && ui.mode == CHARACTER,
                "direction left the character screen");
        require(press(dismiss) == INPUT_NONE && ui.mode == PLAY &&
                !std::memcmp(&before, &game, sizeof game),
                "character screen spent a turn or changed state");
    }
}

static void check_repeat_action()
{
    using namespace rogue;
    // Nothing to repeat: A still waits.
    repeat_fixture();
    require(press(AVM_BUTTON_A) == INPUT_WAIT && ui.mode == PLAY, "A without a repeat did not wait");

    // Menu to Magic Dart is one row down; A then reopens its direction prompt.
    repeat_fixture();
    open_menu_row(MENU_CAST);
    require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == SPELL_MENU, "Cast Spell row");
    require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == SPELL_DIRECTION, "spell pick");
    press(AVM_BUTTON_B);
    Game before = game;
    require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == SPELL_DIRECTION &&
            ui.selection == MAGIC_DART && !std::memcmp(&before, &game, sizeof game),
            "A did not repeat the directional spell");
    require(press(AVM_BUTTON_R) == INPUT_CAST_RIGHT && ui.mode == PLAY, "repeated spell direction");

    // Self spells cast at once; missing mana keeps the repeat without a turn.
    game.known_spells |= spell_bit(BLINK);
    session.repeat_slot = REPEAT_SPELL | BLINK;
    ui.use_target = 3;
    require(press(AVM_BUTTON_A) == INPUT_CAST_IMMEDIATE && ui.selection == BLINK &&
            ui.use_target == NONE && ui.mode == PLAY, "A did not repeat the self spell");
    game.mana = 0;
    before = game;
    require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == PLAY &&
            session.repeat_slot == (REPEAT_SPELL | BLINK) &&
            !std::memcmp(&before, &game, sizeof game), "repeat without mana");
    game.paralyzed = 3;
    require(press(AVM_BUTTON_A) == INPUT_WAIT && session.repeat_slot == (REPEAT_SPELL | BLINK),
            "paralysis discarded the repeat");
    game.paralyzed = 0;
    session.repeat_slot = REPEAT_SPELL | SHOCKWAVE; // Not learned.
    require(press(AVM_BUTTON_A) == INPUT_WAIT && session.repeat_slot == NONE, "unknown spell repeated");

    // Wands picked from Use Item repeat through their own aiming rules.
    repeat_fixture();
    game.inventory[0] = {WAND_FIRE, 3};
    open_menu_row(MENU_USE);
    require(confirm_first_entry() == INPUT_NONE && ui.mode == WAND_DIRECTION &&
            session.repeat_slot == 0, "wand pick was not remembered");
    press(AVM_BUTTON_B);
    require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == WAND_DIRECTION && ui.selection == 0,
            "A did not repeat the wand");
    press(AVM_BUTTON_B);
    set_wand_modifier(game.inventory[0], WAND_SPREADING);
    require(press(AVM_BUTTON_A) == INPUT_WAND_IMMEDIATE && ui.mode == PLAY, "spreading wand repeat");
    for(WandModifier modifier : {WAND_CURSED, WAND_UNRELIABLE}) {
        set_wand_modifier(game.inventory[0], modifier);
        session.repeat_slot = 0;
        before = game;
        require(press(AVM_BUTTON_A) == INPUT_WAIT && session.repeat_slot == NONE &&
                !std::memcmp(&before, &game, sizeof game), "A fired an afflicted wand");
    }

    // Throw/Shoot picks repeat to a direction prompt.
    repeat_fixture();
    game.inventory[0] = {ARROWS, 9};
    open_menu_row(MENU_THROW);
    require(confirm_first_entry() == INPUT_NONE && ui.mode == PROJECTILE_DIRECTION &&
            session.repeat_slot == 0, "projectile pick was not remembered");
    press(AVM_BUTTON_B);
    require(press(AVM_BUTTON_A) == INPUT_NONE && ui.mode == PROJECTILE_DIRECTION &&
            ui.selection == 0, "A did not repeat the shot");
    require(press(AVM_BUTTON_R) == INPUT_PROJECTILE_RIGHT, "repeated shot direction");

    // Equipment repeats as before.
    repeat_fixture();
    game.inventory[2] = {DAGGER, 1};
    session.repeat_slot = 2;
    require(press(AVM_BUTTON_A) == INPUT_USE_INVENTORY && ui.selection == 2 && ui.use_target == NONE,
            "equipment repeat");
}

int main()
{
    using namespace rogue;
    check_dog_feeding_prompt();
    check_close_door_flow();
    check_menu_and_character_screen();
    check_repeat_action();
    // The book modal is inspection-only until its selection frame has unwound.
    for(bool cancel : {false,true}) {
        start_new(71); std::memset(game.monsters,0,sizeof game.monsters); std::memset(game.inventory,0,sizeof game.inventory);
        game.inventory[0]={SPELLBOOK,BOOK_CONTROL}; game.known_spells=1|spell_bit(FROSTBIND)|spell_bit(CONFOUND);
        ui={}; ui.mode=MENU; ui.selection=MENU_USE;
        const uint8_t confirm[]={0,AVM_BUTTON_A,0,AVM_BUTTON_D,0,AVM_BUTTON_D,0,AVM_BUTTON_U,0,AVM_BUTTON_A};
        const uint8_t dismiss[]={0,AVM_BUTTON_A,0,AVM_BUTTON_B};
        std::memcpy(avm_test_buttons,cancel ? dismiss : confirm,cancel ? sizeof dismiss : sizeof confirm);
        avm_test_button_count=cancel ? sizeof dismiss : sizeof confirm; avm_test_button_index=0;
        Game snapshot=game; InputAction result=handle_input(AVM_BUTTON_A);
        require(!std::memcmp(&snapshot,&game,sizeof game) && !studying(),"book selection changed turn/MP/hunger/RNG before unwinding");
        if(cancel) require(result==INPUT_NONE && ui.mode==PLAY,"book B cancellation emitted action");
        else {
            require(result==INPUT_USE_INVENTORY && ui.selection==0 && ui.use_target==BANISH,"book navigation/confirmation selected wrong unknown spell");
            require(use_inventory(ui.selection,ui.use_target) && studying() && !game.turns && session.study_spell==BANISH,"deferred book study failed");
            cancel_study(false);
        }
    }
    start_new(71); game.inventory[0]={SPELLBOOK,BOOK_CONTROL}; game.known_spells=ALL_SPELLS; ui={};
    require(choose_book_spell(0)==NONE && !studying(),"completed book opened empty learning menu");
    // Inventory modals return a command; consumption and effects run afterwards.
    for(uint8_t type : {uint8_t(SCROLL_DETECT_OBJECTS), uint8_t(POTION_HASTE)}) {
        start_new(0x4312);
        std::memset(game.monsters, 0, sizeof game.monsters);
        std::memset(game.inventory, 0, sizeof game.inventory);
        game.inventory[0] = {type, 2};
        ui = {}; ui.mode = MENU; ui.selection = MENU_USE;
        avm_test_buttons[0] = 0; avm_test_buttons[1] = AVM_BUTTON_A;
        avm_test_button_count = 2; avm_test_button_index = 0;
        uint8_t turns = game.turns;
        require(handle_input(AVM_BUTTON_A) == INPUT_USE_INVENTORY &&
                game.turns == turns && item_value(game.inventory[0]) == 2 &&
                !session.object_detection && !game.haste,
                "inventory modal resolved effect before its frame unwound");
        require(use_inventory(ui.selection, ui.use_target) &&
                game.turns == uint8_t(turns + 1) && item_value(game.inventory[0]) == 1,
                "deferred consumable failed turn or stack consumption");
        if(type == SCROLL_DETECT_OBJECTS) {
            require(session.object_detection, "object scroll did not request display");
            session.object_detection = false; ui.mode = OBJECT_MAP;
            Game snapshot = game;
            ui.previous_buttons = 0;
            require(handle_input(AVM_BUTTON_U) == INPUT_NONE && ui.mode == OBJECT_MAP &&
                    !std::memcmp(&game, &snapshot, sizeof game),
                    "object map inspection spent a turn or changed state");
            for(uint8_t dismiss : {uint8_t(AVM_BUTTON_A), uint8_t(AVM_BUTTON_B)}) {
                ui.mode = OBJECT_MAP; ui.previous_buttons = 0;
                require(handle_input(dismiss) == INPUT_NONE && ui.mode == PLAY &&
                        !std::memcmp(&game, &snapshot, sizeof game),
                        "object map dismissal spent a turn");
            }
        }
    }
    for(uint8_t type : {uint8_t(SCROLL_IDENTIFY), uint8_t(SCROLL_ENCHANT), uint8_t(SCROLL_REMOVE_CURSE)}) {
        start_new(0x4312); std::memset(game.inventory, 0, sizeof game.inventory);
        game.inventory[0] = {type, 1}; ui = {}; ui.mode = MENU; ui.selection = MENU_USE;
        const uint8_t cancel_target[] = {0, AVM_BUTTON_A, 0, AVM_BUTTON_B};
        std::memcpy(avm_test_buttons, cancel_target, sizeof cancel_target);
        avm_test_button_count = sizeof cancel_target; avm_test_button_index = 0;
        Game snapshot = game;
        require(handle_input(AVM_BUTTON_A) == INPUT_NONE && ui.mode == PLAY &&
                !std::memcmp(&game, &snapshot, sizeof game),
                "canceling scroll target spent an item or turn");
    }
    start_new(0x4312);
    std::memset(game.walls,0,sizeof game.walls); std::memset(game.monsters,0,sizeof game.monsters);
    game.door_count=0; game.player={10,10}; game.inventory[0]={ARROWS,255};
    ui.mode=PROJECTILE_DIRECTION; ui.selection=0;
    uint8_t before=game.turns;
    require(handle_input(AVM_BUTTON_R)==INPUT_PROJECTILE_RIGHT && game.inventory[0].info==255 && game.turns==before,
            "UI resolved animated projectile before its frame unwound");
    require(throw_or_shoot(ui.selection,1,0) && game.inventory[0].info==254,"deferred arrow dispatch failed");
    ui.mode=PROJECTILE_DIRECTION; ui.previous_buttons=0;
    require(handle_input(AVM_BUTTON_B)==INPUT_NONE && ui.mode==PLAY && game.inventory[0].info==254,"projectile cancel spent ammo");
    start_new(0x4312);
    game.inventory[0] = {WAND_FIRE, 3};
    ui.mode = WAND_DIRECTION;
    ui.selection = 0;
    ui.previous_buttons = 0;
    uint8_t turns = game.turns;
    require(dispatch_input(AVM_BUTTON_B) == INPUT_NONE && ui.mode == PLAY &&
            item_value(game.inventory[0]) == 3 && game.turns == turns &&
            !item_type_identified(WAND_FIRE),
            "B did not cancel wand direction without spending resources");

    for(Monster& monster : game.monsters) monster.type = NO_MONSTER;
    game.player = {10, 10};
    for(uint8_t& wall : game.walls) wall = 0;
    game.door_count = 0;
    ui.mode = WAND_DIRECTION;
    ui.previous_buttons = 0;
    require(dispatch_input(AVM_BUTTON_R) == INPUT_WAND_RIGHT && ui.mode == PLAY &&
            item_value(game.inventory[0]) == 2 &&
            game.turns == static_cast<uint8_t>(turns + 1) &&
            item_type_identified(WAND_FIRE),
            "wand direction did not fire and spend one charge and turn");

    for(uint8_t modifier = WAND_NORMAL; modifier <= WAND_OVERPOWERED;
        ++modifier) {
        start_new(0x4312);
        std::memset(game.walls, 0, sizeof game.walls);
        std::memset(game.monsters, 0, sizeof game.monsters);
        std::memset(game.inventory, 0, sizeof game.inventory); game.offhand_slot = game.helm_slot = game.boots_slot = NONE;
        game.door_count = 0;
        game.player = {10, 10};
        game.hp = game.max_hp = 240;
        game.inventory[0] = {WAND_DIGGING, 2};
        set_wand_modifier(game.inventory[0], static_cast<WandModifier>(modifier));
        ui.mode = MENU;
        ui.selection = MENU_USE;
        ui.previous_buttons = 0;
        avm_test_buttons[0] = 0;
        avm_test_buttons[1] = AVM_BUTTON_A;
        avm_test_button_count = 2;
        avm_test_button_index = 0;
        play_renders = full_renders = deferred_renders = 0;
        turns = game.turns;
        dispatch_input(AVM_BUTTON_A);
        bool needs_direction = modifier == WAND_NORMAL ||
                               modifier == WAND_POWERFUL;
        require(ui.mode == (needs_direction ? WAND_DIRECTION : PLAY) &&
                item_value(game.inventory[0]) == (needs_direction ? 2 : 1) &&
                game.turns == static_cast<uint8_t>(turns +
                                                  (needs_direction ? 0 : 1)),
                "wand selection UI targeted a modifier incorrectly");
        require(play_renders == 0 && full_renders == 0 && deferred_renders == 1,
                "wand selection eagerly restored the dungeon");
        if(needs_direction) {
            dispatch_input(AVM_BUTTON_B);
            require(ui.mode == PLAY && item_value(game.inventory[0]) == 2 &&
                    game.turns == turns,
                    "canceling a normal or powerful wand spent resources");
        }
    }
    // Item actions defer their background until a page/prompt actually needs
    // it; the main loop can otherwise render only the completed turn.
    const uint8_t types[] = {DAGGER, SPEAR, LONG_SWORD, MACE, TWO_HANDED_SWORD,
                             LEATHER_ARMOR, RING_MAIL, SCALE_MAIL, CHAIN_MAIL, SPLINT_MAIL, PLATE_MAIL, RING_STRENGTH, AMULET_SPEED,
                             SCROLL_IDENTIFY, SCROLL_ENCHANT, SCROLL_REMOVE_CURSE};
    for(uint8_t type : types) {
        for(unsigned equipped = 0; equipped < 2; ++equipped) {
            start_new(0x4312);
            std::memset(game.monsters, 0, sizeof game.monsters);
            std::memset(game.inventory, 0, sizeof game.inventory); game.offhand_slot = game.helm_slot = game.boots_slot = NONE;
            game.inventory[0] = {type, 1};
            if(equipped) {
                if(is_weapon(type)) game.weapon_slot = 0;
                if(is_armor(type)) game.armor_slot = 0;
                if(is_ring(type)) game.ring_slots[0] = 0;
                if(is_amulet(type)) game.amulet_slot = 0;
            }
            ui.mode = MENU;
            ui.selection = MENU_USE;
            ui.previous_buttons = 0;
            bool target_scroll = type == SCROLL_IDENTIFY || type == SCROLL_ENCHANT ||
                                 type == SCROLL_REMOVE_CURSE;
            avm_test_buttons[0] = 0;
            avm_test_buttons[1] = AVM_BUTTON_A;
            avm_test_buttons[2] = 0;
            avm_test_buttons[3] = AVM_BUTTON_A;
            avm_test_button_count = target_scroll ? 4 : 2;
            avm_test_button_index = 0;
            play_renders = full_renders = inventory_renders = deferred_renders = 0;
            turns = game.turns;
            dispatch_input(AVM_BUTTON_A);
            require(play_renders == 0 && full_renders == 0 && deferred_renders == 1 &&
                    inventory_renders == (target_scroll ? 2u : 1u),
                    "item selection eagerly restored or displayed the dungeon");
            require(ui.mode == PLAY && game.turns == static_cast<uint8_t>(turns + 1),
                    "item selection changed the turn or left the inventory open");
            if(is_amulet(type)) require(game.amulet_slot == (equipped ? NONE : 0),
                                        "amulet selection failed to toggle equipment");
            if(is_ring(type)) require(game.ring_slots[0] == (equipped ? NONE : 0),
                                      "ring selection failed to toggle equipment");
        }
    }
    // Each new modal must rebuild its metadata after inventory/filter changes.
    std::memset(game.inventory, 0, sizeof game.inventory); game.offhand_slot = game.helm_slot = game.boots_slot = NONE;
    game.inventory[0] = {POTION_HEALING, 1};
    game.inventory[7] = {WAND_FORCE, 2};
    game.inventory[15] = {LONG_SWORD, 1};
    const uint8_t browsing[] = {0, AVM_BUTTON_D, 0, AVM_BUTTON_D,
                               0, AVM_BUTTON_U, 0, AVM_BUTTON_A};
    std::memcpy(avm_test_buttons, browsing, sizeof browsing);
    avm_test_button_count = sizeof browsing;
    avm_test_button_index = 0;
    ui.previous_buttons = ui.held_direction = 0;
    turns = game.turns;
    require(choose_item(F("Choose"), nullptr) == 7 && last_inventory_total == 6 &&
            game.turns == turns,
            "browsing did not skip headers or preserve the game turn");

    game.inventory[15].type = NO_ITEM;
    const uint8_t next_item[] = {0, AVM_BUTTON_D, 0, AVM_BUTTON_A};
    std::memcpy(avm_test_buttons, next_item, sizeof next_item);
    avm_test_button_count = sizeof next_item;
    avm_test_button_index = 0;
    ui.previous_buttons = ui.held_direction = 0;
    require(choose_item(F("Choose"), nullptr) == 0 && last_inventory_total == 4,
            "reopened modal retained removed inventory rows");

    avm_test_buttons[0] = 0;
    avm_test_buttons[1] = AVM_BUTTON_A;
    avm_test_button_count = 2;
    avm_test_button_index = 0;
    ui.previous_buttons = ui.held_direction = 0;
    require(choose_item(F("Choose"), is_potion) == 0 && last_inventory_total == 2,
            "filtered modal reused unfiltered row metadata");

    avm_test_button_index = 0;
    ui.previous_buttons = ui.held_direction = 0;
    require(choose_item(F("Choose"), is_equipment) == NONE && last_inventory_total == 0,
            "empty filtered modal retained row metadata");
    // Run the same deferred feature input/resolver lifecycle as main.cpp.
    for(uint8_t type : {uint8_t(FEATURE_HEALING_SPRING), uint8_t(FEATURE_ENCHANTED_FORGE), uint8_t(FEATURE_SACRIFICIAL_ALTAR), uint8_t(FEATURE_ALCHEMICAL_POOL)}) {
        for(unsigned response = 0; response < 3; ++response) {
            game={}; game.helm_slot = game.boots_slot = NONE; game.offhand_slot=game.helm_slot=game.boots_slot=NONE; session={NONE,DEATH,false}; ui={}; ui.mode=PLAY;
            game.hp=20; game.max_hp=100; game.hunger=220; game.speed=4; game.random_state=123;
            game.player={10,10}; game.up={2,2}; game.down={40,20};
            game.weapon_slot=game.armor_slot=game.amulet_slot=game.ring_slots[0]=game.ring_slots[1]=NONE;
            game.inventory[0]=make_equipment(LONG_SWORD,0);
            game.features[0]={{11,10},type};
            require(resolve_move_input(handle_input(AVM_BUTTON_R))==INPUT_MOVED && session.pending_move && !game.turns,
                "feature input resolved before modal frame unwound");
            const uint8_t buttons[]={0,uint8_t(response==0 ? AVM_BUTTON_B : AVM_BUTTON_A),0,uint8_t(response==1 ? AVM_BUTTON_B : AVM_BUTTON_A)};
            std::memcpy(avm_test_buttons,buttons,sizeof buttons); avm_test_button_count=sizeof buttons; avm_test_button_index=0;
            FeatureChoice choice=prompt_feature();
            require(!game.turns && game.features[0].id==type,"feature modal changed production state/turn");
            complete_player_move(choice);
            bool consumed=response!=0 && (type==FEATURE_HEALING_SPRING || response==2);
            require(game.turns==1 && bool(game.features[0].id)==!consumed,"feature yes/no/target cancel turn or consumption");
        }
    }
    // Overlapping item/feature entry follows main's pickup-before-feature phase.
    for(bool accept : {false,true}) {
        game={}; game.helm_slot = game.boots_slot = NONE; game.offhand_slot=game.helm_slot=game.boots_slot=NONE; session={NONE,DEATH,false}; ui={}; ui.mode=PLAY;
        game.hp=game.max_hp=100; game.hunger=220; game.speed=4; game.random_state=123;
        game.player={10,10}; game.up={2,2}; game.down={40,20};
        game.weapon_slot=game.armor_slot=game.amulet_slot=game.ring_slots[0]=game.ring_slots[1]=NONE;
        game.features[0]={{11,10},FEATURE_TELEPORT_TRAP|MAP_FEATURE_HIDDEN};
        game.ground[0]={{11,10},{YENDOR_AMULET,1}};
        require(resolve_move_input(handle_input(AVM_BUTTON_R))==INPUT_MOVED && session.pending_pickups && !game.turns,
            "UI item/feature overlap activated before pickup");
        const uint8_t buttons[]={0,uint8_t(accept ? AVM_BUTTON_A : AVM_BUTTON_B)};
        std::memcpy(avm_test_buttons,buttons,sizeof buttons); avm_test_button_count=sizeof buttons; avm_test_button_index=0;
        prompt_ground_items();
        require(bool(game.has_amulet)==accept && game.player==Position{11,10} && !game.turns,
            "UI pickup offer ran trap or enemy turn");
        complete_ground_pickups(); complete_player_move(prompt_feature());
        require(game.features[0].id==FEATURE_TELEPORT_TRAP && game.turns==(accept ? 2 : 1) &&
            game.player!=Position{11,10},"UI pickup/decline then teleport completion");
    }
    bool offered_gift=false;
    for(uint16_t seed=1;seed<=100 && !offered_gift;++seed) {
        game={}; game.helm_slot = game.boots_slot = NONE; game.offhand_slot=game.helm_slot=game.boots_slot=NONE; session={NONE,DEATH,false}; ui={}; ui.mode=PLAY;
        game.hp=game.max_hp=100; game.hunger=220; game.speed=4; game.random_state=seed;
        game.player={10,10}; game.up={2,2}; game.down={40,20};
        game.weapon_slot=game.armor_slot=game.amulet_slot=game.ring_slots[0]=game.ring_slots[1]=NONE;
        game.features[0]={{11,10},FEATURE_STATUE}; game.ground[0]={{11,10},{FOOD,1}};
        require(resolve_move_input(handle_input(AVM_BUTTON_R))==INPUT_MOVED,"gift overlap entry");
        Position pickup_position=game.player;
        const uint8_t buttons[]={0,AVM_BUTTON_A};
        std::memcpy(avm_test_buttons,buttons,sizeof buttons); avm_test_button_count=sizeof buttons; avm_test_button_index=0;
        prompt_ground_items();
        if(item_at(game.player)==NONE) pickup_position={NONE,NONE};
        complete_ground_pickups(); complete_player_move({true});
        if(item_at(game.player)==NONE) continue;
        require(game.player!=pickup_position,"new feature gift suppressed by earlier pickup offer");
        avm_test_button_index=0; prompt_ground_items();
        require(item_at(game.player)==NONE && game.turns==3,"feature gift pickup flow or turn cost");
        offered_gift=true;
    }
    require(offered_gift,"statue gift pickup fixture never exercised");
    game={}; game.helm_slot = game.boots_slot = NONE; session={NONE,DEATH,false}; ui={}; ui.mode=SPELL_MENU;
    game.mana=6; game.known_spells=spell_bit(MAGIC_DART)|spell_bit(BLINK); ui.selection=MAGIC_DART;
    Game unchanged=game;
    require(handle_input(AVM_BUTTON_D)==INPUT_NONE && ui.selection==BLINK,"spell menu included unlearned spells");
    handle_input(0); require(handle_input(AVM_BUTTON_B)==INPUT_NONE && ui.mode==PLAY && !std::memcmp(&unchanged,&game,sizeof game),"spell menu cancel spent resources");
    ui={}; ui.mode=SPELL_MENU; ui.selection=MAGIC_DART;
    require(handle_input(AVM_BUTTON_A)==INPUT_NONE && ui.mode==SPELL_DIRECTION,"spell direction prompt absent");
    handle_input(0); handle_input(AVM_BUTTON_B);
    require(ui.mode==PLAY && !std::memcmp(&unchanged,&game,sizeof game),"direction cancel spent resources");
    ui={}; ui.mode=SPELL_DIRECTION; ui.selection=MAGIC_DART;
    require(handle_input(AVM_BUTTON_R)==INPUT_CAST_RIGHT && ui.mode==PLAY && !std::memcmp(&unchanged,&game,sizeof game),"spell resolved inside UI frame");
    ui={}; ui.mode=SPELL_MENU; ui.selection=BLINK;
    require(handle_input(AVM_BUTTON_A)==INPUT_CAST_IMMEDIATE && !std::memcmp(&unchanged,&game,sizeof game),"immediate spell resolved inside UI frame");
    game={}; game.helm_slot = game.boots_slot = NONE; session={NONE,DEATH,false}; game.player={20,15}; game.hp=game.max_hp=100;
    game.inventory[0]={GLOWING_ORB,0}; game.offhand_slot=0;
    game.mana=6; game.known_spells=spell_bit(EXCHANGE);
    game.monsters[2]={{22,15},GOBLIN,10,15,{0,0},0}; game.monsters[5]={{20,13},GOBLIN,10,15,{0,0},0};
    ui={}; ui.mode=SPELL_MENU; ui.selection=EXCHANGE; unchanged=game;
    require(handle_input(AVM_BUTTON_A)==INPUT_NONE && ui.mode==SPELL_TARGET && ui.use_target==2,"Exchange target prompt missing");
    handle_input(0); handle_input(AVM_BUTTON_D); require(ui.use_target==5,"Exchange target navigation ignored visible alternative");
    handle_input(0); handle_input(AVM_BUTTON_B); require(ui.mode==PLAY && !std::memcmp(&unchanged,&game,sizeof game),"target cancel spent mana/turn/RNG");
    ui={}; ui.mode=SPELL_MENU; ui.selection=EXCHANGE; game.mana=spell_cost(EXCHANGE)-1; unchanged=game;
    require(handle_input(AVM_BUTTON_A)==INPUT_NONE && ui.mode==PLAY && !std::memcmp(&unchanged,&game,sizeof game),"insufficient menu mana spent resources");
    session.study_slot=2; session.study_spell=FROSTBIND;
    ui={}; ui.mode=PLAY;
    require(handle_input(AVM_BUTTON_R)==INPUT_STUDY_TURN,"held movement delayed automatic study");
    ui.next_repeat_ms=0;
    require(handle_input(AVM_BUTTON_R)==INPUT_STUDY_TURN,"held movement repeatedly paused study");
    handle_input(0); handle_input(AVM_BUTTON_B); require(!studying(),"B failed to cancel between study turns");
    game.known_spells=ALL_SPELLS; game.mana=16; session.study_slot=NONE;
    ui={}; ui.mode=SPELL_MENU; ui.selection=MAGIC_DART;
    for(uint8_t s=1;s<SPELL_COUNT;++s) { handle_input(AVM_BUTTON_D); handle_input(0); require(ui.selection==s,"16-spell menu skipped/wrapped a spell"); }
    require(ui.selection==SUMMON_GOLEM,"spell menu cannot reach bit 19");
    ui.selection=BLOOD_BOLT; unchanged=game; handle_input(AVM_BUTTON_A); handle_input(0); handle_input(AVM_BUTTON_B);
    require(ui.mode==PLAY && !std::memcmp(&unchanged,&game,sizeof game),"Blood Bolt cancellation paid HP/MP");
    start_new(71); std::memset(game.monsters,0,sizeof game.monsters);
    ui={}; ui.mode=MENU; ui.selection=MENU_COMPANIONS; Game pet_ui_before=game;
    require(handle_input(AVM_BUTTON_A)==INPUT_NONE && ui.mode==COMPANIONS && ui.selection==NONE,"empty companions UI");
    handle_input(0); handle_input(AVM_BUTTON_B);
    require(ui.mode==PLAY && !std::memcmp(&pet_ui_before,&game,sizeof game),"empty companions cancellation costs turn");
    for(uint8_t i=12;i<16;++i) game.monsters[i]={{uint8_t(10+i),15},uint8_t(HOUND+i-12),14,255,{0,0},0};
    ui={}; ui.mode=MENU; ui.selection=MENU_COMPANIONS; handle_input(AVM_BUTTON_A);
    require(ui.mode==COMPANIONS && ui.selection==12,"companions first entry");
    handle_input(0); handle_input(AVM_BUTTON_D); require(ui.selection==13,"companions selection");
    handle_input(0); handle_input(AVM_BUTTON_A); pet_ui_before=game;
    require(ui.mode==DISMISS_CONFIRM,"dismissal missing confirmation");
    handle_input(0); handle_input(AVM_BUTTON_B);
    require(ui.mode==COMPANIONS && !std::memcmp(&pet_ui_before,&game,sizeof game),"dismissal B removes pet");
    handle_input(0); handle_input(AVM_BUTTON_A); handle_input(0);
    require(handle_input(AVM_BUTTON_A)==INPUT_DISMISS_PET && !std::memcmp(&pet_ui_before,&game,sizeof game),"dismissal resolves inside UI frame");
    require(dismiss_pet(ui.use_target) && !game.monsters[13].type && game.turns==uint8_t(pet_ui_before.turns+1),"confirmed dismissal turn/free slot");
    ui={}; ui.mode=END_PENDING; ui.previous_buttons=AVM_BUTTON_A;
    require(handle_input(AVM_BUTTON_A)==INPUT_NONE && ui.mode==END_PENDING,"death wait ignored a held button");
    handle_input(0);
    require(handle_input(AVM_BUTTON_U)==INPUT_NONE && ui.mode==END_PENDING,"death wait ignored a direction press");
    handle_input(0);
    require(handle_input(AVM_BUTTON_B)==INPUT_NONE && ui.mode==END,"death wait did not reach the death screen");
    std::puts("equipment, scroll, wand, inventory, spell and feature UI flow passed");
    return 0;
}
