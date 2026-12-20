#pragma once

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

using namespace godot;

// Native builders for the 3D battle board's scatter pool/instances (BG_BattleBoard3DScatter) and rim/interior cliff
// skirt mesh (BG_BattleBoard3DSkirt), and the split of a board-wide mesh into chunks (BG_BattleBoard3DChunkedMesh).
// Keeps the per-cell and per-point inner loops out of GDScript.
class BG_BattleBoard3DBuilder : public Object
{
	GDCLASS(BG_BattleBoard3DBuilder, Object);

protected:
	static void _bind_methods();

public:
	static Dictionary build_scatter_pool(
		const TypedArray<Vector2i> &p_cell_qrs,
		const PackedColorArray &p_cell_grounds,
		const PackedByteArray &p_cell_flags,
		const PackedFloat32Array &p_cell_elevations,
		const PackedVector2Array &p_pattern,
		const PackedByteArray &p_noise_bytes,
		int p_noise_w,
		int p_noise_h,
		const Dictionary &p_params);

	static Dictionary build_scatter_instances(
		const PackedInt32Array &p_point_cell,
		const PackedFloat32Array &p_point_x,
		const PackedFloat32Array &p_point_z,
		const PackedFloat32Array &p_point_center,
		const PackedInt32Array &p_point_flags,
		const PackedFloat32Array &p_point_border,
		const PackedColorArray &p_point_color,
		const PackedFloat32Array &p_point_y,
		const PackedVector3Array &p_point_normal,
		const PackedFloat32Array &p_point_pick,
		const PackedFloat32Array &p_point_turn,
		const PackedFloat32Array &p_point_size,
		const PackedFloat32Array &p_point_dim,
		const PackedByteArray &p_cell_out,
		const PackedByteArray &p_cell_relief,
		const PackedFloat32Array &p_cell_mults,
		const PackedInt32Array &p_cell_chunk_x,
		const PackedInt32Array &p_cell_chunk_z,
		const PackedFloat32Array &p_rates,
		const PackedInt32Array &p_e_layers,
		const PackedFloat32Array &p_e_border_keep,
		const PackedFloat32Array &p_e_scale_min,
		const PackedFloat32Array &p_e_scale_max,
		const PackedByteArray &p_e_tall,
		const PackedByteArray &p_e_follow_slope,
		const Dictionary &p_params);

	static Dictionary build_skirt_mesh(
		const TypedArray<Vector2i> &p_cell_qrs,
		const PackedColorArray &p_cell_grounds,
		const PackedFloat32Array &p_cell_elevations,
		const PackedByteArray &p_cell_flags,
		const PackedInt32Array &p_cell_ramps,
		const Dictionary &p_params);

	// The rock massifs for a board's rock cells (bg_battle_board_3d_rocks.cpp). p_cell_flags: bit 1 out of bounds, bit 2
	// only counted as rock (a closed cracked wall); p_params: parity, oob_dim. Returns {"surface": Mesh.ArrayType arrays,
	// "tuft_xforms": Array of Transform3D, "tuft_colors": PackedColorArray}, or an empty Dictionary when there's no rock.
	static Dictionary build_rock_mesh(
		const TypedArray<Vector2i> &p_cell_qrs,
		const PackedFloat32Array &p_cell_elevations,
		const PackedByteArray &p_cell_flags,
		const Dictionary &p_params);

	// Splits an indexed triangle surface (Mesh.ArrayType arrays: vertices, normals, colors, UVs, UV2s, indices) into
	// {Vector2i chunk: surface arrays}. A triangle goes to the chunk its middle is in (x, z over p_chunk_size, floored)
	// and isn't cut, so the chunks together draw exactly the same triangles.
	static Dictionary split_surface(const Array &p_arrays, const Vector2 &p_chunk_size);

	// What the ground shader's nearest-cell search may use around each cell, so it needn't read every candidate: the bytes
	// of an RGBA8 texture two pixels wide per cell of the terrain map. Each pixel is 32 bits, bit (dy + 2) * 5 + (dx + 2)
	// for the cell dx columns and dy rows away: in the first the cells on this cell's level, in the second the ones whose
	// ground isn't paved. p_masks and p_map are the cell masks' and the terrain map's RGBA8 bytes
	// (BG_BattleBoard3D._build_cell_masks, _build_terrain_map), p_size their size.
	static PackedByteArray build_cell_reach(const PackedByteArray &p_masks, const PackedByteArray &p_map, const Vector2i &p_size, const PackedInt32Array &p_paved_layers);
};
