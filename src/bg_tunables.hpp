#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/variant/typed_array.hpp>

using namespace godot;

// The game's tunable values (singleton "Tunables"): single numbers, colors, texts and number lists a designer tunes,
// each a section of a res://Tunables/<file>.ini, e.g. "board_camera.zoom_step" in board_camera.ini. A value is its
// `override` when the section has one, else its `default`; the default's type is the value's type. The other fields
// (range, category, tooltip, script) are for DBer's Tunables tab. See the game's Docs/Systems/tunables.md.
//
// The files load on the first read. Run from the editor, changed files load again while the game runs and `changed` is
// emitted. A file that doesn't parse is reported and keeps its last good values.
class BG_Tunables : public Object
{
	GDCLASS(BG_Tunables, Object);

	static BG_Tunables *singleton;

	struct File {
		String text;
		HashMap<StringName, Variant> values;
	};
	HashMap<String, File> _files; // By file name.
	HashMap<StringName, Variant> _values; // Every file's values.
	HashSet<StringName> _reported; // Keys already reported as missing or read as the wrong type.
	bool _is_loaded = false;
	bool _is_watch_decided = false;
	uint64_t _next_check_msec = 0;

	void _prepare();
	void _try_start_watching();
	void _check_files();
	bool _load_changed_files(); // True when any value changed.
	static bool _parse_file(const String &p_file_name, const String &p_text, HashMap<StringName, Variant> &r_values);
	static bool _convert(const Variant &p_value, const Variant &p_like, Variant &r_value);
	static bool _is_in_range(const Variant &p_value, const Array &p_range);
	const Variant *_find(const StringName &p_key);
	void _report_type(const StringName &p_key, const Variant &p_value, const char *p_wanted);

protected:
	static void _bind_methods();

public:
	BG_Tunables();
	~BG_Tunables();
	static BG_Tunables *get_singleton() { return singleton; }

	bool has(const StringName &p_key);
	PackedStringArray get_keys();

	// Each reports a missing key or another type of value (once), and then returns 0 or empty.
	Variant get_value(const StringName &p_key);
	double get_float(const StringName &p_key); // Also reads an int.
	int64_t get_int(const StringName &p_key);
	bool get_bool(const StringName &p_key);
	String get_string(const StringName &p_key);
	Color get_color(const StringName &p_key);
	Vector2 get_vector2(const StringName &p_key);
	Vector3 get_vector3(const StringName &p_key);
	// The lists are read-only.
	TypedArray<double> get_float_list(const StringName &p_key);
	TypedArray<int64_t> get_int_list(const StringName &p_key);

	// Loads files that changed now, instead of at the next check.
	void reload();
};
