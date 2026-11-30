#include "bg_gesture_import.hpp"

#include <godot_cpp/classes/animation.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/skeleton3d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace
{
String track_bone(const Ref<Animation> &p_animation, int p_track)
{
	return String(p_animation->track_get_path(p_track).get_concatenated_subnames());
}

Skeleton3D *find_skeleton(Node *p_base_node)
{
	if (p_base_node == nullptr)
		return nullptr;
	if (Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(p_base_node))
		return skeleton;
	TypedArray<Node> found = p_base_node->find_children("*", "Skeleton3D", true, false);
	return found.is_empty() ? nullptr : Object::cast_to<Skeleton3D>(found[0]);
}

// Bones whose rotation keys turn more than p_threshold (radians) away from the reference time, or whose position
// keys move from it.
PackedStringArray find_moving_bones(const Ref<Animation> &p_animation, double p_ref_time, double p_threshold)
{
	PackedStringArray bones;
	for (int i = 0; i < p_animation->get_track_count(); i++)
	{
		const String bone = track_bone(p_animation, i);
		if (bone.is_empty() || bones.has(bone))
			continue;
		const Animation::TrackType type = p_animation->track_get_type(i);
		bool moves = false;
		if (type == Animation::TYPE_ROTATION_3D)
		{
			const Quaternion reference = p_animation->rotation_track_interpolate(i, p_ref_time);
			for (int k = 0; k < p_animation->track_get_key_count(i) && !moves; k++)
			{
				const Quaternion key = p_animation->track_get_key_value(i, k);
				moves = reference.angle_to(key) > p_threshold;
			}
		}
		else if (type == Animation::TYPE_POSITION_3D)
		{
			const Vector3 reference = p_animation->position_track_interpolate(i, p_ref_time);
			for (int k = 0; k < p_animation->track_get_key_count(i) && !moves; k++)
			{
				const Vector3 key = p_animation->track_get_key_value(i, k);
				moves = reference.distance_to(key) > BG_GestureImport::AUTO_POSITION_EPSILON;
			}
		}
		if (moves)
			bones.push_back(bone);
	}
	return bones;
}

PackedStringArray add_child_bones(Skeleton3D *p_skeleton, const PackedStringArray &p_bones)
{
	PackedStringArray result = p_bones;
	Vector<int> queue;
	for (const String &bone : p_bones)
	{
		const int index = p_skeleton->find_bone(bone);
		if (index >= 0)
			queue.push_back(index);
	}
	while (!queue.is_empty())
	{
		const int bone = queue[queue.size() - 1];
		queue.remove_at(queue.size() - 1);
		const PackedInt32Array children = p_skeleton->get_bone_children(bone);
		for (int c = 0; c < children.size(); c++)
		{
			const String child_name = p_skeleton->get_bone_name(children[c]);
			if (!result.has(child_name))
				result.push_back(child_name);
			queue.push_back(children[c]);
		}
	}
	return result;
}
} // namespace

void BG_GestureImport::_get_internal_import_options(int32_t p_category)
{
	if (p_category != INTERNAL_IMPORT_CATEGORY_ANIMATION)
		return;
	add_import_option_advanced(Variant::INT, OPTION_MASK, MASK_NONE, PROPERTY_HINT_ENUM, "None,Auto,Bones,Mask Resource");
	add_import_option_advanced(Variant::STRING, OPTION_BONES, "");
	add_import_option_advanced(Variant::BOOL, OPTION_INCLUDE_CHILDREN, false);
	add_import_option_advanced(Variant::STRING, OPTION_MASK_RESOURCE, "", PROPERTY_HINT_FILE, "*.tres,*.res");
	add_import_option_advanced(Variant::FLOAT, OPTION_AUTO_THRESHOLD, 1.0, PROPERTY_HINT_RANGE, "0,45,0.1");
	add_import_option_advanced(Variant::INT, OPTION_DEFAULT_MODE, 0, PROPERTY_HINT_ENUM, "Override,Additive");
	add_import_option_advanced(Variant::INT, OPTION_REFERENCE_FRAME, 0, PROPERTY_HINT_RANGE, "0,10000,1");
}

void BG_GestureImport::_internal_process(int32_t p_category, Node *p_base_node, Node *p_node, const Ref<Resource> &p_resource)
{
	if (p_category != INTERNAL_IMPORT_CATEGORY_ANIMATION)
		return;
	Ref<Animation> animation = p_resource;
	if (animation.is_null())
		return;
	const int mask_source = int(get_option_value(OPTION_MASK));
	if (mask_source == MASK_NONE)
		return;

	const String label = animation->get_name();
	const int reference_frame = MAX(int(get_option_value(OPTION_REFERENCE_FRAME)), 0);
	const double step = animation->get_step() > 0.0 ? double(animation->get_step()) : 1.0 / 30.0;
	const double reference_time = CLAMP(reference_frame * step, 0.0, double(animation->get_length()));
	Skeleton3D *skeleton = find_skeleton(p_base_node);

	PackedStringArray bones;
	bool include_children = bool(get_option_value(OPTION_INCLUDE_CHILDREN));
	if (mask_source == MASK_AUTO)
	{
		const double threshold = Math::deg_to_rad(double(get_option_value(OPTION_AUTO_THRESHOLD)));
		bones = find_moving_bones(animation, reference_time, threshold);
		include_children = false;
	}
	else if (mask_source == MASK_BONES)
	{
		const PackedStringArray typed = String(get_option_value(OPTION_BONES)).split(",", false);
		for (const String &bone : typed)
			if (!bone.strip_edges().is_empty())
				bones.push_back(bone.strip_edges());
	}
	else if (mask_source == MASK_RESOURCE)
	{
		const String path = get_option_value(OPTION_MASK_RESOURCE);
		Ref<Resource> mask = path.is_empty() ? Ref<Resource>() : ResourceLoader::get_singleton()->load(path);
		if (mask.is_null())
		{
			UtilityFunctions::push_warning(vformat("Gesture \"%s\": can't load the mask resource \"%s\".", label, path));
			return;
		}
		bones = mask->get("bones");
		include_children = bool(mask->get("include_children"));
	}

	if (skeleton != nullptr)
	{
		for (const String &bone : bones)
			if (skeleton->find_bone(bone) < 0)
				UtilityFunctions::push_warning(vformat("Gesture \"%s\": the skeleton has no bone \"%s\".", label, bone));
		if (include_children)
			bones = add_child_bones(skeleton, bones);
	}

	bool animates_mask = false;
	for (int i = 0; i < animation->get_track_count() && !animates_mask; i++)
		animates_mask = bones.has(track_bone(animation, i));
	if (!animates_mask)
		UtilityFunctions::push_warning(vformat("Gesture \"%s\": the clip animates none of its mask's bones.", label));

	animation->set_meta(META_BONES, bones);
	animation->set_meta(META_MODE, int(get_option_value(OPTION_DEFAULT_MODE)));
	animation->set_meta(META_REF_FRAME, reference_frame);
}

void BG_GestureImportEditorPlugin::_enter_tree()
{
	import_plugin.instantiate();
	add_scene_post_import_plugin(import_plugin);
}

void BG_GestureImportEditorPlugin::_exit_tree()
{
	if (import_plugin.is_valid())
		remove_scene_post_import_plugin(import_plugin);
	import_plugin.unref();
}
