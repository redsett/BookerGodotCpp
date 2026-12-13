#include "bg_mesh_lods.hpp"

#include <godot_cpp/classes/importer_mesh.hpp>
#include <godot_cpp/classes/importer_mesh_instance3d.hpp>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>

namespace
{
struct Surface {
	Array arrays;
	Ref<Material> material;
	uint64_t format = 0;
	bool triangles = true;
	String name;
};

// A level's surfaces, with the transform that brings them into the base mesh's space.
struct Level {
	Vector<Surface> surfaces;
	Transform3D transform;
	float detail_size = 0.0f;
};

int64_t get_vertex_count(const Array &arrays)
{
	return PackedVector3Array(arrays[Mesh::ARRAY_VERTEX]).size();
}

PackedInt32Array get_indices(const Array &arrays)
{
	if (arrays[Mesh::ARRAY_INDEX].get_type() != Variant::NIL) {
		const PackedInt32Array indices = arrays[Mesh::ARRAY_INDEX];
		if (!indices.is_empty()) return indices;
	}
	PackedInt32Array indices;
	indices.resize(get_vertex_count(arrays));
	for (int64_t i = 0; i < indices.size(); i++) indices[i] = static_cast<int32_t>(i);
	return indices;
}

bool can_take_levels(const Surface &surface)
{
	if (!surface.triangles || surface.arrays.size() != Mesh::ARRAY_MAX) return false;
	for (const int array : { int(Mesh::ARRAY_CUSTOM0), int(Mesh::ARRAY_CUSTOM1), int(Mesh::ARRAY_CUSTOM2), int(Mesh::ARRAY_CUSTOM3), int(Mesh::ARRAY_BONES), int(Mesh::ARRAY_WEIGHTS) })
		if (surface.arrays[array].get_type() != Variant::NIL) return false;
	return true;
}

// Adds a level's values of one vertex attribute after the base's, or `missing` for each vertex when the level has none.
// An attribute the base lacks stays out.
template <typename TPacked, typename TValue>
void append_attribute(Array &base, const Array &level, int array, int64_t level_vertices, const TValue &missing)
{
	if (base[array].get_type() == Variant::NIL) return;
	TPacked values = base[array];
	if (level[array].get_type() != Variant::NIL) {
		values.append_array(TPacked(level[array]));
	} else {
		for (int64_t i = 0; i < level_vertices; i++) values.push_back(missing);
	}
	base[array] = values;
}

// Adds a level's vertices to the base surface's arrays and returns the level's triangles over them.
PackedInt32Array append_level(Array &base, const Array &level, const Transform3D &transform)
{
	const int64_t first = get_vertex_count(base);
	const int64_t count = get_vertex_count(level);

	PackedVector3Array vertices = base[Mesh::ARRAY_VERTEX];
	for (const Vector3 &v : PackedVector3Array(level[Mesh::ARRAY_VERTEX])) vertices.push_back(transform.xform(v));
	base[Mesh::ARRAY_VERTEX] = vertices;

	const Basis normal_basis = transform.basis.inverse().transposed();
	PackedVector3Array level_normals;
	if (level[Mesh::ARRAY_NORMAL].get_type() != Variant::NIL) {
		level_normals = level[Mesh::ARRAY_NORMAL];
		for (int64_t i = 0; i < level_normals.size(); i++) level_normals[i] = normal_basis.xform(level_normals[i]).normalized();
	} else {
		level_normals.resize(count);
		level_normals.fill(Vector3(0.0f, 1.0f, 0.0f));
	}
	if (base[Mesh::ARRAY_NORMAL].get_type() != Variant::NIL) {
		PackedVector3Array normals = base[Mesh::ARRAY_NORMAL];
		normals.append_array(level_normals);
		base[Mesh::ARRAY_NORMAL] = normals;
	}
	if (base[Mesh::ARRAY_TANGENT].get_type() != Variant::NIL) {
		PackedFloat32Array tangents = base[Mesh::ARRAY_TANGENT];
		const bool has_tangents = level[Mesh::ARRAY_TANGENT].get_type() != Variant::NIL;
		const PackedFloat32Array level_tangents = has_tangents ? PackedFloat32Array(level[Mesh::ARRAY_TANGENT]) : PackedFloat32Array();
		for (int64_t i = 0; i < count; i++) {
			const Vector3 tangent = has_tangents
					? transform.basis.xform(Vector3(level_tangents[i * 4], level_tangents[i * 4 + 1], level_tangents[i * 4 + 2])).normalized()
					: level_normals[i].get_any_perpendicular();
			tangents.push_back(tangent.x);
			tangents.push_back(tangent.y);
			tangents.push_back(tangent.z);
			tangents.push_back(has_tangents ? level_tangents[i * 4 + 3] : 1.0f);
		}
		base[Mesh::ARRAY_TANGENT] = tangents;
	}
	append_attribute<PackedColorArray>(base, level, Mesh::ARRAY_COLOR, count, Color(1.0f, 1.0f, 1.0f, 1.0f));
	append_attribute<PackedVector2Array>(base, level, Mesh::ARRAY_TEX_UV, count, Vector2());
	append_attribute<PackedVector2Array>(base, level, Mesh::ARRAY_TEX_UV2, count, Vector2());

	PackedInt32Array indices = get_indices(level);
	int32_t *index = indices.ptrw();
	const bool mirrored = transform.basis.determinant() < 0.0f;
	for (int64_t i = 0; i < indices.size(); i++) index[i] += static_cast<int32_t>(first);
	if (mirrored)
		for (int64_t t = 0; t + 2 < indices.size(); t += 3) std::swap(index[t + 1], index[t + 2]);
	return indices;
}

// The level's surface for a base surface: the first one left with its material, or its name when neither has one.
int find_surface(const Level &level, const Surface &surface, const Vector<bool> &used)
{
	for (int i = 0; i < level.surfaces.size(); i++) {
		if (used[i]) continue;
		const Surface &candidate = level.surfaces[i];
		if (candidate.material == surface.material) return i;
		if (candidate.material.is_valid() && surface.material.is_valid() && !surface.material->get_name().is_empty()
				&& candidate.material->get_name() == surface.material->get_name())
			return i;
	}
	return -1;
}

// Adds the levels to the surfaces. Returns each surface's LODs ({detail size: indices}), or an empty list with an error
// when a surface can't take them.
Vector<Dictionary> fold_levels(Vector<Surface> &surfaces, const Vector<Level> &levels, const String &mesh_name)
{
	for (const Surface &surface : surfaces)
		ERR_FAIL_COND_V_MSG(!can_take_levels(surface), Vector<Dictionary>(), vformat("%s: LOD levels need plain triangle surfaces (no bones or custom arrays).", mesh_name));

	Vector<Dictionary> lods;
	lods.resize(surfaces.size());
	for (int l = 0; l < levels.size(); l++) {
		const Level &level = levels[l];
		Vector<bool> used;
		used.resize(level.surfaces.size());
		used.fill(false);
		for (int s = 0; s < surfaces.size(); s++) {
			PackedInt32Array indices;
			const int match = find_surface(level, surfaces[s], used);
			if (match >= 0) {
				ERR_FAIL_COND_V_MSG(!can_take_levels(level.surfaces[match]), Vector<Dictionary>(), vformat("%s: level %d isn't made of plain triangle surfaces.", mesh_name, l + 1));
				used.write[match] = true;
				indices = append_level(surfaces.write[s].arrays, level.surfaces[match].arrays, level.transform);
			}
			// Left out on this level: one triangle of no size, since a LOD can't be empty.
			if (indices.is_empty()) indices.resize(3);
			lods.write[s][level.detail_size] = indices;
		}
		for (int i = 0; i < used.size(); i++)
			if (!used[i]) WARN_PRINT(vformat("%s: level %d's surface %d has a material the mesh doesn't, and is left out.", mesh_name, l + 1, i));
	}
	return lods;
}

// Fills in the default sizes and keeps them growing, as Godot needs.
void set_detail_sizes(Vector<Level> &levels, const PackedFloat32Array &sizes, float longest_side)
{
	float previous = 0.0f;
	for (int l = 0; l < levels.size(); l++) {
		float size = l < sizes.size() ? sizes[l] : 0.0f;
		if (size <= 0.0f) size = longest_side * BG_MeshLods::DEFAULT_DETAIL_SHARE * static_cast<float>(1 << l);
		size = MAX(size, MAX(previous * 1.01f, 0.00001f));
		levels.write[l].detail_size = size;
		previous = size;
	}
}

// Surfaces need their own index list before vertices are added after theirs, since a surface without one draws them all.
void index_surfaces(Vector<Surface> &surfaces)
{
	for (Surface &surface : surfaces)
		if (surface.triangles && surface.arrays.size() == Mesh::ARRAY_MAX) surface.arrays[Mesh::ARRAY_INDEX] = get_indices(surface.arrays);
}

float get_longest_side(const Vector<Surface> &surfaces)
{
	AABB bounds;
	bool any = false;
	for (const Surface &surface : surfaces) {
		for (const Vector3 &v : PackedVector3Array(surface.arrays[Mesh::ARRAY_VERTEX])) {
			if (any) bounds.expand_to(v);
			else bounds = AABB(v, Vector3());
			any = true;
		}
	}
	return bounds.get_longest_axis_size();
}

Vector<Surface> read_surfaces(const Ref<ArrayMesh> &mesh)
{
	Vector<Surface> surfaces;
	for (int s = 0; s < mesh->get_surface_count(); s++) {
		Surface surface;
		surface.arrays = mesh->surface_get_arrays(s);
		surface.material = mesh->surface_get_material(s);
		surface.format = mesh->surface_get_format(s);
		surface.triangles = mesh->surface_get_primitive_type(s) == Mesh::PRIMITIVE_TRIANGLES;
		surface.name = mesh->surface_get_name(s);
		surfaces.push_back(surface);
	}
	return surfaces;
}

Vector<Surface> read_surfaces(const Ref<ImporterMesh> &mesh)
{
	Vector<Surface> surfaces;
	for (int s = 0; s < mesh->get_surface_count(); s++) {
		Surface surface;
		surface.arrays = mesh->get_surface_arrays(s);
		surface.material = mesh->get_surface_material(s);
		surface.format = mesh->get_surface_format(s);
		surface.triangles = mesh->get_surface_primitive_type(s) == Mesh::PRIMITIVE_TRIANGLES;
		surface.name = mesh->get_surface_name(s);
		surfaces.push_back(surface);
	}
	return surfaces;
}

// Splits <name>_lod<n> into the name and n. 0 when it isn't one.
int read_level_name(const String &node_name, String &base_name)
{
	const int at = node_name.rfind(BG_MeshLodsImport::SUFFIX);
	if (at <= 0) return 0;
	const String number = node_name.substr(at + String(BG_MeshLodsImport::SUFFIX).length());
	if (!number.is_valid_int()) return 0;
	base_name = node_name.substr(0, at);
	return static_cast<int>(number.to_int());
}
} // namespace

////
//// BG_MeshLods
////
void BG_MeshLods::_bind_methods()
{
	ClassDB::bind_static_method("BG_MeshLods", D_METHOD("add_levels", "mesh", "levels", "detail_sizes"), &BG_MeshLods::add_levels, DEFVAL(PackedFloat32Array()));
}

Ref<ArrayMesh> BG_MeshLods::add_levels(const Ref<ArrayMesh> &p_mesh, const TypedArray<ArrayMesh> &p_levels, const PackedFloat32Array &p_detail_sizes)
{
	ERR_FAIL_COND_V(p_mesh.is_null(), Ref<ArrayMesh>());
	ERR_FAIL_COND_V_MSG(p_mesh->get_blend_shape_count() > 0, Ref<ArrayMesh>(), "LOD levels can't be added to a mesh with blend shapes.");
	Vector<Surface> surfaces = read_surfaces(p_mesh);
	Vector<Level> levels;
	for (int l = 0; l < p_levels.size(); l++) {
		const Ref<ArrayMesh> mesh = p_levels[l];
		ERR_FAIL_COND_V(mesh.is_null(), Ref<ArrayMesh>());
		Level level;
		level.surfaces = read_surfaces(mesh);
		levels.push_back(level);
	}
	set_detail_sizes(levels, p_detail_sizes, get_longest_side(surfaces));
	index_surfaces(surfaces);
	const Vector<Dictionary> lods = fold_levels(surfaces, levels, p_mesh->get_name());
	if (lods.size() != surfaces.size()) return Ref<ArrayMesh>();

	Ref<ArrayMesh> result;
	result.instantiate();
	result->set_name(p_mesh->get_name());
	for (int s = 0; s < surfaces.size(); s++) {
		const Surface &surface = surfaces[s];
		result->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface.arrays, TypedArray<Array>(), lods[s], BitField<Mesh::ArrayFormat>(surface.format & Mesh::ARRAY_FLAG_COMPRESS_ATTRIBUTES));
		result->surface_set_material(s, surface.material);
		result->surface_set_name(s, surface.name);
	}
	return result;
}

////
//// BG_MeshLodsImport
////
void BG_MeshLodsImport::_get_import_options(const String &p_path)
{
	add_import_option_advanced(Variant::BOOL, OPTION, false);
	add_import_option_advanced(Variant::PACKED_FLOAT32_ARRAY, SIZES_OPTION, PackedFloat32Array());
}

void BG_MeshLodsImport::_pre_process(Node *p_scene)
{
	if (!bool(get_option_value(OPTION)))
		return;
	if (bool(get_option_value("meshes/generate_lods")))
		WARN_PRINT("Booker > Lod Meshes is on with Generate LODs, which replaces the levels with automatic ones. Turn Generate LODs off.");
	const PackedFloat32Array sizes = get_option_value(SIZES_OPTION);

	const TypedArray<Node> nodes = p_scene->find_children("*", "ImporterMeshInstance3D", true, false);
	Vector<Node *> folded_nodes; // Freed once the loop is through with `nodes`.
	for (int i = 0; i < nodes.size(); i++) {
		ImporterMeshInstance3D *node = Object::cast_to<ImporterMeshInstance3D>(nodes[i]);
		String unused;
		if (node == nullptr || node->get_mesh().is_null() || read_level_name(node->get_name(), unused) > 0) continue;

		// Its levels, by number, next to it.
		Vector<ImporterMeshInstance3D *> level_nodes;
		const Node *parent = node->get_parent();
		if (parent == nullptr) continue;
		for (int c = 0; c < parent->get_child_count(); c++) {
			ImporterMeshInstance3D *sibling = Object::cast_to<ImporterMeshInstance3D>(parent->get_child(c));
			String base_name;
			if (sibling == nullptr || sibling->get_mesh().is_null()) continue;
			const int number = read_level_name(sibling->get_name(), base_name);
			if (number <= 0 || base_name != String(node->get_name())) continue;
			while (level_nodes.size() < number) level_nodes.push_back(nullptr);
			level_nodes.write[number - 1] = sibling;
		}
		if (level_nodes.is_empty()) continue;

		const Ref<ImporterMesh> mesh = node->get_mesh();
		if (mesh->get_blend_shape_count() > 0 || node->get_skin().is_valid()) {
			ERR_PRINT(vformat("%s: LOD levels can't be added to a mesh with blend shapes or a skin.", node->get_name()));
			continue;
		}
		Vector<Surface> surfaces = read_surfaces(mesh);
		Vector<Level> levels;
		for (ImporterMeshInstance3D *level_node : level_nodes) {
			if (level_node == nullptr) {
				ERR_PRINT(vformat("%s: a LOD level is missing (they're numbered from 1).", node->get_name()));
				break;
			}
			Level level;
			level.surfaces = read_surfaces(Ref<ImporterMesh>(level_node->get_mesh()));
			level.transform = node->get_transform().affine_inverse() * level_node->get_transform();
			levels.push_back(level);
		}
		if (levels.size() != level_nodes.size()) continue;
		set_detail_sizes(levels, sizes, get_longest_side(surfaces));
		index_surfaces(surfaces);
		const Vector<Dictionary> lods = fold_levels(surfaces, levels, node->get_name());
		if (lods.size() != surfaces.size()) continue;

		Ref<ImporterMesh> folded;
		folded.instantiate();
		folded->set_name(mesh->get_name());
		folded->set_lightmap_size_hint(mesh->get_lightmap_size_hint());
		for (int s = 0; s < surfaces.size(); s++)
			folded->add_surface(Mesh::PRIMITIVE_TRIANGLES, surfaces[s].arrays, TypedArray<Array>(), lods[s], surfaces[s].material, surfaces[s].name, surfaces[s].format & uint64_t(Mesh::ARRAY_FLAG_COMPRESS_ATTRIBUTES));
		node->set_mesh(folded);
		for (ImporterMeshInstance3D *level_node : level_nodes) folded_nodes.push_back(level_node);
		UtilityFunctions::print("Added ", levels.size(), " LOD levels to ", node->get_name(), ".");
	}

	for (Node *folded_node : folded_nodes) {
		folded_node->get_parent()->remove_child(folded_node);
		memdelete(folded_node);
	}

	const TypedArray<Node> left = p_scene->find_children("*", "ImporterMeshInstance3D", true, false);
	for (int i = 0; i < left.size(); i++) {
		const Node *node = Object::cast_to<Node>(left[i]);
		String base_name;
		if (node != nullptr && read_level_name(node->get_name(), base_name) > 0)
			WARN_PRINT(vformat("%s is named like a LOD level but wasn't added to a mesh named %s.", node->get_name(), base_name));
	}
}

////
//// BG_MeshLodsEditorPlugin
////
void BG_MeshLodsEditorPlugin::_enter_tree()
{
	import_plugin.instantiate();
	add_scene_post_import_plugin(import_plugin);
}

void BG_MeshLodsEditorPlugin::_exit_tree()
{
	if (import_plugin.is_valid())
		remove_scene_post_import_plugin(import_plugin);
	import_plugin.unref();
}
