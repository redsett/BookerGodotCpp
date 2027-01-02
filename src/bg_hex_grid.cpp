#include "bg_hex_grid.hpp"

#include <utility>

#include <algorithm>
#include <climits>
#include <queue>
#include <vector>
#include <godot_cpp/templates/hash_set.hpp>

#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

////
//// BG_HexVisualMessage
////
void BG_HexVisualMessage::_bind_methods()
{
    ClassDB::bind_static_method("BG_HexVisualMessage", D_METHOD("get_message_type_names"), &BG_HexVisualMessage::get_message_type_names);

    ClassDB::bind_method(D_METHOD("get_message_type"), &BG_HexVisualMessage::get_message_type);
    ClassDB::bind_method(D_METHOD("set_message_type"), &BG_HexVisualMessage::set_message_type);
    ClassDB::bind_method(D_METHOD("get_linked_qrs"), &BG_HexVisualMessage::get_linked_qrs);
    ClassDB::bind_method(D_METHOD("set_linked_qrs"), &BG_HexVisualMessage::set_linked_qrs);
    ClassDB::bind_method(D_METHOD("get_message"), &BG_HexVisualMessage::get_message);
    ClassDB::bind_method(D_METHOD("set_message"), &BG_HexVisualMessage::set_message);

    ADD_PROPERTY(PropertyInfo(Variant::INT, "message_type", PROPERTY_HINT_ENUM, 
        "TRIGGER_ON:0,TRIGGER_OFF:1"), 
        "set_message_type", "get_message_type");
    ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "linked_qrs"), "set_linked_qrs", "get_linked_qrs");
    ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "message"), "set_message", "get_message");

	BIND_ENUM_CONSTANT(TRIGGER_ON);
	BIND_ENUM_CONSTANT(TRIGGER_OFF);
}

////
//// BG_HexVisualAssetData
////
static const std::pair<const char *, BG_HexVisualAssetData::HexVisualAssetTypes> HEX_TYPE_NAMES[] = {
    { "CITY", BG_HexVisualAssetData::CITY },
    { "REST", BG_HexVisualAssetData::REST },
    { "WALL", BG_HexVisualAssetData::WALL },
    { "SECTION", BG_HexVisualAssetData::SECTION },
    { "TOWN", BG_HexVisualAssetData::TOWN },
    { "RESOURCE", BG_HexVisualAssetData::RESOURCE },
    { "BARRICADE", BG_HexVisualAssetData::BARRICADE },
    { "TURRET", BG_HexVisualAssetData::TURRET },
    { "NO_STOP_CELL", BG_HexVisualAssetData::NO_STOP_CELL },
    { "MISC_VISUAL_1", BG_HexVisualAssetData::MISC_VISUAL_1 },
    { "COMBAT_ENVIRONMENT", BG_HexVisualAssetData::COMBAT_ENVIRONMENT },
    { "NONE", BG_HexVisualAssetData::NONE },
    { "PLAY_SPACE", BG_HexVisualAssetData::PLAY_SPACE },
    { "OUT_OF_BOUNDS", BG_HexVisualAssetData::OUT_OF_BOUNDS },
};

PackedStringArray BG_HexVisualAssetData::get_hex_type_names()
{
    PackedStringArray result;
    for (const auto &entry : HEX_TYPE_NAMES) result.append(entry.first);
    return result;
}

String BG_HexVisualAssetData::get_hex_type_name(int type)
{
    for (const auto &entry : HEX_TYPE_NAMES)
        if ((int)entry.second == type) return entry.first;
    return String();
}

int BG_HexVisualAssetData::get_hex_type_by_name(const String &name)
{
    const String upper_name = name.to_upper();
    for (const auto &entry : HEX_TYPE_NAMES)
        if (upper_name == entry.first) return (int)entry.second;
    return -1;
}

void BG_HexVisualAssetData::_bind_methods()
{
    ClassDB::bind_static_method("BG_HexVisualAssetData", D_METHOD("get_hex_type_names"), &BG_HexVisualAssetData::get_hex_type_names);
    ClassDB::bind_static_method("BG_HexVisualAssetData", D_METHOD("get_hex_type_name", "type"), &BG_HexVisualAssetData::get_hex_type_name);
    ClassDB::bind_static_method("BG_HexVisualAssetData", D_METHOD("get_hex_type_by_name", "name"), &BG_HexVisualAssetData::get_hex_type_by_name);

	ClassDB::bind_method(D_METHOD("get_hex_type"), &BG_HexVisualAssetData::get_hex_type);
	ClassDB::bind_method(D_METHOD("set_hex_type"), &BG_HexVisualAssetData::set_hex_type);
	ClassDB::bind_method(D_METHOD("get_hex_type_dyn"), &BG_HexVisualAssetData::get_hex_type_dyn);
	ClassDB::bind_method(D_METHOD("set_hex_type_dyn"), &BG_HexVisualAssetData::set_hex_type_dyn);
	ClassDB::bind_method(D_METHOD("get_rotation"), &BG_HexVisualAssetData::get_rotation);
	ClassDB::bind_method(D_METHOD("set_rotation"), &BG_HexVisualAssetData::set_rotation);
	ClassDB::bind_method(D_METHOD("get_scale_multiplier"), &BG_HexVisualAssetData::get_scale_multiplier);
	ClassDB::bind_method(D_METHOD("set_scale_multiplier"), &BG_HexVisualAssetData::set_scale_multiplier);
	ClassDB::bind_method(D_METHOD("get_section_index"), &BG_HexVisualAssetData::get_section_index);
	ClassDB::bind_method(D_METHOD("set_section_index"), &BG_HexVisualAssetData::set_section_index);
	ClassDB::bind_method(D_METHOD("get_seed"), &BG_HexVisualAssetData::get_seed);
	ClassDB::bind_method(D_METHOD("set_seed"), &BG_HexVisualAssetData::set_seed);
	ClassDB::bind_method(D_METHOD("get_seed2"), &BG_HexVisualAssetData::get_seed2);
	ClassDB::bind_method(D_METHOD("set_seed2"), &BG_HexVisualAssetData::set_seed2);
	ClassDB::bind_method(D_METHOD("get_asset_health_normalized_percent"), &BG_HexVisualAssetData::get_asset_health_normalized_percent);
	ClassDB::bind_method(D_METHOD("set_asset_health_normalized_percent"), &BG_HexVisualAssetData::set_asset_health_normalized_percent);
	ClassDB::bind_method(D_METHOD("get_force_disable_targeting"), &BG_HexVisualAssetData::get_force_disable_targeting);
	ClassDB::bind_method(D_METHOD("set_force_disable_targeting"), &BG_HexVisualAssetData::set_force_disable_targeting);
	ClassDB::bind_method(D_METHOD("get_messages"), &BG_HexVisualAssetData::get_messages);
	ClassDB::bind_method(D_METHOD("set_messages"), &BG_HexVisualAssetData::set_messages);
	ClassDB::bind_method(D_METHOD("get_misc_data"), &BG_HexVisualAssetData::get_misc_data);
	ClassDB::bind_method(D_METHOD("set_misc_data"), &BG_HexVisualAssetData::set_misc_data);

    ADD_PROPERTY(PropertyInfo(Variant::INT, "hex_type", PROPERTY_HINT_ENUM, 
        "CITY:0,REST:1,WALL:3,SECTION:4,TOWN:5,RESOURCE:6,BARRICADE:8,TURRET:9,NO_STOP_CELL:10,MISC_VISUAL_1:11,COMBAT_ENVIRONMENT:12,NONE:13, PLAY_SPACE:14, OUT_OF_BOUNDS:15"), 
        "set_hex_type", "get_hex_type");
    ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "hex_type_dyn"), "set_hex_type_dyn", "get_hex_type_dyn");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rotation"), "set_rotation", "get_rotation");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scale_multiplier"), "set_scale_multiplier", "get_scale_multiplier");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "section_index"), "set_section_index", "get_section_index");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "seed2"), "set_seed2", "get_seed2");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "asset_health_normalized_percent"), "set_asset_health_normalized_percent", "get_asset_health_normalized_percent");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "force_disable_targeting"), "set_force_disable_targeting", "get_force_disable_targeting");
    ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "messages"), "set_messages", "get_messages");
    ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "misc_data"), "set_misc_data", "get_misc_data");

	BIND_ENUM_CONSTANT(CITY);
	BIND_ENUM_CONSTANT(REST);
	BIND_ENUM_CONSTANT(WALL);
	BIND_ENUM_CONSTANT(SECTION);
	BIND_ENUM_CONSTANT(TOWN);
	BIND_ENUM_CONSTANT(RESOURCE);
	BIND_ENUM_CONSTANT(BARRICADE);
	BIND_ENUM_CONSTANT(TURRET);
	BIND_ENUM_CONSTANT(NO_STOP_CELL);
	BIND_ENUM_CONSTANT(MISC_VISUAL_1);
	BIND_ENUM_CONSTANT(COMBAT_ENVIRONMENT);
	BIND_ENUM_CONSTANT(NONE);
	BIND_ENUM_CONSTANT(PLAY_SPACE);
	BIND_ENUM_CONSTANT(OUT_OF_BOUNDS);
}

////
//// BG_HexVisualData
////
void BG_HexVisualData::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_qr"), &BG_HexVisualData::get_qr);
	ClassDB::bind_method(D_METHOD("set_qr"), &BG_HexVisualData::set_qr);
	ClassDB::bind_method(D_METHOD("get_hex_asset_datas"), &BG_HexVisualData::get_hex_asset_datas);
	ClassDB::bind_method(D_METHOD("set_hex_asset_datas"), &BG_HexVisualData::set_hex_asset_datas);
	ClassDB::bind_method(D_METHOD("get_hex_visual_asset_data_by_type", "type"), &BG_HexVisualData::get_hex_visual_asset_data_by_type);
	ClassDB::bind_method(D_METHOD("get_hex_visual_asset_data_by_id", "id"), &BG_HexVisualData::get_hex_visual_asset_data_by_id);
	ClassDB::bind_method(D_METHOD("get_hex_visual_types"), &BG_HexVisualData::get_hex_visual_types);
	ClassDB::bind_method(D_METHOD("get_terrain_id"), &BG_HexVisualData::get_terrain_id);
	ClassDB::bind_method(D_METHOD("set_terrain_id", "terrain_id"), &BG_HexVisualData::set_terrain_id);

    ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "qr"), "set_qr", "get_qr");
    ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "hex_asset_datas"), "set_hex_asset_datas", "get_hex_asset_datas");
    // terrain_id has no property: it isn't saved with a layout. The board fills it from the cell's visuals.
}

Ref<BG_HexVisualAssetData> BG_HexVisualData::get_hex_visual_asset_data_by_type(BG_HexVisualAssetData::HexVisualAssetTypes t) const
{
	for (int i = 0; i < hex_asset_datas.size(); ++i) {
		const Ref<BG_HexVisualAssetData> hvad = cast_to<BG_HexVisualAssetData>(hex_asset_datas[i]);
        if (!hvad.is_null() && hvad->get_hex_type() == t) return hvad;
    }
    return nullptr;
}

Ref<BG_HexVisualAssetData> BG_HexVisualData::get_hex_visual_asset_data_by_id(const StringName &id) const
{
	for (int i = 0; i < hex_asset_datas.size(); ++i) {
		const Ref<BG_HexVisualAssetData> hvad = cast_to<BG_HexVisualAssetData>(hex_asset_datas[i]);
        if (!hvad.is_null() && hvad->get_hex_type_dyn() == id) return hvad;
    }
    return nullptr;
}

TypedArray<int> BG_HexVisualData::get_hex_visual_types() const
{
    TypedArray<int> result;
	for (int i = 0; i < hex_asset_datas.size(); ++i) {
		const Ref<BG_HexVisualAssetData> hvad = cast_to<BG_HexVisualAssetData>(hex_asset_datas[i]);
        if (hvad.is_null()) continue;
        result.append(hvad->get_hex_type());
    }
    return result;
}

////
//// BG_HexGameSaveData
////
void BG_HexGameSaveData::_bind_methods()
{
    ClassDB::bind_static_method("BG_HexGameSaveData", D_METHOD("get_game_asset_type_names"), &BG_HexGameSaveData::get_game_asset_type_names);
    ClassDB::bind_static_method("BG_HexGameSaveData", D_METHOD("map_asset_type_to_game_type", "type"), &BG_HexGameSaveData::map_asset_type_to_game_type);
    ClassDB::bind_static_method("BG_HexGameSaveData", D_METHOD("map_game_type_to_asset_type", "type"), &BG_HexGameSaveData::map_game_type_to_asset_type);
    ClassDB::bind_static_method("BG_HexGameSaveData", D_METHOD("prep_data_to_move_to_another_board", "old_data", "new_data"), &BG_HexGameSaveData::prep_data_to_move_to_another_board);

	ClassDB::bind_method(D_METHOD("init", "bb_id"), &BG_HexGameSaveData::init);
	ClassDB::bind_method(D_METHOD("get_asset_type"), &BG_HexGameSaveData::get_asset_type);
	ClassDB::bind_method(D_METHOD("set_asset_type"), &BG_HexGameSaveData::set_asset_type);
	ClassDB::bind_method(D_METHOD("get_asset_type_dyn"), &BG_HexGameSaveData::get_asset_type_dyn);
	ClassDB::bind_method(D_METHOD("set_asset_type_dyn"), &BG_HexGameSaveData::set_asset_type_dyn);
	ClassDB::bind_method(D_METHOD("get_asset_type_cost"), &BG_HexGameSaveData::get_asset_type_cost);
	ClassDB::bind_method(D_METHOD("get_is_newly_added_to_board"), &BG_HexGameSaveData::get_is_newly_added_to_board);
	ClassDB::bind_method(D_METHOD("set_is_newly_added_to_board"), &BG_HexGameSaveData::set_is_newly_added_to_board);
	ClassDB::bind_method(D_METHOD("get_has_attacked"), &BG_HexGameSaveData::get_has_attacked);
	ClassDB::bind_method(D_METHOD("set_has_attacked"), &BG_HexGameSaveData::set_has_attacked);
	ClassDB::bind_method(D_METHOD("get_can_move"), &BG_HexGameSaveData::get_can_move);
	ClassDB::bind_method(D_METHOD("set_can_move"), &BG_HexGameSaveData::set_can_move);
	ClassDB::bind_method(D_METHOD("get_resting"), &BG_HexGameSaveData::get_resting);
	ClassDB::bind_method(D_METHOD("set_resting"), &BG_HexGameSaveData::set_resting);
	ClassDB::bind_method(D_METHOD("get_qr"), &BG_HexGameSaveData::get_qr);
	ClassDB::bind_method(D_METHOD("set_qr"), &BG_HexGameSaveData::set_qr);
	ClassDB::bind_method(D_METHOD("get_use_moved_from_qr"), &BG_HexGameSaveData::get_use_moved_from_qr);
	ClassDB::bind_method(D_METHOD("set_use_moved_from_qr"), &BG_HexGameSaveData::set_use_moved_from_qr);
	ClassDB::bind_method(D_METHOD("get_moved_from_qr"), &BG_HexGameSaveData::get_moved_from_qr);
	ClassDB::bind_method(D_METHOD("set_moved_from_qr"), &BG_HexGameSaveData::set_moved_from_qr);
	ClassDB::bind_method(D_METHOD("get_unique_id_reference"), &BG_HexGameSaveData::get_unique_id_reference);
	ClassDB::bind_method(D_METHOD("set_unique_id_reference"), &BG_HexGameSaveData::set_unique_id_reference);
	ClassDB::bind_method(D_METHOD("get_is_destroyed"), &BG_HexGameSaveData::get_is_destroyed);
	ClassDB::bind_method(D_METHOD("set_is_destroyed"), &BG_HexGameSaveData::set_is_destroyed);
	ClassDB::bind_method(D_METHOD("get_has_played_destroyed_vfx"), &BG_HexGameSaveData::get_has_played_destroyed_vfx);
	ClassDB::bind_method(D_METHOD("set_has_played_destroyed_vfx"), &BG_HexGameSaveData::set_has_played_destroyed_vfx);
	ClassDB::bind_method(D_METHOD("get_asset_health_normalized_percent"), &BG_HexGameSaveData::get_asset_health_normalized_percent);
	ClassDB::bind_method(D_METHOD("set_asset_health_normalized_percent"), &BG_HexGameSaveData::set_asset_health_normalized_percent);
	ClassDB::bind_method(D_METHOD("get_objective_unique_id_reference"), &BG_HexGameSaveData::get_objective_unique_id_reference);
	ClassDB::bind_method(D_METHOD("set_objective_unique_id_reference"), &BG_HexGameSaveData::set_objective_unique_id_reference);
	ClassDB::bind_method(D_METHOD("get_is_newly_added_objective"), &BG_HexGameSaveData::get_is_newly_added_objective);
	ClassDB::bind_method(D_METHOD("set_is_newly_added_objective"), &BG_HexGameSaveData::set_is_newly_added_objective);
	ClassDB::bind_method(D_METHOD("get_force_pass_through_by_ally"), &BG_HexGameSaveData::get_force_pass_through_by_ally);
	ClassDB::bind_method(D_METHOD("set_force_pass_through_by_ally"), &BG_HexGameSaveData::set_force_pass_through_by_ally);
	ClassDB::bind_method(D_METHOD("get_force_pass_through_by_enemy"), &BG_HexGameSaveData::get_force_pass_through_by_enemy);
	ClassDB::bind_method(D_METHOD("set_force_pass_through_by_enemy"), &BG_HexGameSaveData::set_force_pass_through_by_enemy);
	ClassDB::bind_method(D_METHOD("get_force_disable_is_actionable"), &BG_HexGameSaveData::get_force_disable_is_actionable);
	ClassDB::bind_method(D_METHOD("set_force_disable_is_actionable"), &BG_HexGameSaveData::set_force_disable_is_actionable);
	ClassDB::bind_method(D_METHOD("get_ai_controller_script"), &BG_HexGameSaveData::get_ai_controller_script);
	ClassDB::bind_method(D_METHOD("set_ai_controller_script"), &BG_HexGameSaveData::set_ai_controller_script);
	ClassDB::bind_method(D_METHOD("get_misc_data"), &BG_HexGameSaveData::get_misc_data);
	ClassDB::bind_method(D_METHOD("set_misc_data"), &BG_HexGameSaveData::set_misc_data);
	ClassDB::bind_method(D_METHOD("get_dyn_hex_type_details"), &BG_HexGameSaveData::get_dyn_hex_type_details);
	ClassDB::bind_method(D_METHOD("get_is_dynamic_type"), &BG_HexGameSaveData::get_is_dynamic_type);

	ClassDB::bind_method(D_METHOD("_update_dyn_hex_type_details"), &BG_HexGameSaveData::_update_dyn_hex_type_details);

    ADD_PROPERTY(PropertyInfo(Variant::INT, "asset_type", PROPERTY_HINT_ENUM, 
        "BAND:0,JOB:1,CITY:2,TOWN:3,RESOURCE:4,BARRICADE:5,TURRET:6,NONE:7"), 
        "set_asset_type", "get_asset_type"
    );
    ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "asset_type_dyn"), "set_asset_type_dyn", "get_asset_type_dyn");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "is_newly_added_to_board"), "set_is_newly_added_to_board", "get_is_newly_added_to_board");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "has_attacked"), "set_has_attacked", "get_has_attacked");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "can_move"), "set_can_move", "get_can_move");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "resting"), "set_resting", "get_resting");
    ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "qr"), "set_qr", "get_qr");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_moved_from_qr"), "set_use_moved_from_qr", "get_use_moved_from_qr");
    ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "moved_from_qr"), "set_moved_from_qr", "get_moved_from_qr");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "unique_id_reference"), "set_unique_id_reference", "get_unique_id_reference");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "is_destroyed"), "set_is_destroyed", "get_is_destroyed");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "has_played_destroyed_vfx"), "set_has_played_destroyed_vfx", "get_has_played_destroyed_vfx");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "asset_health_normalized_percent"), "set_asset_health_normalized_percent", "get_asset_health_normalized_percent");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "objective_unique_id_reference"), "set_objective_unique_id_reference", "get_objective_unique_id_reference");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "force_pass_through_by_ally"), "set_force_pass_through_by_ally", "get_force_pass_through_by_ally");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "force_pass_through_by_enemy"), "set_force_pass_through_by_enemy", "get_force_pass_through_by_enemy");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "force_disable_is_actionable"), "set_force_disable_is_actionable", "get_force_disable_is_actionable");
    ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "misc_data"), "set_misc_data", "get_misc_data");

    BIND_ENUM_CONSTANT(BAND);
    BIND_ENUM_CONSTANT(JOB);
    BIND_ENUM_CONSTANT(CITY);
    BIND_ENUM_CONSTANT(TOWN);
    BIND_ENUM_CONSTANT(RESOURCE);
    BIND_ENUM_CONSTANT(BARRICADE);
    BIND_ENUM_CONSTANT(TURRET);
    BIND_ENUM_CONSTANT(NONE);
}

BG_HexGameSaveData::~BG_HexGameSaveData()
{
    BG_Booker_DB *bdb = BG_Booker_DB::get_singleton();
    if (bdb != nullptr) {
        if (bdb->is_connected(bdb->refreshed_data_signal_name, Callable(this, "_update_dyn_hex_type_details"))) {
            bdb->disconnect(bdb->refreshed_data_signal_name, Callable(this, "_update_dyn_hex_type_details"));
        }
    }
    dyn_hex_type_details = nullptr;
}

/* static */ BG_HexGameSaveData::HexGameAssetTypes BG_HexGameSaveData::map_asset_type_to_game_type(BG_HexVisualAssetData::HexVisualAssetTypes type)
{
    switch(type) {
        case BG_HexVisualAssetData::HexVisualAssetTypes::CITY:
            return HexGameAssetTypes::CITY;
        case BG_HexVisualAssetData::HexVisualAssetTypes::TOWN:
            return HexGameAssetTypes::TOWN;
        case BG_HexVisualAssetData::HexVisualAssetTypes::RESOURCE:
            return HexGameAssetTypes::RESOURCE;
        case BG_HexVisualAssetData::HexVisualAssetTypes::BARRICADE:
            return HexGameAssetTypes::BARRICADE;
        case BG_HexVisualAssetData::HexVisualAssetTypes::TURRET:
            return HexGameAssetTypes::TURRET;
        case BG_HexVisualAssetData::HexVisualAssetTypes::NONE:
            return HexGameAssetTypes::NONE;
    }
    UtilityFunctions::push_error("BG_HexGameSaveData::map_asset_type_to_game_type : Could not find type for: ", BG_HexVisualAssetData::get_hex_type_name(type));
    return HexGameAssetTypes::NONE;
}

/* static */ BG_HexVisualAssetData::HexVisualAssetTypes BG_HexGameSaveData::map_game_type_to_asset_type(HexGameAssetTypes type)
{
    switch (type) {
        case HexGameAssetTypes::CITY:
            return BG_HexVisualAssetData::HexVisualAssetTypes::CITY;
        case HexGameAssetTypes::TOWN:
            return BG_HexVisualAssetData::HexVisualAssetTypes::TOWN;
        case HexGameAssetTypes::RESOURCE:
         return BG_HexVisualAssetData::HexVisualAssetTypes::RESOURCE;
        case HexGameAssetTypes::BARRICADE:
            return BG_HexVisualAssetData::HexVisualAssetTypes::BARRICADE;
        case HexGameAssetTypes::TURRET:
            return BG_HexVisualAssetData::HexVisualAssetTypes::TURRET;
        case HexGameAssetTypes::NONE:
            return BG_HexVisualAssetData::HexVisualAssetTypes::NONE;
    }
    UtilityFunctions::push_error("BG_HexGameSaveData::map_game_type_to_asset_type : Could not find type for: ", get_game_asset_type_names()[type]);
    return BG_HexVisualAssetData::HexVisualAssetTypes::NONE;
}

/* static */ void BG_HexGameSaveData::prep_data_to_move_to_another_board(const Ref<BG_HexGameSaveData> &old_data, Ref<BG_HexGameSaveData> new_data)
{
    if (old_data.is_null() || new_data.is_null()) return;
    new_data->asset_health_normalized_percent = old_data->asset_health_normalized_percent;
    new_data->asset_type = old_data->asset_type;
    new_data->can_move = old_data->can_move;
    new_data->has_attacked = old_data->has_attacked;
    new_data->has_played_destroyed_vfx = old_data->has_played_destroyed_vfx;
    new_data->is_destroyed = old_data->is_destroyed;
    new_data->is_newly_added_to_board = old_data->is_newly_added_to_board;
    // new_data->moved_from_qr = old_data->moved_from_qr;
    new_data->objective_unique_id_reference = old_data->objective_unique_id_reference;
    // new_data->qr = old_data->qr;
    new_data->unique_id_reference = old_data->unique_id_reference;
    // new_data->use_moved_from_qr = old_data->use_moved_from_qr;
}

////
//// BG_BattleBoardGameSaveData
////
void BG_BattleBoardGameSaveData::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_hex_slots"), &BG_BattleBoardGameSaveData::get_hex_slots);
	ClassDB::bind_method(D_METHOD("set_hex_slots"), &BG_BattleBoardGameSaveData::set_hex_slots);

    ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "hex_slots"), "set_hex_slots", "get_hex_slots");
}

////
//// BG_Hex
////
void BG_Hex::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("get_q"), &BG_Hex::get_q);
	ClassDB::bind_method(D_METHOD("set_q"), &BG_Hex::set_q);
	ClassDB::bind_method(D_METHOD("get_r"), &BG_Hex::get_r);
	ClassDB::bind_method(D_METHOD("set_r"), &BG_Hex::set_r);
	ClassDB::bind_method(D_METHOD("get_qr"), &BG_Hex::get_qr);
	ClassDB::bind_method(D_METHOD("get_empty"), &BG_Hex::get_empty);
	ClassDB::bind_method(D_METHOD("set_empty"), &BG_Hex::set_empty);
	ClassDB::bind_method(D_METHOD("get_is_playable_space"), &BG_Hex::get_is_playable_space);
	ClassDB::bind_method(D_METHOD("set_is_playable_space"), &BG_Hex::set_is_playable_space);
	ClassDB::bind_method(D_METHOD("get_is_forced_wall"), &BG_Hex::get_is_forced_wall);
	ClassDB::bind_method(D_METHOD("set_is_forced_wall"), &BG_Hex::set_is_forced_wall);
	ClassDB::bind_method(D_METHOD("get_location"), &BG_Hex::get_location);
}

////
//// BG_HexGrid
////
void BG_HexGrid::_bind_methods()
{
    ClassDB::bind_method(D_METHOD("get_direction_difference", "hex", "direction"), &BG_HexGrid::get_direction_difference);
	ClassDB::bind_method(D_METHOD("get_offset_type"), &BG_HexGrid::get_offset_type);
	ClassDB::bind_method(D_METHOD("set_offset_type"), &BG_HexGrid::set_offset_type);
	ClassDB::bind_method(D_METHOD("get_grid"), &BG_HexGrid::get_grid);
	ClassDB::bind_method(D_METHOD("clear_grid"), &BG_HexGrid::clear_grid);
	ClassDB::bind_method(D_METHOD("get_base_grid_visual_data"), &BG_HexGrid::get_base_grid_visual_data);
	ClassDB::bind_method(D_METHOD("set_base_grid_visual_data", "qr", "data"), &BG_HexGrid::set_base_grid_visual_data);
	ClassDB::bind_method(D_METHOD("get_game_data"), &BG_HexGrid::get_game_data);
	ClassDB::bind_method(D_METHOD("set_game_data"), &BG_HexGrid::set_game_data);
	ClassDB::bind_method(D_METHOD("get_game_data_from_qr", "qr"), &BG_HexGrid::get_game_data_from_qr);
	ClassDB::bind_method(D_METHOD("get_grid_size_min", "playable_space_only"), &BG_HexGrid::get_grid_size_min);
	ClassDB::bind_method(D_METHOD("get_grid_size_max", "playable_space_only"), &BG_HexGrid::get_grid_size_max);
	ClassDB::bind_method(D_METHOD("get_hex_cost", "from_hex", "qr", "do_friendly_check"), &BG_HexGrid::get_hex_cost);
	ClassDB::bind_method(D_METHOD("get_hex_size"), &BG_HexGrid::get_hex_size);
	ClassDB::bind_method(D_METHOD("set_hex_size"), &BG_HexGrid::set_hex_size);
	ClassDB::bind_method(D_METHOD("get_offset_between_hexes"), &BG_HexGrid::get_offset_between_hexes);
	ClassDB::bind_method(D_METHOD("set_offset_between_hexes"), &BG_HexGrid::set_offset_between_hexes);
	ClassDB::bind_method(D_METHOD("get_center_of_hex_location"), &BG_HexGrid::get_center_of_hex_location);
	ClassDB::bind_method(D_METHOD("get_disance_between_hexes", "from_hex", "to_hex"), &BG_HexGrid::get_disance_between_hexes);
	ClassDB::bind_method(D_METHOD("get_hex_direction_vec", "direction"), &BG_HexGrid::get_hex_direction_vec);
	ClassDB::bind_method(D_METHOD("get_hex_in_direction", "from_hex", "direction"), &BG_HexGrid::get_hex_in_direction);
	ClassDB::bind_method(D_METHOD("get_hex_neighbors_directions", "from_hex"), &BG_HexGrid::get_hex_neighbors_directions);
	ClassDB::bind_method(D_METHOD("get_hex_neighbors_qr", "instigator", "from_hex", "cell_distance", "do_pathing_checks"), &BG_HexGrid::get_hex_neighbors_qr);
	ClassDB::bind_method(D_METHOD("get_hex_by_coords", "coords"), &BG_HexGrid::get_hex_by_coords);
	ClassDB::bind_method(D_METHOD("get_hex_by_qr", "qr"), &BG_HexGrid::get_hex_by_qr);
	ClassDB::bind_method(D_METHOD("add_hex", "hex"), &BG_HexGrid::add_hex);
	ClassDB::bind_method(D_METHOD("add_hex_from_qr", "qr", "is_empty"), &BG_HexGrid::add_hex_from_qr);
	ClassDB::bind_method(D_METHOD("add_row", "column_index", "initial_emptys", "count"), &BG_HexGrid::add_row);
	ClassDB::bind_method(D_METHOD("update_locations", "x_offset_percent", "y_offset_percent"), &BG_HexGrid::update_locations);
	ClassDB::bind_method(D_METHOD("get_nearest_attackable", "from_job_hex", "attackable_types", "dyn_types_filter", "bands"), &BG_HexGrid::get_nearest_attackable);
	ClassDB::bind_method(D_METHOD("get_nearest_empty_cell", "instigator", "target", "cells_to_check"), &BG_HexGrid::get_nearest_empty_cell);
	ClassDB::bind_method(D_METHOD("find_path", "instigator", "start", "goal", "include_start", "travel_distance", "allow_partial"), &BG_HexGrid::find_path, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_path_distance", "instigator", "start", "goal", "travel_distance"), &BG_HexGrid::get_path_distance, DEFVAL(99));
	ClassDB::bind_method(D_METHOD("set_terrain_move_costs", "costs"), &BG_HexGrid::set_terrain_move_costs);
	ClassDB::bind_method(D_METHOD("get_move_cost", "qr"), &BG_HexGrid::get_move_cost);
	ClassDB::bind_method(D_METHOD("set_cell_elevations", "heights", "ramps"), &BG_HexGrid::set_cell_elevations);
	ClassDB::bind_method(D_METHOD("get_cell_effective_height_half", "qr"), &BG_HexGrid::get_cell_effective_height_half);
	ClassDB::bind_method(D_METHOD("get_elevation_step_cost", "from_qr", "to_qr"), &BG_HexGrid::get_elevation_step_cost);
	ClassDB::bind_method(D_METHOD("get_step_move_cost", "from_qr", "to_qr"), &BG_HexGrid::get_step_move_cost);
	ClassDB::bind_method(D_METHOD("can_step_between", "from_qr", "to_qr"), &BG_HexGrid::can_step_between);
	ClassDB::bind_method(D_METHOD("can_act_between", "from_qr", "to_qr"), &BG_HexGrid::can_act_between);
	ClassDB::bind_method(D_METHOD("get_path_move_cost", "path"), &BG_HexGrid::get_path_move_cost);
	ClassDB::bind_method(D_METHOD("get_reachable_cells_qr", "instigator", "from_hex", "move_points"), &BG_HexGrid::get_reachable_cells_qr);

	BIND_CONSTANT(MOVE_POINTS_PER_CELL);

	BIND_ENUM_CONSTANT(ODD_R);
	BIND_ENUM_CONSTANT(EVEN_R);
	BIND_ENUM_CONSTANT(ODD_Q);
	BIND_ENUM_CONSTANT(EVEN_Q);

    BIND_ENUM_CONSTANT(TOP);
    BIND_ENUM_CONSTANT(RIGHT);
    BIND_ENUM_CONSTANT(BOTTOM);
    BIND_ENUM_CONSTANT(BOTTOM_LEFT);
    BIND_ENUM_CONSTANT(LEFT);
    BIND_ENUM_CONSTANT(TOP_LEFT);
}

BG_HexGrid::BG_HexGrid()
{
    hex_directions[HexDirections::TOP] = Vector2i(0, -1);
    hex_directions[HexDirections::RIGHT] = Vector2i(1, 0);
    hex_directions[HexDirections::BOTTOM] = Vector2i(0, 1);
    hex_directions[HexDirections::BOTTOM_LEFT] = Vector2i(-1, 1);
    hex_directions[HexDirections::LEFT] = Vector2i(-1, 0);
    hex_directions[HexDirections::TOP_LEFT] = Vector2i(-1, -1);
}

inline static Vector3i offset_to_cube(const Vector3i &a, BG_HexGrid::OffsetType offset_type)
{
    int q, r, s;
    if (offset_type == BG_HexGrid::OffsetType::ODD_R) {
        q = a.x;
        r = a.y - (a.x - (a.x & 1)) / 2;
        s = -q - r;
    } else if (offset_type == BG_HexGrid::OffsetType::EVEN_R) {
        q = a.x;
        r = a.y - (a.x + (a.x & 1)) / 2;
        s = -q - r;
    } else if (offset_type == BG_HexGrid::OffsetType::ODD_Q) {
        q = a.x - (a.y - (a.y & 1)) / 2;
        r = a.y;
        s = -q - r;
    } else {
        q = a.x - (a.y + (a.y & 1)) / 2;
        r = a.y;
        s = -q - r;
    }
    return Vector3i(q, r, s);
}

inline static Vector3i hex_subtract(const Vector3i &a, const Vector3i &b)
{
    return Vector3i(a.x - b.x, a.y - b.y, a.z - b.z);
}

inline static int hex_length(const Vector3i &hex)
{
    return int((abs(hex.x) + abs(hex.y) + abs(hex.z)) / 2);
}

inline static int hex_distance(const Vector3i &a, const Vector3i &b, BG_HexGrid::OffsetType offset_type)
{
    return hex_length(hex_subtract(offset_to_cube(a, offset_type), offset_to_cube(b, offset_type) ));
}

void BG_HexGrid::clear_grid()
{
    grid.clear();
    grid_map.clear();
    cell_heights.clear();
    cell_ramps.clear();
}

Vector2i BG_HexGrid::get_direction_difference(const Ref<BG_Hex> &hex, const Vector2i &d) const
{
    if (hex.is_null()) return Vector2i(0, 0);
    const bool column_is_odd = hex->q & 1; // Bitwise instead of modulo to support negative numbers.
    const bool row_is_odd = hex->r & 1; // Bitwise instead of modulo to support negative numbers.
    switch (offset_type) {
        case ODD_R:
            if (column_is_odd) {
                if (d == Vector2i(0, -1)) return Vector2i(1, -1);
                if (d == Vector2i(1, 0)) return Vector2i(1, 0);
                if (d == Vector2i(0, 1)) return Vector2i(1, 1);
                if (d == Vector2i(-1, 1)) return Vector2i(0, 1);
                if (d == Vector2i(-1, 0)) return Vector2i(-1, 0);
                if (d == Vector2i(-1, -1)) return Vector2i(0, -1);
            } else {
                return d;
            }
            break;
        case EVEN_R:
            if (!column_is_odd) {
                if (d == Vector2i(0, -1)) return Vector2i(1, -1);
                if (d == Vector2i(1, 0)) return Vector2i(1, 0);
                if (d == Vector2i(0, 1)) return Vector2i(1, 1);
                if (d == Vector2i(-1, 1)) return Vector2i(0, 1);
                if (d == Vector2i(-1, 0)) return Vector2i(-1, 0);
                if (d == Vector2i(-1, -1)) return Vector2i(0, -1);
            } else {
                if (d == Vector2i(0, -1)) return Vector2i(0, -1);
                if (d == Vector2i(1, 0)) return Vector2i(1, 0);
                if (d == Vector2i(0, 1)) return Vector2i(0, 1);
                if (d == Vector2i(-1, 1)) return Vector2i(-1, 1);
                if (d == Vector2i(-1, 0)) return Vector2i(-1, 0);
                if (d == Vector2i(-1, -1)) return Vector2i(-1, -1);
            }
            break;
        case ODD_Q:
            if (row_is_odd) {
                if (d == Vector2i(0, -1)) return Vector2i(0, -1);
                if (d == Vector2i(1, 0)) return Vector2i(1, 0);
                if (d == Vector2i(0, 1)) return Vector2i(1, 1);
                if (d == Vector2i(-1, 1)) return Vector2i(0, 1);
                if (d == Vector2i(-1, 0)) return Vector2i(-1, 1);
                if (d == Vector2i(-1, -1)) return Vector2i(-1, 0);
            } else {
                if (d == Vector2i(0, -1)) return Vector2i(0, -1);
                if (d == Vector2i(1, 0)) return Vector2i(1, -1);
                if (d == Vector2i(0, 1)) return Vector2i(1, 0);
                if (d == Vector2i(-1, 1)) return Vector2i(0, 1);
                if (d == Vector2i(-1, 0)) return Vector2i(-1, 0);
                if (d == Vector2i(-1, -1)) return Vector2i(-1, -1);
            }
            break;
        case EVEN_Q:
            if (!row_is_odd) {
                if (d == Vector2i(0, -1)) return Vector2i(0, -1);
                if (d == Vector2i(1, 0)) return Vector2i(1, 0);
                if (d == Vector2i(0, 1)) return Vector2i(1, 1);
                if (d == Vector2i(-1, 1)) return Vector2i(0, 1);
                if (d == Vector2i(-1, 0)) return Vector2i(-1, 1);
                if (d == Vector2i(-1, -1)) return Vector2i(-1, 0);
            } else {
                if (d == Vector2i(0, -1)) return Vector2i(0, -1);
                if (d == Vector2i(1, 0)) return Vector2i(1, -1);
                if (d == Vector2i(0, 1)) return Vector2i(1, 0);
                if (d == Vector2i(-1, 1)) return Vector2i(0, 1);
                if (d == Vector2i(-1, 0)) return Vector2i(-1, 0);
                if (d == Vector2i(-1, -1)) return Vector2i(-1, -1);
            }
            break;
    }
    return d;
}

Ref<BG_Hex> BG_HexGrid::get_hex_by_coords(const Vector2i &coords) const
{
	for (int i = 0; i < grid.size(); ++i) {
		Ref<BG_Hex> h = grid[i];
        if (coords == h->get_coords())
            return h;
    }
    return nullptr;
}

Ref<BG_Hex> BG_HexGrid::get_hex_by_qr(const Vector2i &qr) const
{
    return grid_map.has(qr) ? grid_map[qr] : nullptr;
}

int BG_HexGrid::get_disance_between_hexes(const Ref<BG_Hex> &from_hex, const Ref<BG_Hex> &to_hex)
{
    if (from_hex.is_null() || to_hex.is_null()) return 0;
    return hex_distance(from_hex->get_full_qr(), to_hex->get_full_qr(), offset_type);
}

Ref<BG_Hex> BG_HexGrid::get_hex_in_direction(const Ref<BG_Hex> &from_hex, const Vector2i &d) const
{
    if (from_hex.is_null()) return nullptr;
    const Vector2i direction_diff = get_direction_difference(from_hex, d);
    // coords are (r, q), so direction_diff.x moves r and direction_diff.y moves q.
    // O(1) lookup through grid_map, instead of scanning the whole grid (this is called 6x per cell by every path/flood fill).
    return get_hex_by_qr(Vector2i(from_hex->q + direction_diff.y, from_hex->r + direction_diff.x));
}

HashMap<BG_HexGrid::HexDirections, Ref<BG_Hex>> BG_HexGrid::get_hex_neighbors_fast(const Ref<BG_Hex> &from_hex) const
{
    HashMap<HexDirections, Ref<BG_Hex>> result;
    result[BG_HexGrid::HexDirections::TOP] = get_hex_in_direction(from_hex, hex_directions[BG_HexGrid::HexDirections::TOP]);
    result[BG_HexGrid::HexDirections::RIGHT] = get_hex_in_direction(from_hex, hex_directions[BG_HexGrid::HexDirections::RIGHT]);
    result[BG_HexGrid::HexDirections::BOTTOM] = get_hex_in_direction(from_hex, hex_directions[BG_HexGrid::HexDirections::BOTTOM]);
    result[BG_HexGrid::HexDirections::BOTTOM_LEFT] = get_hex_in_direction(from_hex, hex_directions[BG_HexGrid::HexDirections::BOTTOM_LEFT]);
    result[BG_HexGrid::HexDirections::LEFT] = get_hex_in_direction(from_hex, hex_directions[BG_HexGrid::HexDirections::LEFT]);
    result[BG_HexGrid::HexDirections::TOP_LEFT] = get_hex_in_direction(from_hex, hex_directions[BG_HexGrid::HexDirections::TOP_LEFT]);
    return result;
}

Dictionary BG_HexGrid::get_hex_neighbors_directions(const Ref<BG_Hex> &from_hex) const
{
    Dictionary result;
    const HashMap<BG_HexGrid::HexDirections, Ref<BG_Hex>> neighbors = get_hex_neighbors_fast(from_hex);
    for (const auto &pair : neighbors) {
        result[pair.key] = pair.value;
    }
    return result;
}

Dictionary BG_HexGrid::get_hex_neighbors_qr(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &from_hex, int cell_distance, bool do_pathing_checks) const
{
    if (cell_distance < 1 || from_hex.is_null()) return {};

    Dictionary result;
    if (do_pathing_checks)
    {
        return get_reachable_cells_qr(instigator, from_hex, cell_distance * MOVE_POINTS_PER_CELL);
    }

    const HashMap<BG_HexGrid::HexDirections, Ref<BG_Hex>> neighbors = get_hex_neighbors_fast(from_hex);
    for (const auto &pair : neighbors) {
        if (pair.value.is_valid() && !pair.value->get_empty()) {
            result[pair.value->get_qr()] = pair.value;
        }
    }

    if (cell_distance > 1) {
        for (int i = 1; i < cell_distance; ++i) {
            const TypedArray<Vector2i> keys = result.keys();
            for (int v = 0; v < keys.size(); ++v)
            {
                const Ref<BG_Hex> h = result[keys[v]];
                result.merge(get_hex_neighbors_qr(instigator, h, 1, false));
            }
        }

        // Remove from_hex from the result (keys are qr).
        result.erase(from_hex->get_qr());
    }

    return result;
}

Dictionary BG_HexGrid::get_reachable_cells_qr(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &from_hex, int move_points) const
{
    Dictionary result;
    if (from_hex.is_null() || move_points < 1) return result;
    const TypedArray<BG_Hex> cells = find_reachable_cells_in_distance(instigator, from_hex, move_points);
    for (int i = 0; i < cells.size(); ++i) {
        const Ref<BG_Hex> h = cells[i];
        if (h.is_null() || !h->get_is_playable_space()) continue;
        result[h->get_qr()] = h;
    }
    return result;
}

void BG_HexGrid::set_terrain_move_costs(const Dictionary &costs)
{
    terrain_move_points.clear();
    min_move_points = costs.has(StringName()) || costs.has(String()) ? INT_MAX : MOVE_POINTS_PER_CELL;
    const Array keys = costs.keys();
    for (int i = 0; i < keys.size(); ++i) {
        const int points = MAX(1, (int)Math::round(double(costs[keys[i]]) * MOVE_POINTS_PER_CELL));
        terrain_move_points[StringName(keys[i])] = points;
        min_move_points = MIN(min_move_points, points);
    }
    if (min_move_points == INT_MAX) min_move_points = MOVE_POINTS_PER_CELL;
}

int BG_HexGrid::get_move_cost(const Vector2i &qr) const
{
    StringName terrain_id;
    if (base_grid_visual_data.has(qr)) {
        const Ref<BG_HexVisualData> h = base_grid_visual_data[qr];
        if (h.is_valid()) terrain_id = h->get_terrain_id();
    }
    if (const int *points = terrain_move_points.getptr(terrain_id)) return *points;
    if (const int *default_points = terrain_move_points.getptr(StringName())) return *default_points;
    return MOVE_POINTS_PER_CELL;
}

void BG_HexGrid::set_cell_elevations(const Dictionary &heights, const Dictionary &ramps)
{
    cell_heights.clear();
    cell_ramps.clear();
    const Array height_keys = heights.keys();
    for (int i = 0; i < height_keys.size(); ++i) {
        const Vector2i qr = height_keys[i];
        const int h = heights[qr];
        if (h != 0) cell_heights[qr] = h;
    }
    const Array ramp_keys = ramps.keys();
    for (int i = 0; i < ramp_keys.size(); ++i) {
        const Vector2i qr = ramp_keys[i];
        const int d = ramps[qr];
        if (d >= 0 && d < 6) cell_ramps.insert(qr);
    }
}

int BG_HexGrid::get_cell_effective_height_half(const Vector2i &qr) const
{
    const int *h = cell_heights.getptr(qr);
    return (h != nullptr ? *h * 2 : 0) + (cell_ramps.has(qr) ? 1 : 0);
}

int BG_HexGrid::get_elevation_step_cost(const Vector2i &from_qr, const Vector2i &to_qr) const
{
    if (cell_heights.is_empty() && cell_ramps.is_empty()) return 0;
    const int dh = get_cell_effective_height_half(to_qr) - get_cell_effective_height_half(from_qr);
    if (dh > 3 || dh < -4) return -1;
    // Stepping uphill off a ramp starts from the ramp's high side (the +0.5 climb was paid on entry).
    const int effective_dh = (dh > 0 && cell_ramps.has(from_qr)) ? (dh - 1) : dh;
    switch (effective_dh) {
        case 3:  return 5; // +1.5 levels (e.g. flat 0 -> ramp 1)
        case 2:  return 2; // +1.0 level (e.g. flat 0 -> flat 1)
        case 1:  return 1; // +0.5 level (e.g. flat 0 -> ramp 0, or ramp 0 -> ramp 1)
        case 0:
        case -1:
        case -2: return 0; // Flat, exiting a ramp onto its uphill level, or drop <= 1.0 level
        case -3: return 1; // -1.5 levels
        case -4: return 2; // -2.0 levels (max drop)
        default: return -1;
    }
}

int BG_HexGrid::get_step_move_cost(const Vector2i &from_qr, const Vector2i &to_qr) const
{
    const int elev_cost = get_elevation_step_cost(from_qr, to_qr);
    if (elev_cost < 0) return -1;
    return get_move_cost(to_qr) + elev_cost;
}

bool BG_HexGrid::can_step_between(const Vector2i &from_qr, const Vector2i &to_qr) const
{
    return get_elevation_step_cost(from_qr, to_qr) >= 0;
}

bool BG_HexGrid::can_act_between(const Vector2i &from_qr, const Vector2i &to_qr) const
{
    if (cell_heights.is_empty() && cell_ramps.is_empty()) return true;
    return Math::abs(get_cell_effective_height_half(to_qr) - get_cell_effective_height_half(from_qr)) <= 2;
}

int BG_HexGrid::get_path_move_cost(const TypedArray<BG_Hex> &path) const
{
    int result = 0;
    for (int i = 1; i < path.size(); ++i) {
        const Ref<BG_Hex> prev = path[i - 1];
        const Ref<BG_Hex> curr = path[i];
        if (curr.is_null()) continue;
        if (prev.is_valid()) {
            const int step = get_step_move_cost(prev->get_qr(), curr->get_qr());
            if (step > 0) result += step;
        } else {
            result += get_move_cost(curr->get_qr());
        }
    }
    return result;
}

void BG_HexGrid::add_hex(const Ref<BG_Hex> &hex)
{
    if (hex.is_null()) return;
    grid_map[hex->get_qr()] = hex;
    if (grid.is_empty()) {
        grid.append(hex);
        return;
    }

	for (int i = 0; i < grid.size(); ++i)
	{
		const Ref<BG_Hex> h = grid[i];
        if (h->q > hex->q) {
            grid.insert(i, hex);
            return;
        }
        else if (h->q == hex->q) {
            if (h->r > hex->r) {
                grid.insert(i, hex);
                return;
            }
        }
    }

    // Didn't find a place to insert, so append at the end.
    grid.append(hex);
}

void BG_HexGrid::add_hex_from_qr(const Vector2i &qr, bool is_empty)
{
    if (grid_map.has(qr)) {
        UtilityFunctions::print("Grid already has QR:", qr, "Skipped");
        return;
    }
    Ref<BG_Hex> new_hex = memnew(BG_Hex);
    new_hex->q = qr.x;
    new_hex->r = qr.y;
    new_hex->s = (-new_hex->q - new_hex->r);
    new_hex->empty = is_empty;
    // add_hex(new_hex);
    grid_map[new_hex->get_qr()] = new_hex;
    grid.append(new_hex);
}

void BG_HexGrid::add_row(int column_index, int initial_emptys, int count)
{
    for (int i = 0; i < count + initial_emptys; ++i)
    {
        add_hex_from_qr(Vector2i(column_index, i), i < initial_emptys);
    }
}

void BG_HexGrid::update_locations(float p_x_offset_percent, float p_y_offset_percent)
{
    x_offset_percent = p_x_offset_percent;
    y_offset_percent = p_y_offset_percent;
	for (int i = 0; i < grid.size(); ++i)
	{
		Ref<BG_Hex> h = grid[i];
        const float x_s = get_hex_size().x * (1.0 - x_offset_percent);
        const float y_s = get_hex_size().y * (1.0 - y_offset_percent);
        h->location.x = (float(h->r) * x_s) + (float(h->r) * offset_between_hexes);
        h->location.y = (float(h->q) * y_s) + (float(h->q) * offset_between_hexes);

        const bool column_is_odd = h->q & 1; // Bitwise instead of modulo to support negative numbers.
        const bool row_is_odd = h->r & 1; // Bitwise instead of modulo to support negative numbers.
        switch (offset_type) {
            case ODD_R:
                if (column_is_odd)
                    h->location.x += ((x_s + offset_between_hexes) * 0.5);
                break;
            case EVEN_R:
                if (!column_is_odd)
                    h->location.x += ((x_s + offset_between_hexes) * 0.5);
                break;
            case ODD_Q:
                if (row_is_odd)
                    h->location.y += ((y_s + offset_between_hexes) * 0.5);
                break;
            case EVEN_Q:
                if (!row_is_odd)
                    h->location.y += ((y_s + offset_between_hexes) * 0.5);
                break;
        }
    }
}

BG_HexGrid::GameDataMap BG_HexGrid::_build_game_data_map() const
{
    GameDataMap result;
    for (int i = 0; i < game_data.size(); ++i) {
        const Ref<BG_HexGameSaveData> data = game_data[i];
        if (data.is_null()) continue;
        if (!result.has(data->get_qr())) // First one wins, same as get_game_data_from_qr().
            result.insert(data->get_qr(), data);
    }
    return result;
}

Ref<BG_HexGameSaveData> BG_HexGrid::_get_game_data(const Vector2i &qr, const GameDataMap *game_data_map) const
{
    if (game_data_map == nullptr)
        return get_game_data_from_qr(qr);
    const Ref<BG_HexGameSaveData> *data = game_data_map->getptr(qr);
    return data ? *data : Ref<BG_HexGameSaveData>();
}

int BG_HexGrid::get_hex_cost(const Ref<BG_Hex> &instigator, const Vector2i &qr, bool do_pass_through_check) const
{
    return _get_hex_cost(instigator, qr, do_pass_through_check, nullptr);
}

int BG_HexGrid::_get_hex_cost(const Ref<BG_Hex> &instigator, const Vector2i &qr, bool do_pass_through_check, const GameDataMap *game_data_map) const
{
    const Ref<BG_HexGameSaveData> hgsd = _get_game_data(qr, game_data_map);
    const Ref<BG_HexGameSaveData> instigator_hgsd = instigator.is_valid() ? _get_game_data(instigator->get_qr(), game_data_map) : Ref<BG_HexGameSaveData>();
    const bool is_band = instigator_hgsd.is_valid() ? instigator_hgsd->get_asset_type() == BG_HexGameSaveData::HexGameAssetTypes::BAND : false;
    const bool is_job = instigator_hgsd.is_valid() ? instigator_hgsd->get_asset_type() == BG_HexGameSaveData::HexGameAssetTypes::JOB : false;

    const Ref<BG_Hex> hex = get_hex_by_qr(qr);
    if (hex.is_null() || !hex->get_is_playable_space() || hex->get_is_forced_wall()) return 0;

    // If the instigator is on this cell, then it's good.
    if (instigator_hgsd.is_valid() && instigator == hex) {
        return 1;
    }

    if (base_grid_visual_data.has(qr))
    {
        const Ref<BG_HexVisualData> h = base_grid_visual_data[qr];
        if (h.is_valid()) {
            if (h->hex_asset_datas.is_empty()) return 0; // If there's no data, then let's assume we don't want to move in this space...
            for (int i = 0; i < h->hex_asset_datas.size(); ++i) {
                const Ref<BG_HexVisualAssetData> hvad = h->hex_asset_datas[i];
                if (hvad.is_null()) continue;
                if (hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::CITY ||
                    hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::WALL) {
                    return 0;
                }

                // If this asset can be destroyed, then allow a job to pass through it if it is destroyed. Otherwise always allow bands to pass through it.
                if (is_job) {
                    if (hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::TOWN ||
                        hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::BARRICADE ||
                        hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::TURRET) {
                        if (do_pass_through_check && hgsd.is_valid() && hgsd->get_asset_type_cost() == 0) {
                            if (hgsd->get_is_destroyed()) return 1;
                        }
                        return 0;
                    }
                }

                if (!do_pass_through_check) {
                    if (hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::BARRICADE ||
                        hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::TURRET ||
                        hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::TOWN ||
                        hvad->get_hex_type() == BG_HexVisualAssetData::HexVisualAssetTypes::NO_STOP_CELL) {
                        return 0;
                    }
                }
            }
        }
    }

    if (hgsd.is_valid() && hgsd->get_asset_type_cost() == 0) {
        // Pass through check.
        if (do_pass_through_check && instigator_hgsd.is_valid()) {
            const BG_BattleBoard_HexTypeDetails *dyn_details = hgsd->get_is_dynamic_type() ? hgsd->get_dyn_hex_type_details() : nullptr;
            const BG_HexGameSaveData::HexGameAssetTypes asset_type = hgsd->get_asset_type();
            const bool is_town_barricade_or_turret =
                asset_type == BG_HexGameSaveData::HexGameAssetTypes::TOWN ||
                asset_type == BG_HexGameSaveData::HexGameAssetTypes::BARRICADE ||
                asset_type == BG_HexGameSaveData::HexGameAssetTypes::TURRET;

            // Band: can pass through other bands, towns, barricades, turrets and the city.
            if (is_band) {

                if (hgsd->get_force_pass_through_by_ally()) {
                }
                else if (hgsd->get_is_dynamic_type()) {
                    if (dyn_details == nullptr || !dyn_details->get_pass_through_by_ally()) {
                        return 0;
                    }
                }
                else if (asset_type == BG_HexGameSaveData::HexGameAssetTypes::BAND ||
                    is_town_barricade_or_turret ||
                    asset_type == BG_HexGameSaveData::HexGameAssetTypes::CITY) {
                    // Do nothing.
                } else {
                    return 0;
                }
            // Job: can pass through other jobs. Towns, barricades and turrets only once they're destroyed.
            } else if (is_job) {

                if (hgsd->get_force_pass_through_by_enemy()) {
                }
                else if (hgsd->get_is_dynamic_type()) {
                    const bool can_pass = dyn_details != nullptr && dyn_details->get_pass_through_by_enemy();
                    if (!can_pass && !hgsd->get_is_destroyed()) { // Allow pass through if it's destroyed.
                        return 0;
                    }
                }
                else if (is_town_barricade_or_turret) {
                    if (!hgsd->get_is_destroyed()) { // Allow pass through if it's destroyed.
                        return 0;
                    }
                }
                else if (asset_type != BG_HexGameSaveData::HexGameAssetTypes::JOB) {
                    return 0;
                }
            }
        } else {
            return 0;
        }
    }

    return 1;
}

Vector2i BG_HexGrid::get_grid_size_min(bool playable_space_only) const
{
    Vector2i result = Vector2i(9999, 9999);
    for (const auto &pair : grid_map) {
        if (playable_space_only) {
            const Ref<BG_Hex> &hex = pair.value;
            if (!hex->get_is_playable_space()) continue;
        }

        const Vector2i &qr = pair.key;
        if (qr.x < result.x)
            result.x = qr.x;
        if (qr.y < result.y)
            result.y = qr.y;
    }
    return result;
}

Vector2i BG_HexGrid::get_grid_size_max(bool playable_space_only) const
{
    Vector2i result = Vector2i(-9999, -9999);
    for (const auto &pair : grid_map) {
        if (playable_space_only) {
            const Ref<BG_Hex> &hex = pair.value;
            if (!hex->get_is_playable_space()) continue;
        }

        const Vector2i &qr = pair.key;
        if (qr.x > result.x)
            result.x = qr.x;
        if (qr.y > result.y)
            result.y = qr.y;
    }
    return result;
}

Ref<BG_HexGameSaveData> BG_HexGrid::get_nearest_attackable(const Ref<BG_Hex> &from_job_hex, const TypedArray<int> &attackable_types, const TypedArray<StringName> &dyn_types_filter, const TypedArray<BG_Band> &bands) const
{
    if (from_job_hex.is_null()) return nullptr;

    Array attackable_types_converted;
    for (int i = 0; i < attackable_types.size(); i++) {
        attackable_types_converted.append( static_cast<BG_HexGameSaveData::HexGameAssetTypes>(attackable_types[i].operator int()) );
    }

    struct Candidate {
        Ref<BG_HexGameSaveData> data;
        Ref<BG_Hex> hex;
        int straight_dist;
    };
    std::vector<Candidate> candidates;

    for (uint32_t i = 0; i < game_data.size(); ++i) {
        const Ref<BG_HexGameSaveData> data = game_data[i];
        if (data.is_null()) continue;
        if (data->get_is_destroyed()) continue;

        if (data->get_is_dynamic_type()) {
            if (data->get_dyn_hex_type_details() == nullptr) continue;
            const BG_HexGameSaveData::HexGameAssetTypes game_type = BG_HexGameSaveData::map_asset_type_to_game_type(
                static_cast<BG_HexVisualAssetData::HexVisualAssetTypes>(data->get_dyn_hex_type_details()->get_hex_type())
            );
            if (!attackable_types_converted.has(game_type)) continue;
            if (!dyn_types_filter.is_empty() && 
                ( !dyn_types_filter.has( data->get_dyn_hex_type_details()->get_id()) || !data->get_dyn_hex_type_details()->get_is_actionable() )
            ) {
                continue;
            }
        }
        else {
            if (!attackable_types_converted.has(data->get_asset_type())) continue;
        }

        // If the asset is a band, then ensure the band is still alive.
        if (data->get_asset_type() == BG_HexGameSaveData::HexGameAssetTypes::BAND) {
            bool band_alive = false;
            for (uint32_t y = 0; y < bands.size(); ++y) {
                const Ref<BG_Band> band = bands[y];
                if (band.is_null()) continue;
                if (band->get_unique_id() != data->get_unique_id_reference()) continue;
                band_alive = band->is_band_alive();
                break;
            }
            if (!band_alive) {
                continue;
            }
        }

        const Ref<BG_Hex> data_hex = get_hex_by_qr(data->get_qr());
        if (data_hex.is_null() || data_hex == from_job_hex) continue; // Game data for a cell that isn't on the grid (or our own cell).
        const int d = hex_distance(from_job_hex->get_full_qr(), data_hex->get_full_qr(), offset_type);
        candidates.push_back({ data, data_hex, d });
    }

    if (candidates.empty()) return nullptr;

    std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        return a.straight_dist < b.straight_dist;
    });

    const GameDataMap game_data_map = _build_game_data_map();
    Ref<BG_HexGameSaveData> result;
    int best_path_len = INT_MAX;
    int best_move_cost = INT_MAX;
    int best_straight_dist = INT_MAX;

    for (const Candidate &candidate : candidates) {
        // Any path stopping on or adjacent to the candidate takes at least (straight_dist - 1) steps.
        if (best_path_len != INT_MAX && candidate.straight_dist - 1 > best_path_len) {
            break;
        }

        bool found_goal = false;
        int move_cost = 0;
        const TypedArray<BG_Hex> path = _find_path_internal(
            from_job_hex, from_job_hex, candidate.hex, false, 99, /* allow_partial */ false, game_data_map, &found_goal, &move_cost
        );
        if (!found_goal) continue;

        const int path_len = path.size();
        if (path_len < best_path_len ||
            (path_len == best_path_len && move_cost < best_move_cost) ||
            (path_len == best_path_len && move_cost == best_move_cost && candidate.straight_dist < best_straight_dist)) {
            best_path_len = path_len;
            best_move_cost = move_cost;
            best_straight_dist = candidate.straight_dist;
            result = candidate.data;
        }
    }

    return result;
}

Ref<BG_Hex> BG_HexGrid::get_nearest_empty_cell_neighoring_target(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &target) const
{
    if (target.is_null()) return nullptr;
    const HashMap<HexDirections, Ref<BG_Hex>> neighbors = get_hex_neighbors_fast(target);
    const Vector2i target_qr = target->get_qr();

    TypedArray<BG_Hex> cells_to_check;
    for (const auto &pair : neighbors) {
        const Ref<BG_Hex> hex = pair.value;
        if (hex.is_valid() && can_act_between(hex->get_qr(), target_qr)) {
            cells_to_check.append(hex);
        }
    }

    return get_nearest_empty_cell(instigator, target, cells_to_check);
}

Ref<BG_Hex> BG_HexGrid::get_nearest_empty_cell(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &target, const TypedArray<BG_Hex> &cells_to_check) const
{
    if (instigator.is_null()) return nullptr;
    if (target.is_null()) return nullptr;
    const GameDataMap game_data_map = _build_game_data_map(); // One lookup table for the whole search.

    { // Bail out early if we're already next to the target cell within action height and we can't move to it.
        const int hex_cost = _get_hex_cost(/* from_hex */ instigator, /* qr */ target->get_qr(), /* do_pass_through_check */ false, &game_data_map);
        const int d = hex_distance(instigator->get_full_qr(), target->get_full_qr(), offset_type);
        if (d == 1 && hex_cost == 0 && can_act_between(instigator->get_qr(), target->get_qr())) return instigator;
    }

    Ref<BG_Hex> result;
    int nearest_distance = 999999;

    for (uint32_t i = 0; i < cells_to_check.size(); ++i) {
        const Ref<BG_Hex> hex = cells_to_check[i];

        if (!hex.is_valid()) continue;
        const int hex_cost = _get_hex_cost(/* from_hex */ instigator, /* qr */ hex->get_qr(), /* do_pass_through_check */ false, &game_data_map);
        if (hex_cost == 0) continue; // Can't move into cell?

        const int d1 = hex_distance(instigator->get_full_qr(), hex->get_full_qr(), offset_type);
        const int d2 = hex_distance(target->get_full_qr(), hex->get_full_qr(), offset_type) * 100; // Weight getting to the target more.
        const int dist = d1 + d2;
        if (dist < nearest_distance) {
            nearest_distance = dist;
            result = hex;
        }
    }

    return result;
}

// --- find_path helpers ---
namespace {
struct FindPathNode {
    Ref<BG_Hex> hex;
    Vector2i parent_qr;
    int g = 0;                  // Move points from start (get_move_cost of each cell entered).
    int pass_through_run = 0;   // How many cells in a row (ending here) the unit can walk through but not stop on.
    bool has_landing = false;   // Does the path from start to here (excluding start) have a cell the unit can stop on?
    bool closed = false;
};

struct FindPathOpenItem {
    int f;          // g + h
    int h;          // Estimated move points left: distance to the goal times the cheapest cell's cost.
    int g;          // Move points spent. Used to detect stale entries.
    int order;      // Insertion order, keeps results deterministic on ties.
    Vector2i qr;
};

// std::priority_queue is a max heap, so return true when 'a' should come out AFTER 'b'.
struct FindPathOpenItemCompare {
    bool operator()(const FindPathOpenItem &a, const FindPathOpenItem &b) const {
        if (a.f != b.f) return a.f > b.f;
        if (a.h != b.h) return a.h > b.h; // Prefer cells closer to the goal (fewer expansions).
        return a.order > b.order;         // Then first in, first out.
    }
};
}

TypedArray<BG_Hex> BG_HexGrid::find_path(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &start, const Ref<BG_Hex> &goal, bool include_start, int travel_distance, bool allow_partial) const
{
    if (start.is_null() || goal.is_null()) return {};
    const GameDataMap game_data_map = _build_game_data_map(); // One lookup table for the whole search.
    return _find_path_internal(instigator, start, goal, include_start, travel_distance, allow_partial, game_data_map);
}

int BG_HexGrid::get_path_distance(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &start, const Ref<BG_Hex> &goal, int travel_distance) const
{
    if (start.is_null() || goal.is_null()) return -1;
    const GameDataMap game_data_map = _build_game_data_map();
    bool found_goal = false;
    int move_cost = 0;
    const TypedArray<BG_Hex> path = _find_path_internal(instigator, start, goal, false, travel_distance, /* allow_partial */ false, game_data_map, &found_goal, &move_cost);
    return found_goal ? path.size() : -1;
}

TypedArray<BG_Hex> BG_HexGrid::_find_path_internal(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &start, const Ref<BG_Hex> &goal, bool include_start, int travel_distance, bool allow_partial, const GameDataMap &game_data_map, bool *out_found_goal, int *out_move_cost) const
{
    if (out_found_goal != nullptr) *out_found_goal = false;
    if (out_move_cost != nullptr) *out_move_cost = 0;
    if (start.is_null() || goal.is_null()) return {};
    if (start == goal) {
        if (out_found_goal != nullptr) *out_found_goal = true;
        if (include_start) return {start};
        return {};
    }

    // Whether the unit can stop on a cell (friendlies block stopping, while the instigator's own cell is allowed).
    auto can_land_on = [&](const Ref<BG_Hex> &h) -> bool {
        return _get_hex_cost(/* from_hex */ instigator, /* qr */ h->get_qr(), /* do_pass_through_check */ false, &game_data_map) != 0;
    };

    const bool goal_is_landable = can_land_on(goal);
    const int max_pass_through_run = travel_distance - 1;
    const Vector3i goal_full_qr = goal->get_full_qr();
    const Vector2i start_qr = start->get_qr();

    // Same order as get_hex_neighbors_fast, so ties resolve the same way. Cached so we don't hit the HashMap per cell.
    const Vector2i directions[6] = {
        hex_directions[HexDirections::TOP],
        hex_directions[HexDirections::RIGHT],
        hex_directions[HexDirections::BOTTOM],
        hex_directions[HexDirections::BOTTOM_LEFT],
        hex_directions[HexDirections::LEFT],
        hex_directions[HexDirections::TOP_LEFT],
    };

    HashMap<Vector2i, FindPathNode> nodes;
    std::priority_queue<FindPathOpenItem, std::vector<FindPathOpenItem>, FindPathOpenItemCompare> open;
    int push_order = 0;

    {
        FindPathNode start_node;
        start_node.hex = start;
        start_node.parent_qr = start_qr;
        nodes.insert(start_qr, start_node);
        const int h = hex_distance(start->get_full_qr(), goal_full_qr, offset_type) * min_move_points;
        open.push({ h, h, 0, push_order++, start_qr });
    }

    bool found_goal = false;
    Vector2i end_qr = start_qr;
    int end_g = 0;

    // Fallback if the goal can't be reached: the closest cell to the goal we can stop on (ties -> fewer move points).
    // Starts as the start cell, so if we can't get any closer we just stay put.
    Vector2i closest_qr = start_qr;
    int closest_h = hex_distance(start->get_full_qr(), goal_full_qr, offset_type) * min_move_points;
    int closest_g = 0;

    while (!open.empty() && !found_goal) {
        const FindPathOpenItem item = open.top();
        open.pop();

        FindPathNode *current_node = nodes.getptr(item.qr);
        if (current_node == nullptr || current_node->closed || item.g != current_node->g) continue; // Stale entry, a shorter route was found later.
        current_node->closed = true;

        // Copy out what we need, since inserting into 'nodes' below shouldn't be relied on to keep this pointer valid.
        const Ref<BG_Hex> current_hex = current_node->hex;
        const int current_g = current_node->g;
        const int current_pass_through_run = current_node->pass_through_run;
        const bool current_has_landing = current_node->has_landing;

        if (goal_is_landable && current_hex == goal) { // Early exit.
            found_goal = true;
            end_qr = item.qr;
            end_g = current_g;
            break;
        }

        const bool current_can_land = current_hex == start || can_land_on(current_hex);
        if (item.qr != start_qr && item.h <= closest_h && current_can_land) {
            if (item.h < closest_h || current_g < closest_g) {
                closest_qr = item.qr;
                closest_h = item.h;
                closest_g = current_g;
            }
        }

        // Check to see if we're trying to go through too many pass through cells. Which leads to a unit failing to move, since they can't actually land on the cells.
        const bool allow_pass_through = max_pass_through_run > current_pass_through_run;

        for (int i = 0; i < 6; ++i) {
            const Ref<BG_Hex> next_hex = get_hex_in_direction(current_hex, directions[i]);
            if (!next_hex.is_valid()) continue;
            const Vector2i next_qr = next_hex->get_qr();

            // When the goal isn't landable (an enemy, crate, wall, etc.), stop at the cheapest reachable landable cell
            // beside it within action height, instead of redirecting to a single neighbor by straight-line distance.
            if (!goal_is_landable && next_hex == goal && current_can_land && can_act_between(item.qr, next_qr)) {
                found_goal = true;
                end_qr = item.qr;
                end_g = current_g;
                break;
            }

            const FindPathNode *existing = nodes.getptr(next_qr);
            if (existing != nullptr && existing->closed) continue;

            const int hex_cost = _get_hex_cost(/* from_hex */ instigator, /* qr */ next_qr, /* do_pass_through_check */ allow_pass_through, &game_data_map);
            if (hex_cost == 0) continue;

            const int step_cost = get_step_move_cost(item.qr, next_qr);
            if (step_cost < 0) continue; // Impassable height difference.

            const int new_g = current_g + step_cost;
            if (existing != nullptr && new_g >= existing->g) continue; // Already have an equal or cheaper route here.

            // Pass through only = we can walk through it, but not stop on it. Only possible if pass through was allowed.
            const bool is_pass_through_only = allow_pass_through && !can_land_on(next_hex);

            FindPathNode next_node;
            next_node.hex = next_hex;
            next_node.parent_qr = item.qr;
            next_node.g = new_g;
            next_node.pass_through_run = is_pass_through_only ? current_pass_through_run + 1 : 0;
            next_node.has_landing = current_has_landing || !is_pass_through_only;
            nodes.insert(next_qr, next_node);

            const int h = hex_distance(next_hex->get_full_qr(), goal_full_qr, offset_type) * min_move_points;
            open.push({ new_g + h, h, new_g, push_order++, next_qr });
        }
    }

    if (out_found_goal != nullptr) *out_found_goal = found_goal;
    if (!found_goal) {
        if (!allow_partial) return {};
        end_qr = closest_qr; // No path to the goal, get as close as we can.
        end_g = closest_g;
    }
    if (out_move_cost != nullptr) *out_move_cost = end_g;

    TypedArray<BG_Hex> result;
    Vector2i qr = end_qr;
    while (qr != start_qr) {
        const FindPathNode *n = nodes.getptr(qr);
        if (n == nullptr) { // Should never happen, but don't hang/crash if it does.
            if (include_start) return {start};
            return {};
        }
        result.append(n->hex);
        qr = n->parent_qr;
    }

    // Since we allow building paths through friendlies, let's ensure that the path doesn't end on a friendly.
    if (!result.is_empty()) {
        while (!can_land_on(Ref<BG_Hex>(result[0]))) {
            result.remove_at(0);
            if (result.is_empty()) break;
        }
    }

    if (include_start) result.append(start);
    result.reverse();

    return result;
}

namespace {
struct ReachItem {
    int cost;       // Move points spent to get here.
    int order;      // Insertion order, keeps results deterministic on ties.
    Vector2i qr;
};

// std::priority_queue is a max heap, so return true when 'a' should come out AFTER 'b'.
struct ReachItemCompare {
    bool operator()(const ReachItem &a, const ReachItem &b) const {
        if (a.cost != b.cost) return a.cost > b.cost;
        return a.order > b.order;
    }
};
}

TypedArray<BG_Hex> BG_HexGrid::find_reachable_cells_in_distance(const Ref<BG_Hex> &instigator, const Ref<BG_Hex> &start, int move_points) const
{
    TypedArray<BG_Hex> result;
    if (start.is_null() || move_points < 0) return result;
    const GameDataMap game_data_map = _build_game_data_map(); // One lookup table for the whole search.

    // Same order as get_hex_neighbors_fast, so ties resolve the same way.
    const Vector2i directions[6] = {
        hex_directions[HexDirections::TOP],
        hex_directions[HexDirections::RIGHT],
        hex_directions[HexDirections::BOTTOM],
        hex_directions[HexDirections::BOTTOM_LEFT],
        hex_directions[HexDirections::LEFT],
        hex_directions[HexDirections::TOP_LEFT],
    };

    // Cheapest-first search (Dijkstra) by move points, stopping at move_points. Each cell comes out once, by its
    // cheapest route, and nothing costing more than move_points is ever explored.
    HashMap<Vector2i, int> best_cost;
    HashSet<Vector2i> done;
    std::priority_queue<ReachItem, std::vector<ReachItem>, ReachItemCompare> open;
    int push_order = 0;

    best_cost[start->get_qr()] = 0;
    open.push({ 0, push_order++, start->get_qr() });

    while (!open.empty()) {
        const ReachItem item = open.top();
        open.pop();
        if (done.has(item.qr)) continue; // A cheaper route got here first.
        done.insert(item.qr);
        const Ref<BG_Hex> current_hex = get_hex_by_qr(item.qr);
        if (current_hex.is_null()) continue;

        // Leave out cells we can't stop on (e.g. a friendly unit is there), but still walk through them.
        if (_get_hex_cost(/* from_hex */ nullptr, /* qr */ item.qr, /* do_pass_through_check */ false, &game_data_map) != 0) {
            result.append(current_hex);
        }

        for (int i = 0; i < 6; ++i) {
            const Ref<BG_Hex> next_hex = get_hex_in_direction(current_hex, directions[i]);
            if (!next_hex.is_valid()) continue;

            const Vector2i next_qr = next_hex->get_qr();
            if (done.has(next_qr)) continue;

            const int hex_cost = _get_hex_cost(/* from_hex */ instigator, /* qr */ next_qr, /* do_pass_through_check */ true, &game_data_map);
            if (hex_cost == 0) continue;

            const int step_cost = get_step_move_cost(item.qr, next_qr);
            if (step_cost < 0) continue; // Impassable height difference.

            const int new_cost = item.cost + step_cost;
            if (new_cost > move_points) continue; // Out of movement.
            const int *known = best_cost.getptr(next_qr);
            if (known != nullptr && *known <= new_cost) continue;
            best_cost[next_qr] = new_cost;
            open.push({ new_cost, push_order++, next_qr });
        }
    }

    return result;
}