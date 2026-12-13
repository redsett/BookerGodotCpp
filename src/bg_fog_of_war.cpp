#include "bg_fog_of_war.hpp"

#include "bg_booker_data_base.hpp"

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace
{
uint64_t pack_cube(int q, int r)
{
	return (static_cast<uint64_t>(static_cast<uint32_t>(q)) << 32) | static_cast<uint32_t>(r);
}

void offset_to_cube(const Vector2i &qr, int offset_type, int &q, int &r)
{
	q = qr.x;
	r = qr.y;
	switch (offset_type) {
		case BG_HexGrid::ODD_R: r = qr.y - (qr.x - (qr.x & 1)) / 2; break;
		case BG_HexGrid::EVEN_R: r = qr.y - (qr.x + (qr.x & 1)) / 2; break;
		case BG_HexGrid::ODD_Q: q = qr.x - (qr.y - (qr.y & 1)) / 2; break;
		case BG_HexGrid::EVEN_Q: q = qr.x - (qr.y + (qr.y & 1)) / 2; break;
		default: break;
	}
}

int cube_distance(int aq, int ar, int bq, int br)
{
	const int dq = aq - bq;
	const int dr = ar - br;
	return (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
}

// The cell a fractional cube point is in.
void cube_round(const Vector3 &p, int &q, int &r)
{
	q = static_cast<int>(std::round(p.x));
	r = static_cast<int>(std::round(p.y));
	const int s = static_cast<int>(std::round(p.z));
	const double dq = std::abs(static_cast<double>(q) - p.x);
	const double dr = std::abs(static_cast<double>(r) - p.y);
	const double ds = std::abs(static_cast<double>(s) - p.z);
	if (dq > dr && dq > ds)
		q = -r - s;
	else if (dr > ds)
		r = -q - s;
}

// What a visual asset means for the fog, the same for every cell showing it.
struct AssetTraits {
	bool wall = false;
	bool bush = false;
	bool town = false;
};

AssetTraits read_asset_traits(const StringName &bb_id, const Ref<BG_HexVisualAssetData> &asset)
{
	AssetTraits result;
	const StringName dyn_id = asset->get_hex_type_dyn();
	int hex_type = asset->get_hex_type();
	const BG_Booker_DB *db = BG_Booker_DB::get_singleton();
	const BG_BattleBoard_HexTypeDetails *type = nullptr;
	if (db != nullptr && !bb_id.is_empty()) {
		if (!dyn_id.is_empty()) {
			type = db->get_battle_board_hex_type_by_id(bb_id, dyn_id);
			if (type != nullptr) hex_type = type->get_hex_type();
		} else {
			const TypedArray<BG_BattleBoard_HexTypeDetails> types = db->get_battle_board_hex_types_by_type(bb_id, hex_type, false);
			if (!types.is_empty()) type = Object::cast_to<BG_BattleBoard_HexTypeDetails>(types[0]);
		}
	}
	result.wall = hex_type == BG_HexVisualAssetData::WALL;
	result.town = hex_type == BG_HexVisualAssetData::CITY || hex_type == BG_HexVisualAssetData::TOWN;
	if (type != nullptr) {
		const TypedArray<BG_BattleBoard_HexTypeVisualDetails> visuals = type->get_visuals();
		if (!visuals.is_empty()) {
			const int64_t pick = asset->get_seed() % visuals.size();
			const BG_BattleBoard_HexTypeVisualDetails *visual = Object::cast_to<BG_BattleBoard_HexTypeVisualDetails>(visuals[pick]);
			if (visual != nullptr)
				result.bush = visual->get_combat_environment_id() == StringName("forest") || String(visual->get_model_scene_path()).contains("bush");
		}
	}
	return result;
}
} // namespace

////
//// BG_FogOfWarCells
////
void BG_FogOfWarCells::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("set_cells_from_grid", "grid", "bb_id", "offset_type"), &BG_FogOfWarCells::set_cells_from_grid);
	ClassDB::bind_method(D_METHOD("set_cells", "qrs", "walls", "bushes", "offset_type"), &BG_FogOfWarCells::set_cells);
	ClassDB::bind_method(D_METHOD("get_town_qrs"), &BG_FogOfWarCells::get_town_qrs);
	ClassDB::bind_method(D_METHOD("update", "sources", "vision_range", "revealed", "explored"), &BG_FogOfWarCells::update);
	ClassDB::bind_method(D_METHOD("turn_off"), &BG_FogOfWarCells::turn_off);
	ClassDB::bind_method(D_METHOD("get_state", "qr"), &BG_FogOfWarCells::get_state);
	ClassDB::bind_method(D_METHOD("get_states"), &BG_FogOfWarCells::get_states);
}

void BG_FogOfWarCells::set_cells_from_grid(BG_HexGrid *p_grid, const StringName &p_bb_id, int p_offset_type)
{
	ERR_FAIL_NULL(p_grid);
	// Boards repeat a few assets over thousands of cells, and looking one up in Booker_DB is slow. The key is the type
	// and the seed, under the dynamic type's id.
	HashMap<StringName, HashMap<uint64_t, AssetTraits>> traits_by_asset;
	std::vector<Cell> next;
	next.reserve(p_grid->grid_map.size());
	const StringName forest("forest");
	for (const KeyValue<Vector2i, Ref<BG_Hex>> &pair : p_grid->grid_map) {
		const Ref<BG_Hex> &hex = pair.value;
		if (hex.is_null() || hex->get_empty()) continue;
		Cell cell;
		cell.qr = pair.key;
		cell.wall = hex->get_is_forced_wall();
		const HashMap<Vector2i, Ref<BG_HexVisualData>>::ConstIterator found = p_grid->base_grid_visual_data.find(pair.key);
		if (found && found->value.is_valid()) {
			const Ref<BG_HexVisualData> &data = found->value;
			cell.bush = data->get_terrain_id() == forest;
			const TypedArray<BG_HexVisualAssetData> assets = data->get_hex_asset_datas();
			for (int i = 0; i < assets.size(); i++) {
				const Ref<BG_HexVisualAssetData> asset = assets[i];
				if (asset.is_null()) continue;
				HashMap<uint64_t, AssetTraits> &by_type_and_seed = traits_by_asset[asset->get_hex_type_dyn()];
				const uint64_t key = (static_cast<uint64_t>(asset->get_hex_type()) << 32) | static_cast<uint32_t>(asset->get_seed());
				if (!by_type_and_seed.has(key)) by_type_and_seed.insert(key, read_asset_traits(p_bb_id, asset));
				const AssetTraits &traits = by_type_and_seed[key];
				cell.wall = cell.wall || traits.wall;
				cell.bush = cell.bush || traits.bush;
				cell.town = cell.town || traits.town;
			}
		}
		next.push_back(cell);
	}
	_replace_cells(next, p_offset_type);
}

void BG_FogOfWarCells::set_cells(const TypedArray<Vector2i> &p_qrs, const TypedArray<Vector2i> &p_walls, const TypedArray<Vector2i> &p_bushes, int p_offset_type)
{
	std::vector<Cell> next(p_qrs.size());
	for (int i = 0; i < p_qrs.size(); i++) next[i].qr = p_qrs[i];
	_replace_cells(next, p_offset_type);
	for (int i = 0; i < p_walls.size(); i++) {
		const int at = _find(p_walls[i]);
		if (at >= 0) cells[at].wall = true;
	}
	for (int i = 0; i < p_bushes.size(); i++) {
		const int at = _find(p_bushes[i]);
		if (at >= 0) cells[at].bush = true;
	}
}

void BG_FogOfWarCells::_replace_cells(std::vector<Cell> &p_cells, int p_offset_type)
{
	std::vector<uint8_t> next_states(p_cells.size(), UNEXPLORED);
	bool same = p_cells.size() == cells.size();
	for (size_t i = 0; i < p_cells.size(); i++) {
		const int old = _find(p_cells[i].qr);
		if (old >= 0) next_states[i] = states[old];
		else same = false;
	}
	if (!same) cells_changed = true;
	offset_type = p_offset_type;
	cells = std::move(p_cells);
	states = std::move(next_states);
	index_by_cube.clear();
	index_by_cube.reserve(cells.size());
	for (size_t i = 0; i < cells.size(); i++) {
		offset_to_cube(cells[i].qr, offset_type, cells[i].q, cells[i].r);
		index_by_cube[pack_cube(cells[i].q, cells[i].r)] = static_cast<int>(i);
	}
}

TypedArray<Vector2i> BG_FogOfWarCells::get_town_qrs() const
{
	TypedArray<Vector2i> result;
	for (const Cell &cell : cells)
		if (cell.town) result.append(cell.qr);
	return result;
}

int BG_FogOfWarCells::_find(const Vector2i &p_qr) const
{
	int q = 0;
	int r = 0;
	offset_to_cube(p_qr, offset_type, q, r);
	const auto found = index_by_cube.find(pack_cube(q, r));
	return found != index_by_cube.end() ? found->second : -1;
}

bool BG_FogOfWarCells::_is_wall(int p_q, int p_r) const
{
	const auto found = index_by_cube.find(pack_cube(p_q, p_r));
	return found != index_by_cube.end() && cells[found->second].wall;
}

// Whether no wall is between a cube point and a cell. A ray along the seam of two cells is sampled a little to each side
// of it, and only blocked when both are walls.
bool BG_FogOfWarCells::_has_line_of_sight(int p_from_q, int p_from_r, const Cell &p_to, int p_distance) const
{
	// In cube coordinates (they sum to 0), uneven so no ray stays on a seam.
	const Vector3 nudge_a(1e-5f, 2e-5f, -3e-5f);
	const Vector3 nudge_b(-1e-5f, -2e-5f, 3e-5f);
	const Vector3 from(p_from_q, p_from_r, -p_from_q - p_from_r);
	const Vector3 to(p_to.q, p_to.r, -p_to.q - p_to.r);
	for (int step = 1; step < p_distance; step++) {
		const Vector3 at = from.lerp(to, static_cast<real_t>(static_cast<double>(step) / p_distance));
		int aq = 0;
		int ar = 0;
		int bq = 0;
		int br = 0;
		cube_round(at + nudge_a, aq, ar);
		cube_round(at + nudge_b, bq, br);
		if (_is_wall(aq, ar) && ((aq == bq && ar == br) || _is_wall(bq, br))) return false;
	}
	return true;
}

bool BG_FogOfWarCells::update(const TypedArray<Vector2i> &p_sources, int p_vision_range, const Dictionary &p_revealed, Dictionary p_explored)
{
	const size_t count = cells.size();
	std::vector<uint8_t> next(count, p_vision_range > 0 ? UNEXPLORED : VISIBLE);
	if (p_vision_range > 0) {
		std::vector<uint8_t> was_explored(count, 0);
		const Array explored_qrs = p_explored.keys();
		for (int i = 0; i < explored_qrs.size(); i++) {
			const int at = _find(explored_qrs[i]);
			if (at < 0) continue;
			next[at] = EXPLORED;
			was_explored[at] = 1;
		}
		const Array revealed_qrs = p_revealed.keys();
		for (int i = 0; i < revealed_qrs.size(); i++) {
			const int at = _find(revealed_qrs[i]);
			if (at >= 0) next[at] = VISIBLE;
		}
		// Only the cells in range of a source are looked at, so a bigger board doesn't cost more here.
		for (int i = 0; i < p_sources.size(); i++) {
			int source_q = 0;
			int source_r = 0;
			offset_to_cube(p_sources[i], offset_type, source_q, source_r);
			for (int dq = -p_vision_range; dq <= p_vision_range; dq++) {
				const int first = std::max(-p_vision_range, -dq - p_vision_range);
				const int last = std::min(p_vision_range, -dq + p_vision_range);
				for (int dr = first; dr <= last; dr++) {
					const auto found = index_by_cube.find(pack_cube(source_q + dq, source_r + dr));
					if (found == index_by_cube.end() || next[found->second] == VISIBLE) continue;
					const Cell &cell = cells[found->second];
					const int distance = cube_distance(source_q, source_r, cell.q, cell.r);
					if (distance > 1 && !_has_line_of_sight(source_q, source_r, cell, distance)) continue;
					next[found->second] = cell.bush && distance > 1 ? EXPLORED : VISIBLE;
				}
			}
		}
		for (size_t i = 0; i < count; i++)
			if (next[i] != UNEXPLORED && !was_explored[i]) p_explored[cells[i].qr] = true;
	}
	const bool changed = !on || cells_changed || next != states;
	states = std::move(next);
	on = true;
	cells_changed = false;
	return changed;
}

bool BG_FogOfWarCells::turn_off()
{
	const bool was_on = on;
	on = false;
	return was_on;
}

int BG_FogOfWarCells::get_state(const Vector2i &p_qr) const
{
	const int at = _find(p_qr);
	return at >= 0 ? states[at] : UNEXPLORED;
}

Dictionary BG_FogOfWarCells::get_states() const
{
	Dictionary result;
	for (size_t i = 0; i < cells.size(); i++) result[cells[i].qr] = static_cast<int>(states[i]);
	return result;
}

BG_FogOfWarCells::State BG_FogOfWarCells::get_shown_state(const Vector2i &p_qr) const
{
	return on ? static_cast<State>(get_state(p_qr)) : VISIBLE;
}

////
//// BG_FogOfWarMap
////
void BG_FogOfWarMap::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("setup", "qrs", "origin", "size"), &BG_FogOfWarMap::setup);
	ClassDB::bind_method(D_METHOD("set_targets", "cells"), &BG_FogOfWarMap::set_targets);
	ClassDB::bind_method(D_METHOD("advance", "step"), &BG_FogOfWarMap::advance);
	ClassDB::bind_method(D_METHOD("get_data"), &BG_FogOfWarMap::get_data);
}

void BG_FogOfWarMap::setup(const TypedArray<Vector2i> &p_qrs, const Vector2i &p_origin, const Vector2i &p_size)
{
	constexpr int BYTES_PER_PIXEL = 3;
	pixels.clear();
	data = PackedByteArray();
	if (p_size.x <= 0 || p_size.y <= 0) return;
	data.resize(static_cast<int64_t>(p_size.x) * p_size.y * BYTES_PER_PIXEL);
	data.fill(0);
	pixels.reserve(p_qrs.size());
	uint8_t *bytes = data.ptrw();
	for (int i = 0; i < p_qrs.size(); i++) {
		Pixel pixel;
		pixel.qr = p_qrs[i];
		const int x = pixel.qr.y - p_origin.x;
		const int y = pixel.qr.x - p_origin.y;
		if (x < 0 || y < 0 || x >= p_size.x || y >= p_size.y) continue;
		pixel.offset = (static_cast<int64_t>(y) * p_size.x + x) * BYTES_PER_PIXEL;
		bytes[pixel.offset + 2] = 255; // Blue marks the pixels that are cells.
		pixels.push_back(pixel);
	}
}

bool BG_FogOfWarMap::set_targets(const Ref<BG_FogOfWarCells> &p_cells)
{
	bool changes = false;
	for (Pixel &pixel : pixels) {
		const BG_FogOfWarCells::State state = p_cells.is_valid() ? p_cells->get_shown_state(pixel.qr) : BG_FogOfWarCells::VISIBLE;
		pixel.target_visible = state == BG_FogOfWarCells::VISIBLE ? 1.0f : 0.0f;
		pixel.target_explored = state == BG_FogOfWarCells::UNEXPLORED ? 0.0f : 1.0f;
		changes = changes || pixel.visible != pixel.target_visible || pixel.explored != pixel.target_explored;
	}
	return changes;
}

bool BG_FogOfWarMap::advance(float p_step)
{
	bool further = false;
	uint8_t *bytes = data.ptrw();
	for (Pixel &pixel : pixels) {
		if (pixel.visible == pixel.target_visible && pixel.explored == pixel.target_explored) continue;
		pixel.visible = Math::move_toward(pixel.visible, pixel.target_visible, p_step);
		pixel.explored = Math::move_toward(pixel.explored, pixel.target_explored, p_step);
		bytes[pixel.offset] = static_cast<uint8_t>(pixel.visible * 255.0f);
		bytes[pixel.offset + 1] = static_cast<uint8_t>(pixel.explored * 255.0f);
		further = further || pixel.visible != pixel.target_visible || pixel.explored != pixel.target_explored;
	}
	return further;
}
