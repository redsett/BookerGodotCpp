#pragma once

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/editor_plugin.hpp>
#include <godot_cpp/classes/editor_scene_post_import_plugin.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

using namespace godot;

// Hand-made levels of detail as Godot's own mesh LODs, which every mesh node (MultiMeshes and shadows too) switches by
// itself: a level shows once the detail it loses, in meters (its detail size), is smaller than a pixel on screen
// (Viewport.mesh_lod_threshold pixels). Godot can make levels automatically, but ruins meshes of loose pieces such as
// leaves; these come from meshes made for it.
//
// A level's surfaces go to the mesh's surfaces with the same material. A surface the level leaves out disappears on
// that level, and vertex attributes it lacks are filled with zeros (white for colors).
class BG_MeshLods : public Object
{
	GDCLASS(BG_MeshLods, Object);

protected:
	static void _bind_methods();

public:
	// Each level loses detail this big by default, times the mesh's longest side, doubled on every level after the first.
	static constexpr float DEFAULT_DETAIL_SHARE = 0.01f;

	// A copy of a mesh made in code with levels added, from the most to the least detailed (their own LODs and the mesh's
	// are dropped). p_detail_sizes: one per level; missing ones are the default. Null when a surface can't take levels
	// (blend shapes, bones, custom arrays, not triangles).
	static Ref<ArrayMesh> add_levels(const Ref<ArrayMesh> &p_mesh, const TypedArray<ArrayMesh> &p_levels, const PackedFloat32Array &p_detail_sizes);
};

// A 3D scene import option ("booker/lod_meshes", off by default): meshes named <name>_lod1, <name>_lod2, ... next to a
// mesh <name> become its levels (BG_MeshLods) and leave the scene. "booker/lod_detail_sizes" holds the levels' detail
// sizes in meters (empty: the defaults). "Generate LODs" has to be off, or the importer replaces them.
class BG_MeshLodsImport : public EditorScenePostImportPlugin
{
	GDCLASS(BG_MeshLodsImport, EditorScenePostImportPlugin);

protected:
	static void _bind_methods() {}

public:
	static constexpr const char *OPTION = "booker/lod_meshes";
	static constexpr const char *SIZES_OPTION = "booker/lod_detail_sizes";
	static constexpr const char *SUFFIX = "_lod";

	void _get_import_options(const String &p_path) override;
	void _pre_process(Node *p_scene) override;
};

// Adds BG_MeshLodsImport to the editor's scene importer.
class BG_MeshLodsEditorPlugin : public EditorPlugin
{
	GDCLASS(BG_MeshLodsEditorPlugin, EditorPlugin);

	Ref<BG_MeshLodsImport> import_plugin;

protected:
	static void _bind_methods() {}

public:
	void _enter_tree() override;
	void _exit_tree() override;
};
