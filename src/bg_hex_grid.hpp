#pragma once

#include "bg_booker_data_base.hpp"

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>

using namespace godot;

class BG_HexVisualAssetData;

////
//// BG_HexVisualMessage
////
class BG_HexVisualMessage : public Resource
{
	GDCLASS(BG_HexVisualMessage, Resource);

protected:
    static void _bind_methods();

public:
	enum HexVisualMessageTypes : int32_t {
        TRIGGER_ON,
        TRIGGER_OFF,
	};

    static PackedStringArray get_message_type_names() {
        PackedStringArray result;
        result.append("TRIGGER_ON");
        result.append("TRIGGER_OFF");
        return result;
    }

    HexVisualMessageTypes message_type = HexVisualMessageTypes::TRIGGER_ON;
    HexVisualMessageTypes get_message_type() const { return message_type; }
    void set_message_type(HexVisualMessageTypes v) { message_type = v; }

    TypedArray<Vector2i> linked_qrs;
    TypedArray<Vector2i> get_linked_qrs() const { return linked_qrs; }
    void set_linked_qrs(const TypedArray<Vector2i> &v) { linked_qrs = v; }

    StringName message;
    StringName get_message() const { return message; }
    void set_message(const StringName &v) { message = v; }
};
VARIANT_ENUM_CAST(BG_HexVisualMessage::HexVisualMessageTypes);

////
//// BG_HexVisualAssetData
////
class BG_HexVisualAssetData : public Resource
{
	GDCLASS(BG_HexVisualAssetData, Resource);

protected:
    static void _bind_methods();

public:
	// Layouts save these numbers, so a type keeps its own: don't renumber, and give a new one a number no type has
	// (2 and 7 are retired).
	enum HexVisualAssetTypes : int32_t {
        CITY = 0,
		REST = 1,
        WALL = 3,
        SECTION = 4,
        TOWN = 5,
        RESOURCE = 6,
        BARRICADE = 8,
        TURRET = 9,
        NO_STOP_CELL = 10,
        MISC_VISUAL_1 = 11,
        COMBAT_ENVIRONMENT = 12,
        NONE = 13,
        PLAY_SPACE = 14,
        OUT_OF_BOUNDS = 15,
	};

    // The types' names (WALL), in the order they're listed in the board editor. Not indexed by type: see below.
    static PackedStringArray get_hex_type_names();
    // A type's name, or "" for a number no type has.
    static String get_hex_type_name(int type);
    // The type with a name, in any case (DBer's hex_types enum is lower case), or -1.
    static int get_hex_type_by_name(const String &name);

    HexVisualAssetTypes hex_type = NONE;
    HexVisualAssetTypes get_hex_type() const {
        if (!hex_type_dyn.is_empty())
            return BG_HexVisualAssetData::HexVisualAssetTypes::NONE;
        return hex_type;
    }
    void set_hex_type(HexVisualAssetTypes v) { hex_type = v; }

    StringName hex_type_dyn;
    StringName get_hex_type_dyn() const { return hex_type_dyn; }
    void set_hex_type_dyn(const StringName &v) { hex_type_dyn = v; }

    float rotation = 0.0;
    float get_rotation() const { return rotation; }
    void set_rotation(float v) { rotation = v; }

    float scale_multiplier = 1.0;
    float get_scale_multiplier() const { return scale_multiplier; }
    void set_scale_multiplier(float v) { scale_multiplier = v; }

    int section_index = 0;
    int get_section_index() const { return section_index; }
    void set_section_index(int v) { section_index = v; }

    int seed = 0;
    int get_seed() const { return seed; }
    void set_seed(int v) { seed = v; }

    int seed2 = 0;
    int get_seed2() const { return seed2; }
    void set_seed2(int v) { seed2 = v; }

    float asset_health_normalized_percent = 1.0;
    float get_asset_health_normalized_percent() const { return asset_health_normalized_percent; }
    void set_asset_health_normalized_percent(float v) { asset_health_normalized_percent = v; }

    bool force_disable_targeting = false;
    bool get_force_disable_targeting() const { return force_disable_targeting; }
    void set_force_disable_targeting(bool v) { force_disable_targeting = v; }

    TypedArray<BG_HexVisualMessage> messages;
    TypedArray<BG_HexVisualMessage> get_messages() const { return messages; }
    void set_messages(const TypedArray<BG_HexVisualMessage> &v) { messages = v; }

    Dictionary misc_data;
    Dictionary get_misc_data() { return misc_data; }
    void set_misc_data(const Dictionary &v) { misc_data = v; }
};

VARIANT_ENUM_CAST(BG_HexVisualAssetData::HexVisualAssetTypes);

////
//// BG_HexVisualData
////
class BG_HexVisualData : public Resource
{
	GDCLASS(BG_HexVisualData, Resource);

protected:
    static void _bind_methods();

public:
    Vector2i qr = Vector2i();
    Vector2i get_qr() const { return qr; }
    void set_qr(const Vector2i &v) { qr = v; }

    TypedArray<BG_HexVisualAssetData> hex_asset_datas;
    TypedArray<BG_HexVisualAssetData> get_hex_asset_datas() const { return hex_asset_datas; }
    void set_hex_asset_datas(const TypedArray<BG_HexVisualAssetData> &v) { hex_asset_datas = v; }

    // The cell's terrain (a Terrain_Types id, see BG_Terrain). Empty: the default terrain. Not saved: the board sets
    // it from the combat environment of the cell's visuals (BG_CombatEnvironmentDetails.terrain_id) when a layout loads and
    // when the cell's visuals change. Pathing reads it for move costs.
    StringName terrain_id;
    StringName get_terrain_id() const { return terrain_id; }
    void set_terrain_id(const StringName &v) { terrain_id = v; }

    Ref<BG_HexVisualAssetData> get_hex_visual_asset_data_by_type(BG_HexVisualAssetData::HexVisualAssetTypes t) const;
    Ref<BG_HexVisualAssetData> get_hex_visual_asset_data_by_id(const StringName &id) const;

    TypedArray<int> get_hex_visual_types() const; // Returns TypedArray<BG_HexVisualAssetData::HexVisualAssetTypes>, but had to return an Array because enums are now allowed in TypedArray.
};

////
//// BG_HexGameSaveData
////
class BG_HexGameSaveData : public Resource
{
	GDCLASS(BG_HexGameSaveData, Resource);

protected:
    static void _bind_methods();

public:
    ~BG_HexGameSaveData();

	enum HexGameAssetTypes : int32_t {
        BAND,
		JOB,
		CITY,
		TOWN,
		RESOURCE,
		BARRICADE,
		TURRET,
        NONE,
	};

    static PackedStringArray get_game_asset_type_names() {
        PackedStringArray result;
        result.append("BAND");
        result.append("JOB");
        result.append("CITY");
        result.append("TOWN");
        result.append("RESOURCE");
        result.append("BARRICADE");
        result.append("TURRET");
        result.append("NONE");
        return result;
    }

    HexGameAssetTypes asset_type = BAND;
    HexGameAssetTypes get_asset_type() const {
        if (!asset_type_dyn.is_empty())
            return BG_HexGameSaveData::HexGameAssetTypes::NONE;
        return asset_type;
    }
    void set_asset_type(HexGameAssetTypes v) { asset_type = v; }

    int get_asset_type_cost() const { return 0; }

    StringName bb_id;
    void init(const StringName &_bb_id) {
        bb_id = _bb_id;
        _update_dyn_hex_type_details();

        BG_Booker_DB *bdb = BG_Booker_DB::get_singleton();
        if (bdb != nullptr) {
            if (!bdb->is_connected(bdb->refreshed_data_signal_name, Callable(this, "_update_dyn_hex_type_details"))) {
                bdb->connect(bdb->refreshed_data_signal_name, Callable(this, "_update_dyn_hex_type_details"));
            }
        }
        // if (asset_type_dyn.is_empty()) return;
        // const BG_Booker_DB *bdb = BG_Booker_DB::get_singleton();
        // if (bdb == nullptr) return;
        // dyn_hex_type_details = bdb->get_battle_board_hex_type_by_id(parent_bb_id, bb_id, asset_type_dyn);
    }

    StringName asset_type_dyn;
    StringName get_asset_type_dyn() const { return asset_type_dyn; }
    void set_asset_type_dyn(const StringName &v) { asset_type_dyn = v; }

    bool is_newly_added_to_board = true;
    bool get_is_newly_added_to_board() const { return is_newly_added_to_board; }
    void set_is_newly_added_to_board(bool v) { is_newly_added_to_board = v; }

    bool has_attacked = false;
    bool get_has_attacked() const { return has_attacked; }
    void set_has_attacked(bool v) { has_attacked = v; }

    bool can_move = true;
    bool get_can_move() const { return can_move; }
    void set_can_move(bool v) { can_move = v; }

	bool resting = false;
	bool get_resting() const { return resting; }
	void set_resting(bool value) { resting = value; }

    Vector2i qr = Vector2i();
    Vector2i get_qr() const { return qr; }
    void set_qr(const Vector2i &v) { qr = v; }

    bool use_moved_from_qr = false;
    bool get_use_moved_from_qr() const { return use_moved_from_qr; }
    void set_use_moved_from_qr(bool v) { use_moved_from_qr = v; }

    Vector2i moved_from_qr = Vector2i();
    Vector2i get_moved_from_qr() const { return moved_from_qr; }
    void set_moved_from_qr(const Vector2i &v) { moved_from_qr = v; }

    int unique_id_reference = 0;
    int get_unique_id_reference() const { return unique_id_reference; }
    void set_unique_id_reference(int v) { unique_id_reference = v; }

    bool is_destroyed = false;
    bool get_is_destroyed() const { return is_destroyed; }
    void set_is_destroyed(bool v) { is_destroyed = v; }

    bool has_played_destroyed_vfx = false;
    bool get_has_played_destroyed_vfx() const { return has_played_destroyed_vfx; }
    void set_has_played_destroyed_vfx(bool v) { has_played_destroyed_vfx = v; }

    float asset_health_normalized_percent = 1.0;
    float get_asset_health_normalized_percent() const { return asset_health_normalized_percent; }
    void set_asset_health_normalized_percent(float v) { asset_health_normalized_percent = v; }

    // Objectives
    int objective_unique_id_reference = 0;
    int get_objective_unique_id_reference() const { return objective_unique_id_reference; }
    void set_objective_unique_id_reference(int v) { objective_unique_id_reference = v; }

    bool is_newly_added_objective = false; // Not saved.
    bool get_is_newly_added_objective() const { return is_newly_added_objective; }
    void set_is_newly_added_objective(bool v) { is_newly_added_objective = v; }

    // Forces
    bool force_pass_through_by_ally = false;
    bool get_force_pass_through_by_ally() const { return force_pass_through_by_ally; }
    void set_force_pass_through_by_ally(bool v) { force_pass_through_by_ally = v; }

    bool force_pass_through_by_enemy = false;
    bool get_force_pass_through_by_enemy() const { return force_pass_through_by_enemy; }
    void set_force_pass_through_by_enemy(bool v) { force_pass_through_by_enemy = v; }

    bool force_disable_is_actionable = false;
    bool get_force_disable_is_actionable() const { return force_disable_is_actionable; }
    void set_force_disable_is_actionable(bool v) { force_disable_is_actionable = v; }

    Ref<RefCounted> ai_controller_script = nullptr;
    Ref<RefCounted> get_ai_controller_script() const { return ai_controller_script; }
    void set_ai_controller_script(Ref<RefCounted> v) { ai_controller_script = v; }

    Dictionary misc_data;
    Dictionary get_misc_data() { return misc_data; }
    void set_misc_data(const Dictionary &v) { misc_data = v; }

    static BG_HexGameSaveData::HexGameAssetTypes map_asset_type_to_game_type(BG_HexVisualAssetData::HexVisualAssetTypes type);
    static BG_HexVisualAssetData::HexVisualAssetTypes map_game_type_to_asset_type(HexGameAssetTypes type);
    static void prep_data_to_move_to_another_board(const Ref<BG_HexGameSaveData> &old_data, Ref<BG_HexGameSaveData> new_data);

    BG_BattleBoard_HexTypeDetails *dyn_hex_type_details = nullptr;
    BG_BattleBoard_HexTypeDetails *get_dyn_hex_type_details() const { return dyn_hex_type_details; }

    void _update_dyn_hex_type_details() {
        if (asset_type_dyn.is_empty()) return;
        const BG_Booker_DB *bdb = BG_Booker_DB::get_singleton();
        if (bdb == nullptr) return;
        dyn_hex_type_details = bdb->get_battle_board_hex_type_by_id(bb_id, asset_type_dyn);
    }

    bool get_is_dynamic_type() { return dyn_hex_type_details != nullptr; }
};

VARIANT_ENUM_CAST(BG_HexGameSaveData::HexGameAssetTypes);

////
//// BG_BattleBoardGameSaveData
////
class BG_BattleBoardGameSaveData : public Resource
{
	GDCLASS(BG_BattleBoardGameSaveData, Resource);

protected:
    static void _bind_methods();

public:
    TypedArray<BG_HexGameSaveData> hex_slots;
    TypedArray<BG_HexGameSaveData> get_hex_slots() const { return hex_slots; }
    void set_hex_slots(const TypedArray<BG_HexGameSaveData> &v) { hex_slots = v; }
};

////
//// BG_Hex
////
class BG_Hex : public Resource
{
	GDCLASS(BG_Hex, Resource);

protected:
    static void _bind_methods();

public:
    int q = 0;
    int get_q() const { return q; }
    void set_q(int v) { q = v; }

    int r = 0;
    int get_r() const { return r; }
    void set_r(int v) { r = v; }

    int s = 0;

    Vector2i get_qr() const { return Vector2i(q, r); }
    Vector3i get_full_qr() const { return Vector3i(q, r, s); }
    Vector2i get_coords() const { return Vector2i(r, q); }
    
    bool empty = false;
    bool get_empty() const { return empty; }
    void set_empty(bool v) { empty = v; }

    bool is_playable_space = false;
    bool get_is_playable_space() const { return is_playable_space; }
    void set_is_playable_space(bool v) { is_playable_space = v; }

    bool is_forced_wall = false;
    bool get_is_forced_wall() const { return is_forced_wall; }
    void set_is_forced_wall(bool v) { is_forced_wall = v; }

    Vector2 location;
    Vector2 get_location() const { return location; }
};

////
//// BG_HexGrid
////
class BG_HexGrid : public Object
{
	GDCLASS(BG_HexGrid, Object);

protected:
	static void _bind_methods();

    float x_offset_percent = 0.0;
    float y_offset_percent = 0.0;

public:
    BG_HexGrid();
    
	enum OffsetType : int32_t {
        ODD_R,
		EVEN_R,
		ODD_Q,
        EVEN_Q
	};
    
	enum HexDirections : int32_t {
        TOP,
		RIGHT,
		BOTTOM,
        BOTTOM_LEFT,
        LEFT,
        TOP_LEFT
	};

    Vector2i get_direction_difference(const Ref<BG_Hex> &hex, const Vector2i &d) const;
    
    HashMap<HexDirections, Vector2i> hex_directions;
    Vector2i get_hex_direction_vec(HexDirections dir) const { return hex_directions[dir]; }

    OffsetType offset_type = EVEN_R;
	OffsetType get_offset_type() const { return offset_type; }
	void set_offset_type(OffsetType v) { offset_type = v; }
    
    HashMap<Vector2i, Ref<BG_Hex>> grid_map;
    TypedArray<BG_Hex> grid;
    TypedArray<BG_Hex> get_grid() const { return grid; };
    void clear_grid();
    
    HashMap<Vector2i, Ref<BG_HexVisualData>> base_grid_visual_data;
    Dictionary get_base_grid_visual_data() const {
        Dictionary result;
        for (const auto &pair : base_grid_visual_data) {
            result[pair.key] = pair.value;
        }
        return result;
    }
	void set_base_grid_visual_data(const Vector2i &qr, const Ref<BG_HexVisualData> &v) {
        base_grid_visual_data[qr] = v;
    }
    
    TypedArray<BG_HexGameSaveData> game_data;
    TypedArray<BG_HexGameSaveData> get_game_data() const { return game_data; };
	void set_game_data(const TypedArray<BG_HexGameSaveData> &v) { game_data = v; }
    Ref<BG_HexGameSaveData> get_game_data_from_qr(const Vector2i &qr) const {
        for (int i = 0; i < game_data.size(); ++i) {
            const Ref<BG_HexGameSaveData> h = game_data[i];
            if (h.is_null()) continue;
            if (h->get_qr() != qr) continue;
            return h;
        }
        return nullptr;
    }

    Vector2i get_grid_size_min(bool playable_space_only) const;
    Vector2i get_grid_size_max(bool playable_space_only) const;
    
    // Whether a unit can enter (1) or not (0) a cell. Terrain doesn't change it: that's get_move_cost.
    int get_hex_cost(const Ref<BG_Hex> &from_hex, const Vector2i &qr, bool do_pass_through_check) const;

    // Entering a cell costs move points: MOVE_POINTS_PER_CELL on plains, else its terrain's move cost in cells times
    // MOVE_POINTS_PER_CELL (a road's 0.5 = 1). Whole numbers, so half-step terrain costs add up exactly. Movement
    // budgets (bands, jobs) are in move points too. See Docs/Design/terrain.md.
    static constexpr int MOVE_POINTS_PER_CELL = 2;
    // {terrain id: move points}. The "" key is for cells with no terrain set (the default terrain).
    HashMap<StringName, int> terrain_move_points;
    int min_move_points = MOVE_POINTS_PER_CELL; // The cheapest cell, for find_path's distance estimate.
    // Sets the costs from {terrain id: move cost in cells} (BG_Terrains.get_move_cost_table). The board calls it when
    // it builds its cells.
    void set_terrain_move_costs(const Dictionary &costs);
    // The move points for entering the cell at qr, from its terrain (base_grid_visual_data). Unknown terrain costs what
    // the default terrain does.
    int get_move_cost(const Vector2i &qr) const;
    // Cell elevation levels (default 0) and ramp cells (effective height = level + 0.5). Set by the board from its
    // layout save data so pathing and action adjacency account for height.
    HashMap<Vector2i, int> cell_heights;
    HashSet<Vector2i> cell_ramps;
    void set_cell_elevations(const Dictionary &heights, const Dictionary &ramps);
    // Effective height in half-levels: level * 2 for a flat cell, level * 2 + 1 for a ramp.
    int get_cell_effective_height_half(const Vector2i &qr) const;
    // Extra move points for stepping from from_qr to to_qr due to elevation change, or -1 if the step is impassable
    // (climb > 1.5 levels or drop > 2.0 levels).
    int get_elevation_step_cost(const Vector2i &from_qr, const Vector2i &to_qr) const;
    // Total move points for stepping from from_qr to to_qr (terrain + elevation), or -1 if impassable.
    int get_step_move_cost(const Vector2i &from_qr, const Vector2i &to_qr) const;
    // Whether a unit can step between from_qr and to_qr (within climb/drop height limits).
    bool can_step_between(const Vector2i &from_qr, const Vector2i &to_qr) const;
    // Whether a unit on from_qr can attack or act on to_qr (within 1.0 effective height level).
    bool can_act_between(const Vector2i &from_qr, const Vector2i &to_qr) const;
    // The move points a path costs: every step after the first cell (terrain + elevation).
    int get_path_move_cost(const TypedArray<BG_Hex> &path) const;
    // The cells a unit can stop on within move_points of from_hex, by qr (like get_hex_neighbors_qr with pathing).
    Dictionary get_reachable_cells_qr(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &from_hex, int move_points) const;

    // Game data by qr, built once per search so get_hex_cost doesn't scan game_data for every neighbor.
    using GameDataMap = HashMap<Vector2i, Ref<BG_HexGameSaveData>>;
    GameDataMap _build_game_data_map() const;
    Ref<BG_HexGameSaveData> _get_game_data(const Vector2i &qr, const GameDataMap *game_data_map) const;
    // game_data_map can be nullptr, then it falls back to get_game_data_from_qr().
    int _get_hex_cost(const Ref<BG_Hex> &from_hex, const Vector2i &qr, bool do_pass_through_check, const GameDataMap *game_data_map) const;
    
    Vector2 hex_size = Vector2();
    Vector2 get_hex_size() const { return hex_size; }
    void set_hex_size(const Vector2 &v) { hex_size = v; }

    float offset_between_hexes = 0.0;
    float get_offset_between_hexes() const { return offset_between_hexes; }
    void set_offset_between_hexes(float v) { offset_between_hexes = v; }

    Vector2 get_center_of_hex_location(const Ref<BG_Hex> hex) const {
        const Vector2 half_size = get_hex_size() * 0.5;
        return hex->get_location() + half_size;
    }

    int get_disance_between_hexes(const Ref<BG_Hex> &from_hex, const Ref<BG_Hex> &to_hex);

    Ref<BG_Hex> get_hex_in_direction(const Ref<BG_Hex> &from_hex, const Vector2i &d) const;
    inline HashMap<HexDirections, Ref<BG_Hex>> get_hex_neighbors_fast(const Ref<BG_Hex> &from_hex) const;
    Dictionary get_hex_neighbors_directions(const Ref<BG_Hex> &from_hex) const;
    // Cells within cell_distance. With do_pathing_checks, the cells a unit can reach and stop on with cell_distance
    // plains cells of movement (cell_distance * MOVE_POINTS_PER_CELL move points), so terrain counts.
    Dictionary get_hex_neighbors_qr(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &from_hex, int cell_distance, bool do_pathing_checks) const;

    Ref<BG_Hex> get_hex_by_coords(const Vector2i &coords) const;
    Ref<BG_Hex> get_hex_by_qr(const Vector2i &qr) const;

    void add_hex(const Ref<BG_Hex> &hex);
    void add_hex_from_qr(const Vector2i &qr, bool is_empty);
    void add_row(int column_index, int initial_emptys, int count);

    void update_locations(float x_offset_percent, float y_offset_percent);

    Ref<BG_HexGameSaveData> get_nearest_attackable(const Ref<BG_Hex> &from_job_hex, const TypedArray<int> &attackable_types, const TypedArray<StringName> &dyn_types_filter, const TypedArray<BG_Band> &bands) const;
    Ref<BG_Hex> get_nearest_empty_cell_neighoring_target(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &target) const;
    Ref<BG_Hex> get_nearest_empty_cell(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &target, const TypedArray<BG_Hex> &cells_to_check) const;

    // The cheapest path by move points (get_move_cost). travel_distance (in cells) only caps how many cells in a row
    // the path may walk through without being able to stop on them. Callers cut it to their budget.
    // When allow_partial is false, returns an empty array if the goal (or an actionable neighbor of an occupied goal)
    // cannot be reached, instead of falling back to the closest reachable cell.
    TypedArray<BG_Hex> find_path(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &start, const Ref<BG_Hex> &goal, bool include_start, int travel_distance, bool allow_partial = true) const;
    // Steps along the cheapest path to goal (or to an actionable neighbor of an occupied goal):
    // 0 if already on goal or adjacent within action height, > 0 for steps to walk, or -1 if unreachable.
    int get_path_distance(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &start, const Ref<BG_Hex> &goal, int travel_distance = 99) const;
    // The cells a unit can stop on within move_points of start (start included when it can stop there).
    TypedArray<BG_Hex> find_reachable_cells_in_distance(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &start, int move_points) const;

private:
    TypedArray<BG_Hex> _find_path_internal(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &start, const Ref<BG_Hex> &goal, bool include_start, int travel_distance, bool allow_partial, const GameDataMap &game_data_map, bool *out_found_goal = nullptr, int *out_move_cost = nullptr) const;
};

VARIANT_ENUM_CAST(BG_HexGrid::OffsetType);
VARIANT_ENUM_CAST(BG_HexGrid::HexDirections);