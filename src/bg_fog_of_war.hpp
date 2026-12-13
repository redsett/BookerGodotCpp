#pragma once

#include "bg_hex_grid.hpp"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

using namespace godot;

// The fog of war state of every cell of one battle board: what blocks sight, and what the vision sources see and have
// seen. BG_BattleBoardFog.gd owns one and decides who the sources are, the vision range and what is saved.
class BG_FogOfWarCells : public RefCounted
{
	GDCLASS(BG_FogOfWarCells, RefCounted);

protected:
	static void _bind_methods();

public:
	// Kept equal to BG_BattleBoardFog.State.
	enum State : uint8_t {
		UNEXPLORED = 0,
		EXPLORED = 1,
		VISIBLE = 2,
	};

	// Reads the cells (all but the empty ones) and the layout's walls, bushes, cities and towns from a board's grid.
	// p_bb_id is the Battle_Boards row whose hex types give the visuals. Cells that were there before keep their state
	// until the next update.
	void set_cells_from_grid(BG_HexGrid *p_grid, const StringName &p_bb_id, int p_offset_type);
	// The same from plain lists of cells.
	void set_cells(const TypedArray<Vector2i> &p_qrs, const TypedArray<Vector2i> &p_walls, const TypedArray<Vector2i> &p_bushes, int p_offset_type);
	// The layout's city and town cells (set_cells_from_grid finds them).
	TypedArray<Vector2i> get_town_qrs() const;

	// Works out every cell's state from the vision sources. p_revealed: cells shown whoever sees them ({qr: anything}).
	// p_explored ({qr: true}) says which cells were seen before, and gets the ones seen now. Returns whether any state
	// changed.
	bool update(const TypedArray<Vector2i> &p_sources, int p_vision_range, const Dictionary &p_revealed, Dictionary p_explored);
	// Turns the fog off: every cell shows until the next update. Returns whether it was on.
	bool turn_off();

	// Unexplored for a cell that isn't on the board.
	int get_state(const Vector2i &p_qr) const;
	// {qr: state} of every cell.
	Dictionary get_states() const;
	// What a cell looks like: visible while the fog is off.
	State get_shown_state(const Vector2i &p_qr) const;

private:
	struct Cell {
		Vector2i qr;
		int q = 0; // Cube coordinates; s is -q - r.
		int r = 0;
		bool wall = false;
		bool bush = false;
		bool town = false;
	};

	std::vector<Cell> cells;
	std::vector<uint8_t> states;
	std::unordered_map<uint64_t, int> index_by_cube;
	int offset_type = BG_HexGrid::EVEN_R;
	bool on = false;
	bool cells_changed = false; // Cells came or went since the last update.

	void _replace_cells(std::vector<Cell> &p_cells, int p_offset_type);
	int _find(const Vector2i &p_qr) const;
	bool _is_wall(int p_q, int p_r) const;
	bool _has_line_of_sight(int p_from_q, int p_from_r, const Cell &p_to, int p_distance) const;
};

// The picture of a board's fog for board_fog.gdshader: an RGB8 texture's bytes with one pixel per cell (x = qr.y,
// y = qr.x, from an origin), red for how visible and green for how explored it is, fading to what BG_FogOfWarCells says.
class BG_FogOfWarMap : public RefCounted
{
	GDCLASS(BG_FogOfWarMap, RefCounted);

protected:
	static void _bind_methods();

public:
	// Every cell starts unexplored. p_origin and p_size are in pixels.
	void setup(const TypedArray<Vector2i> &p_qrs, const Vector2i &p_origin, const Vector2i &p_size);
	// Takes the states to fade to. Returns whether any cell has to change.
	bool set_targets(const Ref<BG_FogOfWarCells> &p_cells);
	// Moves every cell up to p_step (0 to 1) toward its target. Returns whether any has further to go.
	bool advance(float p_step);
	PackedByteArray get_data() const { return data; }

private:
	struct Pixel {
		Vector2i qr;
		int64_t offset = 0; // Of its first byte in data.
		float visible = 0.0f;
		float explored = 0.0f;
		float target_visible = 0.0f;
		float target_explored = 0.0f;
	};

	std::vector<Pixel> pixels;
	PackedByteArray data;
};
