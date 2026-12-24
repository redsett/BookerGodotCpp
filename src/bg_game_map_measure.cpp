#include "bg_game_map_measure.hpp"

#include <godot_cpp/variant/packed_byte_array.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

using namespace godot;

namespace
{
constexpr float NO_GROUND = -1000.0f;
constexpr float FAR = 1.0e12f;
// Meters the picture's values are kept within; half floats lose detail past that and nothing reads it.
constexpr float MOST = 60.0f;

struct Grid
{
	int size = 0;
	float pixels_per_meter = 1.0f;
	float half_map = 0.0f;

	float to_pixel(float p_meters) const { return (p_meters + half_map) * pixels_per_meter - 0.5f; }
	float to_meters(int p_pixel) const { return (p_pixel + 0.5f) / pixels_per_meter - half_map; }
};

// Marks the pixels some triangle covers above p_level.
void mark_above(const PackedVector3Array &p_corners, float p_level, const Grid &p_grid, std::vector<uint8_t> &r_marked)
{
	std::vector<float> heights(r_marked.size(), NO_GROUND);
	const Vector3 *corners = p_corners.ptr();
	for (int64_t i = 0; i + 2 < p_corners.size(); i += 3)
	{
		const float ax = p_grid.to_pixel(corners[i].x), ay = p_grid.to_pixel(corners[i].z), ah = corners[i].y;
		const float bx = p_grid.to_pixel(corners[i + 1].x), by = p_grid.to_pixel(corners[i + 1].z), bh = corners[i + 1].y;
		const float cx = p_grid.to_pixel(corners[i + 2].x), cy = p_grid.to_pixel(corners[i + 2].z), ch = corners[i + 2].y;
		const float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
		if (std::fabs(area) < 1.0e-6f || std::max({ah, bh, ch}) <= p_level)
			continue;
		const int x0 = std::max(0, (int)std::ceil(std::min({ax, bx, cx}) - 0.01f));
		const int x1 = std::min(p_grid.size - 1, (int)std::floor(std::max({ax, bx, cx}) + 0.01f));
		const int y0 = std::max(0, (int)std::ceil(std::min({ay, by, cy}) - 0.01f));
		const int y1 = std::min(p_grid.size - 1, (int)std::floor(std::max({ay, by, cy}) + 0.01f));
		for (int y = y0; y <= y1; y++)
		{
			for (int x = x0; x <= x1; x++)
			{
				const float u = ((cx - bx) * (y - by) - (cy - by) * (x - bx)) / area;
				const float v = ((ax - cx) * (y - cy) - (ay - cy) * (x - cx)) / area;
				const float w = 1.0f - u - v;
				if (u < -0.01f || v < -0.01f || w < -0.01f)
					continue;
				float &height = heights[(size_t)y * p_grid.size + x];
				height = std::max(height, u * ah + v * bh + w * ch);
			}
		}
	}
	for (size_t i = 0; i < r_marked.size(); i++)
		r_marked[i] = heights[i] > p_level;
}

// Squared pixels along one row or column to the nearest marked one (Felzenszwalb and Huttenlocher's distance transform).
struct LineTransform
{
	std::vector<float> line;
	std::vector<int> owners;
	std::vector<float> borders;

	explicit LineTransform(int p_size) : line(p_size), owners(p_size), borders(p_size + 1) {}

	void run(float *p_grid, int p_stride)
	{
		const int size = (int)line.size();
		for (int i = 0; i < size; i++)
			line[i] = p_grid[(size_t)i * p_stride];
		int last = -1;
		for (int i = 0; i < size; i++)
		{
			if (line[i] >= FAR)
				continue;
			float border = -INFINITY;
			while (last >= 0)
			{
				const int owner = owners[last];
				border = ((line[i] + (float)i * i) - (line[owner] + (float)owner * owner)) / (2.0f * (i - owner));
				if (border > borders[last])
					break;
				last--;
				border = -INFINITY;
			}
			last++;
			owners[last] = i;
			borders[last] = border;
			borders[last + 1] = INFINITY;
		}
		if (last < 0)
			return;
		int current = 0;
		for (int i = 0; i < size; i++)
		{
			while (borders[current + 1] < i)
				current++;
			const float offset = (float)(i - owners[current]);
			p_grid[(size_t)i * p_stride] = offset * offset + line[owners[current]];
		}
	}
};

std::vector<float> get_squared_distances(const std::vector<uint8_t> &p_marked, uint8_t p_value, int p_size)
{
	std::vector<float> grid(p_marked.size());
	for (size_t i = 0; i < grid.size(); i++)
		grid[i] = p_marked[i] == p_value ? 0.0f : FAR;
	LineTransform transform(p_size);
	for (int x = 0; x < p_size; x++)
		transform.run(grid.data() + x, p_size);
	for (int y = 0; y < p_size; y++)
		transform.run(grid.data() + (size_t)y * p_size, 1);
	return grid;
}

// Meters from each pixel to the border of the marked ones: below 0 on them, above 0 off them.
std::vector<float> get_signed_distances(const std::vector<uint8_t> &p_marked, const Grid &p_grid)
{
	std::vector<float> to_marked = get_squared_distances(p_marked, 1, p_grid.size);
	const std::vector<float> to_unmarked = get_squared_distances(p_marked, 0, p_grid.size);
	for (size_t i = 0; i < to_marked.size(); i++)
	{
		const float pixels = p_marked[i] ? 0.5f - std::sqrt(to_unmarked[i]) : std::sqrt(to_marked[i]) - 0.5f;
		to_marked[i] = pixels / p_grid.pixels_per_meter;
	}
	return to_marked;
}

float get_segment_distance_squared(const Vector2 &p_point, const Vector2 &p_a, const Vector2 &p_b)
{
	const Vector2 along = p_b - p_a;
	const float length_squared = along.length_squared();
	const float share = length_squared > 0.0f ? std::min(1.0f, std::max(0.0f, (float)(p_point - p_a).dot(along) / length_squared)) : 0.0f;
	return p_point.distance_squared_to(p_a + along * share);
}

void lower_to_segment(std::vector<float> &r_road, const Vector2 &p_a, const Vector2 &p_b, const Grid &p_grid)
{
	constexpr float REACH = 8.0f;
	const int x0 = std::max(0, (int)p_grid.to_pixel(std::min(p_a.x, p_b.x) - REACH));
	const int x1 = std::min(p_grid.size - 1, (int)p_grid.to_pixel(std::max(p_a.x, p_b.x) + REACH) + 1);
	const int y0 = std::max(0, (int)p_grid.to_pixel(std::min(p_a.y, p_b.y) - REACH));
	const int y1 = std::min(p_grid.size - 1, (int)p_grid.to_pixel(std::max(p_a.y, p_b.y) + REACH) + 1);
	for (int y = y0; y <= y1; y++)
	{
		for (int x = x0; x <= x1; x++)
		{
			float &best = r_road[(size_t)y * p_grid.size + x];
			best = std::min(best, std::sqrt(get_segment_distance_squared(Vector2(p_grid.to_meters(x), p_grid.to_meters(y)), p_a, p_b)));
		}
	}
}

void mark_inside(const PackedVector2Array &p_edge, const Grid &p_grid, std::vector<uint8_t> &r_marked)
{
	const int64_t count = p_edge.size();
	std::vector<float> crossings;
	for (int y = 0; y < p_grid.size; y++)
	{
		// Where this row crosses the line; the inside lies between pairs of crossings.
		const float z = p_grid.to_meters(y);
		crossings.clear();
		for (int64_t i = 0; i < count; i++)
		{
			const Vector2 a = p_edge[i], b = p_edge[(i + 1) % count];
			if ((a.y > z) != (b.y > z))
				crossings.push_back(a.x + (b.x - a.x) * (z - a.y) / (b.y - a.y));
		}
		std::sort(crossings.begin(), crossings.end());
		for (size_t pair = 0; pair + 1 < crossings.size(); pair += 2)
		{
			const int from = std::max(0, (int)std::ceil(p_grid.to_pixel(crossings[pair])));
			const int to = std::min(p_grid.size, (int)std::ceil(p_grid.to_pixel(crossings[pair + 1])));
			for (int x = from; x < to; x++)
				r_marked[(size_t)y * p_grid.size + x] = 1;
		}
	}
}

// Meters past the closed line, below 0 inside it.
float get_edge_distance(const PackedVector2Array &p_edge, const Vector2 &p_point)
{
	const Vector2 *edge = p_edge.ptr();
	const int64_t count = p_edge.size();
	float best = INFINITY;
	bool is_inside = false;
	for (int64_t i = 0; i < count; i++)
	{
		const Vector2 &a = edge[i];
		const Vector2 &b = edge[(i + 1) % count];
		best = std::min(best, get_segment_distance_squared(p_point, a, b));
		if ((a.y > p_point.y) != (b.y > p_point.y) && p_point.x < a.x + (b.x - a.x) * (p_point.y - a.y) / (b.y - a.y))
			is_inside = !is_inside;
	}
	return is_inside ? -std::sqrt(best) : std::sqrt(best);
}
} // namespace

void BG_GameMapMeasure::_bind_methods()
{
	ClassDB::bind_static_method("BG_GameMapMeasure", D_METHOD("measure_distances", "ground", "models", "roads", "edge", "sea_level", "model_inset", "map_size", "resolution"), &BG_GameMapMeasure::measure_distances);
	ClassDB::bind_static_method("BG_GameMapMeasure", D_METHOD("place_banks", "edge", "bank_seed", "reach", "reach_south", "near_size", "far_size", "spacing"), &BG_GameMapMeasure::place_banks);
}

Ref<Image> BG_GameMapMeasure::measure_distances(const PackedVector3Array &p_ground, const PackedVector3Array &p_models,
	const TypedArray<PackedVector2Array> &p_roads, const PackedVector2Array &p_edge, float p_sea_level, float p_model_inset,
	float p_map_size, int p_resolution)
{
	ERR_FAIL_COND_V(p_resolution < 2 || p_map_size <= 0.0f, Ref<Image>());
	Grid grid;
	grid.size = p_resolution;
	grid.pixels_per_meter = p_resolution / p_map_size;
	grid.half_map = p_map_size * 0.5f;
	const size_t count = (size_t)p_resolution * p_resolution;

	std::vector<uint8_t> marked(count, 0);
	mark_above(p_ground, p_sea_level, grid, marked);
	std::vector<float> shore = get_signed_distances(marked, grid);
	if (!p_models.is_empty())
	{
		mark_above(p_models, p_sea_level, grid, marked);
		const std::vector<float> models = get_signed_distances(marked, grid);
		for (size_t i = 0; i < count; i++)
			shore[i] = std::min(shore[i], models[i] + p_model_inset);
	}

	std::vector<float> road(count, MOST);
	for (int64_t i = 0; i < p_roads.size(); i++)
	{
		const PackedVector2Array line = p_roads[i];
		for (int64_t k = 0; k + 1 < line.size(); k++)
			lower_to_segment(road, line[k], line[k + 1], grid);
	}

	std::fill(marked.begin(), marked.end(), (uint8_t)0);
	// Without an edge the whole map is inside.
	std::vector<float> edge(count, -MOST);
	if (p_edge.size() > 2)
	{
		mark_inside(p_edge, grid, marked);
		edge = get_signed_distances(marked, grid);
	}

	PackedByteArray bytes;
	bytes.resize((int64_t)(count * 3 * sizeof(float)));
	float *values = reinterpret_cast<float *>(bytes.ptrw());
	for (size_t i = 0; i < count; i++)
	{
		values[i * 3] = std::min(MOST, std::max(-MOST, shore[i]));
		values[i * 3 + 1] = road[i];
		values[i * 3 + 2] = std::min(MOST, std::max(-MOST, edge[i]));
	}
	Ref<Image> image = Image::create_from_data(p_resolution, p_resolution, false, Image::FORMAT_RGBF, bytes);
	image->convert(Image::FORMAT_RGBH);
	return image;
}

PackedFloat32Array BG_GameMapMeasure::place_banks(const PackedVector2Array &p_edge, int64_t p_seed, const Vector2 &p_reach,
	float p_reach_south, const Vector2 &p_near_size, const Vector2 &p_far_size, float p_spacing)
{
	// Random tries per square meter: enough to leave no hole a bank would fit in.
	constexpr float TRIES = 0.05f;
	constexpr float FAR_FROM = 8.0f, FAR_TO = 60.0f;
	PackedFloat32Array banks;
	if (p_edge.size() < 3 || p_spacing <= 0.0f)
		return banks;
	Vector2 low = p_edge[0], high = p_edge[0];
	for (const Vector2 &point : p_edge)
	{
		low = low.min(point);
		high = high.max(point);
	}
	low -= Vector2(p_reach.y, p_reach.y);
	high += Vector2(p_reach.y, std::min((float)p_reach.y, p_reach_south));

	// Banks by the cell their middle is in, so each try only looks at its neighbors.
	const float widest = std::max({(float)p_near_size.x, (float)p_near_size.y, (float)p_far_size.x, (float)p_far_size.y});
	const float cell = std::max(1.0f, widest * 2.0f * p_spacing);
	const int columns = (int)((high.x - low.x) / cell) + 1;
	const int rows = (int)((high.y - low.y) / cell) + 1;
	std::vector<std::vector<Vector3>> cells((size_t)columns * rows);

	std::mt19937 random((uint32_t)p_seed);
	// The standard library's own distributions differ between compilers.
	const auto between = [&random](float p_from, float p_to) { return p_from + (p_to - p_from) * (random() / 4294967296.0f); };
	const int tries = (int)((high.x - low.x) * (high.y - low.y) * TRIES);
	for (int i = 0; i < tries; i++)
	{
		const Vector2 point(between(low.x, high.x), between(low.y, high.y));
		const float near_size = between(p_near_size.x, p_near_size.y);
		const float far_size = between(p_far_size.x, p_far_size.y);
		const float past = get_edge_distance(p_edge, point);
		if (past < p_reach.x || past > p_reach.y)
			continue;
		const float t = std::min(1.0f, std::max(0.0f, (past - FAR_FROM) / (FAR_TO - FAR_FROM)));
		const float far = t * t * (3.0f - 2.0f * t);
		const float size = near_size + (far_size - near_size) * far;
		const int column = std::min(columns - 1, (int)((point.x - low.x) / cell));
		const int row = std::min(rows - 1, (int)((point.y - low.y) / cell));
		bool is_taken = false;
		for (int y = std::max(0, row - 1); y <= std::min(rows - 1, row + 1) && !is_taken; y++)
		{
			for (int x = std::max(0, column - 1); x <= std::min(columns - 1, column + 1) && !is_taken; x++)
			{
				for (const Vector3 &other : cells[(size_t)y * columns + x])
				{
					// A little farther apart far out, where nobody sees the ground.
					const float apart = (other.z + size) * p_spacing * (1.0f + 0.15f * far);
					if (point.distance_squared_to(Vector2(other.x, other.y)) < apart * apart)
					{
						is_taken = true;
						break;
					}
				}
			}
		}
		if (is_taken)
			continue;
		cells[(size_t)row * columns + column].push_back(Vector3(point.x, point.y, size));
		banks.push_back(point.x);
		banks.push_back(point.y);
		banks.push_back(size);
		banks.push_back(past);
	}
	return banks;
}
