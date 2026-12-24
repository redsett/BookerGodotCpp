#pragma once

#include <godot_cpp/classes/compositor_effect.hpp>
#include <godot_cpp/classes/rd_shader_file.hpp>
#include <godot_cpp/classes/rd_uniform.hpp>
#include <godot_cpp/classes/render_data.hpp>
#include <godot_cpp/classes/render_scene_buffers_rd.hpp>
#include <godot_cpp/classes/rendering_device.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <mutex>

using namespace godot;

// Light spreading from the bright parts of the picture onto the surfaces around them, with screen space radiance
// cascades (Sannikov): many probes with few directions for near light, few probes with many directions for far light.
// The cost doesn't depend on how many lights there are, and nothing carries over between frames, except the light of
// transparent effects, which is a frame old (BG_BounceLightEffects).
//
// Runs after the opaque geometry in a Forward+ viewport with a perspective camera, and adds to its picture. The
// lighting addon makes one per lit world (BG_LightingBounce.gd) and hands it its shaders. The game's lighting-bounce.md
// has the whole method.
//
// The setters run on the main thread and _render_callback on the render thread, so the settings are copied under a lock.
class BG_BounceLight : public CompositorEffect
{
	GDCLASS(BG_BounceLight, CompositorEffect);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	BG_BounceLight();

	// The compute shaders by pass: "prepare", "mips", "cascade", "gather", "apply", "apply_msaa", "effects"
	// (RDShaderFiles).
	void set_shaders(const Dictionary &p_shaders);

	// How bright the bounce light is; 0 skips the effect.
	void set_strength(float p_strength);
	float get_strength() const;
	// Meters light travels.
	void set_reach(float p_reach);
	float get_reach() const;
	// Brightness above which a pixel gives off light; 0 bounces the whole lit picture.
	void set_threshold(float p_threshold);
	float get_threshold() const;
	// How much things between a light and a surface block it, 0 to 1.
	void set_blocking(float p_blocking);
	float get_blocking() const;
	void set_tint(const Color &p_tint);
	Color get_tint() const;
	// How much the light of transparent effects counts; 0 leaves them out. Needs a BG_BounceLightEffects as well.
	void set_effects_strength(float p_strength);
	float get_effects_strength() const;
	// Pixels between the finest probes: fewer is sharper and costs more.
	void set_probe_pixels(int p_pixels);
	int get_probe_pixels() const;
	// Shows the bounce light without the picture under it, for tuning.
	void set_bounce_only(bool p_bounce_only);
	bool get_bounce_only() const;
	// Hides sources from the light where a texture's red and green are both dark (a board's fog of war, so an unseen
	// light doesn't give itself away). p_uv_from_world turns a world position into the texture's uv, in x and z. A null
	// texture hides nothing.
	void set_source_mask(const Ref<Texture2D> &p_mask, const Transform3D &p_uv_from_world);

	void _render_callback(int32_t p_effect_callback_type, RenderData *p_render_data) override;

	// BG_BounceLightEffects' pass, which shares this one's shaders and pictures.
	void capture_effects(RenderData *p_render_data);

private:
	enum Pass {
		PASS_PREPARE,
		PASS_MIPS,
		PASS_CASCADE,
		PASS_GATHER,
		PASS_APPLY,
		PASS_APPLY_MSAA,
		PASS_EFFECTS,
		PASS_MAX,
	};

	struct Settings {
		float strength = 0.0f;
		float reach = 3.0f;
		float threshold = 0.5f;
		float blocking = 0.8f;
		float effects_strength = 0.0f;
		int probe_pixels = 4;
		bool bounce_only = false;
		Color tint = Color(1, 1, 1);
		Ref<Texture2D> mask;
		Transform3D mask_uv_from_world;
	};

	mutable std::mutex settings_mutex;
	Settings settings;
	Ref<RDShaderFile> shader_files[PASS_MAX];

	// Render thread only.
	RenderingDevice *rd = nullptr;
	bool failed = false;
	RID shaders[PASS_MAX];
	RID pipelines[PASS_MAX];
	RID params_buffer;
	RID linear_sampler;
	RID nearest_sampler;
	RID black_texture;
	int64_t msaa_format = -1; // The framebuffer format PASS_APPLY_MSAA's pipeline was made for.

	Settings _get_settings() const;
	bool _setup();
	void _make_msaa_pipeline(int64_t p_format, RenderingDevice::TextureSamples p_samples);
	void _make_textures(RenderSceneBuffersRD *p_buffers, const Vector2i &p_half, const Vector2i &p_probes, int p_mips);
	void _write_params(const Settings &p_settings, RenderData *p_render_data, const Vector2i &p_full, const Vector2i &p_half, bool p_masked);

	Ref<RDUniform> _texture(int p_binding, const RID &p_texture, bool p_linear = false) const;
	Ref<RDUniform> _image(int p_binding, const RID &p_texture) const;
	void _bind(int64_t p_list, Pass p_pass, const TypedArray<Ref<RDUniform>> &p_uniforms);
	void _dispatch(int64_t p_list, const Vector2i &p_size, int p_layers = 1);
	RID _get_params_set(Pass p_pass);
};

// The second half of BG_BounceLight for spell effects and other transparent things: after they're drawn, keeps the light
// they added, which the next frame's bounce light spreads.
class BG_BounceLightEffects : public CompositorEffect
{
	GDCLASS(BG_BounceLightEffects, CompositorEffect);

	Ref<BG_BounceLight> bounce_light;

protected:
	static void _bind_methods();

public:
	BG_BounceLightEffects();

	void set_bounce_light(const Ref<BG_BounceLight> &p_bounce_light);
	Ref<BG_BounceLight> get_bounce_light() const;

	void _render_callback(int32_t p_effect_callback_type, RenderData *p_render_data) override;
};
