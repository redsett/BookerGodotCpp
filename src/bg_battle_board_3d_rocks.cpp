// The rock massifs of the 3D battle board (BG_BattleBoard3DBuilder::build_rock_mesh, used by BG_BattleBoard3DRocks.gd).
// Every connected cluster of two or more rock cells becomes one terraced formation: a slab per cell, bridges over the
// shared edges, scree on the open sides, and tall peaks (or a ridge on a small cluster). Each piece draws its random
// numbers from its own cell (or shared edge) through Godot's RandomNumberGenerator, so the same cells always make the same
// rock, and changing which cells are rock (a cracked wall breaking) reshapes only the rock near the change.
//
// Scalars are doubles and points Vector2/Vector3, as in GDScript, and arguments that draw random numbers are drawn into
// locals in reading order (C++ leaves the order of a call's arguments open).

#include "bg_battle_board_3d_builder.hpp"

#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/basis.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

using namespace godot;

namespace
{
constexpr double HEX_WIDTH = 1.0;
constexpr double ROW_SPACING = HEX_WIDTH * 0.8660254;
constexpr double HEX_RADIUS = HEX_WIDTH * 0.5 / 0.8660254;
constexpr double PI_D = 3.14159265358979323846;
constexpr double TAU_D = 6.28318530717958647692;
// Steps: a peak outscores every rock cell this close, so peaks stand at least this far apart.
constexpr int PEAK_REACH = 5;

// Cell flags (build_rock_mesh's p_cell_flags).
constexpr uint8_t FLAG_OUT_OF_BOUNDS = 1;
constexpr uint8_t FLAG_COUNTED = 2; // Only counted as rock (a closed cracked wall): the rock keeps low there.

constexpr int NEIGHBOR_DQ_SHIFTED[6] = {0, 1, 1, 0, -1, -1};
constexpr int NEIGHBOR_DR_SHIFTED[6] = {1, 1, 0, -1, 0, 1};
constexpr int NEIGHBOR_DQ_UNSHIFTED[6] = {0, 1, 1, 0, -1, -1};
constexpr int NEIGHBOR_DR_UNSHIFTED[6] = {1, 0, -1, -1, -1, 0};

inline uint64_t rock_pack_qr(int32_t q, int32_t r)
{
	return (static_cast<uint64_t>(static_cast<uint32_t>(q)) << 32) | static_cast<uint64_t>(static_cast<uint32_t>(r));
}

// The rock grain at a point: its angle drifts slowly across the board, so neighboring rock shares a grain while far apart
// outcrops differ.
inline double strata_angle(const Vector2 &p)
{
	return 0.35 + 0.42 * std::sin(p.x * 0.11 + 1.3) * std::cos(p.y * 0.09 - 0.7);
}

// The tilt (15-20 deg) along a grain.
inline Vector2 strata_tilt(double angle)
{
	return Vector2(std::cos(angle), std::sin(angle)) * 0.135;
}

struct RockBuilder
{
	int parity = 0;
	double oob_dim = 0.45;

	std::vector<Vector2i> qrs;
	std::vector<Vector2> pos;
	std::vector<double> elev;
	std::vector<double> dims;
	std::vector<uint8_t> counted;
	std::vector<int> nbrs; // 6 per cell: the rock cell on that side, or -1.
	std::vector<int> depth;
	std::vector<double> terrace_h;
	std::vector<double> score;

	Ref<RandomNumberGenerator> rng;

	std::vector<Vector3> verts;
	std::vector<Vector3> normals;
	std::vector<Color> colors;
	std::vector<Vector2> uvs;
	std::vector<Vector2> uv2s;
	std::vector<int32_t> indices;
	Array tuft_xforms;
	PackedColorArray tuft_colors;

	// Seeds the shared generator by one cell and what it's for (salt), so that piece of rock comes out the same whatever
	// the rest of its cluster is. Only one piece draws at a time, so one generator serves them all.
	void seed_cell(int ci, int64_t salt)
	{
		const Vector2i qr = qrs[ci];
		const int64_t s = (static_cast<int64_t>(qr.x) * 73856093) ^ (static_cast<int64_t>(qr.y) * 19349663) ^
				(salt * 83492791) ^ 0x5A17C3;
		rng->set_seed(static_cast<uint64_t>(s));
	}

	double rr(double from, double to) { return rng->randf_range(from, to); }
	double rf() { return rng->randf(); }

	// ---------- Emitters ----------

	// One flat-shaded triangle, wound so its front face (clockwise in Godot) points along out_hint.
	void emit_tri(const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &out_hint, double base_y,
			double owa, double owb, double owc, const Color &col)
	{
		Vector3 n = (c - a).cross(b - a);
		const double len_sq = n.length_squared();
		if (len_sq < 1e-10)
			return;
		Vector3 v1 = b;
		Vector3 v2 = c;
		double w1 = owb;
		double w2 = owc;
		if (n.dot(out_hint) < 0.0)
		{
			v1 = c;
			v2 = b;
			w1 = owc;
			w2 = owb;
			n = -n;
		}
		n /= std::sqrt(len_sq);

		const int32_t base_idx = static_cast<int32_t>(verts.size());
		verts.push_back(a);
		verts.push_back(v1);
		verts.push_back(v2);
		normals.push_back(n);
		normals.push_back(n);
		normals.push_back(n);
		colors.push_back(col);
		colors.push_back(col);
		colors.push_back(col);
		uvs.push_back(Vector2(0.0, std::max(a.y - base_y, 0.0)));
		uvs.push_back(Vector2(0.0, std::max(v1.y - base_y, 0.0)));
		uvs.push_back(Vector2(0.0, std::max(v2.y - base_y, 0.0)));
		uv2s.push_back(Vector2(owa, 0.0));
		uv2s.push_back(Vector2(w1, 0.0));
		uv2s.push_back(Vector2(w2, 0.0));
		indices.push_back(base_idx);
		indices.push_back(base_idx + 1);
		indices.push_back(base_idx + 2);
	}

	void emit_quad(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3, const Vector3 &out_hint,
			double base_y, double ow0, double ow1, double ow2, double ow3, const Color &col)
	{
		emit_tri(p0, p1, p2, out_hint, base_y, ow0, ow1, ow2, col);
		emit_tri(p0, p2, p3, out_hint, base_y, ow0, ow2, ow3, col);
	}

	// A single-tier frustum (bottom ring -> top ring -> flat top cap).
	void emit_frustum(const Vector3 *bot, const Vector3 *top, int n, const Vector3 &top_center, double base_y,
			const double *open_ws, double dim)
	{
		const Color col(1.0, 1.0, 1.0, dim);
		for (int k = 0; k < n; k++)
		{
			const int kn = (k + 1) % n;
			const Vector3 &b0 = bot[k];
			const Vector3 &b1 = bot[kn];
			const Vector3 &t0 = top[k];
			const Vector3 &t1 = top[kn];
			const Vector3 side_out = Vector3((b0.x + b1.x) * 0.5 - top_center.x, 0.25,
					(b0.z + b1.z) * 0.5 - top_center.z).normalized();
			emit_quad(b0, b1, t1, t0, side_out, base_y, open_ws[k], open_ws[kn], 0.0, 0.0, col);
			emit_tri(top_center, t0, t1, Vector3(0, 1, 0), base_y, 0.0, 0.0, 0.0, col);
		}
	}

	// A two-tier chiseled crag (bottom -> mid shoulder -> top crown -> cap).
	void emit_two_tier_frustum(const Vector3 *bot, const Vector3 *mid, const Vector3 *top, int n,
			const Vector3 &top_center, double base_y, const double *open_ws, double dim)
	{
		const Color col(1.0, 1.0, 1.0, dim);
		for (int k = 0; k < n; k++)
		{
			const int kn = (k + 1) % n;
			const Vector3 &b0 = bot[k];
			const Vector3 &b1 = bot[kn];
			const Vector3 &m0 = mid[k];
			const Vector3 &m1 = mid[kn];
			const Vector3 &t0 = top[k];
			const Vector3 &t1 = top[kn];
			const Vector3 out_low = Vector3((b0.x + b1.x) * 0.5 - top_center.x, 0.2,
					(b0.z + b1.z) * 0.5 - top_center.z).normalized();
			const Vector3 out_hi = Vector3((m0.x + m1.x) * 0.5 - top_center.x, 0.4,
					(m0.z + m1.z) * 0.5 - top_center.z).normalized();
			emit_quad(b0, b1, m1, m0, out_low, base_y, open_ws[k], open_ws[kn], 0.0, 0.0, col);
			emit_quad(m0, m1, t1, t0, out_hi, base_y, 0.0, 0.0, 0.0, 0.0, col);
			emit_tri(top_center, t0, t1, Vector3(0, 1, 0), base_y, 0.0, 0.0, 0.0, col);
		}
	}

	// ---------- Shapes ----------

	// A 6-sided terraced slab for one cell. Merged sides push out across the hex border; open sides pull in a little,
	// unevenly, so the outer hex silhouette reads.
	void add_hex_terrace(const Vector2 &center, double base_y, double height, const bool *merged_sides,
			const Vector2 &tilt, double dim)
	{
		Vector3 bot_ring[6];
		Vector3 top_ring[6];
		double open_weights[6];
		for (int k = 0; k < 6; k++)
		{
			// Vertex k at (30 + 60*k) deg sits between side k (60*k) and side (k + 1) % 6 (60*(k + 1)).
			const double corner_ang = (30.0 + 60.0 * k) * PI_D / 180.0;
			const bool left_merged = merged_sides[k];
			const bool right_merged = merged_sides[(k + 1) % 6];
			double r_bot;
			double r_top;
			double open_w;
			if (left_merged && right_merged)
			{
				r_bot = HEX_RADIUS * 1.15;
				r_top = HEX_RADIUS * 0.98;
				open_w = 0.0;
			}
			else if (left_merged || right_merged)
			{
				r_bot = HEX_RADIUS * rr(0.95, 1.05);
				r_top = HEX_RADIUS * rr(0.70, 0.80);
				open_w = 0.6;
			}
			else
			{
				r_bot = HEX_RADIUS * rr(0.82, 0.92);
				r_top = HEX_RADIUS * rr(0.54, 0.66);
				open_w = 1.0;
			}
			const Vector2 dir(std::cos(corner_ang), std::sin(corner_ang));
			const Vector2 bp = center + dir * r_bot;
			const Vector2 tp = center + dir * r_top;
			const double tilt_y = (tp - center).dot(tilt);
			bot_ring[k] = Vector3(bp.x, base_y - 0.04, bp.y);
			top_ring[k] = Vector3(tp.x, base_y + std::max(height + tilt_y, 0.14), tp.y);
			open_weights[k] = open_w;
		}
		const Vector3 top_center(center.x, base_y + height + 0.02, center.y);
		emit_frustum(bot_ring, top_ring, 6, top_center, base_y, open_weights, dim);
	}

	// A chiseled, flat-topped angular crag (a lower shoulder, then an upper crown table).
	void add_chiseled_crag(const Vector2 &center, double base_y, double radius, double height, int sides, double rot,
			const Vector2 &tilt, double crown_ratio, double open_w, double dim)
	{
		Vector3 bot_ring[8];
		Vector3 mid_ring[8];
		Vector3 top_ring[8];
		double open_ws[8];
		const double mid_h = height * rr(0.58, 0.72);
		const double mid_ratio = crown_ratio + (0.86 - crown_ratio) * 0.55;
		// Leans the top along the grain.
		const Vector2 lean = tilt * (height * 0.55);
		for (int k = 0; k < sides; k++)
		{
			const double a = rot + TAU_D * k / sides + rr(-0.14, 0.14);
			const Vector2 dir(std::cos(a), std::sin(a));
			const double r = radius * rr(0.84, 1.12);
			const Vector2 bp = center + dir * r;
			const Vector2 mp = center + lean * 0.55 + dir * (r * mid_ratio);
			const Vector2 tp = center + lean + dir * (r * crown_ratio);
			const double mt = (mp - center).dot(tilt);
			const double tt = (tp - center).dot(tilt);
			bot_ring[k] = Vector3(bp.x, base_y - 0.06, bp.y);
			mid_ring[k] = Vector3(mp.x, base_y + std::max(mid_h + mt, 0.08), mp.y);
			top_ring[k] = Vector3(tp.x, base_y + std::max(height + tt, 0.12), tp.y);
			open_ws[k] = open_w;
		}
		const Vector3 top_center(center.x + lean.x, base_y + height + 0.015, center.y + lean.y);
		emit_two_tier_frustum(bot_ring, mid_ring, top_ring, sides, top_center, base_y, open_ws, dim);
	}

	// An elongated angular slab (the bridges over shared edges, a ridge's spine).
	void add_elongated_slab(const Vector2 &center, double base_y, double half_len, double half_wid, double height,
			double rot, const Vector2 &tilt, double open_w, double dim)
	{
		const Vector2 fwd(std::cos(rot), std::sin(rot));
		const Vector2 right(-fwd.y, fwd.x);
		Vector3 bot_ring[6];
		Vector3 top_ring[6];
		double open_ws[6];
		for (int k = 0; k < 6; k++)
		{
			const double a = TAU_D * k / 6.0 + rr(-0.10, 0.10);
			const double lx = std::cos(a) * half_len * rr(0.90, 1.08);
			const double ly = std::sin(a) * half_wid * rr(0.88, 1.08);
			const Vector2 off = fwd * lx + right * ly;
			const Vector2 bp = center + off;
			const Vector2 tp = center + off * 0.78;
			const double tilt_y = (tp - center).dot(tilt);
			bot_ring[k] = Vector3(bp.x, base_y - 0.06, bp.y);
			top_ring[k] = Vector3(tp.x, base_y + std::max(height + tilt_y, 0.12), tp.y);
			open_ws[k] = open_w;
		}
		const Vector3 top_center(center.x, base_y + height + 0.01, center.y);
		emit_frustum(bot_ring, top_ring, 6, top_center, base_y, open_ws, dim);
	}

	// ---------- Clusters ----------

	int nearest_of(const Vector2 &p, const std::vector<int> &cells) const
	{
		int best = cells[0];
		double best_d = p.distance_squared_to(pos[best]);
		for (int ci : cells)
		{
			const double d = p.distance_squared_to(pos[ci]);
			if (d < best_d)
			{
				best_d = d;
				best = ci;
			}
		}
		return best;
	}

	// The cluster cells at most reach steps from ci through the cluster, ci first, nearest first.
	void cells_within(int ci, int reach, std::vector<int> &out, HashMap<int, int> &steps) const
	{
		out.clear();
		steps.clear();
		out.push_back(ci);
		steps.insert(ci, 0);
		for (size_t head = 0; head < out.size(); head++)
		{
			const int cur = out[head];
			const int cur_steps = steps[cur];
			if (cur_steps >= reach)
				continue;
			for (int side = 0; side < 6; side++)
			{
				const int nb = nbrs[cur * 6 + side];
				if (nb < 0 || steps.has(nb))
					continue;
				steps.insert(nb, cur_steps + 1);
				out.push_back(nb);
			}
		}
	}

	bool beats(int other, int ci) const
	{
		if (score[other] != score[ci])
			return score[other] > score[ci];
		const Vector2i a = qrs[other];
		const Vector2i b = qrs[ci];
		return a.x < b.x || (a.x == b.x && a.y < b.y);
	}

	// Whether ci scores above every rock cell within PEAK_REACH steps (ties go to the smaller qr). Searches outward and
	// stops at the first cell that beats it, which is usually a close one.
	bool is_peak(int ci, std::vector<int> &queue, HashMap<int, int> &steps) const
	{
		queue.clear();
		steps.clear();
		queue.push_back(ci);
		steps.insert(ci, 0);
		for (size_t head = 0; head < queue.size(); head++)
		{
			const int cur = queue[head];
			if (cur != ci && beats(cur, ci))
				return false;
			const int cur_steps = steps[cur];
			if (cur_steps >= PEAK_REACH)
				continue;
			for (int side = 0; side < 6; side++)
			{
				const int nb = nbrs[cur * 6 + side];
				if (nb < 0 || steps.has(nb))
					continue;
				steps.insert(nb, cur_steps + 1);
				queue.push_back(nb);
			}
		}
		return true;
	}

	// A hero crag (a broad faceted spire with a tilted crown table) on a peak cell, with shoulder buttresses around it.
	// near: the rock cells within PEAK_REACH steps; the more of them, the bigger the peak.
	void add_peak(int ci, const std::vector<int> &near)
	{
		seed_cell(ci, 3);
		const double ox = rr(-0.12, 0.12);
		const double oy = rr(-0.12, 0.12);
		const Vector2 hero_p = pos[ci] + Vector2(ox, oy);
		const double angle = strata_angle(hero_p);
		const Vector2 tilt = strata_tilt(angle);
		const double size_boost = std::clamp((static_cast<double>(near.size()) - 5.0) / 14.0, 0.0, 1.0);
		const double hero_h = (1.18 + (1.68 - 1.18) * size_boost) + rr(-0.08, 0.10);
		const double hero_r = 0.64 + (0.86 - 0.64) * size_boost;
		add_chiseled_crag(hero_p, elev[ci], hero_r, hero_h, 7, angle, tilt * 1.65, 0.28, 0.0, dims[ci]);

		const int buttress_count = 2 + (near.size() >= 10 ? 1 : 0);
		for (int b = 0; b < buttress_count; b++)
		{
			const double bang = angle + b * (TAU_D / buttress_count) + rr(-0.35, 0.35);
			const double bdist = hero_r * rr(0.62, 0.92);
			Vector2 bp = hero_p + Vector2(std::cos(bang), std::sin(bang)) * bdist;
			// Pulled toward the nearest rock cell so it never hangs over open ground.
			const int nearest = nearest_of(bp, near);
			bp = bp.lerp(pos[nearest], 0.45);
			const double br = hero_r * rr(0.58, 0.76);
			const double bh = hero_h * rr(0.54, 0.74);
			add_chiseled_crag(bp, elev[nearest], br, bh, 6, bang, tilt * 1.25, 0.50, 0.0, dims[nearest]);
		}
	}

	// The tall crags of a cluster of five or more: one on each cell that outscores every rock cell within PEAK_REACH
	// steps (deep, high cells, with a little noise of its own). Cells only counted as rock never take one, nor a shoulder.
	void add_peaks(const std::vector<int> &cluster)
	{
		for (int ci : cluster)
		{
			if (counted[ci])
			{
				score[ci] = -1e9;
				continue;
			}
			seed_cell(ci, 2);
			score[ci] = depth[ci] * 2.5 + elev[ci] * 1.4 + rr(0.0, 0.45);
		}
		std::vector<int> queue;
		std::vector<int> within;
		std::vector<int> near;
		HashMap<int, int> steps;
		for (int ci : cluster)
		{
			if (counted[ci] || !is_peak(ci, queue, steps))
				continue;
			cells_within(ci, PEAK_REACH, within, steps);
			near.clear();
			for (int cell : within)
			{
				if (!counted[cell])
					near.push_back(cell);
			}
			add_peak(ci, near);
		}
	}

	// A small cluster (2-4 cells): a tilted ridge spanning it, seeded by its smallest cell, standing on cells that are
	// rock of their own.
	void add_ridge(const std::vector<int> &cluster)
	{
		int canon = cluster[0];
		Vector2 centroid;
		for (int ci : cluster)
		{
			centroid += pos[ci];
			const Vector2i qr = qrs[ci];
			const Vector2i cq = qrs[canon];
			if (qr.x < cq.x || (qr.x == cq.x && qr.y < cq.y))
				canon = ci;
		}
		centroid /= static_cast<double>(cluster.size());
		seed_cell(canon, 4);
		const double angle = strata_angle(centroid);
		const Vector2 dir(std::cos(angle), std::sin(angle));
		const Vector2 tilt = strata_tilt(angle);

		std::vector<int> own_rock;
		for (int ci : cluster)
		{
			if (!counted[ci])
				own_rock.push_back(ci);
		}
		if (own_rock.empty())
			return;
		int prow = own_rock[0];
		double best_proj = -1e9;
		for (int ci : own_rock)
		{
			const double proj = (pos[ci] - centroid).dot(dir) + elev[ci] * 0.8;
			if (proj > best_proj)
			{
				best_proj = proj;
				prow = ci;
			}
		}
		const Vector2 prow_p = pos[prow].lerp(centroid, 0.25);
		const double ridge_h = 0.78 + (static_cast<double>(cluster.size()) - 2.0) * 0.14 + rr(-0.06, 0.08);
		add_chiseled_crag(prow_p, elev[prow], 0.54, ridge_h, 6, angle, tilt * 1.5, 0.40, 0.0, dims[prow]);
		// A lower spine stretching back across the middle of the cluster.
		const Vector2 spine_p = centroid.lerp(prow_p, -0.25);
		const int spine = nearest_of(spine_p, own_rock);
		add_elongated_slab(spine_p.lerp(pos[spine], 0.35), elev[spine], 0.58, 0.38, ridge_h * 0.62, angle,
				tilt * 1.2, 0.0, dims[spine]);
	}

	void build_cluster(const std::vector<int> &cluster)
	{
		// Depth: 1 on the cells with an open side, growing inward.
		std::vector<int> bfs_q;
		for (int ci : cluster)
		{
			bool open = false;
			for (int side = 0; side < 6; side++)
				open = open || nbrs[ci * 6 + side] < 0;
			depth[ci] = open ? 1 : 999;
			if (open)
				bfs_q.push_back(ci);
		}
		for (size_t head = 0; head < bfs_q.size(); head++)
		{
			const int cur = bfs_q[head];
			for (int side = 0; side < 6; side++)
			{
				const int nb = nbrs[cur * 6 + side];
				if (nb >= 0 && depth[nb] > depth[cur] + 1)
				{
					depth[nb] = depth[cur] + 1;
					bfs_q.push_back(nb);
				}
			}
		}

		// Terraced slabs, caps and scree.
		for (int ci : cluster)
		{
			seed_cell(ci, 1);
			const Vector2 c2 = pos[ci];
			const double y0 = elev[ci];
			const int d = depth[ci];
			const double dim = dims[ci];
			const double angle = strata_angle(c2);
			const Vector2 tilt = strata_tilt(angle);

			const double h_base = 0.25 + std::min(d - 1, 3) * 0.16 + rr(-0.04, 0.06);
			terrace_h[ci] = h_base;

			bool merged_sides[6];
			int merged_count = 0;
			for (int side = 0; side < 6; side++)
			{
				merged_sides[side] = nbrs[ci * 6 + side] >= 0;
				if (merged_sides[side])
					merged_count++;
			}
			add_hex_terrace(c2, y0, h_base, merged_sides, tilt, dim);

			// A smaller stepped cap on inner cells, for layered strata (none on a cell only counted as rock, so what
			// stands there shows).
			if (!counted[ci] && (d >= 2 || (merged_count >= 2 && rf() < 0.42)))
			{
				const double ox = rr(-0.14, 0.14);
				const double oy = rr(-0.14, 0.14);
				const double cap_r = rr(0.28, 0.42);
				const double cap_h = h_base + rr(0.14, 0.28);
				const double cap_rot = angle + rr(-0.25, 0.25);
				add_chiseled_crag(c2 + Vector2(ox, oy), y0, cap_r, cap_h, 6, cap_rot, tilt * 1.1, 0.72, 0.0, dim);
			}

			// Scree boulders along the open sides of border cells.
			if (d == 1)
			{
				for (int side = 0; side < 6; side++)
				{
					if (merged_sides[side])
						continue;
					const double ang = side * PI_D / 3.0;
					const Vector2 n2(std::cos(ang), std::sin(ang));
					const Vector2 t2(-n2.y, n2.x);
					const int scree_count = 1 + (rf() < 0.55 ? 1 : 0);
					for (int s = 0; s < scree_count; s++)
					{
						const double along = rr(-0.20, 0.20);
						const double out_d = rr(0.35, 0.44);
						const double sr = rr(0.075, 0.145);
						const double sh = rr(0.07, 0.17);
						const double rot = rr(0.0, TAU_D);
						add_chiseled_crag(c2 + n2 * out_d + t2 * along, y0, sr, sh, 5, rot, tilt * 0.8, 0.55, 1.0, dim);
					}
				}
			}
		}

		// Bridges over each shared edge (sides 0-2 visit each edge once), fusing the seams and elevation steps.
		for (int ci : cluster)
		{
			for (int side = 0; side < 3; side++)
			{
				const int nb = nbrs[ci * 6 + side];
				if (nb < 0)
					continue;
				seed_cell(ci, 10 + side);
				const Vector2 p_a = pos[ci];
				const Vector2 p_b = pos[nb];
				const double y_a = elev[ci];
				const double y_b = elev[nb];
				const double dim = std::min(dims[ci], dims[nb]);
				const Vector2 mid = (p_a + p_b) * 0.5;
				const Vector2 edge_vec = (p_b - p_a).normalized();
				const double edge_ang = std::atan2(edge_vec.y, edge_vec.x);
				const double base_y = std::min(y_a, y_b);
				const double top_world_y = std::max(y_a + terrace_h[ci], y_b + terrace_h[nb]) + rr(0.02, 0.10);
				const double bridge_h = std::max(top_world_y - base_y, 0.26);
				const double rot = edge_ang + rr(-0.18, 0.18);
				add_elongated_slab(mid, base_y, 0.44, 0.34, bridge_h, rot, strata_tilt(strata_angle(mid)), 0.0, dim);

				// Now and then a grass tuft on the bridge's ledge.
				if (rf() < 0.28 && std::abs(y_a - y_b) < 0.05)
				{
					const double tx = mid.x + rr(-0.12, 0.12);
					const double tz = mid.y + rr(-0.12, 0.12);
					const Vector3 tuft_pos(tx, base_y + bridge_h - 0.02, tz);
					const double tuft_scale = rr(0.65, 1.05);
					const double turn = rr(0.0, TAU_D);
					const Basis tuft_basis = Basis(Vector3(0, 1, 0), turn).scaled(Vector3(1, 1, 1) * tuft_scale);
					tuft_xforms.push_back(Transform3D(tuft_basis, tuft_pos));
					tuft_colors.push_back(Color(0.58, 0.62, 0.36, dim));
				}
			}
		}

		if (cluster.size() >= 5)
			add_peaks(cluster);
		else
			add_ridge(cluster);
	}
};

template <typename T, typename P>
P to_packed(const std::vector<T> &src)
{
	P out;
	out.resize(static_cast<int64_t>(src.size()));
	if (!src.empty())
		std::memcpy(out.ptrw(), src.data(), src.size() * sizeof(T));
	return out;
}
} // namespace

Dictionary BG_BattleBoard3DBuilder::build_rock_mesh(
		const TypedArray<Vector2i> &p_cell_qrs,
		const PackedFloat32Array &p_cell_elevations,
		const PackedByteArray &p_cell_flags,
		const Dictionary &p_params)
{
	const int cell_count = static_cast<int>(p_cell_qrs.size());
	if (cell_count < 2 || p_cell_elevations.size() != cell_count || p_cell_flags.size() != cell_count)
		return Dictionary();

	RockBuilder rb;
	{
		Variant v = p_params.get("parity", Variant());
		rb.parity = v.get_type() == Variant::NIL ? 0 : static_cast<int>(v);
		v = p_params.get("oob_dim", Variant());
		rb.oob_dim = v.get_type() == Variant::NIL ? 0.45 : static_cast<double>(v);
	}
	rb.rng.instantiate();
	rb.qrs.resize(cell_count);
	rb.pos.resize(cell_count);
	rb.elev.resize(cell_count);
	rb.dims.resize(cell_count);
	rb.counted.resize(cell_count);
	rb.nbrs.assign(cell_count * 6, -1);
	rb.depth.assign(cell_count, 0);
	rb.terrace_h.assign(cell_count, 0.0);
	rb.score.assign(cell_count, 0.0);

	HashMap<uint64_t, int> index;
	index.reserve(cell_count * 2);
	const float *elev_ptr = p_cell_elevations.ptr();
	const uint8_t *flags_ptr = p_cell_flags.ptr();
	for (int i = 0; i < cell_count; i++)
	{
		const Vector2i qr = p_cell_qrs[i];
		rb.qrs[i] = qr;
		const bool shifted = (qr.x & 1) == rb.parity;
		rb.pos[i] = Vector2(qr.y * HEX_WIDTH + (shifted ? HEX_WIDTH * 0.5 : 0.0), qr.x * ROW_SPACING);
		rb.elev[i] = elev_ptr[i];
		rb.dims[i] = (flags_ptr[i] & FLAG_OUT_OF_BOUNDS) ? rb.oob_dim : 1.0;
		rb.counted[i] = (flags_ptr[i] & FLAG_COUNTED) ? 1 : 0;
		index.insert(rock_pack_qr(qr.x, qr.y), i);
	}
	for (int i = 0; i < cell_count; i++)
	{
		const Vector2i qr = rb.qrs[i];
		const bool shifted = (qr.x & 1) == rb.parity;
		const int *dq = shifted ? NEIGHBOR_DQ_SHIFTED : NEIGHBOR_DQ_UNSHIFTED;
		const int *dr = shifted ? NEIGHBOR_DR_SHIFTED : NEIGHBOR_DR_UNSHIFTED;
		for (int side = 0; side < 6; side++)
		{
			const int *found = index.getptr(rock_pack_qr(qr.x + dq[side], qr.y + dr[side]));
			if (found)
				rb.nbrs[i * 6 + side] = *found;
		}
	}

	// Connected clusters, in the order of the cells given.
	std::vector<uint8_t> visited(cell_count, 0);
	std::vector<int> cluster;
	for (int start = 0; start < cell_count; start++)
	{
		if (visited[start])
			continue;
		cluster.clear();
		cluster.push_back(start);
		visited[start] = 1;
		for (size_t head = 0; head < cluster.size(); head++)
		{
			const int cur = cluster[head];
			for (int side = 0; side < 6; side++)
			{
				const int nb = rb.nbrs[cur * 6 + side];
				if (nb >= 0 && !visited[nb])
				{
					visited[nb] = 1;
					cluster.push_back(nb);
				}
			}
		}
		if (cluster.size() >= 2)
			rb.build_cluster(cluster);
	}

	Dictionary out;
	if (rb.verts.empty())
		return out;
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = to_packed<Vector3, PackedVector3Array>(rb.verts);
	arrays[Mesh::ARRAY_NORMAL] = to_packed<Vector3, PackedVector3Array>(rb.normals);
	arrays[Mesh::ARRAY_COLOR] = to_packed<Color, PackedColorArray>(rb.colors);
	arrays[Mesh::ARRAY_TEX_UV] = to_packed<Vector2, PackedVector2Array>(rb.uvs);
	arrays[Mesh::ARRAY_TEX_UV2] = to_packed<Vector2, PackedVector2Array>(rb.uv2s);
	arrays[Mesh::ARRAY_INDEX] = to_packed<int32_t, PackedInt32Array>(rb.indices);
	out["surface"] = arrays;
	out["tuft_xforms"] = rb.tuft_xforms;
	out["tuft_colors"] = rb.tuft_colors;
	return out;
}
