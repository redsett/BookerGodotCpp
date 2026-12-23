#include "bg_tunables.hpp"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

static const char *TUNABLES_FOLDER = "res://Tunables";
static const uint64_t CHECK_INTERVAL_MSEC = 300;

BG_Tunables *BG_Tunables::singleton = nullptr;

BG_Tunables::BG_Tunables()
{
	singleton = this;
}

BG_Tunables::~BG_Tunables()
{
	if (singleton == this)
		singleton = nullptr;
}

void BG_Tunables::_bind_methods()
{
	ADD_SIGNAL(MethodInfo("changed"));

	ClassDB::bind_method(D_METHOD("has", "key"), &BG_Tunables::has);
	ClassDB::bind_method(D_METHOD("get_keys"), &BG_Tunables::get_keys);
	ClassDB::bind_method(D_METHOD("get_value", "key"), &BG_Tunables::get_value);
	ClassDB::bind_method(D_METHOD("get_float", "key"), &BG_Tunables::get_float);
	ClassDB::bind_method(D_METHOD("get_int", "key"), &BG_Tunables::get_int);
	ClassDB::bind_method(D_METHOD("get_bool", "key"), &BG_Tunables::get_bool);
	ClassDB::bind_method(D_METHOD("get_string", "key"), &BG_Tunables::get_string);
	ClassDB::bind_method(D_METHOD("get_color", "key"), &BG_Tunables::get_color);
	ClassDB::bind_method(D_METHOD("get_vector2", "key"), &BG_Tunables::get_vector2);
	ClassDB::bind_method(D_METHOD("get_vector3", "key"), &BG_Tunables::get_vector3);
	ClassDB::bind_method(D_METHOD("get_float_list", "key"), &BG_Tunables::get_float_list);
	ClassDB::bind_method(D_METHOD("get_int_list", "key"), &BG_Tunables::get_int_list);
	ClassDB::bind_method(D_METHOD("reload"), &BG_Tunables::reload);
}

//// Loading

void BG_Tunables::_prepare()
{
	if (!_is_loaded) {
		_is_loaded = true;
		_load_changed_files();
	}
	if (!_is_watch_decided)
		_try_start_watching();
}

// Only runs from the editor watch the files: an exported game's can't change. The scene tree may not exist yet at the
// first reads, so this is tried again until it does.
void BG_Tunables::_try_start_watching()
{
	if (!OS::get_singleton()->has_feature("editor")) {
		_is_watch_decided = true;
		return;
	}
	SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
	if (tree == nullptr)
		return;
	_is_watch_decided = true;
	tree->connect("process_frame", callable_mp(this, &BG_Tunables::_check_files));
}

void BG_Tunables::_check_files()
{
	const uint64_t now = Time::get_singleton()->get_ticks_msec();
	if (now < _next_check_msec)
		return;
	_next_check_msec = now + CHECK_INTERVAL_MSEC;
	reload();
}

void BG_Tunables::reload()
{
	_is_loaded = true;
	if (_load_changed_files())
		emit_signal("changed");
}

// Compares the files' text, not their times, which only have whole seconds: two quick edits could share one.
bool BG_Tunables::_load_changed_files()
{
	bool any_file_changed = false;
	HashSet<String> found;
	const PackedStringArray file_names = DirAccess::get_files_at(TUNABLES_FOLDER);
	for (int i = 0; i < file_names.size(); ++i) {
		const String file_name = file_names[i];
		if (file_name.get_extension() != "ini")
			continue;
		found.insert(file_name);

		const String text = FileAccess::get_file_as_string(String(TUNABLES_FOLDER) + "/" + file_name);
		// An empty file is one being written right now.
		if (text.is_empty() || (_files.has(file_name) && _files[file_name].text == text))
			continue;

		File &file = _files[file_name];
		file.text = text;
		HashMap<StringName, Variant> values;
		if (_parse_file(file_name, text, values)) {
			file.values = values;
			any_file_changed = true;
		}
	}

	Vector<String> removed;
	for (const KeyValue<String, File> &kv : _files) {
		if (!found.has(kv.key))
			removed.push_back(kv.key);
	}
	for (int i = 0; i < removed.size(); ++i) {
		_files.erase(removed[i]);
		any_file_changed = true;
	}
	if (!any_file_changed)
		return false;

	HashMap<StringName, Variant> values;
	for (const KeyValue<String, File> &kv : _files) {
		for (const KeyValue<StringName, Variant> &entry : kv.value.values)
			values[entry.key] = entry.value;
	}
	bool any_value_changed = values.size() != _values.size();
	for (const KeyValue<StringName, Variant> &entry : values) {
		if (any_value_changed)
			break;
		any_value_changed = !_values.has(entry.key) || _values[entry.key] != entry.value;
	}
	_values = values;
	_reported.clear();
	return any_value_changed;
}

// False when the text doesn't parse. An entry with a mistake is reported and left out, or keeps its default.
bool BG_Tunables::_parse_file(const String &p_file_name, const String &p_text, HashMap<StringName, Variant> &r_values)
{
	const String place = String("Tunables/") + p_file_name + ": ";
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->parse(p_text) != OK) {
		UtilityFunctions::push_error(place, "doesn't parse, so its last good values are kept.");
		return false;
	}

	const String prefix = p_file_name.get_basename() + ".";
	const PackedStringArray keys = config->get_sections();
	for (int i = 0; i < keys.size(); ++i) {
		const String key = keys[i];
		if (!key.begins_with(prefix)) {
			UtilityFunctions::push_error(place, "[", key, "] has to start with \"", prefix, "\", the file's name.");
			continue;
		}
		if (p_text.count("[" + key + "]") > 1)
			UtilityFunctions::push_error(place, "[", key, "] is there more than once.");
		if (!config->has_section_key(key, "default")) {
			UtilityFunctions::push_error(place, "[", key, "] has no default.");
			continue;
		}

		const Variant default_value = config->get_value(key, "default");
		Variant value;
		if (!_convert(default_value, default_value, value)) {
			UtilityFunctions::push_error(place, "[", key, "]'s default is a list with something other than numbers.");
			continue;
		}
		if (config->has_section_key(key, "override")) {
			Variant converted;
			if (_convert(config->get_value(key, "override"), default_value, converted))
				value = converted;
			else
				UtilityFunctions::push_error(place, "[", key, "]'s override isn't the default's type, so the default is used.");
		}
		if (config->has_section_key(key, "range")) {
			const Variant range = config->get_value(key, "range");
			if (range.get_type() == Variant::ARRAY && !_is_in_range(value, range))
				UtilityFunctions::push_warning(place, "[", key, "] is outside its range: ", value);
		}
		r_values[StringName(key)] = value;
	}
	return true;
}

// p_value as the type of p_like (a section's default): whole floats become ints and ints floats, and a list of numbers
// becomes a read-only list of floats (when p_like has any float) or ints. False when it doesn't fit.
bool BG_Tunables::_convert(const Variant &p_value, const Variant &p_like, Variant &r_value)
{
	const Variant::Type type = p_like.get_type();
	if (type == Variant::ARRAY) {
		if (p_value.get_type() != Variant::ARRAY)
			return false;
		const Array like = p_like;
		const Array list = p_value;
		bool is_float = false;
		for (int i = 0; i < like.size(); ++i)
			is_float = is_float || like[i].get_type() == Variant::FLOAT;

		TypedArray<double> floats;
		TypedArray<int64_t> ints;
		for (int i = 0; i < list.size(); ++i) {
			Variant number;
			if (!_convert(list[i], is_float ? Variant(0.0) : Variant(0), number))
				return false;
			if (is_float)
				floats.append(number);
			else
				ints.append(number);
		}
		floats.make_read_only();
		ints.make_read_only();
		r_value = is_float ? Variant(floats) : Variant(ints);
		return true;
	}
	if (p_value.get_type() == type) {
		r_value = p_value;
		return true;
	}
	if (type == Variant::FLOAT && p_value.get_type() == Variant::INT) {
		r_value = double(int64_t(p_value));
		return true;
	}
	if (type == Variant::INT && p_value.get_type() == Variant::FLOAT && double(p_value) == double(int64_t(double(p_value)))) {
		r_value = int64_t(double(p_value));
		return true;
	}
	return false;
}

// Whether a number, or every number of a list or vector, is within [min, max].
bool BG_Tunables::_is_in_range(const Variant &p_value, const Array &p_range)
{
	if (p_range.size() != 2)
		return true;
	const double low = p_range[0];
	const double high = p_range[1];
	Array numbers;
	switch (p_value.get_type()) {
		case Variant::INT:
		case Variant::FLOAT:
			numbers.append(p_value);
			break;
		case Variant::ARRAY:
			numbers = Array(p_value);
			break;
		case Variant::VECTOR2: {
			const Vector2 v = p_value;
			numbers.append(v.x);
			numbers.append(v.y);
		} break;
		case Variant::VECTOR3: {
			const Vector3 v = p_value;
			numbers.append(v.x);
			numbers.append(v.y);
			numbers.append(v.z);
		} break;
		default:
			break;
	}
	for (int i = 0; i < numbers.size(); ++i) {
		const double number = numbers[i];
		if (number < low || number > high)
			return false;
	}
	return true;
}

//// Reading

const Variant *BG_Tunables::_find(const StringName &p_key)
{
	_prepare();
	const Variant *value = _values.getptr(p_key);
	if (value == nullptr && !_reported.has(p_key)) {
		_reported.insert(p_key);
		UtilityFunctions::push_error("Tunables: there's no \"", p_key, "\" in res://Tunables/.");
	}
	return value;
}

void BG_Tunables::_report_type(const StringName &p_key, const Variant &p_value, const char *p_wanted)
{
	if (_reported.has(p_key))
		return;
	_reported.insert(p_key);
	UtilityFunctions::push_error("Tunables: \"", p_key, "\" was read as ", p_wanted, ", but it's ", Variant::get_type_name(p_value.get_type()), ".");
}

bool BG_Tunables::has(const StringName &p_key)
{
	_prepare();
	return _values.has(p_key);
}

PackedStringArray BG_Tunables::get_keys()
{
	_prepare();
	PackedStringArray keys;
	for (const KeyValue<StringName, Variant> &entry : _values)
		keys.append(String(entry.key));
	keys.sort();
	return keys;
}

Variant BG_Tunables::get_value(const StringName &p_key)
{
	const Variant *value = _find(p_key);
	return value != nullptr ? *value : Variant();
}

double BG_Tunables::get_float(const StringName &p_key)
{
	const Variant *value = _find(p_key);
	if (value == nullptr)
		return 0.0;
	if (value->get_type() != Variant::FLOAT && value->get_type() != Variant::INT) {
		_report_type(p_key, *value, "a float");
		return 0.0;
	}
	return double(*value);
}

// The typed getters that take only their own type.
#define TUNABLE_GETTER(m_type, m_name, m_variant_type, m_wanted, m_empty) \
	m_type BG_Tunables::m_name(const StringName &p_key) \
	{ \
		const Variant *value = _find(p_key); \
		if (value == nullptr) \
			return m_empty; \
		if (value->get_type() != m_variant_type) { \
			_report_type(p_key, *value, m_wanted); \
			return m_empty; \
		} \
		return value->operator m_type(); \
	}

TUNABLE_GETTER(int64_t, get_int, Variant::INT, "an int", 0)
TUNABLE_GETTER(bool, get_bool, Variant::BOOL, "a bool", false)
TUNABLE_GETTER(String, get_string, Variant::STRING, "a string", String())
TUNABLE_GETTER(Color, get_color, Variant::COLOR, "a color", Color())
TUNABLE_GETTER(Vector2, get_vector2, Variant::VECTOR2, "a Vector2", Vector2())
TUNABLE_GETTER(Vector3, get_vector3, Variant::VECTOR3, "a Vector3", Vector3())

TypedArray<double> BG_Tunables::get_float_list(const StringName &p_key)
{
	const Variant *value = _find(p_key);
	if (value == nullptr)
		return TypedArray<double>();
	const Array list = value->get_type() == Variant::ARRAY ? Array(*value) : Array();
	if (list.get_typed_builtin() != Variant::FLOAT) {
		_report_type(p_key, *value, "a list of floats");
		return TypedArray<double>();
	}
	return TypedArray<double>(list);
}

TypedArray<int64_t> BG_Tunables::get_int_list(const StringName &p_key)
{
	const Variant *value = _find(p_key);
	if (value == nullptr)
		return TypedArray<int64_t>();
	const Array list = value->get_type() == Variant::ARRAY ? Array(*value) : Array();
	if (list.get_typed_builtin() != Variant::INT) {
		_report_type(p_key, *value, "a list of ints");
		return TypedArray<int64_t>();
	}
	return TypedArray<int64_t>(list);
}
