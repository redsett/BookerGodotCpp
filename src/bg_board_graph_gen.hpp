#pragma once

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>

using namespace godot;

// The board graph generator's work (the game's addons/booker_board_gen/Runtime/BG_BoardGraphGenerator.gd wraps it and
// documents the steps): places a graph's areas on a hex board, cuts borders, gates and roads, fills areas from their
// looks, places spawns, adds the out-of-bounds frame, picks tile seeds and runs the checks. The GDScript side passes
// the graph and biome settings as plain data and builds the layout resource from the arrays this returns.
// Determinism: it uses Godot's RandomNumberGenerator, FastNoiseLite and String::hash exactly as the GDScript version
// did, and keeps the same visiting orders, so a graph and seed give the same board in both.
class BG_BoardGraphGen : public Object
{
	GDCLASS(BG_BoardGraphGen, Object);

protected:
	static void _bind_methods();

public:
	static Dictionary generate(const Dictionary &p_in);
};
