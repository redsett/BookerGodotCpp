#pragma once

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

using namespace godot;

// What the game map's nodes measure over the whole map, fast enough to follow edits in the editor. Points are world x and
// z; a map picture covers p_map_size meters around the world's middle.
class BG_GameMapMeasure : public Object
{
	GDCLASS(BG_GameMapMeasure, Object);

protected:
	static void _bind_methods();

public:
	// A picture (RGBH) of distances in meters, which game_map_paint.gdshaderinc reads:
	//   r: to the shoreline, above 0 on water, below 0 on land and shore models. Models count as p_model_inset farther
	//      away than land, for thinner foam.
	//   g: to the nearest road's middle
	//   b: past the closed line p_edge, below 0 inside it
	// p_ground and p_models are triangle corners.
	static Ref<Image> measure_distances(
		const PackedVector3Array &p_ground,
		const PackedVector3Array &p_models,
		const TypedArray<PackedVector2Array> &p_roads,
		const PackedVector2Array &p_edge,
		float p_sea_level,
		float p_model_inset,
		float p_map_size,
		int p_resolution);

	// Where cloud banks stand outside the closed line p_edge: x, z, size and meters past the edge, for each one. They cover
	// from p_reach.x to p_reach.y meters past it, but no more than p_reach_south to the south. Sizes go from p_near_size
	// (smallest, largest) at the edge to p_far_size 60 m past it. p_spacing: how far apart, as a share of two banks'
	// sizes together.
	static PackedFloat32Array place_banks(
		const PackedVector2Array &p_edge,
		int64_t p_seed,
		const Vector2 &p_reach,
		float p_reach_south,
		const Vector2 &p_near_size,
		const Vector2 &p_far_size,
		float p_spacing);
};
