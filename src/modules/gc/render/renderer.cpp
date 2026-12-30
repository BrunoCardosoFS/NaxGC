/*
NaxTV
Copyright (C) 2026 Bruno Cardoso <brunocardosofs@gmail.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "modules/gc/render/renderer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include <graphics/matrix4.h>
#include <graphics/vec4.h>
#include <obs-module.h>

namespace naxtv::gc {

namespace {

constexpr const char *kLayerEffectSource = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float opacity;

sampler_state def_sampler {
	Filter   = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertInOut {
	float4 pos : POSITION;
	float2 uv  : TEXCOORD0;
};

VertInOut VSDefault(VertInOut vert_in)
{
	VertInOut vert_out;
	vert_out.pos = mul(float4(vert_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv  = vert_in.uv;
	return vert_out;
}

float srgb_ch_to_linear(float u)
{
	return (u <= 0.04045) ? (u / 12.92) : pow((u + 0.055) / 1.055, 2.4);
}

float3 srgb_to_linear(float3 c)
{
	return float3(srgb_ch_to_linear(c.r), srgb_ch_to_linear(c.g), srgb_ch_to_linear(c.b));
}

float4 PSDrawPremult(VertInOut vert_in) : TARGET
{
	return image.Sample(def_sampler, vert_in.uv) * opacity;
}

float4 PSDrawPremultLinearSrgb(VertInOut vert_in) : TARGET
{
	float4 rgba = image.Sample(def_sampler, vert_in.uv);
	if (rgba.a > 0.0) {
		float3 straight_srgb = saturate(rgba.rgb / rgba.a);
		float3 straight_lin = srgb_to_linear(straight_srgb);
		rgba.rgb = straight_lin * rgba.a;
	}
	return rgba * opacity;
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(vert_in);
		pixel_shader  = PSDrawPremult(vert_in);
	}
}

technique DrawLinearSrgb
{
	pass
	{
		vertex_shader = VSDefault(vert_in);
		pixel_shader  = PSDrawPremultLinearSrgb(vert_in);
	}
}
)";

constexpr const char *kMaskEffectSource = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform texture2d target;
uniform float4 mask_uv_row0;
uniform float4 mask_uv_row1;
uniform float layer_opacity;
uniform float mask_opacity;

sampler_state def_sampler {
	Filter   = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertIn {
	float4 pos : POSITION;
	float2 uv  : TEXCOORD0;
};

struct VertOut {
	float4 pos     : POSITION;
	float2 uv      : TEXCOORD0;
	float2 mask_uv : TEXCOORD1;
};

VertOut VSMask(VertIn vert_in)
{
	VertOut vert_out;
	vert_out.pos = mul(float4(vert_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv  = vert_in.uv;
	float3 uv1   = float3(vert_in.uv, 1.0);
	vert_out.mask_uv = float2(dot(mask_uv_row0.xyz, uv1), dot(mask_uv_row1.xyz, uv1));
	return vert_out;
}

float srgb_ch_to_linear(float u)
{
	return (u <= 0.04045) ? (u / 12.92) : pow((u + 0.055) / 1.055, 2.4);
}

float3 srgb_to_linear(float3 c)
{
	return float3(srgb_ch_to_linear(c.r), srgb_ch_to_linear(c.g), srgb_ch_to_linear(c.b));
}

float sample_mask_alpha(float2 mask_uv)
{
	float sampled_a = target.Sample(def_sampler, mask_uv).a;
	float in_bounds = step(0.0, mask_uv.x) * step(mask_uv.x, 1.0) *
			  step(0.0, mask_uv.y) * step(mask_uv.y, 1.0);
	return sampled_a * mask_opacity * in_bounds;
}

float4 PSMaskAlpha(VertOut vert_in) : TARGET
{
	float4 layer_c = image.Sample(def_sampler, vert_in.uv);
	float mask_a   = sample_mask_alpha(vert_in.mask_uv);
	return layer_c * (mask_a * layer_opacity);
}

float4 PSMaskAlphaLinearSrgb(VertOut vert_in) : TARGET
{
	float4 layer_c = image.Sample(def_sampler, vert_in.uv);
	float mask_a   = sample_mask_alpha(vert_in.mask_uv);
	if (layer_c.a > 0.0) {
		float3 straight_srgb = saturate(layer_c.rgb / layer_c.a);
		float3 straight_lin  = srgb_to_linear(straight_srgb);
		layer_c.rgb = straight_lin * layer_c.a;
	}
	return layer_c * (mask_a * layer_opacity);
}

float4 PSMaskInverse(VertOut vert_in) : TARGET
{
	float4 layer_c = image.Sample(def_sampler, vert_in.uv);
	float mask_a   = sample_mask_alpha(vert_in.mask_uv);
	return layer_c * ((1.0 - mask_a) * layer_opacity);
}

float4 PSMaskInverseLinearSrgb(VertOut vert_in) : TARGET
{
	float4 layer_c = image.Sample(def_sampler, vert_in.uv);
	float mask_a   = sample_mask_alpha(vert_in.mask_uv);
	if (layer_c.a > 0.0) {
		float3 straight_srgb = saturate(layer_c.rgb / layer_c.a);
		float3 straight_lin  = srgb_to_linear(straight_srgb);
		layer_c.rgb = straight_lin * layer_c.a;
	}
	return layer_c * ((1.0 - mask_a) * layer_opacity);
}

technique DrawAlpha
{
	pass
	{
		vertex_shader = VSMask(vert_in);
		pixel_shader  = PSMaskAlpha(vert_in);
	}
}

technique DrawAlphaLinearSrgb
{
	pass
	{
		vertex_shader = VSMask(vert_in);
		pixel_shader  = PSMaskAlphaLinearSrgb(vert_in);
	}
}

technique DrawInverse
{
	pass
	{
		vertex_shader = VSMask(vert_in);
		pixel_shader  = PSMaskInverse(vert_in);
	}
}

technique DrawInverseLinearSrgb
{
	pass
	{
		vertex_shader = VSMask(vert_in);
		pixel_shader  = PSMaskInverseLinearSrgb(vert_in);
	}
}
)";

void mat2d_to_obs_matrix4(const Mat2D &mat, struct matrix4 &out) noexcept
{
	vec4_set(&out.x, static_cast<float>(mat.a), static_cast<float>(mat.b), 0.0f, 0.0f);
	vec4_set(&out.y, static_cast<float>(mat.c), static_cast<float>(mat.d), 0.0f, 0.0f);
	vec4_set(&out.z, 0.0f, 0.0f, 1.0f, 0.0f);
	vec4_set(&out.t, static_cast<float>(mat.tx), static_cast<float>(mat.ty), 0.0f, 1.0f);
}

} // namespace

Renderer::~Renderer()
{
	debug_overlay_.clear();
	texture_cache_.clear();
	texrender_pool_.clear();
	if (layer_effect_ != nullptr || mask_effect_ != nullptr) {
		obs_enter_graphics();
		if (layer_effect_ != nullptr) {
			gs_effect_destroy(layer_effect_);
			layer_effect_ = nullptr;
			image_param_ = nullptr;
			opacity_param_ = nullptr;
			tech_layer_draw_ = nullptr;
			tech_layer_draw_srgb_ = nullptr;
		}
		if (mask_effect_ != nullptr) {
			gs_effect_destroy(mask_effect_);
			mask_effect_ = nullptr;
			mask_image_param_ = nullptr;
			mask_target_param_ = nullptr;
			mask_uv_row0_param_ = nullptr;
			mask_uv_row1_param_ = nullptr;
			mask_layer_opacity_param_ = nullptr;
			mask_opacity_param_ = nullptr;
			tech_mask_alpha_ = nullptr;
			tech_mask_alpha_srgb_ = nullptr;
			tech_mask_inverse_ = nullptr;
			tech_mask_inverse_srgb_ = nullptr;
		}
		obs_leave_graphics();
	}
}

void Renderer::set_template(std::shared_ptr<const LoadedTemplate> tpl, Scene &scene,
			    std::shared_ptr<PreparedSvgData> prepared_svg)
{
	if (!tpl) {
		clear();
		return;
	}

	active_template_ = std::move(tpl);
	svg_rasterizer_ = prepared_svg ? SvgRasterizer(std::move(prepared_svg)) : SvgRasterizer(*active_template_);
	svg_rasterizer_.populate_scene_rest_bboxes(scene);
	text_rasterizer_ = TextRasterizer::from_cached_aliases(*active_template_);
	last_font_registry_generation_ = TextRasterizer::font_registry_generation();
	texture_cache_.reset(scene.layers().size());
	debug_overlay_.invalidate_template();

	// Track which layers can have dynamic content mutations (Text, Image, or SVG targeted by controls/clips/states)
	layer_has_dynamic_content_.assign(scene.layers().size(), false);
	for (std::size_t i = 0; i < scene.layers().size(); ++i) {
		if (scene.layers()[i].type != LayerType::Svg) {
			layer_has_dynamic_content_[i] = true;
		}
	}

	implicit_bg_dirty_ = svg_rasterizer_.has_implicit_background();
	last_canvas_scale_x_ = 0.0;
	last_canvas_scale_y_ = 0.0;
}

void Renderer::clear()
{
	active_template_.reset();
	svg_rasterizer_ = SvgRasterizer{};
	text_rasterizer_ = TextRasterizer{};
	texture_cache_.clear();
	texrender_pool_.clear();
	debug_overlay_.clear();
	layer_has_dynamic_content_.clear();
	last_frame_reraster_count_ = 0;
	implicit_bg_dirty_ = false;
	last_font_registry_generation_ = 0;
	last_canvas_scale_x_ = 1.0;
	last_canvas_scale_y_ = 1.0;
}

bool Renderer::ensure_effect_in_graphics()
{
	if (layer_effect_ != nullptr) {
		return true;
	}

	char *err_str = nullptr;
	layer_effect_ = gs_effect_create(kLayerEffectSource, "naxtv_gc_layer_effect", &err_str);
	if (err_str != nullptr) {
		blog(LOG_ERROR, "[NaxTV][GC] Failed to compile layer effect: %s", err_str);
		bfree(err_str);
	}
	if (layer_effect_ == nullptr) {
		return false;
	}

	image_param_ = gs_effect_get_param_by_name(layer_effect_, "image");
	opacity_param_ = gs_effect_get_param_by_name(layer_effect_, "opacity");
	tech_layer_draw_ = gs_effect_get_technique(layer_effect_, "Draw");
	tech_layer_draw_srgb_ = gs_effect_get_technique(layer_effect_, "DrawLinearSrgb");
	return image_param_ != nullptr && opacity_param_ != nullptr && tech_layer_draw_ != nullptr &&
	       tech_layer_draw_srgb_ != nullptr;
}

bool Renderer::ensure_mask_effect_in_graphics()
{
	if (mask_effect_ != nullptr) {
		return true;
	}

	char *err_str = nullptr;
	mask_effect_ = gs_effect_create(kMaskEffectSource, "naxtv_gc_mask_effect", &err_str);
	if (err_str != nullptr) {
		blog(LOG_ERROR, "[NaxTV][GC] Failed to compile mask effect: %s", err_str);
		bfree(err_str);
	}
	if (mask_effect_ == nullptr) {
		return false;
	}

	mask_image_param_ = gs_effect_get_param_by_name(mask_effect_, "image");
	mask_target_param_ = gs_effect_get_param_by_name(mask_effect_, "target");
	mask_uv_row0_param_ = gs_effect_get_param_by_name(mask_effect_, "mask_uv_row0");
	mask_uv_row1_param_ = gs_effect_get_param_by_name(mask_effect_, "mask_uv_row1");
	mask_layer_opacity_param_ = gs_effect_get_param_by_name(mask_effect_, "layer_opacity");
	mask_opacity_param_ = gs_effect_get_param_by_name(mask_effect_, "mask_opacity");
	tech_mask_alpha_ = gs_effect_get_technique(mask_effect_, "DrawAlpha");
	tech_mask_alpha_srgb_ = gs_effect_get_technique(mask_effect_, "DrawAlphaLinearSrgb");
	tech_mask_inverse_ = gs_effect_get_technique(mask_effect_, "DrawInverse");
	tech_mask_inverse_srgb_ = gs_effect_get_technique(mask_effect_, "DrawInverseLinearSrgb");
	return mask_image_param_ != nullptr && mask_target_param_ != nullptr && mask_uv_row0_param_ != nullptr &&
	       mask_uv_row1_param_ != nullptr && mask_layer_opacity_param_ != nullptr &&
	       mask_opacity_param_ != nullptr && tech_mask_alpha_ != nullptr && tech_mask_alpha_srgb_ != nullptr &&
	       tech_mask_inverse_ != nullptr && tech_mask_inverse_srgb_ != nullptr;
}

std::size_t Renderer::update_dirty_layers_in_graphics(Scene &scene, uint32_t output_width, uint32_t output_height,
						      std::size_t max_layers_per_frame, bool measure_reraster_time)
{
	last_frame_reraster_count_ = 0;
	if (!active_template_) {
		return 0;
	}

	const uint64_t cur_font_gen = TextRasterizer::font_registry_generation();
	if (cur_font_gen != last_font_registry_generation_) {
		last_font_registry_generation_ = cur_font_gen;
		text_rasterizer_.refresh_aliases_from_cache(*active_template_);
		scene.mark_text_layers_dirty();
	}

	const double cw = static_cast<double>(std::max(1u, scene.canvas().width));
	const double ch = static_cast<double>(std::max(1u, scene.canvas().height));
	const double scale_x = static_cast<double>(std::max(1u, output_width)) / cw;
	const double scale_y = static_cast<double>(std::max(1u, output_height)) / ch;

	const bool scale_changed =
		(std::abs(scale_x - last_canvas_scale_x_) > 1e-4 || std::abs(scale_y - last_canvas_scale_y_) > 1e-4);

	if (scale_changed) {
		last_canvas_scale_x_ = scale_x;
		last_canvas_scale_y_ = scale_y;
		implicit_bg_dirty_ = svg_rasterizer_.has_implicit_background();
		scene.mark_all_layers_dirty();
	}

	if (!implicit_bg_dirty_ && !scene.any_layer_dirty()) {
		return 0;
	}

	if (implicit_bg_dirty_) {
		const RasterizedBitmap bg_bmp = svg_rasterizer_.rasterize_implicit_background(scale_x, scale_y);
		texture_cache_.upload_implicit_background_in_graphics(bg_bmp);
		implicit_bg_dirty_ = false;
	}

	if (!scene.any_layer_dirty()) {
		return 0;
	}

	const bool should_log = measure_reraster_time && static_cast<bool>(reraster_log_cb_);
	std::size_t rerastered_count = 0;
	bool any_remaining_dirty = false;
	for (std::size_t i = 0; i < scene.layers().size(); ++i) {
		SceneLayer &layer = scene.layers()[i];
		if (!layer.content_dirty) {
			continue;
		}
		if (rerastered_count >= max_layers_per_frame) {
			any_remaining_dirty = true;
			break;
		}

		const auto t0 = should_log ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
		RasterizedBitmap bmp;
		if (layer.type == LayerType::Svg) {
			bmp = svg_rasterizer_.rasterize_layer(layer, scale_x, scale_y);
		} else if (layer.type == LayerType::Text) {
			bmp = text_rasterizer_.rasterize_layer(layer, scale_x, scale_y);
			scene.set_layer_measured_text_width(i, bmp.content_width);
		}

		const bool is_dyn = (i < layer_has_dynamic_content_.size()) && layer_has_dynamic_content_[i];
		texture_cache_.upload_in_graphics(i, bmp, is_dyn);
		if (i < layer_has_dynamic_content_.size()) {
			// Subsequent dirty updates on an SVG layer indicate dynamic color/stroke changes -> keep GS_DYNAMIC
			layer_has_dynamic_content_[i] = true;
		}
		layer.content_dirty = false;
		++rerastered_count;

		if (should_log) {
			const auto t1 = std::chrono::steady_clock::now();
			const double elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
			reraster_log_cb_(layer, bmp.width, bmp.height, elapsed_ms);
		}
	}

	if (!any_remaining_dirty) {
		scene.clear_any_layer_dirty();
	}
	last_frame_reraster_count_ = rerastered_count;
	return rerastered_count;
}

void Renderer::draw_slot_with_matrix(const LayerTextureSlot &slot, const Mat2D &canvas_to_output,
				     const Mat2D &world_matrix, double opacity, bool linear_srgb)
{
	if (!slot.has_content || slot.texture == nullptr || slot.width == 0 || slot.height == 0 ||
	    slot.canvas_rect.is_empty() || opacity <= 0.0) {
		return;
	}

	const double tex_to_canvas_sx = slot.canvas_rect.width / static_cast<double>(slot.width);
	const double tex_to_canvas_sy = slot.canvas_rect.height / static_cast<double>(slot.height);
	const Mat2D tex_to_canvas = Mat2D::translation(slot.canvas_rect.x, slot.canvas_rect.y) *
				    Mat2D::scale(tex_to_canvas_sx, tex_to_canvas_sy);

	const Mat2D final_mat = canvas_to_output * world_matrix * tex_to_canvas;

	struct matrix4 obs_mat;
	mat2d_to_obs_matrix4(final_mat, obs_mat);

	gs_effect_set_texture(image_param_, slot.texture);
	gs_effect_set_float(opacity_param_, static_cast<float>(std::clamp(opacity, 0.0, 1.0)));

	gs_technique_t *tech = linear_srgb ? tech_layer_draw_srgb_ : tech_layer_draw_;
	if (tech == nullptr) {
		return;
	}

	gs_matrix_push();
	gs_matrix_mul(&obs_mat);

	const size_t passes = gs_technique_begin(tech);
	for (size_t p = 0; p < passes; ++p) {
		if (gs_technique_begin_pass(tech, p)) {
			gs_draw_sprite(slot.texture, 0, slot.width, slot.height);
			gs_technique_end_pass(tech);
		}
	}
	gs_technique_end(tech);

	gs_matrix_pop();
}

void Renderer::draw_masked_layer(const Scene &scene, std::size_t layer_index, const Mat2D &canvas_to_output,
				 bool linear_srgb)
{
	const SceneLayer &layer = scene.layers()[layer_index];
	const LayerTextureSlot *layer_slot = texture_cache_.get(layer_index);
	if (layer_slot == nullptr || !layer_slot->has_content || layer_slot->texture == nullptr ||
	    layer_slot->width == 0 || layer_slot->height == 0 || layer_slot->canvas_rect.is_empty()) {
		return;
	}

	if (!layer.mask_layer_index.has_value()) {
		draw_slot_with_matrix(*layer_slot, canvas_to_output, layer.world_matrix, layer.effective_opacity,
				      linear_srgb);
		return;
	}

	const std::size_t mask_index = *layer.mask_layer_index;
	if (mask_index >= scene.layers().size()) {
		draw_slot_with_matrix(*layer_slot, canvas_to_output, layer.world_matrix, layer.effective_opacity,
				      linear_srgb);
		return;
	}

	const SceneLayer &mask_layer = scene.layers()[mask_index];
	const LayerTextureSlot *mask_slot = texture_cache_.get(mask_index);

	const bool mask_invisible = (!mask_layer.effective_visible || mask_layer.effective_opacity <= 0.0 ||
				     mask_slot == nullptr || !mask_slot->has_content || mask_slot->texture == nullptr ||
				     mask_slot->canvas_rect.is_empty());

	std::optional<Mat2D> inv_mask_uv_to_canvas;
	if (!mask_invisible) {
		const Mat2D mask_uv_to_canvas =
			mask_layer.world_matrix *
			Mat2D::translation(mask_slot->canvas_rect.x, mask_slot->canvas_rect.y) *
			Mat2D::scale(mask_slot->canvas_rect.width, mask_slot->canvas_rect.height);
		inv_mask_uv_to_canvas = mask_uv_to_canvas.inverted();
	}

	if (!inv_mask_uv_to_canvas.has_value()) {
		if (layer.mask_mode == MaskMode::Alpha) {
			return;
		}
		draw_slot_with_matrix(*layer_slot, canvas_to_output, layer.world_matrix, layer.effective_opacity,
				      linear_srgb);
		return;
	}

	if (!ensure_mask_effect_in_graphics()) {
		return;
	}

	// Single-pass GPU mask: compute affine transform mapping layer UV [0..1]^2 -> mask UV [0..1]^2
	const Mat2D layer_uv_to_canvas = layer.world_matrix *
					 Mat2D::translation(layer_slot->canvas_rect.x, layer_slot->canvas_rect.y) *
					 Mat2D::scale(layer_slot->canvas_rect.width, layer_slot->canvas_rect.height);
	const Mat2D layer_uv_to_mask_uv = (*inv_mask_uv_to_canvas) * layer_uv_to_canvas;

	const double tex_to_canvas_sx = layer_slot->canvas_rect.width / static_cast<double>(layer_slot->width);
	const double tex_to_canvas_sy = layer_slot->canvas_rect.height / static_cast<double>(layer_slot->height);
	const Mat2D tex_to_canvas = Mat2D::translation(layer_slot->canvas_rect.x, layer_slot->canvas_rect.y) *
				    Mat2D::scale(tex_to_canvas_sx, tex_to_canvas_sy);
	const Mat2D final_mat = canvas_to_output * layer.world_matrix * tex_to_canvas;

	struct matrix4 obs_mat;
	mat2d_to_obs_matrix4(final_mat, obs_mat);

	struct vec4 row0;
	vec4_set(&row0, static_cast<float>(layer_uv_to_mask_uv.a), static_cast<float>(layer_uv_to_mask_uv.c),
		 static_cast<float>(layer_uv_to_mask_uv.tx), 0.0f);
	struct vec4 row1;
	vec4_set(&row1, static_cast<float>(layer_uv_to_mask_uv.b), static_cast<float>(layer_uv_to_mask_uv.d),
		 static_cast<float>(layer_uv_to_mask_uv.ty), 0.0f);

	gs_effect_set_texture(mask_image_param_, layer_slot->texture);
	gs_effect_set_texture(mask_target_param_, mask_slot->texture);
	gs_effect_set_vec4(mask_uv_row0_param_, &row0);
	gs_effect_set_vec4(mask_uv_row1_param_, &row1);
	gs_effect_set_float(mask_layer_opacity_param_,
			    static_cast<float>(std::clamp(layer.effective_opacity, 0.0, 1.0)));
	gs_effect_set_float(mask_opacity_param_,
			    static_cast<float>(std::clamp(mask_layer.effective_opacity, 0.0, 1.0)));

	gs_technique_t *tech = nullptr;
	if (layer.mask_mode == MaskMode::Alpha) {
		tech = linear_srgb ? tech_mask_alpha_srgb_ : tech_mask_alpha_;
	} else {
		tech = linear_srgb ? tech_mask_inverse_srgb_ : tech_mask_inverse_;
	}
	if (tech == nullptr) {
		return;
	}

	gs_matrix_push();
	gs_matrix_mul(&obs_mat);

	const size_t passes = gs_technique_begin(tech);
	for (size_t p = 0; p < passes; ++p) {
		if (gs_technique_begin_pass(tech, p)) {
			gs_draw_sprite(layer_slot->texture, 0, layer_slot->width, layer_slot->height);
			gs_technique_end_pass(tech);
		}
	}
	gs_technique_end(tech);

	gs_matrix_pop();
}

void Renderer::render(Scene &scene, uint32_t output_width, uint32_t output_height, bool measure_reraster_time)
{
	last_frame_reraster_count_ = 0;
	if (!active_template_ || output_width == 0 || output_height == 0) {
		return;
	}

	if (!ensure_effect_in_graphics()) {
		return;
	}

	update_dirty_layers_in_graphics(scene, output_width, output_height, kDefaultMaxRerastersPerFrame,
					measure_reraster_time);
	if (scene.transforms_dirty()) {
		scene.evaluate_transforms();
	}

	const double cw = static_cast<double>(std::max(1u, scene.canvas().width));
	const double ch = static_cast<double>(std::max(1u, scene.canvas().height));
	const Mat2D canvas_to_output =
		Mat2D::scale(static_cast<double>(output_width) / cw, static_cast<double>(output_height) / ch);

	const bool linear_srgb = gs_get_linear_srgb();
	const bool prev_srgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(linear_srgb);

	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

	// Draw implicit static background first if present
	if (svg_rasterizer_.has_implicit_background()) {
		draw_slot_with_matrix(texture_cache_.implicit_background(), canvas_to_output, Mat2D::identity(), 1.0,
				      linear_srgb);
	}

	// Draw visible non-mask layers in SVG z-order
	for (std::size_t i = 0; i < scene.layers().size(); ++i) {
		const SceneLayer &layer = scene.layers()[i];
		if (layer.role == LayerRole::Mask) {
			continue;
		}
		if (!layer.effective_visible || layer.effective_opacity <= 0.0) {
			continue;
		}

		if (layer.mask_layer_index.has_value()) {
			draw_masked_layer(scene, i, canvas_to_output, linear_srgb);
		} else {
			const LayerTextureSlot *slot = texture_cache_.get(i);
			if (slot != nullptr && slot->has_content) {
				draw_slot_with_matrix(*slot, canvas_to_output, layer.world_matrix,
						      layer.effective_opacity, linear_srgb);
			}
		}
	}

	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(prev_srgb);
}

void Renderer::render_debug_overlay(const Scene &scene, const DebugFrameMetrics &metrics, uint32_t output_width,
				    uint32_t output_height)
{
	if (!active_template_ || output_width == 0 || output_height == 0) {
		return;
	}
	if (!ensure_effect_in_graphics()) {
		return;
	}

	const double cw = static_cast<double>(std::max(1u, scene.canvas().width));
	const double ch = static_cast<double>(std::max(1u, scene.canvas().height));
	const Mat2D canvas_to_output =
		Mat2D::scale(static_cast<double>(output_width) / cw, static_cast<double>(output_height) / ch);

	const bool linear_srgb = gs_get_linear_srgb();
	const bool prev_srgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(linear_srgb);

	gs_technique_t *draw_tech = linear_srgb ? tech_layer_draw_srgb_ : tech_layer_draw_;
	debug_overlay_.render_in_graphics(scene, metrics, canvas_to_output, output_width, output_height, layer_effect_,
					  image_param_, opacity_param_, draw_tech, linear_srgb);

	gs_enable_framebuffer_srgb(prev_srgb);
}

void Renderer::release_debug_overlay_in_graphics() noexcept
{
	debug_overlay_.clear_in_graphics();
}

} // namespace naxtv::gc
