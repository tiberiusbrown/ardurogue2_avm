#include "metrics.hpp"
#include "agent.hpp"
#include "game.hpp"
#include "world.hpp"
#include "world_gen.hpp"
#include "game_internal.hpp"
#include "trace.hpp"
#include <algorithm>
#include <ostream>
#include <stdexcept>

namespace sim {
namespace {
Collector* collector = nullptr;
Cause cause = Cause::Other;
uint8_t cause_type = 0;
template<class T> struct Field { const char* name; uint64_t T::* member; };
const Field<FeatureMetrics> feature_fields[] = {
    {"generated",&FeatureMetrics::generated},{"discovered",&FeatureMetrics::discovered},
    {"activated",&FeatureMetrics::activated},{"declined",&FeatureMetrics::declined},
    {"damage",&FeatureMetrics::damage},{"deaths",&FeatureMetrics::deaths},
    {"spawned",&FeatureMetrics::spawned},{"holy_damage",&FeatureMetrics::holy_damage},{"repeated",&FeatureMetrics::repeated},
    {"max_entries",&FeatureMetrics::max_entries},{"displacement",&FeatureMetrics::displacement},
    {"monster_activated",&FeatureMetrics::monster_activated},{"monster_damage",&FeatureMetrics::monster_damage},
    {"monster_killed",&FeatureMetrics::monster_killed},{"monster_teleported",&FeatureMetrics::monster_teleported},
    {"monster_status",&FeatureMetrics::monster_status},{"monster_spawned",&FeatureMetrics::monster_spawned}};
const Field<PetMetrics> pet_fields[] = {
    {"base_xp", &PetMetrics::base_xp},
    {"scroll_attempts", &PetMetrics::scroll_attempts},
    {"scroll_successes", &PetMetrics::scroll_successes},
    {"potion_attempts", &PetMetrics::potion_attempts},
    {"potion_successes", &PetMetrics::potion_successes},
    {"wand_attempts", &PetMetrics::wand_attempts},
    {"wand_successes", &PetMetrics::wand_successes},
    {"interceptions", &PetMetrics::interceptions},
    {"chain_hits", &PetMetrics::chain_hits},
    {"friendly_effects", &PetMetrics::friendly_effects},

    {"acquired_spell", &PetMetrics::acquired_spell},
    {"acquired_scroll", &PetMetrics::acquired_scroll},
    {"acquired_potion", &PetMetrics::acquired_potion},
    {"acquired_wand", &PetMetrics::acquired_wand},
    {"acquired_altar", &PetMetrics::acquired_altar},
    {"tame_attempts", &PetMetrics::tame_attempts},
    {"tame_successes", &PetMetrics::tame_successes},
    {"attacks", &PetMetrics::attacks},
    {"hits", &PetMetrics::hits},
    {"damage", &PetMetrics::damage},
    {"kills", &PetMetrics::kills},
    {"xp", &PetMetrics::xp},
    {"control_events", &PetMetrics::control_events},
    {"control_turns", &PetMetrics::control_turns},
    {"damage_absorbed", &PetMetrics::damage_absorbed},
    {"friendly_damage", &PetMetrics::friendly_damage},
    {"deaths", &PetMetrics::deaths},
    {"hostile_deaths", &PetMetrics::hostile_deaths},
    {"player_deaths", &PetMetrics::player_deaths},
    {"trap_deaths", &PetMetrics::trap_deaths},
    {"other_deaths", &PetMetrics::other_deaths},
    {"dismissals", &PetMetrics::dismissals},
    {"lifetime_turns", &PetMetrics::lifetime_turns},
    {"recalls", &PetMetrics::recalls},
    {"recall_distance", &PetMetrics::recall_distance},
    {"visible_recalls", &PetMetrics::visible_recalls},
    {"regenerated", &PetMetrics::regenerated},
    {"active_turns", &PetMetrics::active_turns},
    {"entry_count", &PetMetrics::entry_count},
    {"exit_count", &PetMetrics::exit_count},
    {"study_interruptions", &PetMetrics::study_interruptions},
    {"food_attempts", &PetMetrics::food_attempts}, {"food_successes", &PetMetrics::food_successes},
    {"acquired_food", &PetMetrics::acquired_food}};
const Field<ItemMetrics> item_fields[] = {
    {"generated",&ItemMetrics::generated},{"reached",&ItemMetrics::reached},
    {"picked_up",&ItemMetrics::picked_up},{"used",&ItemMetrics::used},{"consumed",&ItemMetrics::consumed},
    {"equipped",&ItemMetrics::equipped},{"dropped",&ItemMetrics::dropped},{"discarded",&ItemMetrics::discarded},
    {"damage",&ItemMetrics::damage},{"kills",&ItemMetrics::kills},
    {"direct_damage",&ItemMetrics::direct_damage},{"chained_damage",&ItemMetrics::chained_damage},
    {"carried",&ItemMetrics::carried},{"charges_used",&ItemMetrics::charges_used},
    {"potions_drunk",&ItemMetrics::drunk},{"potions_thrown",&ItemMetrics::thrown},
    {"scrolls_read",&ItemMetrics::scrolls_read},{"turns_equipped",&ItemMetrics::turns_equipped},
    {"wands_picked_up",&ItemMetrics::wands_picked_up},{"wands_activated",&ItemMetrics::wands_activated},
    {"identified",&ItemMetrics::identified},{"expired",&ItemMetrics::expired},
    {"active_turns",&ItemMetrics::active_turns},{"pack_full",&ItemMetrics::pack_full}};
const Field<MonsterMetrics> monster_fields[] = {
    {"generated",&MonsterMetrics::generated},{"encountered",&MonsterMetrics::encountered},
    {"engaged",&MonsterMetrics::engaged},{"killed",&MonsterMetrics::killed},
    {"player_attacks",&MonsterMetrics::player_attacks},{"damage_to_monster",&MonsterMetrics::damage_taken},
    {"monster_attacks",&MonsterMetrics::attacks},{"monster_hits",&MonsterMetrics::hits},
    {"damage_to_player",&MonsterMetrics::player_damage},{"deaths_caused",&MonsterMetrics::deaths},
    {"poison",&MonsterMetrics::poison},{"confusion",&MonsterMetrics::confusion},
    {"paralysis",&MonsterMetrics::paralysis},{"fire",&MonsterMetrics::fire}};
const Field<InvisibleMetrics> invisible_fields[] = {
    {"unseen_encounters",&InvisibleMetrics::encounters},{"unseen_probes",&InvisibleMetrics::probes},
    {"unseen_probes_to_first_contact",&InvisibleMetrics::probes_to_first},{"unseen_located",&InvisibleMetrics::located},
    {"unseen_confirmations",&InvisibleMetrics::confirmations},{"unseen_contact_hits",&InvisibleMetrics::hits},
    {"unseen_contact_misses",&InvisibleMetrics::misses},{"unseen_max_consecutive",&InvisibleMetrics::max_consecutive},
    {"unseen_contact_turns",&InvisibleMetrics::contact_turns},{"unseen_contact_losses",&InvisibleMetrics::losses},
    {"unseen_premature_abandonments",&InvisibleMetrics::premature_abandonments},{"unseen_damage_total",&InvisibleMetrics::damage},
    {"unseen_healing",&InvisibleMetrics::healing},{"unseen_disengagements",&InvisibleMetrics::disengagements},
    {"unseen_kills",&InvisibleMetrics::kills},{"unseen_over_12",&InvisibleMetrics::over_12},
    {"unseen_over_32",&InvisibleMetrics::over_32},{"unseen_over_64",&InvisibleMetrics::over_64},
    {"unseen_over_128",&InvisibleMetrics::over_128},{"unseen_summons",&InvisibleMetrics::summons},
    {"unseen_stationary_starvation",&InvisibleMetrics::stationary_starvation},{"phantom_deaths",&InvisibleMetrics::phantom_deaths},
    {"unseen_hazard_encounters",&InvisibleMetrics::hazard_encounters},{"unseen_ordinary_damage",&InvisibleMetrics::ordinary_damage},
    {"unseen_hazard_damage",&InvisibleMetrics::hazard_damage},{"unseen_ordinary_kills",&InvisibleMetrics::ordinary_kills},
    {"unseen_hazard_kills",&InvisibleMetrics::hazard_kills}};
template<class T, size_t N> void field_header(std::ostream& o,const Field<T> (&fields)[N]) {
    for(const auto& f:fields) o<<','<<f.name;
    o<<'\n';
}
template<class T, size_t N> void field_values(std::ostream& o,const T& metric,const Field<T> (&fields)[N]) {
    for(const auto& f:fields) o<<','<<metric.*(f.member);
    o<<'\n';
}
template<class T, size_t N> bool active(const T& metric,const Field<T> (&fields)[N]) {
    for(const auto& f:fields) if(metric.*(f.member)) return true;
    return false;
}
void key(std::ostream& o,const RunMetrics& r) { o<<r.seed<<','<<r.effective_seed<<','<<r.agent; }
void visit_key(std::ostream& o,const RunMetrics& r,const FloorMetrics& f) {
    key(o,r); o<<','<<f.visit<<','<<f.floor<<','<<(f.ascent ? "ascent" : "descent");
}
uint16_t units(rogue::Item i) {
    return rogue::is_stackable(i.type) ? rogue::item_value(i) : 1;
}
std::string csv(const std::string& text) {
    std::string result = "\"";
    for(char c : text) { if(c == '"') result += '"'; result += c; }
    return result+'"';
}
}
DamageScope::DamageScope(Cause c, uint8_t type) : previous_cause(cause), previous_type(cause_type) {
    cause = c; cause_type = type;
}
DamageScope::~DamageScope() { cause = previous_cause; cause_type = previous_type; }
CollectScope::CollectScope(Collector& c) : previous(collector) { collector = &c; }
CollectScope::~CollectScope() { collector = previous; }
void event(EventKind kind, uint8_t index, uint8_t type, uint16_t amount, uint8_t detail) {
    if(collector) collector->handle(kind,index,type,amount,detail);
}
void after_floor_generation() {
    if(!collector || !collector->experiment) return;
    auto rng=rogue::game.random_state;
    collector->experiment->apply(rogue::game,{rogue::game.run_seed,collector->data.floors_entered+1},collector->data.interventions);
    if(rogue::game.random_state!=rng) throw std::runtime_error("experiment consumed gameplay RNG");
}
bool monster_traps_enabled() {
    return !collector || !collector->experiment || collector->experiment->monster_traps_enabled();
}
bool light_awareness() {
    return !collector || !collector->experiment || collector->experiment->light_awareness();
}
bool features_enabled() {
    return !collector || !collector->experiment || collector->experiment->features_enabled();
}
bool original_features(FeatureVariant variant) {
    return collector && collector->experiment && collector->experiment->original_features(variant);
}
uint8_t balance_value(const char* name, uint8_t fallback) {
    return collector && collector->experiment ? collector->experiment->balance_value(name,fallback) : fallback;
}
bool full_light() {
    return collector && collector->experiment && collector->experiment->full_light();
}
bool artifacts_enabled() {
    return !collector || !collector->experiment || collector->experiment->artifacts_enabled();
}
const char* item_name(uint8_t type) {
    // Stable schema-2 labels, independent of renamed C++ enum identifiers.
    static const char* names[] = {"NO_ITEM","FOOD","ARROWS","HEALING","CONFUSION","POISON","HARMING",
        "STRENGTH","DEXTERITY","PARALYSIS","SLOWING","EXPERIENCE","INVISIBILITY","BLINDNESS","SEE_INVISIBLE","EXTRA_HEALING","RESTORE_VITALITY","HASTE","LEVITATION","FIRE_RESISTANCE","FIRE","MANA_RESTORATION","FRIENDSHIP",
        "LONG_SWORD","DAGGER","SPEAR","MACE","TWO_HANDED_SWORD","SHORT_BOW","LONG_BOW","STORMBRINGER","GLASS_SWORD","HAMMER_OF_RUIN","CHAIN_MAIL","LEATHER_ARMOR",
        "RING_MAIL","SCALE_MAIL","SPLINT_MAIL","PLATE_MAIL","DRAGONHIDE","TITAN_PLATE",
        "LEATHER_CAP","IRON_HELM","MINERS_HELM","HORNED_HELM","SEEING_HELM","LEATHER_BOOTS","IRON_BOOTS","SOFT_BOOTS","SPEED_BOOTS","WINGED_BOOTS",
        "CANDLE","TORCH","LANTERN","GLOWING_ORB","BUCKLER","ROUND_SHIELD","TOWER_SHIELD","YENDOR_AMULET","RING_SEE_INVISIBLE",
        "RING_STRENGTH","RING_DEXTERITY","RING_PROTECTION","RING_FIRE_IMMUNITY","RING_ATTACK",
        "RING_SUSTENANCE","RING_INVISIBILITY","RING_REPRISAL","RING_HUNT","RING_ILLUMINATION","AMULET_SPEED","AMULET_CLARITY","AMULET_CONSERVATION",
        "AMULET_REGENERATION","AMULET_VAMPIRE","AMULET_IRONBLOOD","AMULET_VITALITY","AMULET_WISDOM","AMULET_PHOENIX_HEART","AMULET_HEART_OF_GIANT","AMULET_BRILLIANCE","AMULET_MEDITATION",
        "SCROLL_IDENTIFY","SCROLL_ENCHANT","SCROLL_REMOVE_CURSE","SCROLL_TELEPORT","SCROLL_MAPPING",
        "SCROLL_FEAR","SCROLL_TORMENT","SCROLL_MASS_CONFUSE","SCROLL_MASS_POISON","SCROLL_HOLD_MONSTER","SCROLL_DETECT_TRAPS","SCROLL_SUMMONING","SCROLL_MASS_TELEPORT","SCROLL_FIRE","SCROLL_DETECT_OBJECTS","SCROLL_TAMING","WAND_FORCE",
        "WAND_TELEPORT","WAND_DIGGING","WAND_FIRE","WAND_STRIKING","WAND_ICE","WAND_POLYMORPH","WAND_LIGHTNING","WAND_DOMINATION","SPELLBOOK",
        "ELIXIR_OF_LIFE","TITANS_BLOOD","SCROLL_ANNIHILATION","SCROLL_STASIS","WAND_DEATH","WAND_STORMS"};
    static_assert(sizeof(names)/sizeof(*names) == rogue::ITEM_TYPE_COUNT, "item names changed");
    return type < rogue::ITEM_TYPE_COUNT ? names[type] : "INVALID";
}
const char* monster_name(uint8_t type) {
    static const char* names[] = {"NO_MONSTER","BAT","SNAKE","RATTLESNAKE","ZOMBIE","GOBLIN",
        "PHANTOM","ORC","TARANTULA","HOBGOBLIN","MIMIC","INCUBUS","TROLL","GRIFFIN","DRAGON","ANGEL","LORD","HOUND","SPIDER","WISP","GOLEM","DOG"};
    return type < rogue::MONSTER_TYPES ? names[type] : "INVALID";
}
size_t Collector::new_wand() {
    wand_flags.push_back(0); return wand_flags.size()-1;
}
void Collector::prepare_action(const Action& a) {
    exploring_action=a.goal=="explore known frontier" || a.goal=="explicit tactile probe at radius zero" || a.goal=="patrol surveyed final floor";
    pickup_slot = drop_slot = rogue::NONE;
    if(!enabled) return;
    intentional_action=(a.kind==ActionKind::Move && a.goal=="melee visible monster") ||
        a.kind==ActionKind::Throw || a.kind==ActionKind::Wand;
    movement_action=a.kind==ActionKind::Move;
    action_origin={rogue::game.player.x,rogue::game.player.y};
    // Direct defeat effects credit the player; non-player damage explicitly
    // overrides this within the action before its subsequent kill event.
    player_damage_this_action.fill(true);
    essential_action=a.goal=="essential progression through known summoning hazard";
    record_route(a);
    healing_action=a.kind==ActionKind::Use && a.slot<rogue::INVENTORY &&
        (rogue::game.inventory[a.slot].type==rogue::POTION_HEALING || rogue::game.inventory[a.slot].type==rogue::POTION_EXTRA_HEALING || rogue::game.inventory[a.slot].type==rogue::POTION_EXPERIENCE);
    if(!data.floors.empty()) {
        auto& e=data.floors.back().exploration;
        e.last_one=decision_risk.one; e.last_two=decision_risk.two; e.safe_retreat=decision_risk.retreat;
        e.caution_actions+=decision_risk.danger==Danger::Caution;
        e.serious_actions+=decision_risk.danger==Danger::Serious;
        e.lethal_actions+=decision_risk.danger==Danger::Lethal;
    }
    if(a.kind == ActionKind::Take || a.kind == ActionKind::Swap) {
        pickup_slot = a.slot;
        if(a.kind == ActionKind::Take)
            for(uint8_t s=0; s<rogue::INVENTORY; ++s)
                if(!rogue::game.inventory[s].type) { pickup_slot=s; break; }
    }
    if(a.kind == ActionKind::Drop) drop_slot = a.slot;
    if(a.kind == ActionKind::Move && !data.floors.empty()) ++data.floors.back().moves;
}
void Collector::begin_invisible() {
    if(!enabled || data.agent!="explorer-v1" || data.floors.empty()) return;
    invisible_evidence=data.turns;
    if(invisible_engagement) return;
    invisible_engagement=true; invisible_hazard=invisible_located=invisible_disengaging=false;
    invisible_started=data.turns; invisible_probes=contact_streak=invisible_duration=invisible_damage=invisible_kills=0;
    contact_square=contact_player={}; initially_unseen.fill(false);
    ++data.floors.back().exploration.invisible.encounters;
    // Privileged reporting classification only; even undiscovered hazards may
    // label an episode, but never alter observations or tactical decisions.
    for(auto& feature:rogue::game.features) if(rogue::feature_type(feature.id)==rogue::FEATURE_SUMMONING_TRAP &&
        std::abs(int(feature.pos.x)-rogue::game.player.x)+std::abs(int(feature.pos.y)-rogue::game.player.y)<=3) invisible_hazard=true;
}
void Collector::close_invisible() {
    if(!invisible_engagement || data.floors.empty()) return;
    auto& e=data.floors.back().exploration.invisible;
    e.over_12+=invisible_duration>12; e.over_32+=invisible_duration>32;
    e.over_64+=invisible_duration>64; e.over_128+=invisible_duration>128;
    e.hazard_encounters+=invisible_hazard;
    if(invisible_hazard) { e.hazard_damage+=invisible_damage; e.hazard_kills+=invisible_kills; }
    else { e.ordinary_damage+=invisible_damage; e.ordinary_kills+=invisible_kills; }
    invisible_engagement=false; contact_square=contact_player={}; initially_unseen.fill(false);
}
void Collector::observe_contact(const ExplorerObservation& o) {
    if(!enabled || data.agent!="explorer-v1" || data.floors.empty() || contact_last_action==o.actions) return;
    contact_last_action=o.actions;
    bool contact=o.contact_reported && !o.contact_type && o.melee_feedback!=MeleeFeedback::Defeat;
    if(o.anonymous_attacks || contact) begin_invisible();
    if(!invisible_engagement) return;
    if(o.anonymous_attacks || contact) invisible_evidence=data.turns;
    auto& e=data.floors.back().exploration.invisible;
    if(contact) {
        ++e.confirmations; e.hits+=o.melee_feedback==MeleeFeedback::Hit; e.misses+=o.melee_feedback==MeleeFeedback::Miss;
        contact_streak=contact_square==o.contact && contact_player==o.player ? contact_streak+1 : 1;
        e.max_consecutive=std::max(e.max_consecutive,contact_streak); ++e.contact_turns;
        contact_square=o.contact; contact_player=o.player;
        if(!invisible_located) { invisible_located=true; ++e.located; e.probes_to_first+=invisible_probes; }
    } else if(contact_square.x!=255) {
        ++e.losses; contact_square={}; contact_streak=0;
    }
    if(data.turns>invisible_evidence+6) {
        if(invisible_disengaging && !rogue::session.ended) ++e.disengagements;
        close_invisible();
    }
}
void Collector::decide_contact(const ExplorerObservation& o,const Action& a,const SurvivalRisk& risk) {
    if(!enabled || !invisible_engagement || data.floors.empty()) return;
    auto& e=data.floors.back().exploration.invisible;
    if(a.goal=="probe unseen contact candidates" || a.goal=="probe for reported unseen attacker") {
        ++e.probes; ++invisible_probes;
    }
    bool other_move=a.kind==ActionKind::Move && (int(o.player.x)+a.dx!=o.contact.x || int(o.player.y)+a.dy!=o.contact.y);
    if(o.contact_reported && !o.contact_type && o.melee_feedback!=MeleeFeedback::Defeat && !o.encounter_changed &&
        other_move && risk.danger<Danger::Serious && a.goal!="disengage from unseen encounter") ++e.premature_abandonments;
    invisible_disengaging=invisible_disengaging || a.goal=="disengage from unseen encounter" ||
        a.goal=="detour around repeated melee contact" || a.goal=="bounded observed retreat" ||
        (a.kind==ActionKind::Use && a.slot<rogue::INVENTORY && rogue::game.inventory[a.slot].type==rogue::SCROLL_TELEPORT);
}
void Collector::enter_floor() {
    const auto& g = rogue::game;
    close_floor(true);
    ++data.floors_entered;
    data.deepest = std::max(data.deepest,int(g.floor));
    reached.fill(false); encountered.fill(false); engaged.fill(false); aware.fill(false); feature_entries.fill(0);
    FloorMetrics f;
    for(uint8_t i=rogue::HOSTILE_MONSTERS;i<rogue::MONSTERS;++i) if(g.monsters[i].type) ++f.pets[g.monsters[i].type].entry_count;
    f.floor = g.floor; f.visit = data.floors_entered;
    observed_terrain.reset(); observed_floor.reset(); surveyed_floor.reset(); visited_tiles.reset();
    visibly_observed.fill(false); visible_before.fill(false); observed_items.fill(false);
    observed_position={}; exploration_entry_turn=data.turns; entry_explorer_stats=explorer_stats;
    known_features.fill(0); known_terrain.fill(Terrain::Unknown); known_trap_entries.fill(0); hazard_window=summoning_window=0;
    previous_observed_position=reported_goal={};
    if(enabled) {
        // Ground truth for reporting ONLY; never passed to any policy.
        std::array<int16_t,EXPLORER_CELLS> dist; dist.fill(-1);
        std::array<int16_t,EXPLORER_CELLS> queue{}; int read=0,write=0;
        int root=g.player.y*rogue::MAP_W+g.player.x; dist[root]=0; queue[write++]=int16_t(root);
        while(read<write) {
            int at=queue[read++];
            for(int delta:{-64,1,64,-1}) {
                int n=at+delta;
                if(n<0 || n>=EXPLORER_CELLS || (delta==1 && at%64==63) || (delta==-1 && at%64==0) || dist[n]>=0 || rogue::wall_at(int16_t(n%64),int16_t(n/64))) continue;
                dist[n]=int16_t(dist[at]+1); queue[write++]=int16_t(n);
            }
        }
        f.exploration.reachable=write;
        auto objective=g.has_amulet ? g.up : g.floor==15 ? g.monsters[11].pos : g.down;
        if(objective.x<64 && objective.y<32) f.exploration.shortest=dist[objective.y*64+objective.x];
    }
    for(uint8_t i=0;i<rogue::HOSTILE_MONSTERS;++i) f.unholy_count += rogue::undead_or_demonic(g.monsters[i].type);
    if(enabled) for(uint8_t y=0;y<rogue::MAP_H;++y) for(uint8_t x=0;x<rogue::MAP_W;++x) {
        rogue::Position pos{x,y};
        if(rogue::wall_at(x,y) || pos==g.player || pos==g.up || pos==g.down ||
            rogue::door_at(pos)!=rogue::NONE || rogue::monster_at(pos)!=rogue::NONE || rogue::item_at(pos)!=rogue::NONE) continue;
        ++f.holy_candidates;
        f.holy_preferred += bool(rogue::generation::geometry(pos) & (rogue::generation::OPEN | rogue::generation::ROOMY));
    }
    f.ascent = g.has_amulet; f.entry_hp = f.exit_hp = g.hp; f.entry_level = f.exit_level = g.level;
    f.entry_max_hp=rogue::player_max_hp(); f.entry_strength=rogue::player_strength();
    f.entry_dexterity=rogue::player_dexterity();
    // Exactly end_turn's effective enemy-turn budget (no separate speed model).
    f.entry_speed=rogue::player_speed_cost(); f.entry_hunger=g.hunger;
    f.entry_armor_rating=rogue::player_defense();
    if(g.armor_slot<rogue::INVENTORY) f.entry_armor_enchant=rogue::equipment_enchant(g.inventory[g.armor_slot]);
    if(g.weapon_slot<rogue::INVENTORY) {
        auto i=g.inventory[g.weapon_slot]; f.entry_weapon_type=i.type; f.entry_weapon_enchant=rogue::equipment_enchant(i);
    }
    if(g.armor_slot<rogue::INVENTORY) f.entry_armor_type=g.inventory[g.armor_slot].type;
    for(auto i:g.inventory) {
        if(i.type==rogue::FOOD) f.entry_food_units+=rogue::item_value(i);
        if((i.type==rogue::POTION_HEALING || i.type==rogue::POTION_EXTRA_HEALING)) f.entry_healing_units+=rogue::item_value(i);
        if(i.type==rogue::POTION_CONFUSION || i.type==rogue::POTION_PARALYSIS || i.type==rogue::POTION_SLOWING ||
           i.type==rogue::POTION_STRENGTH || i.type==rogue::POTION_INVISIBILITY || i.type==rogue::SCROLL_FEAR ||
           i.type==rogue::SCROLL_TELEPORT || i.type==rogue::SCROLL_MASS_CONFUSE)
                f.entry_control_units+=rogue::item_value(i);
        if(rogue::is_wand(i.type) && !rogue::wand_afflicted(i) && i.type!=rogue::WAND_DIGGING) {
            auto charges=rogue::wand_charges(i);
            f.entry_wand_charges+=charges;
            if(i.type==rogue::WAND_LIGHTNING || i.type==rogue::WAND_FIRE || i.type==rogue::WAND_STRIKING || i.type==rogue::WAND_ICE)
                f.entry_offensive_charges+=charges;
            if(i.type==rogue::WAND_FORCE || i.type==rogue::WAND_TELEPORT || i.type==rogue::WAND_POLYMORPH || i.type==rogue::WAND_DOMINATION)
                f.entry_emergency_charges+=charges;
        }
    }
    for(auto slot:{g.ring_slots[0],g.ring_slots[1]})
        if(slot<rogue::INVENTORY && g.inventory[slot].type==rogue::RING_INVISIBILITY)
            f.entry_ring_invisibility=true;
    f.magic.entry_known=g.known_spells;
    f.entry_speed_amulet=g.amulet_slot<rogue::INVENTORY &&
        g.inventory[g.amulet_slot].type==rogue::AMULET_SPEED;
    f.entry_invisible=rogue::player_is_invisible();
    const auto& d=rogue::generation::diagnostics;
    const char* archetypes[]={"CHAMBERS","WARREN","FORTRESS","RUINS"};
    f.archetype=archetypes[rogue::generation::archetype(rogue::generation::floor_seed(rogue::generation::LAYOUT))];
    f.floor_tiles=d.floor_tiles; f.major_features=d.major_features; f.corridors=d.corridors;
    f.loops=d.loops; f.open_connections=d.open_connections;
    std::copy(std::begin(d.families),std::end(d.families),f.families.begin());
    entry_items=data.items; entry_monsters=data.monsters;
    data.floors.push_back(f);
    if(!g.has_amulet && (g.floor==0 || g.floor==2 || g.floor==4 || g.floor==7 || g.floor==9 || g.floor==11 || g.floor==14))
        milestone("floor_"+std::to_string(g.floor+1)+"_reached");
    if(!enabled) return;
    for(size_t s=0; s<rogue::INVENTORY; ++s) {
        if(!rogue::is_wand(g.inventory[s].type)) inventory_wands[s]=0;
        else if(!inventory_wands[s]) inventory_wands[s]=new_wand();
    }
    for(size_t s=0; s<rogue::GROUND_ITEMS; ++s) {
        const auto& i=g.ground[s];
        ground_wands[s]=rogue::is_wand(i.item.type) ? new_wand() : 0;
        if(i.item.type) data.items[i.item.type].generated += units(i.item);
        if(i.item.type==rogue::SPELLBOOK) {
            ++data.floors.back().magic.books_generated;
            for(uint8_t s=1;s<rogue::SPELL_COUNT;++s) if(rogue::spellbook_mask(i.item.info) & rogue::spell_bit(s)) {
                ++data.spells[s].generated; ++data.floors.back().magic.spells[s].generated;
            }
        }
        if(rogue::is_ammo(i.item.type)) {
            ++data.ranged.bundles; data.ranged.generated += units(i.item);
            ++data.floors.back().arrow_bundles; data.floors.back().arrow_generated += units(i.item);
            if(data.ranged.first_generated == 255) data.ranged.first_generated = g.floor;
        }
    }
    for(uint8_t i=0;i<rogue::HOSTILE_MONSTERS;++i) if(g.monsters[i].type) ++data.monsters[g.monsters[i].type].generated;
    for(const auto& feature : g.features) if(feature.id) {
        unsigned t = rogue::feature_type(feature.id)/2;
        ++data.features[t].generated; ++data.floors.back().features[t].generated;
    }
}
void Collector::close_floor(bool exited) {
    if(data.floors.empty() || data.floors.back().exited) return;
    close_invisible();
    auto& f = data.floors.back();
    if(data.agent=="explorer-v1") {
        auto& n=f.exploration.navigation;
#define NAV_DELTA(member) n.member=explorer_stats.member-entry_explorer_stats.member
        NAV_DELTA(hazard_abandoned); NAV_DELTA(no_safe_route);
        NAV_DELTA(goal_failures); NAV_DELTA(cycles);
#undef NAV_DELTA
        f.exploration.frontier_changes=explorer_stats.frontier_changes-entry_explorer_stats.frontier_changes;
        f.exploration.unreachable=explorer_stats.unreachable-entry_explorer_stats.unreachable;
        f.exploration.missing_items=explorer_stats.missing_items-entry_explorer_stats.missing_items;
    }
    if(f.visit != closed_ranged_visit && !f.ascent) {
        generation_gap = f.arrow_bundles ? 0 : generation_gap + 1;
        acquisition_gap = !f.bow_owned || f.arrow_picked ? 0 : acquisition_gap + 1;
        data.ranged.generation_gap = std::max(data.ranged.generation_gap, generation_gap);
        data.ranged.acquisition_gap = std::max(data.ranged.acquisition_gap, acquisition_gap);
        closed_ranged_visit = f.visit;
    }
    for(size_t i=0;i<data.items.size();++i) for(const auto& field:item_fields)
        f.items[i].*(field.member)=data.items[i].*(field.member)-entry_items[i].*(field.member);
    for(size_t i=0;i<data.monsters.size();++i) for(const auto& field:monster_fields)
        f.monsters[i].*(field.member)=data.monsters[i].*(field.member)-entry_monsters[i].*(field.member);
    f.exit_hunger = rogue::game.hunger;
    f.exit_hp = rogue::game.hp; f.exit_level = rogue::game.level;
    auto& e=f.exploration;
    e.remaining_food=e.remaining_healing=e.remaining_escape=e.remaining_control=e.unknown_potions=0;
    for(auto i:rogue::game.inventory) {
        if(i.type==rogue::FOOD) e.remaining_food+=units(i);
        if((i.type==rogue::POTION_HEALING || i.type==rogue::POTION_EXTRA_HEALING) && rogue::item_type_identified(i.type)) e.remaining_healing+=units(i);
        if((i.type==rogue::SCROLL_TELEPORT || i.type==rogue::POTION_INVISIBILITY) && rogue::item_type_identified(i.type)) e.remaining_escape+=units(i);
        if((i.type==rogue::SCROLL_FEAR || i.type==rogue::POTION_PARALYSIS || i.type==rogue::POTION_CONFUSION || i.type==rogue::POTION_BLINDNESS) && rogue::item_type_identified(i.type)) e.remaining_control+=units(i);
        if(rogue::is_potion(i.type) && !rogue::item_type_identified(i.type)) e.unknown_potions+=units(i);
    }
    e.recent_damage=0;
    for(size_t i=0;i<damage_turns.size();++i) if(data.turns<=damage_turns[i]+7) e.recent_damage+=int(damage_amounts[i]);
    for(auto& p:f.pets) p.exit_count=0;
    for(uint8_t i=rogue::HOSTILE_MONSTERS;i<rogue::MONSTERS;++i) if(rogue::game.monsters[i].type) ++f.pets[rogue::game.monsters[i].type].exit_count;
    if(exited) { f.exited = true; ++data.floors_exited; }
    close_encounter(exited ? "floor_exit" : data.stuck ? "censored" : "run_end");
    if(exited && !f.ascent && f.floor==0) milestone("floor_1_complete");
    if(exited && f.ascent) milestone("ascent_floor_"+std::to_string(f.floor+1)+"_complete");
}
void Collector::observe() {
    if(!enabled) return;
    update_encounters();
    const auto& g = rogue::game;
    if(!data.floors.empty()) for(auto i:g.inventory)
        if(rogue::is_bow(i.type)) data.floors.back().bow_owned=true;
    for(int i = 0; i < rogue::GROUND_ITEMS; ++i)
        if(!reached[i] && g.ground[i].item.type && g.ground[i].pos == g.player) {
            reached[i] = true; data.items[g.ground[i].item.type].reached += units(g.ground[i].item);
        }
    for(int i = 0; i < rogue::HOSTILE_MONSTERS; ++i)
        if(!encountered[i] && g.monsters[i].type && rogue::can_see(g.monsters[i].pos)) {
            encountered[i] = true; ++data.monsters[g.monsters[i].type].encountered;
        }
}
void Collector::observe_exploration(const ExplorerObservation& o) {
    if(!enabled || data.floors.empty()) return;
    observe_contact(o);
    for(int n=0;n<EXPLORER_CELLS;++n) if(o.terrain[n]!=Terrain::Unknown) { known_features[n]=o.features[n]; known_terrain[n]=o.terrain[n]; }
    auto& e=data.floors.back().exploration;
    combat_action=o.attacked;
    for(int m=0;m<o.monster_count;++m) if(!o.monsters[m].friendly && std::abs(int(o.player.x)-o.monsters[m].pos.x)+std::abs(int(o.player.y)-o.monsters[m].pos.y)<=2) combat_action=true;
    for(auto& i:o.inventory) if(i.category==ItemCategory::Potion && i.type && !known_potions[i.type]) {
        known_potions.set(i.type); ++e.identified_potions;
    }
    for(int n=0;n<EXPLORER_CELLS;++n) if(o.terrain[n]!=Terrain::Unknown) {
        if(!observed_terrain[n]) { ++e.terrain_cells; observed_terrain.set(n); }
        if(o.terrain[n]!=Terrain::Wall && !observed_floor[n]) { ++e.floor_cells; observed_floor.set(n); }
        if(o.visible[n] && o.terrain[n]!=Terrain::Wall && !surveyed_floor[n]) { ++e.surveyed_floor_cells; surveyed_floor.set(n); }
    }
    int n=o.player.y*64+o.player.x;
    if(o.player!=observed_position) {
        if(o.player==previous_observed_position) ++e.navigation.reversals;
        previous_observed_position=observed_position;
        if(visited_tiles[n]) ++e.repeated_visits;
        visited_tiles.set(n);
        if(observed_position.x!=255) {
            int d=std::abs(int(o.player.x)-observed_position.x)+std::abs(int(o.player.y)-observed_position.y);
            if(d==1) ++e.travel; else ++e.displacements;
        }
        observed_position=o.player;
    }
    for(int i=0;i<rogue::MONSTERS;++i) {
        const auto& m=rogue::game.monsters[i];
        visible_before[i]=m.type && m.pos.x<64 && m.pos.y<32 && o.visible[m.pos.y*64+m.pos.x] && rogue::player_can_see_monster(uint8_t(i)) && !(m.type==rogue::MIMIC && !(m.state&rogue::MON_AGGRO));
        if(i<rogue::HOSTILE_MONSTERS && visible_before[i] && !visibly_observed[i]) {
            visibly_observed[i]=true;
            int d=std::max(std::abs(int(m.pos.x)-o.player.x),std::abs(int(m.pos.y)-o.player.y));
            ++e.monster_distances[std::min(6,d)];
        }
    }
    for(int i=0;i<rogue::GROUND_ITEMS;++i) {
        const auto& g=rogue::game.ground[i];
        if(g.item.type && !observed_items[i] && o.visible[g.pos.y*64+g.pos.x]) { observed_items[i]=true; ++e.items_observed; }
    }
    auto stairs=data.floors.back().ascent ? rogue::game.up : rogue::game.down;
    if(rogue::game.floor<15 || data.floors.back().ascent) {
        int index=stairs.y*64+stairs.x;
        if(o.terrain[index]==Terrain::Up || o.terrain[index]==Terrain::Down)
            if(e.stair_discovery<0) e.stair_discovery=int64_t(data.turns-exploration_entry_turn);
        if(o.player.x==stairs.x && o.player.y==stairs.y && e.stair_reached<0) e.stair_reached=int64_t(data.turns-exploration_entry_turn);
    }
}
void Collector::handle(EventKind k, uint8_t index, uint8_t type, uint16_t amount, uint8_t detail) {
    encounter_event(k,index,type,amount,detail);
    if(enabled && data.agent=="explorer-v1" && !data.floors.empty()) {
        if((k==EventKind::MonsterAttack || k==EventKind::PlayerAttack) && index<rogue::HOSTILE_MONSTERS && !visible_before[index]) {
            begin_invisible(); initially_unseen[index]=true;
        }
        auto& e=data.floors.back().exploration.invisible;
        if(invisible_engagement) {
            if(k==EventKind::Turn) ++invisible_duration;
            if(k==EventKind::PlayerDamage) { e.damage+=amount; invisible_damage+=amount; }
            if(k==EventKind::Consumed && (type==rogue::POTION_HEALING || type==rogue::POTION_EXTRA_HEALING || type==rogue::POTION_EXPERIENCE)) e.healing+=amount;
            if(k==EventKind::MonsterKilled && index<rogue::HOSTILE_MONSTERS && initially_unseen[index]) {
                ++e.kills; ++invisible_kills; initially_unseen[index]=false;
            }
            if((k==EventKind::FeatureActivated || k==EventKind::MonsterTrapActivated) && type==rogue::FEATURE_SUMMONING_TRAP) {
                ++e.summons; invisible_hazard=true;
            }
            if(k==EventKind::Finished && type==rogue::DEATH && data.death_cause=="starvation" && contact_streak>1) ++e.stationary_starvation;
        }
        if(k==EventKind::Finished && type==rogue::DEATH && data.death_cause=="PHANTOM") ++e.phantom_deaths;
        if(k==EventKind::MonsterChanged || k==EventKind::FeatureSpawn || k==EventKind::MonsterSummoned)
            if(index<rogue::MONSTERS) initially_unseen[index]=false;
    }
    if(k==EventKind::MonsterKilled && type==rogue::LORD) data.lord_killed=true;
    if(k==EventKind::Finished && type==rogue::DEATH && healing_action && !data.floors.empty()) ++data.floors.back().exploration.healing_then_death;
    if(k==EventKind::Consumed && type==rogue::FOOD && !data.floors.empty()) data.floors.back().exploration.food_waste+=std::max(0,int(rogue::game.hunger)-145);
    if(k==EventKind::MonsterAttack) last_attack_monster=index;
    if(enabled && index < rogue::MONSTERS && !data.floors.empty()) {
        auto& e=data.floors.back().exploration;
        if(k==EventKind::MonsterAware && !aware[index]) {
            aware[index]=true;
            ++e.alert_distances[std::min<unsigned>(amount,8)];
            ++e.alert_light[std::min<unsigned>(detail,6)];
        }
        if(k==EventKind::MonsterAttack && e.first_contact<0)
            e.first_contact=int64_t(data.turns-exploration_entry_turn);
        if(k==EventKind::MonsterChanged || k==EventKind::FeatureSpawn || k==EventKind::MonsterSummoned) aware[index]=false;
    }
    if(trace) trace_event(*trace,k,index,type,amount);
    if(enabled && !data.floors.empty()) {
        auto& m=data.floors.back().magic;
        m.exit_known=rogue::game.known_spells;
        if(type<rogue::SPELL_COUNT) {
            auto& spell=m.spells[type];
            switch(k) {
            case EventKind::StudyStarted: ++spell.studied; has_studied=true; last_study_turn=data.turns; break;
            case EventKind::StudyTurn: ++spell.study_turns; last_study_turn=data.turns; break;
            case EventKind::SpellLearned: ++spell.learned; break;
            case EventKind::StudyInterrupted: ++spell.interrupted; died_during_study=!rogue::game.hp; break;
            case EventKind::SpellCast: ++spell.casts; spell.mana_spent+=amount; break;
            default: break;
            }
        }
        if(k==EventKind::Pickup && type==rogue::SPELLBOOK) {
            ++m.books_collected;
            for(uint8_t spell=1;spell<rogue::SPELL_COUNT;++spell)
                if(rogue::spellbook_mask(detail)&rogue::spell_bit(spell)) ++m.spells[spell].collected;
        }
        // Successful final study supplies its inventory slot. Destruction uses NONE.
        if(k==EventKind::Consumed && type==rogue::SPELLBOOK && index<rogue::INVENTORY) ++m.books_completed;
        if(k==EventKind::ManaRegenerated) {
            ++m.mana_regenerated;
            if(rogue::game.amulet_slot<rogue::INVENTORY && rogue::game.inventory[rogue::game.amulet_slot].type==rogue::AMULET_MEDITATION) ++m.meditation_mp;
        }
        if(k==EventKind::ManaRestored) m.mana_restored+=amount;
        if(k==EventKind::AmuletHealthRegenerated) m.amulet_hp+=amount;
        if(k==EventKind::Finished && type==rogue::DEATH && has_studied && data.turns<=last_study_turn+16) {
            if(died_during_study) ++m.study_deaths;
            else ++m.shortly_after_study_deaths;
        }
    }
    if(k == EventKind::FloorEntered) { enter_floor(); return; }
    if(k == EventKind::FloorExited) { close_floor(true); return; }
    if(k == EventKind::Finished && type == rogue::DEATH && rogue::game.blindness) ++data.blind_deaths;
    if(k == EventKind::FuelExhausted) { ++data.fuel_exhaustions; return; }
    if(k == EventKind::Turn) {
        if(enabled && !data.floors.empty()) for(uint8_t i=rogue::HOSTILE_MONSTERS;i<rogue::MONSTERS;++i)
            if(rogue::game.monsters[i].type) ++data.floors.back().pets[rogue::game.monsters[i].type].active_turns;
        if(enabled && combat_action && !data.floors.empty()) ++data.floors.back().exploration.combat_turns;
        if(enabled && exploring_action && !data.floors.empty()) ++data.floors.back().exploration.exploring_turns;
        ++data.light_turns[rogue::player_light_radius()];
        if(rogue::game.blindness) ++data.blind_turns;
        uint8_t offhand = rogue::game.offhand_slot;
        if(offhand < rogue::INVENTORY) {
            if(rogue::is_shield(rogue::game.inventory[offhand].type)) ++data.shield_turns;
            if(rogue::is_light(rogue::game.inventory[offhand].type)) ++data.offhand_light_turns;
        }
        ++data.turns;
        if(enabled) for(uint8_t type : {uint8_t(rogue::POTION_SEE_INVISIBLE),uint8_t(rogue::POTION_HASTE),uint8_t(rogue::POTION_LEVITATION),uint8_t(rogue::POTION_FIRE_RESISTANCE)}) {
            bool active=type==rogue::POTION_SEE_INVISIBLE ? rogue::game.see_invisible!=0 :
                type==rogue::POTION_HASTE ? rogue::game.haste!=0 :
                type==rogue::POTION_LEVITATION ? rogue::game.levitation!=0 : rogue::game.fire_resistance!=0;
            if(!active) continue;
            ++data.items[type].active_turns;
            if(!data.floors.empty()) ++data.floors.back().items[type].active_turns;
        }
        if(enabled) {
            uint8_t weapon = rogue::game.weapon_slot < rogue::INVENTORY ?
                rogue::game.inventory[rogue::game.weapon_slot].type : uint8_t(rogue::NO_ITEM);
            if(weapon != last_weapon) {
                if(rogue::is_bow(weapon)) ++data.ranged.switches_to;
                if(rogue::is_bow(last_weapon)) ++data.ranged.switches_away;
                last_weapon = weapon;
            }
            if(rogue::is_bow(weapon)) ++data.ranged.bow_turns;
        }
        if(!data.floors.empty()) ++data.floors.back().turns;
        if(enabled) for(uint8_t s : {rogue::game.weapon_slot,rogue::game.armor_slot,rogue::game.helm_slot,rogue::game.boots_slot,
            rogue::game.offhand_slot,rogue::game.amulet_slot,
                                   rogue::game.ring_slots[0],rogue::game.ring_slots[1]})
            if(s < rogue::INVENTORY) ++data.items[rogue::game.inventory[s].type].turns_equipped;
        return;
    }
    if(k == EventKind::PlayerDamage && amount) {
        auto at=data.turns%damage_turns.size();
        if(damage_turns[at]!=data.turns) { damage_turns[at]=data.turns; damage_amounts[at]=0; }
        damage_amounts[at]+=amount;
        if(enabled && !data.floors.empty() && (cause==Cause::Monster || cause==Cause::Fire) &&
            last_attack_monster<rogue::MONSTERS && !visible_before[last_attack_monster]) data.floors.back().exploration.unseen_damage+=amount;
        switch(cause) {
        case Cause::Trap: data.death_cause = "trap:"+std::to_string(cause_type); break;
        case Cause::Feature: data.death_cause = "feature:"+std::to_string(cause_type); break;
        case Cause::Monster: data.death_cause = monster_name(cause_type); break;
        case Cause::Spell: data.death_cause = "spell:"+std::to_string(cause_type); break;
        case Cause::Starvation: data.death_cause = "starvation"; break;
        case Cause::Item: data.death_cause = std::string("item:")+item_name(cause_type); break;
        case Cause::Fire: data.death_cause = cause_type ? std::string("fire:")+monster_name(cause_type) : "fire"; break;
        default: data.death_cause = "other"; break;
        }
        if(enabled && cause_type && (cause == Cause::Monster || cause == Cause::Fire)) {
            data.monsters[cause_type].player_damage += amount;
            if(amount >= rogue::game.hp && !(rogue::game.amulet_slot < rogue::INVENTORY &&
                rogue::game.inventory[rogue::game.amulet_slot].type == rogue::AMULET_PHOENIX_HEART &&
                !rogue::item_is_cursed(rogue::game.inventory[rogue::game.amulet_slot])))
                ++data.monsters[cause_type].deaths;
        }
    }
    if(!enabled) return;
    FloorMetrics* f = data.floors.empty() ? nullptr : &data.floors.back();
    auto feature_metric = [&](uint8_t id, uint64_t FeatureMetrics::*member, uint64_t value) {
        if(id > rogue::FEATURE_HOLY_SYMBOL) return;
        data.features[id / 2].*member += value;
        if(f) f->features[id / 2].*member += value;
    };
    if(k == EventKind::PlayerDamage && (cause == Cause::Trap || cause == Cause::Feature)) {
        feature_metric(cause_type, &FeatureMetrics::damage, amount);
        bool phoenix = rogue::game.amulet_slot < rogue::INVENTORY &&
            rogue::game.inventory[rogue::game.amulet_slot].type == rogue::AMULET_PHOENIX_HEART &&
            !rogue::item_is_cursed(rogue::game.inventory[rogue::game.amulet_slot]);
        if(amount >= rogue::game.hp && !phoenix) feature_metric(cause_type, &FeatureMetrics::deaths, 1);
    }
    auto engage = [&] {
        if(index < rogue::HOSTILE_MONSTERS && !engaged[index]) {
            engaged[index] = true; ++data.monsters[type].engaged;
            if(!encountered[index]) { encountered[index] = true; ++data.monsters[type].encountered; }
        }
    };
    if(k==EventKind::ExperienceAwarded) {
        if(cause==Cause::Pet && cause_type<rogue::MONSTER_TYPES && f) f->pets[cause_type].xp+=amount;
        return;
    }
    if(type<rogue::MONSTER_TYPES && f) {
        PetMetrics& p=f->pets[type];
        switch(k) {
        case EventKind::PetAcquired:
            if(detail==0) ++p.acquired_spell; else if(detail==1) ++p.acquired_scroll;
            else if(detail==2) ++p.acquired_potion; else if(detail==3) ++p.acquired_wand;
            else if(detail==4) ++p.acquired_food; else ++p.acquired_altar;
            if(rogue::friendly_slot(index)) pet_born[index-rogue::HOSTILE_MONSTERS]=data.turns;
            return;
        case EventKind::TamingAttempt:
            ++p.tame_attempts; p.tame_successes+=amount;
            if(detail==0) { ++p.scroll_attempts; p.scroll_successes+=amount; }
            else if(detail==1) { ++p.potion_attempts; p.potion_successes+=amount; }
            else if(detail==3) { ++p.food_attempts; p.food_successes+=amount; }
            else { ++p.wand_attempts; p.wand_successes+=amount; }
            return;
        case EventKind::PetMessage: if(rogue::session.study_slot!=rogue::NONE) study_pet_event=true; return;
        case EventKind::PetIntercept: if(cause==Cause::Spell) { if(detail) ++p.chain_hits; else ++p.interceptions; } return;
        case EventKind::PetAttack:
            if(detail) ++p.attacks;
            return;
        case EventKind::PetHit: if(detail) ++p.hits; return;
        case EventKind::PetDealtDamage: if(detail) p.damage+=amount; return;
        case EventKind::PetKilled: ++p.kills; p.base_xp+=amount; return;
        case EventKind::PetControl: if(rogue::friendly_slot(index)) { ++p.control_events; p.control_turns+=amount; } return;
        case EventKind::PetDamage:
            p.damage_absorbed+=amount; if(detail) p.friendly_damage+=amount;
            if(rogue::friendly_slot(index)) pet_death_cause[index-rogue::HOSTILE_MONSTERS]=detail ? 1 : cause==Cause::MonsterTrap ? 2 : cause==Cause::Monster || cause==Cause::Fire ? 0 : 3;
            return;
        case EventKind::PetDied: {
            if(rogue::session.study_slot!=rogue::NONE) study_pet_event=true;
            ++p.deaths;
            uint8_t slot=index-rogue::HOSTILE_MONSTERS;
            p.lifetime_turns+=data.turns-pet_born[slot];
            uint8_t death=pet_death_cause[slot];
            if(death==0) ++p.hostile_deaths; else if(death==1) ++p.player_deaths; else if(death==2) ++p.trap_deaths; else ++p.other_deaths;
            return;
        }
        case EventKind::PetDismissed: ++p.dismissals; return;
        case EventKind::PetRecall: ++p.recalls; p.recall_distance+=amount; p.visible_recalls+=detail; return;
        case EventKind::PetRegenerated: p.regenerated+=amount; return;
        default: break;
        }
    }
    if(rogue::friendly_slot(index) && cause==Cause::Spell &&
       (k==EventKind::SpellStatus || k==EventKind::SpellDisabled || k==EventKind::SpellDisplacement) && f)
        ++f->pets[rogue::game.monsters[index].type].friendly_effects;
    if(k==EventKind::StudyStarted) study_pet_event=false;
    if(k==EventKind::StudyInterrupted && study_pet_event && f) { ++f->pets[0].study_interruptions; study_pet_event=false; }
    if(rogue::friendly_slot(index) && (k==EventKind::PlayerAttack || k==EventKind::MonsterDamage || k==EventKind::MonsterKilled)) return;
    switch(k) {
    case EventKind::LightningDamage:
        if(cause==Cause::Spell && cause_type<rogue::SPELL_COUNT) {
            auto& s=data.spells[cause_type]; (detail ? s.chained_damage : s.direct_damage)+=amount;
        } else if(cause==Cause::Item && cause_type<rogue::ITEM_TYPE_COUNT) {
            auto& i=data.items[cause_type]; (detail ? i.chained_damage : i.direct_damage)+=amount;
            if(f) { auto& v=f->items[cause_type]; (detail ? v.chained_damage : v.direct_damage)+=amount; }
        } break;
    case EventKind::SpellDisabled:
        ++data.spells[type].disabled; data.spells[type].stun_turns+=amount;
        if(f) { ++f->magic.spells[type].disabled; f->magic.spells[type].stun_turns+=amount; } break;
    case EventKind::SpellStatus:
        ++data.spells[type].status_targets; data.spells[type].status_turns+=amount;
        if(f) { ++f->magic.spells[type].status_targets; f->magic.spells[type].status_turns+=amount; } break;
    case EventKind::TrapRevealed:
        data.spells[type].traps_revealed+=amount;
        if(f) f->magic.spells[type].traps_revealed+=amount; break;
    case EventKind::StatusCleared:
        data.spells[type].statuses_cleared+=amount;
        if(f) f->magic.spells[type].statuses_cleared+=amount; break;
    case EventKind::HealthSacrificed: data.spells[type].hp_paid+=amount; break;
    case EventKind::BloodDeath: ++data.spells[type].self_deaths; break;
    case EventKind::ManaRegenerated: ++data.mana_regenerated; break;
    case EventKind::ManaRestored: data.mana_restored+=amount; break;
    case EventKind::AmuletHealthRegenerated: data.amulet_hp_regenerated+=amount; break;
    case EventKind::StudyStarted: ++data.spells[type].studied; break;
    case EventKind::StudyTurn: ++data.spells[type].study_turns; break;
    case EventKind::SpellLearned: ++data.spells[type].learned; break;
    case EventKind::StudyInterrupted:
        ++data.spells[type].interrupted;
        if(detail==1) ++data.spells[type].message_interruptions;
        else if(detail==3) ++data.spells[type].hunger_interruptions;
        else ++data.spells[type].canceled;
        break;
    case EventKind::SpellCast:
        ++data.spells[type].casts; data.spells[type].mana_spent+=amount; break;
    case EventKind::SpellDisplacement:
        if(cause==Cause::Spell && cause_type<rogue::SPELL_COUNT) {
            auto& s=data.spells[cause_type]; s.displaced+=amount!=0; s.displacement_tiles+=amount; s.multi_tile_pushes+=amount>=2;
            if(f) { auto& v=f->magic.spells[cause_type]; v.displaced+=amount!=0; v.displacement_tiles+=amount; v.multi_tile_pushes+=amount>=2; }
        } break;
    case EventKind::ItemIdentified:
        ++data.items[type].identified; if(f) ++f->items[type].identified; break;
    case EventKind::InventoryFull:
        ++data.items[type].pack_full; if(f) ++f->items[type].pack_full; break;
    case EventKind::SeeInvisibleExpired:
        ++data.items[rogue::POTION_SEE_INVISIBLE].expired;
        if(f) ++f->items[rogue::POTION_SEE_INVISIBLE].expired; break;
    case EventKind::PlayerEffectExpired:
        ++data.items[type].expired; if(f) ++f->items[type].expired; break;
    case EventKind::MonsterTrapActivated: feature_metric(type, &FeatureMetrics::monster_activated, 1); break;
    case EventKind::MonsterTrapTeleport: feature_metric(type, &FeatureMetrics::monster_teleported, amount); break;
    case EventKind::MonsterTrapStatus: feature_metric(type, &FeatureMetrics::monster_status, amount); break;
    case EventKind::FeatureDiscovered: feature_metric(type, &FeatureMetrics::discovered, 1); break;
    case EventKind::FeatureActivated:
        feature_metric(type, &FeatureMetrics::activated, 1);
        if(index < feature_entries.size()) {
            unsigned entries=++feature_entries[index];
            if(entries>1) feature_metric(type,&FeatureMetrics::repeated,1);
            data.features[type/2].max_entries=std::max<uint64_t>(data.features[type/2].max_entries,entries);
            if(f) f->features[type/2].max_entries=std::max<uint64_t>(f->features[type/2].max_entries,entries);
        }
        break;
    case EventKind::FeatureDisplacement: feature_metric(type,&FeatureMetrics::displacement,amount); break;
    case EventKind::FeatureDeclined: feature_metric(type, &FeatureMetrics::declined, 1); break;
    case EventKind::HolyDamage: feature_metric(type, &FeatureMetrics::holy_damage, amount); break;
    case EventKind::MonsterSummoned:
        ++data.monsters[type].generated;
        if(index < rogue::MONSTERS) encountered[index] = engaged[index] = visibly_observed[index] = aware[index] = false;
        break;
    case EventKind::FeatureSpawn:
        feature_metric(cause_type, cause == Cause::MonsterTrap ? &FeatureMetrics::monster_spawned : &FeatureMetrics::spawned, 1);
        ++data.monsters[type].generated;
        if(index < rogue::MONSTERS) encountered[index] = engaged[index] = false;
        break;
    case EventKind::ArrowFired:
        ++data.items[rogue::ARROWS].used; ++data.items[rogue::ARROWS].consumed;
        if(f) ++f->consumables;
        if(rogue::is_bow(type)) {
            ++data.ranged.fired;
            ++data.ranged.bows[type == rogue::LONG_BOW].shots;
            ++data.ranged.distances[std::min<unsigned>(amount,6)].shots;
        } else ++data.ranged.thrown;
        break;
    case EventKind::ArrowTarget:
        if(rogue::is_bow(type) && index < rogue::MONSTERS) {
            uint8_t target = rogue::game.monsters[index].type;
            bool hit = detail & 0x80;
            auto damage = std::min<uint16_t>(amount, rogue::game.monsters[index].hp);
            for(auto* shot : {&data.ranged.bows[type == rogue::LONG_BOW],
                             &data.ranged.distances[detail & 0x7f], &data.ranged.targets[target]}) {
                shot->hits += hit; shot->damage += damage;
                shot->kills += hit && amount >= rogue::game.monsters[index].hp;
            }
            ++data.ranged.targets[target].shots;
        }
        break;
    case EventKind::PlayerDamage: if(f) f->damage_taken += amount; break;
    case EventKind::PlayerAttack: ++data.monsters[type].player_attacks; engage(); break;
    case EventKind::MonsterDamage:
        if(cause==Cause::Spell && cause_type<rogue::SPELL_COUNT) {
            data.spells[cause_type].damage+=amount;
            if(f) f->magic.spells[cause_type].damage+=amount;
        }
        if(cause==Cause::Item && cause_type<rogue::ITEM_TYPE_COUNT) {
            data.items[cause_type].damage+=amount;
            if(f) f->items[cause_type].damage+=amount;
        }
        if(cause == Cause::MonsterTrap) feature_metric(cause_type, &FeatureMetrics::monster_damage, amount);
        data.monsters[type].damage_taken += amount;
        if(detail) { engage(); if(f) f->damage_dealt += amount; }
        break;
    case EventKind::MonsterKilled:
        if(cause==Cause::Spell && cause_type<rogue::SPELL_COUNT) {
            ++data.spells[cause_type].kills;
            if(f) ++f->magic.spells[cause_type].kills;
        }
        if(cause==Cause::Item && cause_type<rogue::ITEM_TYPE_COUNT) {
            ++data.items[cause_type].kills;
            if(f) ++f->items[cause_type].kills;
        }
        if(cause == Cause::MonsterTrap) feature_metric(cause_type, &FeatureMetrics::monster_killed, 1);
        ++data.monsters[type].killed; if(f) ++f->kills; break;
    case EventKind::MonsterAttack: ++data.monsters[type].attacks; engage(); break;
    case EventKind::MonsterHit: ++data.monsters[type].hits; break;
    case EventKind::Special:
        if(detail == uint8_t(Special::Poison)) ++data.monsters[type].poison;
        if(detail == uint8_t(Special::Confusion)) ++data.monsters[type].confusion;
        if(detail == uint8_t(Special::Paralysis)) ++data.monsters[type].paralysis;
        if(detail == uint8_t(Special::Fire)) ++data.monsters[type].fire;
        break;
    case EventKind::GeneratedItem:
        if(type==rogue::SPELLBOOK && index<rogue::GROUND_ITEMS) for(uint8_t s=1;s<rogue::SPELL_COUNT;++s)
            if(rogue::spellbook_mask(rogue::game.ground[index].item.info) & rogue::spell_bit(s)) ++data.spells[s].generated;
        data.items[type].generated += amount;
        if(index < rogue::GROUND_ITEMS) {
            observed_items[index] = false;
            reached[index] = false; ground_wands[index] = rogue::is_wand(type) ? new_wand() : 0;
        }
        break;
    case EventKind::Pickup:
        if(type==rogue::SPELLBOOK) for(uint8_t s=1;s<rogue::SPELL_COUNT;++s)
            if(rogue::spellbook_mask(detail) & rogue::spell_bit(s)) ++data.spells[s].collected;
        data.items[type].picked_up += amount; if(f) f->pickups += amount;
        if(rogue::is_ammo(type)) {
            data.ranged.picked += amount; if(f) f->arrow_picked += amount;
            if(data.ranged.first_picked == 255) data.ranged.first_picked = rogue::game.floor;
        }
        if(f && rogue::is_bow(type)) f->bow_owned=true;
        if(index < rogue::GROUND_ITEMS) {
            observed_items[index] = false;
            reached[index] = false;
            bool swapped = rogue::game.ground[index].item.type != rogue::NO_ITEM;
            size_t incoming = ground_wands[index];
            if(rogue::is_wand(type)) {
                if(!incoming) incoming = new_wand();
                if(!(wand_flags[incoming]&1)) { ++data.items[type].wands_picked_up; wand_flags[incoming]|=1; }
            }
            size_t outgoing = swapped && pickup_slot < rogue::INVENTORY ? inventory_wands[pickup_slot] : 0;
            if(pickup_slot < rogue::INVENTORY && (rogue::is_wand(type) || swapped))
                inventory_wands[pickup_slot] = rogue::is_wand(type) ? incoming : 0;
            ground_wands[index] = outgoing;
        }
        break;
    case EventKind::Dropped:
        data.items[type].dropped += amount;
        if(index < rogue::GROUND_ITEMS) {
            observed_items[index] = false;
            reached[index] = false;
            if(drop_slot < rogue::INVENTORY)
                ground_wands[index] = rogue::is_wand(type) && amount ? inventory_wands[drop_slot] : 0;
        }
        if(drop_slot < rogue::INVENTORY) inventory_wands[drop_slot] = 0;
        break;
    case EventKind::Discarded: data.items[type].discarded += amount; break;
    case EventKind::Equipped: ++data.items[type].equipped; break;
    case EventKind::ItemUsed:
        ++data.items[type].used;
        if(rogue::is_potion(type)) ++data.items[type].drunk;
        if(rogue::is_scroll(type)) ++data.items[type].scrolls_read;
        if(f && (type == rogue::FOOD || rogue::is_potion(type) || rogue::is_scroll(type))) ++f->consumables;
        break;
    case EventKind::Consumed:
        data.items[type].consumed += amount;
        if(type == rogue::ARROWS && cause == Cause::Feature && cause_type == rogue::FEATURE_SACRIFICIAL_ALTAR)
            data.ranged.sacrificed += amount;
        break;
    case EventKind::PotionThrown:
        ++data.items[type].used; ++data.items[type].thrown;
        if(f) ++f->consumables;
        break;
    case EventKind::ChargeUsed:
        ++data.items[type].used; ++data.items[type].charges_used;
        if(index < rogue::INVENTORY) {
            size_t& id = inventory_wands[index];
            if(!id) id = new_wand();
            if(!(wand_flags[id]&2)) { ++data.items[type].wands_activated; wand_flags[id]|=2; }
        }
        break;
    case EventKind::MonsterChanged: if(index < rogue::MONSTERS) { encountered[index] = engaged[index] = false; visibly_observed[index]=false; } break;
    default: break;
    }
}
void write_exploration_header(std::ostream& o) {
    o<<"seed,effective_seed,agent,visit,floor,direction,terrain_cells,floor_cells,reachable_floor_cells,exploring_turns,travel,shortest_objective_route,repeated_visits,frontier_changes,unreachable_attempts,missing_items,unseen_damage,items_observed,displacements,stair_discovery_turn,stair_reached_turn";
    for(int d=0;d<=6;++d) o<<",monsters_first_seen_"<<d;
    o<<",surveyed_floor_cells";
    o<<",combat_turns,caution_actions,serious_actions,lethal_actions,healing_then_death,food_waste,identified_potions,remaining_food,remaining_healing,remaining_escape,remaining_control,unknown_potions,last_one,last_two,recent_damage,safe_retreat";
    for(int d=0;d<=8;++d) o<<",initial_alert_distance_"<<d;
    for(int d=0;d<=6;++d) o<<",initial_alert_light_"<<d;
    o<<",first_hostile_contact_turn";
    for(const auto& f:invisible_fields) o<<','<<f.name;
    o<<",known_trap_crossings,repeated_known_trap_crossings,hazard_following_damage,safe_detours,hazard_objectives_abandoned,essential_hazard_crossings,no_safe_routes,movement_reversals,objective_changes,goal_failures,navigation_cycles\n";
}
void write_exploration(std::ostream& o,const RunMetrics& r) {
    for(const auto& f:r.floors) {
        visit_key(o,r,f); auto& e=f.exploration;
        o<<','<<e.terrain_cells<<','<<e.floor_cells<<','<<e.reachable<<','<<e.exploring_turns<<','<<e.travel<<','<<e.shortest<<','<<e.repeated_visits<<','<<e.frontier_changes<<','<<e.unreachable<<','<<e.missing_items<<','<<e.unseen_damage<<','<<e.items_observed<<','<<e.displacements<<','<<e.stair_discovery<<','<<e.stair_reached;
        for(auto n:e.monster_distances) o<<','<<n;
        o<<','<<e.surveyed_floor_cells;
        o<<','<<e.combat_turns<<','<<e.caution_actions<<','<<e.serious_actions<<','<<e.lethal_actions<<','<<e.healing_then_death<<','<<e.food_waste<<','<<e.identified_potions
            <<','<<e.remaining_food<<','<<e.remaining_healing<<','<<e.remaining_escape<<','<<e.remaining_control<<','<<e.unknown_potions<<','<<e.last_one<<','<<e.last_two<<','<<e.recent_damage<<','<<e.safe_retreat;
        for(auto n:e.alert_distances) o<<','<<n;
        for(auto n:e.alert_light) o<<','<<n;
        o<<','<<e.first_contact;
        for(const auto& f:invisible_fields) o<<','<<e.invisible.*(f.member);
        auto& n=e.navigation;
        o<<','<<e.known_trap_crossings<<','<<e.repeated_known_trap_crossings<<','<<e.hazard_damage<<','<<e.safe_detours
          <<','<<n.hazard_abandoned<<','<<n.essential_crossings<<','<<n.no_safe_route<<','<<n.reversals
          <<','<<n.goal_changes<<','<<n.goal_failures<<','<<n.cycles<<'\n';
    }
}
void write_runs_header(std::ostream& o) {
    o << "seed,effective_seed,agent,result,actions,turns,score,deepest_floor,final_floor,level,hp,max_hp,has_yendor,floors_entered,floors_exited,stuck,reason,death_cause,action_hash,xp,final_hunger,fuel_exhaustions,blind_turns,blind_deaths,shield_turns,offhand_light_turns,light_0,light_1,light_2,light_3,light_4,light_5,light_6,lord_killed\n";
}
void write_floors_header(std::ostream& o) {
    o << "seed,effective_seed,agent,visit,floor,direction,entry_hp,exit_hp,entry_level,exit_level,actions,turns,monsters_killed,damage_taken,damage_dealt,items_picked_up,consumables_used,exited,exit_hunger,entry_max_hp,entry_strength,entry_dexterity,entry_speed,entry_hunger,entry_armor_rating,entry_food_units,entry_healing_units,entry_weapon_type,entry_weapon_enchant,entry_armor_type,entry_armor_enchant,arrow_bundles,arrow_generated,arrow_picked,bow_owned,archetype,floor_tiles,major_features,corridors,loops,open_connections";
    for(int i=0;i<16;++i) o<<",feature_family_"<<i;
    o<<",move_actions,unholy_count,holy_candidates,holy_preferred\n";
}
void write_items_header(std::ostream& o) {
    o << "seed,effective_seed,agent,item_type,item"; field_header(o,item_fields);
}
void write_monsters_header(std::ostream& o) {
    o << "seed,effective_seed,agent,monster_type,monster"; field_header(o,monster_fields);
}
void write_run(std::ostream& o, const RunMetrics& r) {
    o << r.seed << ',' << r.effective_seed << ',' << r.agent << ',' << r.result << ',' << r.actions << ',' << r.turns
      << ',' << r.score << ',' << r.deepest << ',' << r.final_floor << ',' << r.level << ',' << r.hp << ',' << r.max_hp
      << ',' << r.has_yendor << ',' << r.floors_entered << ',' << r.floors_exited << ',' << r.stuck << ','
      << csv(r.reason) << ',' << csv(r.death_cause) << ',' << r.action_hash << ',' << r.xp << ',' << r.final_hunger << ',' << r.fuel_exhaustions << ',' << r.blind_turns << ',' << r.blind_deaths << ',' << r.shield_turns << ',' << r.offhand_light_turns;
    for(auto turns : r.light_turns) o << ',' << turns;
    o<<','<<r.lord_killed;
    o << '\n';
}
void write_floors(std::ostream& o, const RunMetrics& r) {
    for(const auto& f : r.floors) { visit_key(o,r,f); o << ',' << f.entry_hp << ',' << f.exit_hp << ',' << f.entry_level << ','
      << f.exit_level << ',' << f.actions << ',' << f.turns << ',' << f.kills << ',' << f.damage_taken << ','
      << f.damage_dealt << ',' << f.pickups << ',' << f.consumables << ',' << f.exited
      << ',' << f.exit_hunger << ',' << f.entry_max_hp << ',' << f.entry_strength << ',' << f.entry_dexterity << ',' << f.entry_speed
      << ',' << f.entry_hunger << ',' << f.entry_armor_rating << ',' << f.entry_food_units << ',' << f.entry_healing_units
      << ',' << f.entry_weapon_type << ',' << f.entry_weapon_enchant << ',' << f.entry_armor_type << ',' << f.entry_armor_enchant
      << ',' << f.arrow_bundles << ',' << f.arrow_generated << ',' << f.arrow_picked << ',' << f.bow_owned
      << ',' << f.archetype << ',' << f.floor_tiles << ',' << f.major_features << ',' << f.corridors << ',' << f.loops << ',' << f.open_connections;
      for(auto family:f.families) o<<','<<int(family);
      o<<','<<f.moves<<','<<f.unholy_count<<','<<f.holy_candidates<<','<<f.holy_preferred<<'\n';
    }
}
void write_items(std::ostream& o, const RunMetrics& r) {
    for(size_t i = 1; i < r.items.size(); ++i) {
        key(o,r); o<<','<<i<<','<<item_name(uint8_t(i)); field_values(o,r.items[i],item_fields);
    }
}
void write_monsters(std::ostream& o, const RunMetrics& r) {
    for(size_t i = 1; i < r.monsters.size(); ++i) {
        key(o,r); o<<','<<i<<','<<monster_name(uint8_t(i)); field_values(o,r.monsters[i],monster_fields);
    }
}
void write_visit_items_header(std::ostream& o) {
    o<<"seed,effective_seed,agent,visit,floor,direction,item_type,item"; field_header(o,item_fields);
}
void write_visit_monsters_header(std::ostream& o) {
    o<<"seed,effective_seed,agent,visit,floor,direction,monster_type,monster"; field_header(o,monster_fields);
}
void write_visit_items(std::ostream& o,const RunMetrics& r) {
    for(const auto& f:r.floors) for(size_t i=1;i<f.items.size();++i) if(active(f.items[i],item_fields)) {
        visit_key(o,r,f); o<<','<<i<<','<<item_name(uint8_t(i)); field_values(o,f.items[i],item_fields);
    }
}
void write_visit_monsters(std::ostream& o,const RunMetrics& r) {
    for(const auto& f:r.floors) for(size_t i=1;i<f.monsters.size();++i) if(active(f.monsters[i],monster_fields)) {
        visit_key(o,r,f); o<<','<<i<<','<<monster_name(uint8_t(i)); field_values(o,f.monsters[i],monster_fields);
    }
}
void write_interventions_header(std::ostream& o) {
    o<<"seed,effective_seed,agent,visit,floor,direction,experiment,variant,operation,from_type,to_type,count\n";
}
void write_interventions(std::ostream& o,const RunMetrics& r) {
    for(const auto& i:r.interventions) {
        key(o,r); o<<','<<i.visit<<','<<i.floor<<','<<(i.ascent ? "ascent" : "descent")<<','
            <<csv(r.experiment)<<','<<csv(r.variant)<<','<<i.operation<<','<<i.from<<','<<i.to<<','<<i.count<<'\n';
    }
}
void write_entry_state_header(std::ostream& o) {
    o<<"seed,effective_seed,agent,visit,floor,direction,entry_control_units,entry_wand_charges,"
        "entry_offensive_charges,entry_emergency_charges,entry_ring_invisibility,entry_speed_amulet,entry_invisible\n";
}
void write_entry_state(std::ostream& o,const RunMetrics& r) {
    for(const auto& f:r.floors) {
        visit_key(o,r,f);
        o<<','<<f.entry_control_units<<','<<f.entry_wand_charges<<','<<f.entry_offensive_charges
         <<','<<f.entry_emergency_charges<<','<<f.entry_ring_invisibility<<','<<f.entry_speed_amulet
         <<','<<f.entry_invisible<<'\n';
    }
}
void write_ranged_header(std::ostream& o) {
    o << "seed,effective_seed,agent,bundles,generated,picked,fired,thrown,sacrificed,carried,bow_turns,switches_to,switches_away,first_generated,first_picked,generation_gap,acquisition_gap";
    for(const char* bow:{"short","long"}) for(const char* field:{"shots","hits","damage","kills"}) o << ',' << bow << '_' << field;
    for(int d=0;d<=6;++d) for(const char* field:{"shots","hits","damage","kills"}) o << ",distance" << d << '_' << field;
    for(int t=1;t<rogue::MONSTER_TYPES;++t) for(const char* field:{"shots","hits","damage","kills"}) o << ',' << monster_name(t) << '_' << field;
    o << '\n';
}
void write_ranged(std::ostream& o,const RunMetrics& r) {
    key(o,r); const auto& m=r.ranged;
    o << ',' << m.bundles << ',' << m.generated << ',' << m.picked << ',' << m.fired << ',' << m.thrown
      << ',' << m.sacrificed << ',' << m.carried << ',' << m.bow_turns << ',' << m.switches_to << ',' << m.switches_away
      << ',' << m.first_generated << ',' << m.first_picked << ',' << m.generation_gap << ',' << m.acquisition_gap;
    auto shot=[&](const ShotMetrics& s) { o << ',' << s.shots << ',' << s.hits << ',' << s.damage << ',' << s.kills; };
    for(auto s:m.bows) shot(s);
    for(auto s:m.distances) shot(s);
    for(int t=1;t<rogue::MONSTER_TYPES;++t) shot(m.targets[t]);
    o << '\n';
}
void write_features_header(std::ostream& o) {
    o << "seed,effective_seed,agent,visit,floor,direction,feature_type"; field_header(o,feature_fields);
}
void write_features(std::ostream& o, const RunMetrics& r) {
    for(const auto& f : r.floors) for(unsigned t = 1; t <= rogue::FEATURE_TYPES; ++t) {
        if(!active(f.features[t],feature_fields)) continue;
        visit_key(o,r,f); o << ',' << t*2; field_values(o,f.features[t],feature_fields);
    }
}
void write_spells_header(std::ostream& o) {
    o<<"seed,effective_seed,agent,spell,generated,collected,studied,study_turns,learned,interrupted,message_interruptions,hunger_interruptions,canceled,casts,mana_spent,damage,kills,displaced,displacement_tiles,multi_tile_pushes,mana_regenerated,direct_damage,chained_damage,disabled,stun_turns,hp_paid,self_deaths,status_targets,status_turns,traps_revealed,statuses_cleared\n";
}
void write_spells(std::ostream& o,const RunMetrics& r) {
    for(unsigned i=0;i<rogue::SPELL_COUNT;++i) {
        const auto& s=r.spells[i]; key(o,r);
        o<<','<<i<<','<<s.generated<<','<<s.collected<<','<<s.studied<<','<<s.study_turns<<','<<s.learned<<','<<s.interrupted
         <<','<<s.message_interruptions<<','<<s.hunger_interruptions<<','<<s.canceled<<','<<s.casts<<','<<s.mana_spent<<','<<s.damage<<','<<s.kills
         <<','<<s.displaced<<','<<s.displacement_tiles<<','<<s.multi_tile_pushes<<','<<(i==0 ? r.mana_regenerated : 0)<<','<<s.direct_damage<<','<<s.chained_damage<<','<<s.disabled<<','<<s.stun_turns<<','<<s.hp_paid<<','<<s.self_deaths<<','<<s.status_targets<<','<<s.status_turns<<','<<s.traps_revealed<<','<<s.statuses_cleared<<'\n';
    }
}
void write_magic_header(std::ostream& o) {
    o<<"seed,effective_seed,agent,visit,floor,direction,spell,generated,collected,studied,study_turns,learned,interrupted,casts,mana_spent,entry_known,exit_known,books_generated,books_collected,books_completed,mana_regenerated,mana_restored,meditation_mp,amulet_hp,study_deaths,shortly_after_study_deaths,damage,kills,displaced,displacement_tiles,disabled,stun_turns,status_targets,status_turns,traps_revealed,statuses_cleared\n";
}
void write_magic(std::ostream& o,const RunMetrics& r) {
    for(const auto& f:r.floors) for(uint8_t spell=0;spell<rogue::SPELL_COUNT;++spell) {
        visit_key(o,r,f); const auto& m=f.magic; const auto& s=m.spells[spell];
        o<<','<<int(spell)<<','<<s.generated<<','<<s.collected<<','<<s.studied<<','<<s.study_turns<<','<<s.learned<<','<<s.interrupted<<','<<s.casts<<','<<s.mana_spent
         <<','<<m.entry_known<<','<<m.exit_known;
        if(spell==0) o<<','<<m.books_generated<<','<<m.books_collected<<','<<m.books_completed<<','<<m.mana_regenerated<<','<<m.mana_restored<<','<<m.meditation_mp<<','<<m.amulet_hp<<','<<m.study_deaths<<','<<m.shortly_after_study_deaths;
        else o<<",0,0,0,0,0,0,0,0,0";
        o<<','<<s.damage<<','<<s.kills<<','<<s.displaced<<','<<s.displacement_tiles<<','<<s.disabled<<','<<s.stun_turns
         <<','<<s.status_targets<<','<<s.status_turns<<','<<s.traps_revealed<<','<<s.statuses_cleared;
        o<<'\n';
    }
}
void write_pets_header(std::ostream& o) {
    o<<"seed,effective_seed,agent,visit,floor,direction,monster_type,monster";
    field_header(o,pet_fields);
}
void write_pets(std::ostream& o,const RunMetrics& r) {
    for(const auto& f:r.floors) for(unsigned t=0;t<rogue::MONSTER_TYPES;++t) if(active(f.pets[t],pet_fields)) {
        visit_key(o,r,f); o<<','<<t<<','<<monster_name(uint8_t(t)); field_values(o,f.pets[t],pet_fields);
    }
}
const std::array<CsvStream,CSV_STREAM_COUNT> csv_streams{{
    {"runs.csv",write_runs_header,write_run},{"floors.csv",write_floors_header,write_floors},
    {"items.csv",write_items_header,write_items},{"monsters.csv",write_monsters_header,write_monsters},
    {"visit_items.csv",write_visit_items_header,write_visit_items},
    {"visit_monsters.csv",write_visit_monsters_header,write_visit_monsters},
    {"interventions.csv",write_interventions_header,write_interventions},
    {"ranged.csv",write_ranged_header,write_ranged},
    {"features.csv",write_features_header,write_features},
    {"encounters.csv",write_encounters_header,write_encounters},
    {"milestones.csv",write_milestones_header,write_milestones},
    {"spells.csv",write_spells_header,write_spells},
    {"magic.csv",write_magic_header,write_magic},
    {"pets.csv",write_pets_header,write_pets}}};
}
