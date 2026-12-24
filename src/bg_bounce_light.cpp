#include "bg_bounce_light.hpp"

#include <godot_cpp/classes/framebuffer_cache_rd.hpp>
#include <godot_cpp/classes/rd_framebuffer_pass.hpp>
#include <godot_cpp/classes/rd_pipeline_color_blend_state.hpp>
#include <godot_cpp/classes/rd_pipeline_color_blend_state_attachment.hpp>
#include <godot_cpp/classes/rd_pipeline_depth_stencil_state.hpp>
#include <godot_cpp/classes/rd_pipeline_multisample_state.hpp>
#include <godot_cpp/classes/rd_pipeline_rasterization_state.hpp>
#include <godot_cpp/classes/rd_sampler_state.hpp>
#include <godot_cpp/classes/rd_shader_spirv.hpp>
#include <godot_cpp/classes/rd_texture_format.hpp>
#include <godot_cpp/classes/rd_texture_view.hpp>
#include <godot_cpp/classes/render_scene_data.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/uniform_set_cache_rd.hpp>
#include <godot_cpp/variant/projection.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
constexpr int CASCADES = 7;
constexpr int BASE_DIRECTIONS = 8; // The same as in bounce_common.glslinc.
constexpr int GROUP_SIZE = 8; // The compute shaders' local size, across and down.
// How far the finest cascade's rays go, in half size pixels on a screen REFERENCE_HEIGHT tall. Each coarser cascade's
// go twice as far as the one before, so all of them reach 127 times this. Longer would leave gaps between a cascade's
// rays wider than a small light, which then flickers as the camera moves.
constexpr float BASE_INTERVAL = 4.0f;
constexpr float REFERENCE_HEIGHT = 1080.0f;

const char *PASS_NAMES[] = { "prepare", "mips", "cascade", "gather", "apply", "apply_msaa", "effects" };
// The pictures live in the viewport's buffers under this name, so they follow its size and go with it.
const char *CONTEXT = "booker_bounce_light";

// Matches Params in bounce_common.glslinc.
struct Params {
	float view_to_world[16];
	float world_to_mask[16];
	float projection[4];
	float depth_size[4];
	float half_size[4];
	float tint_strength[4];
	float light[4];
	float grid[4];
	float misc[4];
};

// Matches Push in bounce_cascade.glsl.
struct CascadePush {
	int32_t size[2];
	int32_t coarser_size[2];
	int32_t cascade;
	int32_t directions;
	int32_t has_coarser;
	int32_t pad;
};

void store_transform(const Transform3D &p_from, float *r_to)
{
	for (int column = 0; column < 3; column++) {
		const Vector3 axis = p_from.basis.get_column(column);
		r_to[column * 4 + 0] = axis.x;
		r_to[column * 4 + 1] = axis.y;
		r_to[column * 4 + 2] = axis.z;
		r_to[column * 4 + 3] = 0.0f;
	}
	r_to[12] = p_from.origin.x;
	r_to[13] = p_from.origin.y;
	r_to[14] = p_from.origin.z;
	r_to[15] = 1.0f;
}

template <typename T>
PackedByteArray to_bytes(const T &p_struct)
{
	PackedByteArray bytes;
	bytes.resize(sizeof(T));
	memcpy(bytes.ptrw(), &p_struct, sizeof(T));
	return bytes;
}

Vector2i divide_up(const Vector2i &p_size, int p_by)
{
	return Vector2i(std::max((p_size.x + p_by - 1) / p_by, 1), std::max((p_size.y + p_by - 1) / p_by, 1));
}

StringName get_cascade_name(int p_cascade)
{
	return StringName(String("cascade_") + String::num_int64(p_cascade));
}

RenderSceneBuffersRD *get_buffers(RenderData *p_render_data)
{
	return p_render_data != nullptr ? Object::cast_to<RenderSceneBuffersRD>(p_render_data->get_render_scene_buffers().ptr()) : nullptr;
}
} // namespace

#pragma region Settings
BG_BounceLight::BG_BounceLight()
{
	set_effect_callback_type(EFFECT_CALLBACK_TYPE_POST_OPAQUE);
	set_access_resolved_color(true);
	set_access_resolved_depth(true);
	set_needs_normal_roughness(true);
}

void BG_BounceLight::set_shaders(const Dictionary &p_shaders)
{
	std::lock_guard<std::mutex> lock(settings_mutex);
	for (int i = 0; i < PASS_MAX; i++) {
		shader_files[i] = p_shaders.get(PASS_NAMES[i], Variant());
	}
}

BG_BounceLight::Settings BG_BounceLight::_get_settings() const
{
	std::lock_guard<std::mutex> lock(settings_mutex);
	return settings;
}

#define BOUNCE_LIGHT_SETTING(m_type, m_argument, m_name, m_value)     \
	void BG_BounceLight::set_##m_name(m_argument p_value)             \
	{                                                                 \
		std::lock_guard<std::mutex> lock(settings_mutex);             \
		settings.m_name = m_value;                                    \
	}                                                                 \
	m_type BG_BounceLight::get_##m_name() const                       \
	{                                                                 \
		return _get_settings().m_name;                                \
	}

BOUNCE_LIGHT_SETTING(float, float, strength, std::max(p_value, 0.0f))
BOUNCE_LIGHT_SETTING(float, float, reach, std::max(p_value, 0.01f))
BOUNCE_LIGHT_SETTING(float, float, threshold, std::max(p_value, 0.0f))
BOUNCE_LIGHT_SETTING(float, float, blocking, std::clamp(p_value, 0.0f, 1.0f))
BOUNCE_LIGHT_SETTING(float, float, effects_strength, std::max(p_value, 0.0f))
BOUNCE_LIGHT_SETTING(int, int, probe_pixels, std::clamp(p_value, 2, 16))
BOUNCE_LIGHT_SETTING(bool, bool, bounce_only, p_value)
BOUNCE_LIGHT_SETTING(Color, const Color &, tint, p_value)

#undef BOUNCE_LIGHT_SETTING

void BG_BounceLight::set_source_mask(const Ref<Texture2D> &p_mask, const Transform3D &p_uv_from_world)
{
	std::lock_guard<std::mutex> lock(settings_mutex);
	settings.mask = p_mask;
	settings.mask_uv_from_world = p_uv_from_world;
}
#pragma endregion

#pragma region Setting up
bool BG_BounceLight::_setup()
{
	if (rd != nullptr) {
		return !failed;
	}
	rd = RenderingServer::get_singleton()->get_rendering_device();
	if (rd == nullptr) {
		return false;
	}
	failed = true;

	Ref<RDShaderFile> files[PASS_MAX];
	{
		std::lock_guard<std::mutex> lock(settings_mutex);
		std::copy(std::begin(shader_files), std::end(shader_files), std::begin(files));
	}
	for (int i = 0; i < PASS_MAX; i++) {
		ERR_FAIL_COND_V_MSG(files[i].is_null(), false, vformat("BG_BounceLight: no shader for the %s pass.", PASS_NAMES[i]));
		const Ref<RDShaderSPIRV> spirv = files[i]->get_spirv();
		ERR_FAIL_COND_V_MSG(spirv.is_null(), false, vformat("BG_BounceLight: the %s shader didn't compile: %s", PASS_NAMES[i], files[i]->get_base_error()));
		shaders[i] = rd->shader_create_from_spirv(spirv, String("BG_BounceLight ") + PASS_NAMES[i]);
		ERR_FAIL_COND_V(!shaders[i].is_valid(), false);
		if (i != PASS_APPLY_MSAA) {
			pipelines[i] = rd->compute_pipeline_create(shaders[i]);
		}
	}

	params_buffer = rd->uniform_buffer_create(sizeof(Params));

	Ref<RDSamplerState> sampler;
	sampler.instantiate();
	nearest_sampler = rd->sampler_create(sampler);
	sampler->set_min_filter(RenderingDevice::SAMPLER_FILTER_LINEAR);
	sampler->set_mag_filter(RenderingDevice::SAMPLER_FILTER_LINEAR);
	sampler->set_mip_filter(RenderingDevice::SAMPLER_FILTER_LINEAR);
	linear_sampler = rd->sampler_create(sampler);

	// Stands in for the coarser cascade of the coarsest one, and for a missing mask or effects picture.
	Ref<RDTextureFormat> format;
	format.instantiate();
	format->set_format(RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT);
	format->set_texture_type(RenderingDevice::TEXTURE_TYPE_2D_ARRAY);
	format->set_array_layers(2);
	format->set_usage_bits(RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT);
	Ref<RDTextureView> view;
	view.instantiate();
	black_texture = rd->texture_create(format, view);
	rd->texture_clear(black_texture, Color(0, 0, 0, 0), 0, 1, 0, 2);

	failed = false;
	return true;
}

void BG_BounceLight::_make_msaa_pipeline(int64_t p_format, RenderingDevice::TextureSamples p_samples)
{
	if (p_format == msaa_format) {
		return;
	}
	if (pipelines[PASS_APPLY_MSAA].is_valid()) {
		rd->free_rid(pipelines[PASS_APPLY_MSAA]);
	}
	msaa_format = p_format;

	Ref<RDPipelineRasterizationState> rasterization;
	rasterization.instantiate();
	Ref<RDPipelineMultisampleState> multisample;
	multisample.instantiate();
	multisample->set_sample_count(p_samples);
	Ref<RDPipelineDepthStencilState> depth_stencil;
	depth_stencil.instantiate();
	Ref<RDPipelineColorBlendStateAttachment> attachment;
	attachment.instantiate();
	attachment->set_enable_blend(true);
	attachment->set_src_color_blend_factor(RenderingDevice::BLEND_FACTOR_ONE);
	attachment->set_dst_color_blend_factor(RenderingDevice::BLEND_FACTOR_ONE);
	attachment->set_src_alpha_blend_factor(RenderingDevice::BLEND_FACTOR_ZERO);
	attachment->set_dst_alpha_blend_factor(RenderingDevice::BLEND_FACTOR_ONE);
	Ref<RDPipelineColorBlendState> blend;
	blend.instantiate();
	TypedArray<Ref<RDPipelineColorBlendStateAttachment>> attachments;
	attachments.push_back(attachment);
	blend->set_attachments(attachments);
	pipelines[PASS_APPLY_MSAA] = rd->render_pipeline_create(shaders[PASS_APPLY_MSAA], p_format, RenderingDevice::INVALID_FORMAT_ID,
			RenderingDevice::RENDER_PRIMITIVE_TRIANGLES, rasterization, multisample, depth_stencil, blend);
}

void BG_BounceLight::_make_textures(RenderSceneBuffersRD *p_buffers, const Vector2i &p_half, const Vector2i &p_probes, int p_mips)
{
	// The viewport drops its pictures when its size changes, but not when the probe spacing does.
	if (p_buffers->has_texture(CONTEXT, "light")) {
		if (p_buffers->get_texture_slice_size(CONTEXT, "light", 0) == p_probes && p_buffers->get_texture_slice_size(CONTEXT, "source", 0) == p_half) {
			return;
		}
		p_buffers->clear_context(CONTEXT);
	}
	const uint32_t usage = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_STORAGE_BIT | RenderingDevice::TEXTURE_USAGE_CAN_COPY_TO_BIT;
	const auto make = [&](const StringName &p_name, const Vector2i &p_size, int p_layers, int p_levels, RenderingDevice::DataFormat p_format = RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT) {
		return p_buffers->create_texture(CONTEXT, p_name, p_format, usage,
				RenderingDevice::TEXTURE_SAMPLES_1, p_size, p_layers, p_levels, true, false);
	};
	make("source", p_half, 1, p_mips);
	make("surface", p_half, 1, p_mips);
	// 16 bits would round depths to steps of a centimeter, and flat ground would shade itself in bands that crawl as the
	// camera moves.
	make("source_depth", p_half, 1, p_mips, RenderingDevice::DATA_FORMAT_R32_SFLOAT);
	make("surface_depth", p_half, 1, p_mips, RenderingDevice::DATA_FORMAT_R32_SFLOAT);
	make("lit", p_half, 1, 1);
	make("light", p_probes, 1, 1);
	rd->texture_clear(make("effects", p_half, 1, 1), Color(0, 0, 0, 0), 0, 1, 0, 1);
	for (int i = 0; i < CASCADES; i++) {
		make(get_cascade_name(i), divide_up(p_probes, 1 << i), BASE_DIRECTIONS << i, 1);
	}
}

void BG_BounceLight::_notification(int p_what)
{
	if (p_what != NOTIFICATION_PREDELETE || rd == nullptr) {
		return;
	}
	// Freeing a shader frees its pipelines.
	for (const RID &rid : shaders) {
		if (rid.is_valid()) {
			rd->free_rid(rid);
		}
	}
	for (const RID &rid : { params_buffer, linear_sampler, nearest_sampler, black_texture }) {
		if (rid.is_valid()) {
			rd->free_rid(rid);
		}
	}
	rd = nullptr;
}
#pragma endregion

#pragma region Drawing
Ref<RDUniform> BG_BounceLight::_texture(int p_binding, const RID &p_texture, bool p_linear) const
{
	Ref<RDUniform> uniform;
	uniform.instantiate();
	uniform->set_uniform_type(RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE);
	uniform->set_binding(p_binding);
	uniform->add_id(p_linear ? linear_sampler : nearest_sampler);
	uniform->add_id(p_texture);
	return uniform;
}

Ref<RDUniform> BG_BounceLight::_image(int p_binding, const RID &p_texture) const
{
	Ref<RDUniform> uniform;
	uniform.instantiate();
	uniform->set_uniform_type(RenderingDevice::UNIFORM_TYPE_IMAGE);
	uniform->set_binding(p_binding);
	uniform->add_id(p_texture);
	return uniform;
}

RID BG_BounceLight::_get_params_set(Pass p_pass)
{
	Ref<RDUniform> uniform;
	uniform.instantiate();
	uniform->set_uniform_type(RenderingDevice::UNIFORM_TYPE_UNIFORM_BUFFER);
	uniform->set_binding(0);
	uniform->add_id(params_buffer);
	TypedArray<Ref<RDUniform>> uniforms;
	uniforms.push_back(uniform);
	return UniformSetCacheRD::get_cache(shaders[p_pass], 0, uniforms);
}

void BG_BounceLight::_bind(int64_t p_list, Pass p_pass, const TypedArray<Ref<RDUniform>> &p_uniforms)
{
	rd->compute_list_bind_compute_pipeline(p_list, pipelines[p_pass]);
	rd->compute_list_bind_uniform_set(p_list, _get_params_set(p_pass), 0);
	rd->compute_list_bind_uniform_set(p_list, UniformSetCacheRD::get_cache(shaders[p_pass], 1, p_uniforms), 1);
}

void BG_BounceLight::_dispatch(int64_t p_list, const Vector2i &p_size, int p_layers)
{
	const Vector2i groups = divide_up(p_size, GROUP_SIZE);
	rd->compute_list_dispatch(p_list, groups.x, groups.y, p_layers);
	rd->compute_list_add_barrier(p_list); // Every pass reads what the one before wrote.
}

void BG_BounceLight::_write_params(const Settings &p_settings, RenderData *p_render_data, const Vector2i &p_full, const Vector2i &p_half, bool p_masked)
{
	const RenderSceneData *scene = p_render_data->get_render_scene_data();
	const Projection projection = scene->get_cam_projection();
	const Color tint = p_settings.tint.srgb_to_linear();
	Params params = {};
	store_transform(scene->get_cam_transform(), params.view_to_world);
	store_transform(p_settings.mask_uv_from_world, params.world_to_mask);
	params.projection[0] = projection.columns[0][0];
	params.projection[1] = projection.columns[1][1];
	params.projection[2] = projection.columns[2][0];
	params.projection[3] = projection.columns[2][1];
	params.depth_size[0] = projection.columns[2][2];
	params.depth_size[1] = projection.columns[3][2];
	params.depth_size[2] = p_full.x;
	params.depth_size[3] = p_full.y;
	params.half_size[0] = p_half.x;
	params.half_size[1] = p_half.y;
	params.half_size[2] = 1.0f / p_half.x;
	params.half_size[3] = 1.0f / p_half.y;
	params.tint_strength[0] = tint.r;
	params.tint_strength[1] = tint.g;
	params.tint_strength[2] = tint.b;
	params.tint_strength[3] = p_settings.strength;
	params.light[0] = p_settings.reach;
	params.light[1] = p_settings.threshold;
	params.light[2] = p_settings.blocking;
	params.light[3] = p_settings.effects_strength;
	params.grid[0] = p_settings.probe_pixels * 0.5f;
	params.grid[1] = BASE_INTERVAL * p_full.y / REFERENCE_HEIGHT;
	params.grid[2] = CASCADES;
	params.grid[3] = p_masked ? 1.0f : 0.0f;
	params.misc[0] = p_settings.bounce_only ? 1.0f : 0.0f;
	rd->buffer_update(params_buffer, 0, sizeof(Params), to_bytes(params));
}

void BG_BounceLight::_render_callback(int32_t p_effect_callback_type, RenderData *p_render_data)
{
	const Settings now = _get_settings();
	RenderSceneBuffersRD *buffers = get_buffers(p_render_data);
	if (now.strength <= 0.0f || buffers == nullptr || !_setup()) {
		return;
	}
	const Vector2i full = buffers->get_internal_size();
	// An orthographic camera's depth reads differently, and its rays don't meet at the camera.
	if (full.x < 16 || full.y < 16 || p_render_data->get_render_scene_data()->get_cam_projection().is_orthogonal()) {
		return;
	}
	if (!buffers->has_texture("forward_clustered", "normal_roughness")) {
		return;
	}
	const RID normal = buffers->get_texture("forward_clustered", "normal_roughness");
	const RID color = buffers->get_color_layer(0);
	const RID depth = buffers->get_depth_layer(0);

	const Vector2i half = divide_up(full, 2);
	const Vector2i probes = divide_up(full, now.probe_pixels);
	const int mips = std::clamp(int(std::floor(std::log2(std::min(half.x, half.y)))), 1, 7);
	_make_textures(buffers, half, probes, mips);

	RID mask;
	if (now.mask.is_valid()) {
		mask = RenderingServer::get_singleton()->texture_get_rd_texture(now.mask->get_rid());
	}
	_write_params(now, p_render_data, full, half, mask.is_valid());

	const RID source = buffers->get_texture(CONTEXT, "source");
	const RID surface = buffers->get_texture(CONTEXT, "surface");
	const RID source_depth = buffers->get_texture(CONTEXT, "source_depth");
	const RID surface_depth = buffers->get_texture(CONTEXT, "surface_depth");
	const RID light = buffers->get_texture(CONTEXT, "light");
	const auto get_level = [&](const char *p_name, int p_mip) {
		return buffers->get_texture_slice(CONTEXT, p_name, 0, p_mip, 1, 1);
	};

	rd->draw_command_begin_label("Bounce light", Color(1, 0.8, 0.4));
	int64_t list = rd->compute_list_begin();

	TypedArray<Ref<RDUniform>> uniforms;
	uniforms.push_back(_texture(0, color));
	uniforms.push_back(_texture(1, depth));
	uniforms.push_back(_texture(2, normal));
	uniforms.push_back(_texture(3, buffers->get_texture(CONTEXT, "effects"), true));
	uniforms.push_back(_texture(4, mask.is_valid() ? mask : buffers->get_texture(CONTEXT, "effects"), true));
	uniforms.push_back(_image(5, get_level("source", 0)));
	uniforms.push_back(_image(6, get_level("surface", 0)));
	uniforms.push_back(_image(7, buffers->get_texture(CONTEXT, "lit")));
	uniforms.push_back(_image(8, get_level("source_depth", 0)));
	uniforms.push_back(_image(9, get_level("surface_depth", 0)));
	_bind(list, PASS_PREPARE, uniforms);
	_dispatch(list, half);

	for (int mip = 1; mip < mips; mip++) {
		uniforms = TypedArray<Ref<RDUniform>>();
		uniforms.push_back(_texture(0, get_level("source", mip - 1)));
		uniforms.push_back(_texture(1, get_level("surface", mip - 1)));
		uniforms.push_back(_texture(2, get_level("source_depth", mip - 1)));
		uniforms.push_back(_texture(3, get_level("surface_depth", mip - 1)));
		uniforms.push_back(_image(4, get_level("source", mip)));
		uniforms.push_back(_image(5, get_level("surface", mip)));
		uniforms.push_back(_image(6, get_level("source_depth", mip)));
		uniforms.push_back(_image(7, get_level("surface_depth", mip)));
		_bind(list, PASS_MIPS, uniforms);
		_dispatch(list, buffers->get_texture_slice_size(CONTEXT, "source", mip));
	}

	for (int i = CASCADES - 1; i >= 0; i--) {
		const bool has_coarser = i + 1 < CASCADES;
		const Vector2i size = divide_up(probes, 1 << i);
		const Vector2i coarser_size = divide_up(probes, 2 << i);
		uniforms = TypedArray<Ref<RDUniform>>();
		uniforms.push_back(_texture(0, source, true));
		uniforms.push_back(_texture(1, surface, true));
		uniforms.push_back(_texture(2, has_coarser ? buffers->get_texture(CONTEXT, get_cascade_name(i + 1)) : black_texture));
		uniforms.push_back(_texture(3, source_depth, true));
		uniforms.push_back(_texture(4, surface_depth, true));
		uniforms.push_back(_image(5, buffers->get_texture(CONTEXT, get_cascade_name(i))));
		_bind(list, PASS_CASCADE, uniforms);
		const CascadePush push = { { size.x, size.y }, { coarser_size.x, coarser_size.y }, i, BASE_DIRECTIONS << i, has_coarser ? 1 : 0, 0 };
		rd->compute_list_set_push_constant(list, to_bytes(push), sizeof(CascadePush));
		_dispatch(list, size, BASE_DIRECTIONS << i);
	}

	uniforms = TypedArray<Ref<RDUniform>>();
	uniforms.push_back(_texture(0, buffers->get_texture(CONTEXT, get_cascade_name(0))));
	uniforms.push_back(_image(1, light));
	_bind(list, PASS_GATHER, uniforms);
	_dispatch(list, probes);

	uniforms = TypedArray<Ref<RDUniform>>();
	uniforms.push_back(_texture(0, light));
	uniforms.push_back(_texture(1, get_level("surface", 0)));
	uniforms.push_back(_texture(2, get_level("surface_depth", 0)));
	uniforms.push_back(_texture(3, depth));
	uniforms.push_back(_texture(4, normal));
	if (buffers->get_msaa_3d() == RenderingServer::VIEWPORT_MSAA_DISABLED) {
		uniforms.push_back(_image(5, color));
		_bind(list, PASS_APPLY, uniforms);
		_dispatch(list, full);
		rd->compute_list_end();
	} else {
		rd->compute_list_end();
		uniforms.push_back(_texture(5, color));
		TypedArray<RID> targets;
		targets.push_back(buffers->get_color_layer(0, true));
		const RID framebuffer = FramebufferCacheRD::get_cache_multipass(targets, TypedArray<Ref<RDFramebufferPass>>(), 1);
		_make_msaa_pipeline(rd->framebuffer_get_format(framebuffer), buffers->get_texture_samples());
		const int64_t draw_list = rd->draw_list_begin(framebuffer);
		rd->draw_list_bind_render_pipeline(draw_list, pipelines[PASS_APPLY_MSAA]);
		rd->draw_list_bind_uniform_set(draw_list, _get_params_set(PASS_APPLY_MSAA), 0);
		rd->draw_list_bind_uniform_set(draw_list, UniformSetCacheRD::get_cache(shaders[PASS_APPLY_MSAA], 1, uniforms), 1);
		rd->draw_list_draw(draw_list, false, 1, 3);
		rd->draw_list_end();
	}
	rd->draw_command_end_label();
}

void BG_BounceLight::capture_effects(RenderData *p_render_data)
{
	const Settings now = _get_settings();
	RenderSceneBuffersRD *buffers = get_buffers(p_render_data);
	// _render_callback set everything up earlier in the frame, or skipped it.
	if (now.strength <= 0.0f || now.effects_strength <= 0.0f || rd == nullptr || failed || buffers == nullptr || !buffers->has_texture(CONTEXT, "effects")) {
		return;
	}
	TypedArray<Ref<RDUniform>> uniforms;
	uniforms.push_back(_texture(0, buffers->get_texture(CONTEXT, "light")));
	uniforms.push_back(_texture(1, buffers->get_texture_slice(CONTEXT, "surface", 0, 0, 1, 1)));
	uniforms.push_back(_texture(2, buffers->get_texture_slice(CONTEXT, "surface_depth", 0, 0, 1, 1)));
	uniforms.push_back(_texture(3, buffers->get_color_layer(0), true));
	uniforms.push_back(_texture(4, buffers->get_texture(CONTEXT, "lit")));
	uniforms.push_back(_image(5, buffers->get_texture(CONTEXT, "effects")));
	rd->draw_command_begin_label("Bounce light effects", Color(1, 0.8, 0.4));
	const int64_t list = rd->compute_list_begin();
	_bind(list, PASS_EFFECTS, uniforms);
	_dispatch(list, buffers->get_texture_slice_size(CONTEXT, "effects", 0));
	rd->compute_list_end();
	rd->draw_command_end_label();
}
#pragma endregion

#pragma region Bindings
void BG_BounceLight::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("set_shaders", "shaders"), &BG_BounceLight::set_shaders);
	ClassDB::bind_method(D_METHOD("set_source_mask", "mask", "uv_from_world"), &BG_BounceLight::set_source_mask);

#define BIND_SETTING(m_type, m_name)                                                          \
	ClassDB::bind_method(D_METHOD("set_" #m_name, #m_name), &BG_BounceLight::set_##m_name);   \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &BG_BounceLight::get_##m_name);            \
	ADD_PROPERTY(PropertyInfo(m_type, #m_name), "set_" #m_name, "get_" #m_name);

	BIND_SETTING(Variant::FLOAT, strength)
	BIND_SETTING(Variant::FLOAT, reach)
	BIND_SETTING(Variant::FLOAT, threshold)
	BIND_SETTING(Variant::FLOAT, blocking)
	BIND_SETTING(Variant::COLOR, tint)
	BIND_SETTING(Variant::FLOAT, effects_strength)
	BIND_SETTING(Variant::INT, probe_pixels)
	BIND_SETTING(Variant::BOOL, bounce_only)

#undef BIND_SETTING
}

BG_BounceLightEffects::BG_BounceLightEffects()
{
	set_effect_callback_type(EFFECT_CALLBACK_TYPE_POST_TRANSPARENT);
	set_access_resolved_color(true);
}

void BG_BounceLightEffects::set_bounce_light(const Ref<BG_BounceLight> &p_bounce_light)
{
	bounce_light = p_bounce_light;
}

Ref<BG_BounceLight> BG_BounceLightEffects::get_bounce_light() const
{
	return bounce_light;
}

void BG_BounceLightEffects::_render_callback(int32_t p_effect_callback_type, RenderData *p_render_data)
{
	if (bounce_light.is_valid()) {
		bounce_light->capture_effects(p_render_data);
	}
}

void BG_BounceLightEffects::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("set_bounce_light", "bounce_light"), &BG_BounceLightEffects::set_bounce_light);
	ClassDB::bind_method(D_METHOD("get_bounce_light"), &BG_BounceLightEffects::get_bounce_light);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "bounce_light", PROPERTY_HINT_RESOURCE_TYPE, "BG_BounceLight"), "set_bounce_light", "get_bounce_light");
}
#pragma endregion
