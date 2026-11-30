#pragma once

#include <godot_cpp/classes/editor_plugin.hpp>
#include <godot_cpp/classes/editor_scene_post_import_plugin.hpp>
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

// Per-animation import options ("booker/gesture/", in a clip's Advanced Import Settings) that set a clip up as a
// gesture: the bones it plays on and how it blends over a character's clip. The result goes into the clip as
// metadata, rebuilt on every import and read by the game's BG_GestureClips:
//   gesture_bones (PackedStringArray), gesture_mode (0 Override, 1 Additive), gesture_ref_frame (int).
//
// The mask comes from the clip's moving bones (Auto: bones that turn more than the threshold away from the
// reference frame, or move at all), a typed bone list, or a BG_BoneMask resource (its "bones" and
// "include_children" properties, read by name). Mask None writes nothing: the clip is a normal clip.
class BG_GestureImport : public EditorScenePostImportPlugin
{
	GDCLASS(BG_GestureImport, EditorScenePostImportPlugin);

protected:
	static void _bind_methods() {}

public:
	enum MaskSource
	{
		MASK_NONE,
		MASK_AUTO,
		MASK_BONES,
		MASK_RESOURCE,
	};

	static constexpr const char *OPTION_MASK = "booker/gesture/mask";
	static constexpr const char *OPTION_BONES = "booker/gesture/bones";
	static constexpr const char *OPTION_INCLUDE_CHILDREN = "booker/gesture/include_children";
	static constexpr const char *OPTION_MASK_RESOURCE = "booker/gesture/mask_resource";
	static constexpr const char *OPTION_AUTO_THRESHOLD = "booker/gesture/auto_threshold_degrees";
	static constexpr const char *OPTION_DEFAULT_MODE = "booker/gesture/default_mode";
	static constexpr const char *OPTION_REFERENCE_FRAME = "booker/gesture/reference_frame";

	static constexpr const char *META_BONES = "gesture_bones";
	static constexpr const char *META_MODE = "gesture_mode";
	static constexpr const char *META_REF_FRAME = "gesture_ref_frame";

	// Matches BG_GestureClips.AUTO_POSITION_EPSILON.
	static constexpr double AUTO_POSITION_EPSILON = 0.0005;

	void _get_internal_import_options(int32_t p_category) override;
	void _internal_process(int32_t p_category, Node *p_base_node, Node *p_node, const Ref<Resource> &p_resource) override;
};

// Adds BG_GestureImport to the editor's scene importer.
class BG_GestureImportEditorPlugin : public EditorPlugin
{
	GDCLASS(BG_GestureImportEditorPlugin, EditorPlugin);

	Ref<BG_GestureImport> import_plugin;

protected:
	static void _bind_methods() {}

public:
	void _enter_tree() override;
	void _exit_tree() override;
};
