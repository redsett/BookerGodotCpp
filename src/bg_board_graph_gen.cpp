#include "bg_board_graph_gen.hpp"

#include <godot_cpp/classes/fast_noise_lite.hpp>
#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <vector>

namespace {

// Kept equal to BG_BoardGraphGenerator.gd's constants.
constexpr int VERSION = 2;
constexpr int PLACEMENT_TRIES = 64;
constexpr double GOOD_ENOUGH_SCORE = 10.0;
constexpr int PINNED_TRIES = 16;
constexpr double PIN_SLACK = 1.2;
constexpr int FORCE_STEPS = 80;
constexpr double BORDER_NOISE = 0.45;
constexpr double FILL_NOISE = 0.16;
constexpr double OUTSIDE_FOREST_NOISE = 0.2;
constexpr double OUTSIDE_ROCK_NOISE = 0.25;
constexpr int EDGE_MIN = 1;
constexpr int EDGE_MAX = 2;
constexpr int FRAME_WIDTH = 2;
constexpr double ROW_HEIGHT = 0.8660254;
constexpr int MAX_HEIGHT = 4;
constexpr int PAD = 4; // Grid cells around the board for the frame.

enum Placement { FREE = 0, NEAR = 1, PINNED = 2, DRAWN = 3 };
enum Barrier { B_ROCK = 0, B_HEDGE = 1, B_CLIFF = 2, B_WATER = 3 };
enum LinkType { L_OPEN = 0, L_ROAD = 1, L_PASS = 2, L_RAMP = 3, L_FORD = 4, L_CLIFF = 5 };
enum Kind { K_GRASS, K_DIRT, K_FOREST, K_SWAMP, K_WATER, K_ROCK, K_HEDGE, K_ROAD, K_FORD, K_OUTSIDE,
	K_OUTSIDE_GRASS, K_OUTSIDE_FOREST, K_OUTSIDE_ROCK, K_COUNT };
const char *KIND_NAMES[K_COUNT] = { "grass", "dirt", "forest", "swamp", "water", "rock", "hedge", "road", "ford", "outside",
	"outside_grass", "outside_forest", "outside_rock" };
const Kind FILL_ORDER[5] = { K_WATER, K_ROCK, K_SWAMP, K_FOREST, K_DIRT };
const int DIRS[6][3] = { { 0, 1, -1 }, { 1, 0, -1 }, { 1, -1, 0 }, { 0, -1, 1 }, { -1, 0, 1 }, { -1, 1, 0 } };

struct AreaD {
	String id, look, role;
	int level = 1, size = 30, placement = FREE, barrier = B_ROCK, reroll = 0;
	Vector2 position;
	PackedVector2Array shape;
	PackedStringArray spawns;
	bool drawn() const { return placement == DRAWN && shape.size() >= 3; }
};

struct LinkD {
	String a, b;
	int type = L_OPEN, width = 1;
	bool gate_pinned = false, one_way = false;
	Vector2 gate_position;
	bool has_gate() const { return type == L_ROAD || type == L_PASS || type == L_RAMP || type == L_FORD; }
};

struct Cube {
	int x, y, z;
};

Cube to_cube(int r, int c) {
	const int y = c - (r + (r & 1)) / 2;
	return { r, y, -r - y };
}

void from_cube(const Cube &cu, int &r, int &c) {
	r = cu.x;
	c = cu.y + (cu.x + (cu.x & 1)) / 2;
}

int cube_dist(int r1, int c1, int r2, int c2) {
	const Cube a = to_cube(r1, c1), b = to_cube(r2, c2);
	return (std::abs(a.x - b.x) + std::abs(a.y - b.y) + std::abs(a.z - b.z)) / 2;
}

Vector2 world_of(int r, int c) {
	return Vector2((real_t)((double)c + ((r & 1) == 0 ? 0.5 : 0.0)), (real_t)((double)r * ROW_HEIGHT));
}

// The game's BG_BoardGraphGenerator._Heap: costs kept as 32-bit floats, same sifting, so ties break the same way.
struct Heap {
	std::vector<float> costs;
	std::vector<int> items;
	bool empty() const { return items.empty(); }
	void swap_at(size_t i, size_t j) {
		std::swap(costs[i], costs[j]);
		std::swap(items[i], items[j]);
	}
	void push(double cost, int item) {
		costs.push_back((float)cost);
		items.push_back(item);
		size_t i = items.size() - 1;
		while (i > 0) {
			const size_t p = (i - 1) >> 1;
			if (costs[p] <= costs[i])
				break;
			swap_at(i, p);
			i = p;
		}
	}
	int pop() {
		const int top = items[0];
		const size_t last = items.size() - 1;
		swap_at(0, last);
		costs.resize(last);
		items.resize(last);
		size_t i = 0;
		while (true) {
			const size_t l = i * 2 + 1, r = l + 1;
			size_t m = i;
			if (l < last && costs[l] < costs[m])
				m = l;
			if (r < last && costs[r] < costs[m])
				m = r;
			if (m == i)
				break;
			swap_at(i, m);
			i = m;
		}
		return top;
	}
};

// An insertion-ordered set of cells (GDScript dictionaries keep insertion order; the generator's results depend on it).
struct OrderedSet {
	std::vector<int> order;
	std::vector<char> in;
	void init(size_t n) { in.assign(n, 0); order.clear(); }
	bool has(int c) const { return c >= 0 && in[c]; }
	void add(int c) {
		if (!in[c]) {
			in[c] = 1;
			order.push_back(c);
		}
	}
	void erase(int c) {
		if (!in[c])
			return;
		in[c] = 0;
		order.erase(std::find(order.begin(), order.end(), c));
	}
	size_t size() const { return order.size(); }
};

struct Gen {
	int cols = 0, rows = 0;
	int64_t gen_seed = 0;
	bool quick = false;
	int live_attempt = -1;
	std::vector<AreaD> areas;
	std::vector<LinkD> links;
	int min_lair_distance = 0, min_ways_in = 0;
	Dictionary live, looks, fill_tiles;
	Array never_adjacent;
	int separator_kind = K_GRASS;
	double out_of_bounds_forest = 0.0, out_of_bounds_rock = 0.0;
	double patch_size = 1.0, border_waviness = 1.0;
	int road_tile_seed = 14;
	Array frame_tile_seeds;
	Vector2 ws;

	int W = 0, H = 0;
	std::vector<char> exists, inside, has_height;
	std::vector<int> area, kind, height, ramp, gate;
	std::vector<char> road;
	std::vector<int> claimed;
	std::vector<int> assign_order; // Cells in the order they got their area (drawn areas first, then the rest).
	OrderedSet ramps;
	std::vector<int> marker_order;
	std::vector<std::vector<std::pair<String, int>>> markers;
	std::vector<Vector2> positions;
	std::vector<int> centres; // Cell per area, -1 when it has none.
	std::map<int, Vector2> gate_points;
	Array issues;
	double placement_score = 0.0;
	int placement_attempt = 0;

	int idx(int r, int c) const {
		const int gr = r + PAD, gc = c + PAD;
		if (gr < 0 || gc < 0 || gr >= H || gc >= W)
			return -1;
		return gr * W + gc;
	}
	int row_of(int i) const { return i / W - PAD; }
	int col_of(int i) const { return i % W - PAD; }
	Vector2 world(int i) const { return world_of(row_of(i), col_of(i)); }
	Vector2i qr(int i) const { return Vector2i(row_of(i), col_of(i)); }
	std::vector<char> id_less; // id_less[a * areas + b]: area a's id sorts before b's.
	std::vector<int> nb_table; // Six neighbours per grid cell (-1 off the grid).
	void build_neighbours() {
		nb_table.assign(W * H * 6, -1);
		for (int i = 0; i < W * H; i++) {
			for (int d = 0; d < 6; d++) {
				Cube cu = to_cube(row_of(i), col_of(i));
				cu.x += DIRS[d][0];
				cu.y += DIRS[d][1];
				cu.z += DIRS[d][2];
				int r, c;
				from_cube(cu, r, c);
				nb_table[i * 6 + d] = idx(r, c);
			}
		}
	}
	int nb(int i, int d) const { return i < 0 ? -1 : nb_table[i * 6 + d]; }
	mutable std::vector<int> seen_stamp;
	mutable int stamp = 0;
	int dist(int a, int b) const { return cube_dist(row_of(a), col_of(a), row_of(b), col_of(b)); }
	bool walkable(int i) const {
		if (i < 0 || !inside[i])
			return false;
		const int k = kind[i];
		return k != K_WATER && k != K_ROCK && k != K_HEDGE;
	}
	int half_levels(int i) const { return height[i] * 2 + (ramps.has(i) ? 1 : 0); }
	int area_index(const String &id) const {
		for (size_t a = 0; a < areas.size(); a++)
			if (areas[a].id == id)
				return (int)a;
		return -1;
	}
	int link_index(int a, int b) const {
		for (size_t l = 0; l < links.size(); l++) {
			const LinkD &k = links[l];
			if ((k.a == areas[a].id && k.b == areas[b].id) || (k.a == areas[b].id && k.b == areas[a].id))
				return (int)l;
		}
		return -1;
	}
	// The game's row-major cell order (GDScript's result.cells).
	std::vector<int> cells() const {
		std::vector<int> out;
		for (int i = 0; i < W * H; i++)
			if (exists[i])
				out.push_back(i);
		return out;
	}

	Ref<RandomNumberGenerator> rng(const String &purpose) const {
		Ref<RandomNumberGenerator> r;
		r.instantiate();
		const String key = String::num_int64(gen_seed) + String("|") + String::num_int64(VERSION) + String("|") + purpose + String("|") +
				String::num_int64(cols) + String("|") + String::num_int64(rows);
		r->set_seed((uint64_t)key.hash());
		return r;
	}
	static Ref<FastNoiseLite> noise(int64_t noise_seed, double frequency) {
		Ref<FastNoiseLite> n;
		n.instantiate();
		n->set_noise_type(FastNoiseLite::TYPE_SIMPLEX_SMOOTH);
		n->set_seed((int32_t)noise_seed);
		n->set_frequency((real_t)frequency);
		n->set_fractal_octaves(2);
		return n;
	}
	int64_t area_seed(const AreaD &a, const String &purpose) const {
		const String key = String::num_int64(gen_seed) + String("|") + a.id + String("|") + String::num_int64(a.reroll) + String("|") + purpose;
		return (int64_t)key.hash();
	}
	void add_issue(const String &text, const String &level, const PackedStringArray &issue_areas = PackedStringArray(),
			const TypedArray<Vector2i> &issue_cells = TypedArray<Vector2i>()) {
		Dictionary d;
		d["text"] = text;
		d["level"] = level;
		d["areas"] = issue_areas;
		d["cells"] = issue_cells;
		issues.push_back(d);
	}

	double area_radius(const AreaD &a, double scale) const {
		return std::sqrt((double)a.size * scale * ROW_HEIGHT / Math::PI);
	}

	// --- 1. edge ---
	void make_edge() {
		Ref<RandomNumberGenerator> r = rng("edge");
		Ref<FastNoiseLite> n = noise((int64_t)r->randi(), 0.15);
		for (int row = 0; row < rows; row++) {
			for (int col = 0; col < cols; col++) {
				const int i = idx(row, col);
				exists[i] = 1;
				const int depth = std::min(std::min(row, rows - 1 - row), std::min(col, cols - 1 - col));
				const Vector2 w = world_of(row, col);
				const double edge = EDGE_MIN + (EDGE_MAX - EDGE_MIN + 1) * ((double)n->get_noise_2d(w.x, w.y) * 0.5 + 0.5);
				if ((double)depth >= edge)
					inside[i] = 1;
			}
		}
	}

	// --- 2. areas ---
	int area_centre(const std::vector<int> &order, const std::vector<int> &assign_of, int a) const {
		Vector2 sum;
		int count = 0;
		for (int c : order)
			if (assign_of[c] == a) {
				sum += world(c);
				count++;
			}
		if (count == 0)
			return -1;
		const Vector2 mean = sum / (real_t)(double)count;
		int best = -1;
		double best_d = std::numeric_limits<double>::infinity();
		for (int c : order) {
			if (assign_of[c] != a)
				continue;
			const double d = (double)world(c).distance_squared_to(mean);
			if (d < best_d) {
				best_d = d;
				best = c;
			}
		}
		return best;
	}

	int pieces(const std::vector<int> &order, const std::vector<int> &assign_of, int a) const {
		if ((int)seen_stamp.size() != W * H)
			seen_stamp.assign(W * H, 0);
		const int mark = ++stamp;
		int count = 0;
		std::vector<int> queue;
		for (int c : order) {
			if (assign_of[c] != a || seen_stamp[c] == mark)
				continue;
			count++;
			queue.assign(1, c);
			seen_stamp[c] = mark;
			while (!queue.empty()) {
				const int q = queue.back();
				queue.pop_back();
				for (int d = 0; d < 6; d++) {
					const int n = nb(q, d);
					if (n >= 0 && assign_of[n] == a && seen_stamp[n] != mark) {
						seen_stamp[n] = mark;
						queue.push_back(n);
					}
				}
			}
		}
		return count;
	}

	double score(const std::vector<int> &order, const std::vector<int> &assign_of, double scale) const {
		const size_t na = areas.size();
		std::vector<int> counts(na, 0);
		std::vector<int> border(na * na, 0); // Cell pairs per (a, b), counted once (from the area whose id sorts first).
		for (int c : order) {
			const int a = assign_of[c];
			counts[a]++;
			for (int d = 0; d < 6; d++) {
				const int n = nb(c, d);
				if (n < 0)
					continue;
				const int b = assign_of[n];
				if (b >= 0 && b != a && id_less[a * na + b])
					border[a * na + b]++;
			}
		}
		double s = 0.0;
		for (const LinkD &l : links) {
			const int a = area_index(l.a), b = area_index(l.b);
			int shared = 0;
			if (a >= 0 && b >= 0)
				shared = id_less[a * na + b] ? border[a * na + b] : border[b * na + a];
			const int need = std::max(3, l.width + 2);
			if (shared < need)
				s += (shared == 0 ? 100.0 : 20.0) + (double)(need - shared) * 2.0;
		}
		for (size_t a = 0; a < areas.size(); a++) {
			if (areas[a].drawn())
				continue;
			const int got = counts[a];
			const double want = (double)areas[a].size * scale;
			s += std::abs((double)got - want) / std::max(want, 1.0) * 4.0;
			if (got == 0)
				s += 50.0;
			else if (pieces(order, assign_of, (int)a) > 1)
				s += 15.0;
		}
		if (min_lair_distance > 0) {
			int deploy = -1, lair = -1;
			for (size_t a = 0; a < areas.size(); a++) {
				if (deploy < 0 && areas[a].role == String("deploy"))
					deploy = (int)a;
				if (lair < 0 && areas[a].role == String("lair"))
					lair = (int)a;
			}
			if (deploy >= 0 && lair >= 0) {
				const int cd = area_centre(order, assign_of, deploy), cl = area_centre(order, assign_of, lair);
				const int d = cube_dist(cd >= 0 ? row_of(cd) : -1, cd >= 0 ? col_of(cd) : -1, cl >= 0 ? row_of(cl) : -1, cl >= 0 ? col_of(cl) : -1);
				if (d < min_lair_distance)
					s += 10.0 + (double)(min_lair_distance - d) * 2.0;
			}
		}
		return s;
	}

	void relax(std::vector<Vector2> &points, const std::vector<char> &fixed, const std::vector<int> &grown, double margin, double scale) const {
		for (int step = 0; step < FORCE_STEPS; step++) {
			std::vector<Vector2> push(areas.size());
			for (size_t i = 0; i < grown.size(); i++) {
				for (size_t j = i + 1; j < grown.size(); j++) {
					const int a = grown[i], b = grown[j];
					const Vector2 delta = points[b] - points[a];
					const double d = std::max((double)delta.length(), 0.01);
					const double want = area_radius(areas[a], scale) + area_radius(areas[b], scale);
					double force = 0.0;
					if (d < want)
						force = (d - want) * 0.5;
					else if (link_index(a, b) >= 0)
						force = (d - want * 0.9) * 0.3;
					const Vector2 move = delta / (real_t)d * (real_t)force * (real_t)0.5;
					push[a] += move;
					push[b] -= move;
				}
			}
			for (int a : grown) {
				if (fixed[a])
					continue;
				if (areas[a].placement == NEAR)
					push[a] += (areas[a].position * ws - points[a]) * (real_t)0.3;
				const Vector2 p = points[a] + push[a] * (real_t)0.5;
				points[a] = Vector2((real_t)CLAMP((double)p.x, margin, (double)ws.x - margin), (real_t)CLAMP((double)p.y, margin, (double)ws.y - margin));
			}
		}
	}

	void place_areas() {
		Ref<RandomNumberGenerator> r = rng("areas");
		claimed.assign(W * H, -1);
		std::vector<int> claim_order;
		const std::vector<int> all = cells();
		Geometry2D *geo = Geometry2D::get_singleton();
		for (size_t a = 0; a < areas.size(); a++) {
			if (!areas[a].drawn())
				continue;
			PackedVector2Array poly;
			for (int k = 0; k < areas[a].shape.size(); k++)
				poly.push_back(areas[a].shape[k] * ws);
			for (int c : all) {
				if (inside[c] && claimed[c] < 0 && geo->is_point_in_polygon(world(c), poly)) {
					claimed[c] = (int)a;
					claim_order.push_back(c);
				}
			}
		}
		std::vector<int> grown;
		for (size_t a = 0; a < areas.size(); a++)
			if (!areas[a].drawn())
				grown.push_back((int)a);
		std::vector<int> open;
		for (int c : all)
			if (inside[c] && claimed[c] < 0)
				open.push_back(c);
		int total_size = 0;
		for (int a : grown)
			total_size += areas[a].size;
		const double scale = (double)open.size() / (double)std::max(total_size, 1);
		std::vector<Vector2> worlds;
		for (int c : open)
			worlds.push_back(world(c));
		int free_count = 0;
		for (int a : grown)
			if ((areas[a].placement == FREE || areas[a].placement == NEAR) && !live.has(areas[a].id))
				free_count++;
		const int tries = free_count > 0 ? PLACEMENT_TRIES : ((quick || live_attempt >= 0) ? 1 : PINNED_TRIES);
		const double margin = (double)EDGE_MAX;
		const double bend = BORDER_NOISE * border_waviness;
		double best_score = std::numeric_limits<double>::infinity();
		std::vector<int> best_assign;
		std::vector<Vector2> best_points;
		std::vector<int> order = claim_order;
		order.insert(order.end(), open.begin(), open.end());
		for (int try_index = 0; try_index < tries; try_index++) {
			const int attempt = live_attempt >= 0 ? live_attempt : try_index;
			std::vector<Vector2> points(areas.size());
			std::vector<char> fixed(areas.size(), 0);
			for (int a : grown) {
				const AreaD &ar = areas[a];
				if (live.has(ar.id)) {
					points[a] = live[ar.id];
					fixed[a] = 1;
				} else if (ar.placement == PINNED) {
					Vector2 nudge;
					if (attempt > 0) {
						const real_t nx = r->randf_range((real_t)-PIN_SLACK, (real_t)PIN_SLACK);
						const real_t ny = r->randf_range((real_t)-PIN_SLACK, (real_t)PIN_SLACK);
						nudge = Vector2(nx, ny);
					}
					points[a] = ar.position * ws + nudge;
					fixed[a] = 1;
				} else if (ar.placement == NEAR) {
					const real_t nx = r->randf_range(-1.5f, 1.5f);
					const real_t ny = r->randf_range(-1.5f, 1.5f);
					points[a] = ar.position * ws + Vector2(nx, ny);
				} else {
					const real_t px = r->randf_range((real_t)margin, (real_t)((double)ws.x - margin));
					const real_t py = r->randf_range((real_t)margin, (real_t)((double)ws.y - margin));
					points[a] = Vector2(px, py);
				}
			}
			if (free_count > 0)
				relax(points, fixed, grown, margin, scale);
			// Each area's border noise, sampled only where it can change the result: a cell goes to the area with the
			// lowest distance plus noise, and noise is at most `bend` either way, so an area whose distance alone is
			// more than twice that above the nearest can't win. Skipping those samples gives the same assignment.
			std::vector<Ref<FastNoiseLite>> noises(areas.size());
			for (int a : grown)
				noises[a] = noise(area_seed(areas[a], "border") + (int64_t)attempt * 7919, 0.18);
			std::vector<double> radius(areas.size(), 1.0);
			for (int a : grown)
				radius[a] = area_radius(areas[a], scale);
			std::vector<double> raw(areas.size(), 0.0);
			std::vector<int> assign_of = claimed;
			for (size_t i = 0; i < open.size(); i++) {
				const Vector2 w = worlds[i];
				double min_raw = std::numeric_limits<double>::infinity();
				for (int a : grown) {
					raw[a] = (double)w.distance_to(points[a]) / radius[a];
					min_raw = std::min(min_raw, raw[a]);
				}
				const double reach = min_raw + bend * 2.0 * 1.05;
				int best_id = -1;
				double best_d = std::numeric_limits<double>::infinity();
				for (int a : grown) {
					if (raw[a] > reach)
						continue;
					const float nv = (float)((double)noises[a]->get_noise_2d(w.x, w.y) * bend);
					const double d = raw[a] + (double)nv;
					if (d < best_d) {
						best_d = d;
						best_id = a;
					}
				}
				if (best_id < 0) {
					double nd = std::numeric_limits<double>::infinity();
					for (int c : claim_order) {
						const double dd = (double)world(c).distance_squared_to(w);
						if (dd < nd) {
							nd = dd;
							best_id = claimed[c];
						}
					}
				}
				assign_of[open[i]] = best_id;
			}
			const double s = tries > 1 ? score(order, assign_of, scale) : 0.0;
			if (s < best_score) {
				best_score = s;
				best_assign = assign_of;
				best_points = points;
				placement_attempt = attempt;
			}
			if (best_score <= GOOD_ENOUGH_SCORE)
				break;
		}
		area = best_assign;
		assign_order = order;
		placement_score = best_score;
		centres.assign(areas.size(), -1);
		positions.assign(areas.size(), Vector2());
		for (size_t a = 0; a < areas.size(); a++) {
			centres[a] = area_centre(order, area, (int)a);
			if (!areas[a].drawn())
				positions[a] = best_points[a];
			else
				positions[a] = centres[a] >= 0 ? world(centres[a]) : world_of(-1, -1);
		}
	}

	// --- 3. heights ---
	void spread_heights() {
		std::vector<int> ring;
		for (int c : cells())
			if (area[c] >= 0)
				ring.push_back(c);
		while (!ring.empty()) {
			std::vector<int> next;
			for (int c : ring) {
				for (int d = 0; d < 6; d++) {
					const int n = nb(c, d);
					if (n >= 0 && exists[n] && !has_height[n]) {
						height[n] = height[c];
						has_height[n] = 1;
						next.push_back(n);
					}
				}
			}
			ring = next;
		}
	}

	// --- 4. borders ---
	std::vector<int> gate_cells(const std::vector<std::pair<int, int>> &pairs, const LinkD &l, int a_id, int b_id) const {
		const Vector2 a = world(centres[a_id]);
		const Vector2 b = world(centres[b_id]);
		const Vector2 pin = l.gate_position * ws;
		Geometry2D *geo = Geometry2D::get_singleton();
		struct Scored {
			double cost;
			int p0, p1;
		};
		std::vector<Scored> scored;
		for (const auto &pr : pairs) {
			const Vector2 mid = (world(pr.first) + world(pr.second)) * (real_t)0.5;
			double cost = l.gate_pinned ? (double)mid.distance_to(pin) : (double)geo->get_closest_point_to_segment(mid, a, b).distance_to(mid);
			const int own0 = area[pr.first], own1 = area[pr.second];
			for (int cell : { pr.first, pr.second }) {
				for (int d = 0; d < 6; d++) {
					const int n = nb(cell, d);
					if (n >= 0 && area[n] >= 0 && area[n] != own0 && area[n] != own1)
						cost += 3.0;
				}
			}
			scored.push_back({ cost, pr.first, pr.second });
		}
		std::sort(scored.begin(), scored.end(), [this](const Scored &x, const Scored &y) {
			if (x.cost != y.cost)
				return x.cost < y.cost;
			if (x.p0 != y.p0)
				return qr(x.p0) < qr(y.p0);
			return qr(x.p1) < qr(y.p1);
		});
		const int width = std::max(1, l.width);
		std::vector<int> side_a, side_b;
		const int first = scored[0].p0;
		for (const Scored &it : scored) {
			if ((int)side_a.size() >= width && (int)side_b.size() >= width)
				break;
			if (dist(it.p0, first) > width + 1)
				continue;
			if ((int)side_a.size() < width && std::find(side_a.begin(), side_a.end(), it.p0) == side_a.end())
				side_a.push_back(it.p0);
			if ((int)side_b.size() < width && std::find(side_b.begin(), side_b.end(), it.p1) == side_b.end())
				side_b.push_back(it.p1);
		}
		std::vector<int> out = side_a;
		for (int c : side_b)
			if (std::find(out.begin(), out.end(), c) == out.end())
				out.push_back(c);
		return out;
	}

	void ramp_gate(const std::vector<int> &gate_list, int low) {
		for (int c : gate_list) {
			if (area[c] != low || kind[c] == K_FORD)
				continue;
			for (int d = 0; d < 6; d++) {
				const int n = nb(c, d);
				const int back = nb(c, (d + 3) % 6);
				const bool in_gate = std::find(gate_list.begin(), gate_list.end(), n) != gate_list.end();
				if (in_gate && n >= 0 && area[n] != low && (exists[n] ? height[n] : 0) == height[c] + 1 && back >= 0 && area[back] == low) {
					ramps.add(c);
					ramp[c] = d;
					break;
				}
			}
		}
	}

	void make_borders() {
		Ref<RandomNumberGenerator> r = rng("borders");
		std::vector<String> keys;
		std::vector<std::vector<std::pair<int, int>>> key_pairs;
		std::vector<std::pair<int, int>> key_areas;
		for (int c : cells()) {
			if (area[c] < 0)
				continue;
			for (int d = 0; d < 6; d++) {
				const int n = nb(c, d);
				if (n < 0 || area[n] < 0)
					continue;
				const int a = area[c], b = area[n];
				if (areas[a].id < areas[b].id) {
					const String key = areas[a].id + String("|") + areas[b].id;
					auto it = std::find(keys.begin(), keys.end(), key);
					size_t k;
					if (it == keys.end()) {
						keys.push_back(key);
						key_pairs.emplace_back();
						key_areas.push_back({ a, b });
						k = keys.size() - 1;
					} else {
						k = it - keys.begin();
					}
					key_pairs[k].push_back({ c, n });
				}
			}
		}
		std::vector<size_t> key_order(keys.size());
		for (size_t k = 0; k < keys.size(); k++)
			key_order[k] = k;
		std::sort(key_order.begin(), key_order.end(), [&keys](size_t x, size_t y) { return keys[x] < keys[y]; });
		struct BarrierJob {
			int cell, k, raise;
		};
		std::vector<BarrierJob> barriers;
		std::vector<std::pair<std::vector<int>, int>> ramp_jobs;
		for (size_t k : key_order) {
			const int a_id = key_areas[k].first, b_id = key_areas[k].second;
			const AreaD &A = areas[a_id];
			const AreaD &B = areas[b_id];
			const int li = link_index(a_id, b_id);
			const LinkD *l = li >= 0 ? &links[li] : nullptr;
			const int type = l ? l->type : -1;
			if (type == L_OPEN && !l->one_way)
				continue;
			std::vector<int> gate_list;
			if (l && (l->has_gate() || l->one_way)) {
				gate_list = gate_cells(key_pairs[k], *l, a_id, b_id);
				Vector2 sum;
				for (int c : gate_list) {
					gate[c] = li;
					sum += world(c);
				}
				if (!gate_list.empty())
					gate_points[li] = sum / (real_t)(double)gate_list.size();
			}
			const bool high_is_a = A.level > B.level || (A.level == B.level && r->randf() < 0.5);
			const bool is_ford = type == L_FORD && !l->one_way;
			const bool barrier_on_a = is_ford ? !high_is_a : high_is_a;
			const bool closing = type == -1 || type == L_CLIFF;
			if (closing && std::abs(A.level - B.level) >= 3)
				continue;
			const AreaD &side = barrier_on_a ? A : B;
			const int side_idx = barrier_on_a ? a_id : b_id;
			int bk = K_ROCK;
			if (is_ford)
				bk = K_WATER;
			else if (side.barrier == B_HEDGE)
				bk = K_HEDGE;
			else if (side.barrier == B_WATER)
				bk = K_WATER;
			const int raise = (!is_ford && side.barrier == B_CLIFF) ? 1 : 0;
			for (const auto &pr : key_pairs[k])
				barriers.push_back({ barrier_on_a ? pr.first : pr.second, bk, raise });
			if (is_ford)
				for (int c : gate_list)
					if (area[c] == side_idx)
						kind[c] = K_FORD;
			if (l && !l->one_way && A.level != B.level && !gate_list.empty())
				ramp_jobs.push_back({ gate_list, A.level < B.level ? a_id : b_id });
		}
		for (const BarrierJob &j : barriers) {
			if (gate[j.cell] >= 0)
				continue;
			kind[j.cell] = j.k;
			if (j.raise > 0)
				height[j.cell] = std::min(height[j.cell] + j.raise, MAX_HEIGHT);
		}
		for (const auto &job : ramp_jobs)
			ramp_gate(job.first, job.second);
	}

	// --- 5. roads ---
	std::vector<int> path(int start, int goal, int a0, int a1, const Ref<FastNoiseLite> &jitter) const {
		if (start < 0 || goal < 0 || area[start] < 0 || area[goal] < 0)
			return {};
		std::vector<double> d(W * H, std::numeric_limits<double>::infinity());
		std::vector<int> prev(W * H, -1);
		std::vector<char> done(W * H, 0);
		Heap heap;
		d[start] = 0.0;
		heap.push(0.0, start);
		while (!heap.empty()) {
			const int c = heap.pop();
			if (done[c])
				continue;
			done[c] = 1;
			if (c == goal)
				break;
			for (int k = 0; k < 6; k++) {
				const int n = nb(c, k);
				if (n < 0 || done[n] || (area[n] != a0 && area[n] != a1) || area[n] < 0 || !walkable(n))
					continue;
				const int dh = std::abs(height[n] - height[c]);
				if (dh > 1)
					continue;
				const Vector2 w = world(n);
				const double total = d[c] + 1.0 + (double)dh * 3.0 + ((double)jitter->get_noise_2d(w.x, w.y) * 0.5 + 0.5) * 0.8;
				if (total < d[n]) {
					d[n] = total;
					prev[n] = c;
					heap.push(total, n);
				}
			}
		}
		if (!done[goal])
			return {};
		std::vector<int> out{ goal };
		while (out.back() != start)
			out.push_back(prev[out.back()]);
		std::reverse(out.begin(), out.end());
		return out;
	}

	int dir_between(int low, int high) const {
		const Cube a = to_cube(row_of(low), col_of(low)), b = to_cube(row_of(high), col_of(high));
		for (int d = 0; d < 6; d++)
			if (b.x - a.x == DIRS[d][0] && b.y - a.y == DIRS[d][1] && b.z - a.z == DIRS[d][2])
				return d;
		return -1;
	}

	void make_roads() {
		Ref<RandomNumberGenerator> r = rng("roads");
		Ref<FastNoiseLite> jitter = noise((int64_t)r->randi(), 0.3);
		for (const LinkD &l : links) {
			if (l.type != L_ROAD)
				continue;
			const int a = area_index(l.a), b = area_index(l.b);
			if (a < 0 || b < 0)
				continue;
			const std::vector<int> p = path(centres[a], centres[b], a, b, jitter);
			for (size_t i = 0; i < p.size(); i++) {
				const int c = p[i];
				if (kind[c] != K_FORD)
					kind[c] = K_ROAD;
				road[c] = 1;
				if (i + 1 < p.size()) {
					const int n = p[i + 1];
					const int low = height[c] < height[n] ? c : n;
					const int high = low == c ? n : c;
					if (height[high] == height[low] + 1 && !ramps.has(low)) {
						const int d = dir_between(low, high);
						if (d >= 0) {
							ramps.add(low);
							ramp[low] = d;
						}
					}
				}
			}
		}
	}

	// --- 6. fill ---
	void fill() {
		Ref<RandomNumberGenerator> r = rng("fill");
		Ref<FastNoiseLite> noises[5];
		for (int k = 0; k < 5; k++)
			noises[k] = noise((int64_t)r->randi(), FILL_NOISE / patch_size);
		const std::vector<int> all = cells();
		for (size_t a = 0; a < areas.size(); a++) {
			const AreaD &ar = areas[a];
			const Dictionary look = looks.get(ar.look, Dictionary());
			if (look.is_empty())
				add_issue("area " + ar.id + String(": no look '") + ar.look + String("' in its biome"), "warning", PackedStringArray({ ar.id }));
			std::vector<int> area_cells;
			for (int c : all)
				if (area[c] == (int)a)
					area_cells.push_back(c);
			Vector2 offset;
			if (ar.reroll != 0) {
				Ref<RandomNumberGenerator> off;
				off.instantiate();
				off->set_seed((uint64_t)area_seed(ar, "fill"));
				const real_t ox = off->randf_range(-500.0f, 500.0f);
				const real_t oy = off->randf_range(-500.0f, 500.0f);
				offset = Vector2(ox, oy);
			}
			std::vector<int> free_cells;
			for (int c : area_cells)
				if (gate[c] < 0 && !road[c] && kind[c] == K_GRASS)
					free_cells.push_back(c);
			for (int k = 0; k < 5; k++) {
				const int want = (int)Math::round((double)look.get(KIND_NAMES[FILL_ORDER[k]], 0.0) * (double)area_cells.size());
				paint_share(free_cells, want, FILL_ORDER[k], noises[k], offset);
			}
		}
	}

	// Turns the `want` free cells with the highest noise into kind k and takes them out of free_cells.
	void paint_share(std::vector<int> &free_cells, int want, int k, const Ref<FastNoiseLite> &share_noise, const Vector2 &offset) {
		if (want <= 0 || free_cells.empty())
			return;
		std::vector<float> vals(W * H, 0.0f);
		for (int c : free_cells) {
			const Vector2 w = world(c) + offset;
			vals[c] = share_noise->get_noise_2d(w.x, w.y);
		}
		std::sort(free_cells.begin(), free_cells.end(), [&](int x, int y) {
			if (vals[x] != vals[y])
				return vals[x] > vals[y];
			return qr(x) < qr(y);
		});
		const size_t take = std::min((size_t)want, free_cells.size());
		for (size_t i = 0; i < take; i++)
			kind[free_cells[i]] = k;
		free_cells.erase(free_cells.begin(), free_cells.begin() + take);
	}

	std::vector<std::vector<int>> walkable_pieces(int a) const {
		std::vector<char> seen(W * H, 0);
		std::vector<std::vector<int>> out;
		for (int c : cells()) {
			if (area[c] != a || !walkable(c) || seen[c])
				continue;
			std::vector<int> piece{ c };
			seen[c] = 1;
			size_t i = 0;
			while (i < piece.size()) {
				const int q = piece[i++];
				for (int d = 0; d < 6; d++) {
					const int n = nb(q, d);
					if (n >= 0 && area[n] == a && walkable(n) && !seen[n] && std::abs(half_levels(n) - half_levels(q)) <= 2) {
						seen[n] = 1;
						piece.push_back(n);
					}
				}
			}
			out.push_back(piece);
		}
		return out;
	}

	std::vector<int> clearing_path(int a, int start, const std::vector<char> &goal) const {
		std::vector<double> d(W * H, std::numeric_limits<double>::infinity());
		std::vector<int> prev(W * H, -1);
		std::vector<char> done(W * H, 0);
		Heap heap;
		d[start] = 0.0;
		heap.push(0.0, start);
		int end = -1;
		while (!heap.empty()) {
			const int c = heap.pop();
			if (done[c])
				continue;
			done[c] = 1;
			if (goal[c]) {
				end = c;
				break;
			}
			for (int k = 0; k < 6; k++) {
				const int n = nb(c, k);
				if (n < 0 || done[n] || area[n] != a)
					continue;
				if (gate[n] >= 0 && !walkable(n))
					continue;
				const double total = d[c] + (walkable(n) ? 1.0 : 4.0);
				if (total < d[n]) {
					d[n] = total;
					prev[n] = c;
					heap.push(total, n);
				}
			}
		}
		if (end < 0)
			return {};
		std::vector<int> out{ end };
		while (out.back() != start)
			out.push_back(prev[out.back()]);
		return out;
	}

	void join_areas() {
		for (size_t a = 0; a < areas.size(); a++) {
			std::vector<std::vector<int>> ps = walkable_pieces((int)a);
			if (ps.size() <= 1)
				continue;
			std::sort(ps.begin(), ps.end(), [this](const std::vector<int> &x, const std::vector<int> &y) {
				if (x.size() != y.size())
					return x.size() > y.size();
				return qr(x[0]) < qr(y[0]);
			});
			std::vector<char> main(W * H, 0);
			for (int c : ps[0])
				main[c] = 1;
			for (size_t i = 1; i < ps.size(); i++) {
				for (int c : clearing_path((int)a, ps[i][0], main)) {
					if (!walkable(c))
						kind[c] = kind[c] == K_WATER ? K_SWAMP : K_DIRT;
					main[c] = 1;
				}
				for (int c : ps[i])
					main[c] = 1;
			}
		}
	}

	void separate_kinds() {
		for (int p = 0; p < never_adjacent.size(); p++) {
			const Array pair = never_adjacent[p];
			const int k = kind_index(pair[0]);
			const int other = kind_index(pair[1]);
			if (k < 0 || other < 0)
				continue;
			std::vector<int> changed;
			for (int c : cells()) {
				if (kind[c] != k)
					continue;
				for (int d = 0; d < 6; d++) {
					const int n = nb(c, d);
					if (n >= 0 && exists[n] && kind[n] == other) {
						changed.push_back(c);
						break;
					}
				}
			}
			for (int c : changed)
				kind[c] = separator_kind;
		}
	}

	static int kind_index(const String &name) {
		for (int k = 0; k < K_COUNT; k++)
			if (name == String(KIND_NAMES[k]))
				return k;
		return -1;
	}

	void drop_broken_ramps() {
		const std::vector<int> order = ramps.order;
		for (int c : order) {
			const int d = ramp[c];
			const int up = nb(c, d), down = nb(c, (d + 3) % 6);
			const int h = height[c];
			const bool ok = walkable(c) && walkable(up) && height[up] == h + 1 && !ramps.has(up) && walkable(down) && height[down] == h && !ramps.has(down);
			if (!ok) {
				ramps.erase(c);
				ramp[c] = -1;
			}
		}
	}

	// --- 7. spawns ---
	void place_spawns() {
		std::vector<int> placed;
		const std::vector<int> all = cells();
		for (size_t a = 0; a < areas.size(); a++) {
			const AreaD &ar = areas[a];
			std::vector<std::pair<String, int>> tokens;
			for (int t = 0; t < ar.spawns.size(); t++) {
				const String token = ar.spawns[t];
				const String type = token.get_slice(":", 0).strip_edges();
				if (type.is_empty())
					continue;
				tokens.push_back({ type, token.contains(":") ? (int)token.get_slice(":", 1).to_int() : 0 });
			}
			if (tokens.empty())
				continue;
			std::vector<int> spots;
			for (int c : all)
				if (area[c] == (int)a && walkable(c) && gate[c] < 0 && !road[c] && !ramps.has(c) && markers[c].empty())
					spots.push_back(c);
			const int centre = centres[a];
			for (const auto &tk : tokens) {
				if (spots.empty()) {
					add_issue("area " + ar.id + String(": no room for ") + tk.first + String(":") + String::num_int64(tk.second), "warning", PackedStringArray({ ar.id }));
					break;
				}
				int pick = spots[0];
				if (tk.first == String("BAND_SPAWN")) {
					int best_d = 1 << 30;
					for (int c : spots) {
						const int d = dist(c, centre);
						if (d < best_d) {
							best_d = d;
							pick = c;
						}
					}
				} else {
					double best_s = -std::numeric_limits<double>::infinity();
					for (int c : spots) {
						int far = 6;
						for (int p : placed)
							far = std::min(far, dist(c, p));
						const int mid = dist(c, centre);
						const double s = (double)far - (double)mid * 0.35;
						if (s > best_s) {
							best_s = s;
							pick = c;
						}
					}
				}
				spots.erase(std::find(spots.begin(), spots.end(), pick));
				placed.push_back(pick);
				if (markers[pick].empty())
					marker_order.push_back(pick);
				markers[pick].push_back(tk);
			}
		}
	}

	// --- 8. frame, tiles, checks ---
	void add_frame() {
		std::vector<int> ring = cells();
		for (int i = 0; i < FRAME_WIDTH; i++) {
			std::vector<int> next;
			for (int c : ring) {
				for (int d = 0; d < 6; d++) {
					const int n = nb(c, d);
					if (n >= 0 && !exists[n]) {
						exists[n] = 1;
						kind[n] = K_OUTSIDE;
						height[n] = height[c];
						next.push_back(n);
					}
				}
			}
			ring = next;
		}
	}

	// The ground out of bounds, in clumps by noise: the biome's shares of rock and forest, the rest grass.
	void paint_outside() {
		Ref<RandomNumberGenerator> r = rng("outside");
		Ref<FastNoiseLite> woods = noise((int64_t)r->randi(), OUTSIDE_FOREST_NOISE / patch_size);
		Ref<FastNoiseLite> rocks = noise((int64_t)r->randi(), OUTSIDE_ROCK_NOISE / patch_size);
		std::vector<int> free_cells;
		for (int c : cells()) {
			if (inside[c])
				continue;
			kind[c] = K_OUTSIDE_GRASS;
			free_cells.push_back(c);
		}
		const double total = (double)free_cells.size();
		paint_share(free_cells, (int)Math::round(out_of_bounds_rock * total), K_OUTSIDE_ROCK, rocks, Vector2());
		paint_share(free_cells, (int)Math::round(out_of_bounds_forest * total), K_OUTSIDE_FOREST, woods, Vector2());
	}

	int tile_seed(int k, const Ref<RandomNumberGenerator> &r) const {
		String name = KIND_NAMES[k];
		if (name.begins_with("outside_"))
			name = name.substr(8);
		if (name == String("road"))
			return road_tile_seed;
		if (name == String("ford"))
			name = "dirt";
		if (name == String("hedge"))
			name = "forest";
		const Array seeds = fill_tiles.get(name, Array());
		if (seeds.is_empty())
			return frame_tile_seeds.is_empty() ? 12 : (int)frame_tile_seeds[0];
		return (int)seeds[r->randi_range(0, seeds.size() - 1)];
	}

	bool has_crossing(int a, int b) const {
		for (int c : assign_order) {
			if (area[c] != a || !walkable(c))
				continue;
			for (int d = 0; d < 6; d++) {
				const int n = nb(c, d);
				if (n >= 0 && area[n] == b && walkable(n) && std::abs(half_levels(n) - half_levels(c)) <= 2)
					return true;
			}
		}
		return false;
	}

	void check() {
		std::vector<String> cross_keys;
		std::vector<int> cross_count;
		std::map<String, int> downs;
		auto key_of = [this](int a, int b) { return areas[a].id + String("|") + areas[b].id; };
		for (int c : cells()) {
			if (!walkable(c) || area[c] < 0)
				continue;
			for (int d = 0; d < 6; d++) {
				const int n = nb(c, d);
				if (n < 0 || !walkable(n) || area[n] < 0)
					continue;
				const int a = area[c], b = area[n];
				if (a == b || areas[a].id > areas[b].id)
					continue;
				const String key = key_of(a, b);
				const int dh = std::abs(half_levels(n) - half_levels(c));
				if (dh <= 2) {
					auto it = std::find(cross_keys.begin(), cross_keys.end(), key);
					if (it == cross_keys.end()) {
						cross_keys.push_back(key);
						cross_count.push_back(1);
					} else {
						cross_count[it - cross_keys.begin()]++;
					}
				} else if (dh == 4) {
					downs[key]++;
				}
			}
		}
		const char *type_names[6] = { "open", "road", "pass", "ramp", "ford", "cliff" };
		for (const LinkD &l : links) {
			const String key = l.a < l.b ? l.a + String("|") + l.b : l.b + String("|") + l.a;
			auto it = std::find(cross_keys.begin(), cross_keys.end(), key);
			const int crossings = it == cross_keys.end() ? 0 : cross_count[it - cross_keys.begin()];
			if (l.one_way) {
				if (downs[key] == 0)
					add_issue("one-way " + l.a + String("-") + l.b + String(" has no drop to cross"), "warning", PackedStringArray({ l.a, l.b }));
			} else if (l.type != L_CLIFF && crossings == 0) {
				add_issue("link " + l.a + String("-") + l.b + String(" (") + String(type_names[l.type]) + String(") can't be crossed"), "warning", PackedStringArray({ l.a, l.b }));
			}
			if (it != cross_keys.end()) {
				cross_count.erase(cross_count.begin() + (it - cross_keys.begin()));
				cross_keys.erase(it);
			}
		}
		for (const String &key : cross_keys) {
			const String a = key.get_slice("|", 0), b = key.get_slice("|", 1);
			const int ai = area_index(a), bi = area_index(b);
			const int li = (ai >= 0 && bi >= 0) ? link_index(ai, bi) : -1;
			if (li < 0 || links[li].type == L_CLIFF)
				add_issue(a + String(" and ") + b + String(" touch and can be crossed without a link"), "warning", PackedStringArray({ a, b }));
		}
		std::vector<int> counts(areas.size(), 0);
		for (int c : assign_order)
			counts[area[c]]++;
		int total_size = 0, drawn_cells = 0;
		for (size_t a = 0; a < areas.size(); a++) {
			if (areas[a].drawn())
				drawn_cells += counts[a];
			else
				total_size += areas[a].size;
		}
		const int grown_cells = (int)assign_order.size() - drawn_cells;
		for (size_t a = 0; a < areas.size(); a++) {
			bool has_link = false;
			for (const LinkD &l : links)
				if (l.a == areas[a].id || l.b == areas[a].id)
					has_link = true;
			if (!has_link && areas.size() > 1)
				add_issue(areas[a].id + String(" has no links (closed off from the rest)"), "info", PackedStringArray({ areas[a].id }));
			const int got = counts[a];
			const double want = (double)areas[a].size * (double)grown_cells / (double)std::max(total_size, 1);
			if (got == 0 || (!areas[a].drawn() && (double)got < want * 0.35))
				add_issue(areas[a].id + String(" is squeezed out (") + String::num_int64(got) + String(" cells)"), "warning", PackedStringArray({ areas[a].id }));
		}
		int deploy = -1, lair = -1;
		for (size_t a = 0; a < areas.size(); a++) {
			if (deploy < 0 && areas[a].role == String("deploy"))
				deploy = (int)a;
			if (lair < 0 && areas[a].role == String("lair"))
				lair = (int)a;
		}
		if (deploy < 0 || lair < 0)
			return;
		int start = centres[deploy];
		for (int c : marker_order)
			for (const auto &tk : markers[c])
				if (tk.first == String("BAND_SPAWN"))
					start = c;
		std::vector<char> seen(W * H, 0);
		if (start >= 0 && walkable(start)) {
			seen[start] = 1;
			std::vector<int> queue{ start };
			while (!queue.empty()) {
				const int c = queue.back();
				queue.pop_back();
				for (int d = 0; d < 6; d++) {
					const int n = nb(c, d);
					if (n >= 0 && walkable(n) && !seen[n] && std::abs(half_levels(n) - half_levels(c)) <= 2) {
						seen[n] = 1;
						queue.push_back(n);
					}
				}
			}
		}
		const int lair_cell = centres[lair];
		if (lair_cell < 0 || !seen[lair_cell])
			add_issue("the lair can't be reached from the deploy area", "warning", PackedStringArray({ areas[deploy].id, areas[lair].id }));
		TypedArray<Vector2i> cut_off;
		for (int c : cells())
			if (walkable(c) && !seen[c])
				cut_off.push_back(qr(c));
		if (!cut_off.is_empty())
			add_issue(String::num_int64(cut_off.size()) + String(" walkable cell(s) can't be reached from the deploy area"), "warning", PackedStringArray(), cut_off);
		if (min_lair_distance > 0) {
			const int dc = centres[deploy];
			const int d = cube_dist(dc >= 0 ? row_of(dc) : -1, dc >= 0 ? col_of(dc) : -1, lair_cell >= 0 ? row_of(lair_cell) : -1, lair_cell >= 0 ? col_of(lair_cell) : -1);
			if (d < min_lair_distance)
				add_issue("the lair is " + String::num_int64(d) + String(" cells from deploy (rule: ") + String::num_int64(min_lair_distance) + String("+)"), "warning",
						PackedStringArray({ areas[deploy].id, areas[lair].id }));
		}
		if (min_ways_in > 0) {
			int ways = 0;
			for (const LinkD &l : links) {
				if (l.a != areas[lair].id && l.b != areas[lair].id)
					continue;
				const int other = area_index(l.a == areas[lair].id ? l.b : l.a);
				if (other >= 0 && l.type != L_CLIFF && has_crossing(lair, other))
					ways++;
			}
			if (ways < min_ways_in)
				add_issue(String::num_int64(ways) + String(" way(s) into the lair (rule: ") + String::num_int64(min_ways_in) + String("+)"), "warning", PackedStringArray({ areas[lair].id }));
		}
	}
};

} // namespace

void BG_BoardGraphGen::_bind_methods()
{
	ClassDB::bind_static_method("BG_BoardGraphGen", D_METHOD("generate", "input"), &BG_BoardGraphGen::generate);
}

Dictionary BG_BoardGraphGen::generate(const Dictionary &p_in)
{
	Gen g;
	g.cols = p_in.get("columns", 26);
	g.rows = p_in.get("rows", 20);
	g.gen_seed = p_in.get("seed", 0);
	g.quick = p_in.get("quick", false);
	g.live_attempt = p_in.get("live_attempt", -1);
	g.min_lair_distance = p_in.get("min_lair_distance", 0);
	g.min_ways_in = p_in.get("min_ways_in", 0);
	g.live = p_in.get("live_positions", Dictionary());
	g.looks = p_in.get("looks", Dictionary());
	g.fill_tiles = p_in.get("fill_tiles", Dictionary());
	g.never_adjacent = p_in.get("never_adjacent", Array());
	const int sep = Gen::kind_index(p_in.get("separator_kind", "grass"));
	g.separator_kind = sep >= 0 ? sep : K_GRASS;
	g.out_of_bounds_forest = p_in.get("out_of_bounds_forest", 0.0);
	g.out_of_bounds_rock = p_in.get("out_of_bounds_rock", 0.0);
	g.patch_size = p_in.get("patch_size", 1.0);
	g.border_waviness = p_in.get("border_waviness", 1.0);
	g.road_tile_seed = p_in.get("road_tile_seed", 14);
	g.frame_tile_seeds = p_in.get("frame_tile_seeds", Array());
	const Array areas = p_in.get("areas", Array());
	for (int i = 0; i < areas.size(); i++) {
		const Dictionary d = areas[i];
		AreaD a;
		a.id = d.get("id", "");
		a.look = d.get("look", "");
		a.role = d.get("role", "filler");
		a.level = d.get("level", 1);
		a.size = d.get("size", 30);
		a.placement = d.get("placement", 0);
		a.barrier = d.get("barrier", 0);
		a.reroll = d.get("reroll", 0);
		a.position = d.get("position", Vector2());
		a.shape = d.get("shape", PackedVector2Array());
		a.spawns = d.get("spawns", PackedStringArray());
		g.areas.push_back(a);
	}
	const Array links = p_in.get("links", Array());
	for (int i = 0; i < links.size(); i++) {
		const Dictionary d = links[i];
		LinkD l;
		l.a = d.get("a", "");
		l.b = d.get("b", "");
		l.type = d.get("type", 0);
		l.width = d.get("width", 1);
		l.gate_pinned = d.get("gate_pinned", false);
		l.gate_position = d.get("gate_position", Vector2());
		l.one_way = d.get("one_way", false);
		g.links.push_back(l);
	}
	// Live positions arrive keyed by StringName; look them up by String.
	Dictionary live_by_string;
	const Array live_keys = g.live.keys();
	for (int i = 0; i < live_keys.size(); i++)
		live_by_string[String(live_keys[i])] = g.live[live_keys[i]];
	g.live = live_by_string;

	Dictionary out;
	if (g.areas.empty()) {
		out["ok"] = false;
		out["error"] = "the graph has no areas";
		return out;
	}
	g.ws = Vector2((real_t)g.cols, (real_t)((double)g.rows * ROW_HEIGHT));
	g.W = g.cols + PAD * 2;
	g.H = g.rows + PAD * 2;
	const int n = g.W * g.H;
	g.exists.assign(n, 0);
	g.inside.assign(n, 0);
	g.has_height.assign(n, 0);
	g.area.assign(n, -1);
	g.kind.assign(n, K_OUTSIDE);
	g.height.assign(n, 0);
	g.ramp.assign(n, -1);
	g.gate.assign(n, -1);
	g.road.assign(n, 0);
	g.markers.assign(n, {});
	g.ramps.init(n);

	g.build_neighbours();
	g.id_less.assign(g.areas.size() * g.areas.size(), 0);
	for (size_t a = 0; a < g.areas.size(); a++)
		for (size_t b = 0; b < g.areas.size(); b++)
			g.id_less[a * g.areas.size() + b] = g.areas[a].id < g.areas[b].id;
	g.make_edge();
	g.place_areas();

	if (!g.quick) {
		const PackedStringArray errors = p_in.get("validation_errors", PackedStringArray());
		for (int i = 0; i < errors.size(); i++)
			g.add_issue(errors[i], "error");
		for (int c : g.cells()) {
			g.kind[c] = g.inside[c] ? K_GRASS : K_OUTSIDE;
			if (g.area[c] >= 0) {
				g.height[c] = g.areas[g.area[c]].level;
				g.has_height[c] = 1;
			}
		}
		g.spread_heights();
		g.make_borders();
		g.make_roads();
		g.fill();
		g.join_areas();
		g.separate_kinds();
		g.drop_broken_ramps();
		g.place_spawns();
		g.add_frame();
		g.paint_outside();
		g.check();
	}

	const std::vector<int> cells = g.cells();
	PackedInt32Array cell_rc, area_out, kind_out, height_out, ramp_out, gate_out, tiles;
	PackedByteArray inside_out, road_out;
	Ref<RandomNumberGenerator> dress = g.rng("dress");
	int min_r = 1 << 30, min_c = 1 << 30;
	for (int c : cells) {
		cell_rc.push_back(g.row_of(c));
		cell_rc.push_back(g.col_of(c));
		inside_out.push_back(g.inside[c]);
		area_out.push_back(g.area[c]);
		min_r = std::min(min_r, g.row_of(c));
		min_c = std::min(min_c, g.col_of(c));
		if (!g.quick) {
			kind_out.push_back(g.kind[c]);
			height_out.push_back(g.height[c]);
			ramp_out.push_back(g.ramps.has(c) ? g.ramp[c] : -1);
			gate_out.push_back(g.gate[c]);
			road_out.push_back(g.road[c]);
			tiles.push_back(g.tile_seed(g.kind[c], dress));
		}
	}
	out["ok"] = true;
	out["error"] = "";
	out["quick"] = g.quick;
	out["cells"] = cell_rc;
	out["inside"] = inside_out;
	out["area"] = area_out;
	Array positions, centres;
	for (size_t a = 0; a < g.areas.size(); a++) {
		positions.push_back(g.positions[a]);
		centres.push_back(g.centres[a] >= 0 ? g.qr(g.centres[a]) : Vector2i(-1, -1));
	}
	out["positions"] = positions;
	out["centres"] = centres;
	out["placement_score"] = g.placement_score;
	out["placement_attempt"] = g.placement_attempt;
	if (g.quick)
		return out;
	PackedStringArray kind_names;
	for (int k = 0; k < K_COUNT; k++)
		kind_names.push_back(KIND_NAMES[k]);
	out["kind_names"] = kind_names;
	out["kind"] = kind_out;
	out["height"] = height_out;
	out["ramp"] = ramp_out;
	out["gate"] = gate_out;
	out["road"] = road_out;
	out["tiles"] = tiles;
	out["scatter_seed"] = (int64_t)(dress->randi() & 0x7fffffff);
	out["shift"] = Vector2i(-min_r + Math::posmod(min_r, 2), -min_c);
	Array markers;
	for (int c : g.marker_order)
		for (const auto &tk : g.markers[c]) {
			Array m;
			m.push_back(g.qr(c));
			m.push_back(tk.first);
			m.push_back(tk.second);
			markers.push_back(m);
		}
	out["markers"] = markers;
	Dictionary gate_points;
	for (const auto &gp : g.gate_points)
		gate_points[gp.first] = gp.second;
	out["gate_points"] = gate_points;
	out["issues"] = g.issues;
	return out;
}
