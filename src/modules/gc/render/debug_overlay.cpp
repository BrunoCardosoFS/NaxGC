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

#include "modules/gc/render/debug_overlay.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QString>
#include <QStringList>

#include <graphics/vec4.h>
#include <obs-module.h>

namespace naxtv::gc {

namespace {

constexpr auto kHudUpdateInterval = std::chrono::milliseconds(250);
constexpr float kPivotHalfSizePx = 7.0f;
constexpr float kHudMarginPx = 12.0f;
constexpr std::size_t kMaxClipLinesInHud = 4;

float srgb_to_linear_channel(float u) noexcept
{
	return (u <= 0.04045f) ? (u / 12.92f) : std::pow((u + 0.055f) / 1.055f, 2.4f);
}

struct vec4 make_overlay_vec4(float r, float g, float b, float a, bool linear_srgb) noexcept
{
	struct vec4 v;
	if (linear_srgb) {
		vec4_set(&v, srgb_to_linear_channel(r), srgb_to_linear_channel(g), srgb_to_linear_channel(b), a);
	} else {
		vec4_set(&v, r, g, b, a);
	}
	return v;
}

QFont make_debug_font(int pixel_size, bool bold)
{
	QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	font.setPixelSize(pixel_size);
	font.setBold(bold);
	font.setStyleStrategy(QFont::PreferAntialias);
	return font;
}

void upload_qimage_to_texture(gs_texture_t *&tex, uint32_t &tex_w, uint32_t &tex_h, const QImage &img, bool dynamic)
{
	if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
		return;
	}

	const uint32_t w = static_cast<uint32_t>(img.width());
	const uint32_t h = static_cast<uint32_t>(img.height());
	const std::size_t expected_stride = static_cast<std::size_t>(w) * 4u;

	const uint8_t *upload_ptr = img.constBits();
	std::vector<uint8_t> packed_staging;
	if (static_cast<std::size_t>(img.bytesPerLine()) != expected_stride) {
		packed_staging.resize(expected_stride * static_cast<std::size_t>(h));
		for (uint32_t y = 0; y < h; ++y) {
			std::memcpy(packed_staging.data() + static_cast<std::size_t>(y) * expected_stride,
				    img.constScanLine(static_cast<int>(y)), expected_stride);
		}
		upload_ptr = packed_staging.data();
	}

	if (dynamic && tex != nullptr && tex_w == w && tex_h == h) {
		gs_texture_set_image(tex, upload_ptr, static_cast<uint32_t>(expected_stride), false);
		return;
	}

	if (tex != nullptr) {
		gs_texture_destroy(tex);
		tex = nullptr;
	}

	tex = gs_texture_create(w, h, GS_BGRA, 1, &upload_ptr, dynamic ? GS_DYNAMIC : 0);
	if (tex != nullptr) {
		tex_w = w;
		tex_h = h;
	} else {
		tex_w = 0;
		tex_h = 0;
	}
}

} // namespace

DebugOverlay::~DebugOverlay()
{
	clear();
}

void DebugOverlay::invalidate_template()
{
	labels_dirty_ = true;
	hud_dirty_ = true;
}

void DebugOverlay::clear_in_graphics() noexcept
{
	for (auto &slot : label_slots_) {
		if (slot.texture != nullptr) {
			gs_texture_destroy(slot.texture);
			slot.texture = nullptr;
		}
	}
	label_slots_.clear();
	labels_dirty_ = true;

	if (hud_texture_ != nullptr) {
		gs_texture_destroy(hud_texture_);
		hud_texture_ = nullptr;
	}
	hud_width_ = 0;
	hud_height_ = 0;
	hud_dirty_ = true;
}

void DebugOverlay::clear() noexcept
{
	bool has_gpu = (hud_texture_ != nullptr);
	if (!has_gpu) {
		for (const auto &slot : label_slots_) {
			if (slot.texture != nullptr) {
				has_gpu = true;
				break;
			}
		}
	}
	if (has_gpu) {
		obs_enter_graphics();
		clear_in_graphics();
		obs_leave_graphics();
	} else {
		label_slots_.clear();
		labels_dirty_ = true;
		hud_dirty_ = true;
	}
}

void DebugOverlay::rebuild_labels_in_graphics(const Scene &scene)
{
	for (auto &slot : label_slots_) {
		if (slot.texture != nullptr) {
			gs_texture_destroy(slot.texture);
			slot.texture = nullptr;
		}
	}

	const auto &layers = scene.layers();
	label_slots_.resize(layers.size());

	const QFont font = make_debug_font(12, true);
	const QFontMetrics fm(font);

	for (std::size_t i = 0; i < layers.size(); ++i) {
		const SceneLayer &layer = layers[i];
		std::string text = layer.name + " (#" + layer.svg_id + ")";
		QColor accent(0, 230, 255);
		if (layer.role == LayerRole::Mask) {
			text += " [mask]";
			accent = QColor(255, 70, 245);
		} else if (layer.type == LayerType::Text) {
			text += " [txt]";
			accent = QColor(72, 245, 92);
		}

		const QString qtext = QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
		const int text_w = fm.horizontalAdvance(qtext);
		const int text_h = fm.height();
		const int pad_x = 6;
		const int pad_y = 2;
		const int bar_w = 3;
		const int img_w = std::max(8, bar_w + pad_x * 2 + text_w);
		const int img_h = std::max(8, pad_y * 2 + text_h);

		QImage img(img_w, img_h, QImage::Format_ARGB32_Premultiplied);
		img.fill(Qt::transparent);
		{
			QPainter p(&img);
			p.setRenderHint(QPainter::Antialiasing, true);
			p.setFont(font);

			p.setPen(Qt::NoPen);
			p.setBrush(QColor(10, 14, 22, 215));
			p.drawRoundedRect(0, 0, img_w, img_h, 3.0, 3.0);

			p.setBrush(accent);
			p.drawRect(0, 0, bar_w, img_h);

			p.setPen(QColor(242, 246, 252));
			p.drawText(bar_w + pad_x, pad_y + fm.ascent(), qtext);
		}

		upload_qimage_to_texture(label_slots_[i].texture, label_slots_[i].width, label_slots_[i].height, img,
					 false);
	}

	labels_dirty_ = false;
}

void DebugOverlay::update_hud_if_due_in_graphics(const DebugFrameMetrics &metrics)
{
	const auto now = std::chrono::steady_clock::now();
	if (!hud_dirty_ && hud_texture_ != nullptr && (now - last_hud_update_) < kHudUpdateInterval) {
		return;
	}
	last_hud_update_ = now;
	hud_dirty_ = false;

	QStringList lines;
	const QString tpl_id = metrics.template_id.empty()
				       ? QStringLiteral("<none>")
				       : QString::fromUtf8(metrics.template_id.data(),
							   static_cast<qsizetype>(metrics.template_id.size()));
	lines.append(QStringLiteral("NaxTV GC Debug | %1 (%2x%3 -> %4x%5)")
			     .arg(tpl_id)
			     .arg(metrics.canvas_width)
			     .arg(metrics.canvas_height)
			     .arg(metrics.output_width)
			     .arg(metrics.output_height));

	char buf[256];
	std::snprintf(buf, sizeof(buf), "Animator: %5.1f fps | Tick: %4.2f ms (max %4.2f ms)", metrics.animator_fps,
		      metrics.tick_avg_ms, metrics.tick_max_ms);
	lines.append(QString::fromUtf8(buf));

	std::snprintf(buf, sizeof(buf), "Render:   %4.2f ms (max %4.2f ms) | Textures: %zu | Reraster/s: %.1f",
		      metrics.render_avg_ms, metrics.render_max_ms, metrics.texture_count, metrics.rerasters_per_sec);
	lines.append(QString::fromUtf8(buf));

	const std::size_t clip_count = (metrics.active_clips != nullptr) ? metrics.active_clips->size() : 0;
	if (clip_count == 0) {
		lines.append(QStringLiteral("Clips (0): idle"));
	} else {
		std::string clip_summary = "Clips (" + std::to_string(clip_count) + "): ";
		const std::size_t shown = std::min(clip_count, kMaxClipLinesInHud);
		for (std::size_t i = 0; i < shown; ++i) {
			const ActiveClipDebugInfo &c = (*metrics.active_clips)[i];
			if (i > 0) {
				clip_summary += ", ";
			}
			std::snprintf(buf, sizeof(buf), "%.*s (%.2f/%.2fs%s)", static_cast<int>(c.name.size()),
				      c.name.data(), c.time, c.duration, c.loop ? " loop" : "");
			clip_summary += buf;
		}
		if (clip_count > shown) {
			clip_summary += " +" + std::to_string(clip_count - shown) + " more";
		}
		lines.append(QString::fromUtf8(clip_summary.data(), static_cast<qsizetype>(clip_summary.size())));
	}

	const QFont font = make_debug_font(13, false);
	const QFont bold_font = make_debug_font(13, true);
	const QFontMetrics fm(font);
	const QFontMetrics bold_fm(bold_font);

	int max_text_w = 0;
	for (int i = 0; i < lines.size(); ++i) {
		const int w = (i == 0) ? bold_fm.horizontalAdvance(lines[i]) : fm.horizontalAdvance(lines[i]);
		max_text_w = std::max(max_text_w, w);
	}
	const QString legend = QStringLiteral("Legend: [cyan] SVG   [green] Text   [magenta] Mask   [+] Pivot");
	max_text_w = std::max(max_text_w, fm.horizontalAdvance(legend));

	const int pad = 10;
	const int line_h = fm.height() + 2;
	const int total_lines = lines.size() + 1;
	const int img_w = std::max(32, pad * 2 + max_text_w);
	const int img_h = std::max(32, pad * 2 + total_lines * line_h);

	QImage img(img_w, img_h, QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	{
		QPainter p(&img);
		p.setRenderHint(QPainter::Antialiasing, true);

		p.setPen(QColor(80, 120, 165, 220));
		p.setBrush(QColor(10, 14, 22, 222));
		p.drawRoundedRect(0, 0, img_w - 1, img_h - 1, 5.0, 5.0);

		int y = pad + fm.ascent();
		for (int i = 0; i < lines.size(); ++i) {
			p.setFont(i == 0 ? bold_font : font);
			p.setPen(i == 0 ? QColor(125, 220, 255) : QColor(235, 240, 248));
			p.drawText(pad, y, lines[i]);
			y += line_h;
		}

		p.setFont(font);
		p.setPen(QColor(175, 188, 205));
		p.drawText(pad, y, legend);
	}

	upload_qimage_to_texture(hud_texture_, hud_width_, hud_height_, img, true);
}

void DebugOverlay::draw_sprite_at(gs_texture_t *tex, uint32_t w, uint32_t h, float x, float y, gs_eparam_t *image_param,
				  gs_eparam_t *opacity_param, gs_technique_t *draw_tech)
{
	if (tex == nullptr || w == 0 || h == 0 || draw_tech == nullptr || image_param == nullptr ||
	    opacity_param == nullptr) {
		return;
	}

	gs_effect_set_texture(image_param, tex);
	gs_effect_set_float(opacity_param, 1.0f);

	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0.0f);

	const size_t passes = gs_technique_begin(draw_tech);
	for (size_t p = 0; p < passes; ++p) {
		if (gs_technique_begin_pass(draw_tech, p)) {
			gs_draw_sprite(tex, 0, w, h);
			gs_technique_end_pass(draw_tech);
		}
	}
	gs_technique_end(draw_tech);

	gs_matrix_pop();
}

void DebugOverlay::render_in_graphics(const Scene &scene, const DebugFrameMetrics &metrics,
				      const Mat2D &canvas_to_output, uint32_t output_width, uint32_t output_height,
				      gs_effect_t *layer_effect, gs_eparam_t *image_param, gs_eparam_t *opacity_param,
				      gs_technique_t *draw_tech, bool linear_srgb)
{
	const auto &layers = scene.layers();
	if (labels_dirty_ || label_slots_.size() != layers.size()) {
		rebuild_labels_in_graphics(scene);
	}
	update_hud_if_due_in_graphics(metrics);

	svg_verts_.clear();
	hidden_verts_.clear();
	text_verts_.clear();
	mask_verts_.clear();
	pivot_verts_.clear();

	auto push_line = [](std::vector<DebugVertex> &buf, float x0, float y0, float x1, float y1) {
		buf.push_back(DebugVertex{x0, y0});
		buf.push_back(DebugVertex{x1, y1});
	};

	for (const SceneLayer &layer : layers) {
		if (layer.rest_bbox.is_empty()) {
			continue;
		}

		const Mat2D total_mat = canvas_to_output * layer.world_matrix;
		const double x0 = layer.rest_bbox.x;
		const double y0 = layer.rest_bbox.y;
		const double x1 = x0 + layer.rest_bbox.width;
		const double y1 = y0 + layer.rest_bbox.height;

		const auto p0 = total_mat.apply(x0, y0);
		const auto p1 = total_mat.apply(x1, y0);
		const auto p2 = total_mat.apply(x1, y1);
		const auto p3 = total_mat.apply(x0, y1);

		const bool visible_now = layer.effective_visible && layer.effective_opacity > 0.01;
		std::vector<DebugVertex> *target_buf = &svg_verts_;
		if (layer.role == LayerRole::Mask) {
			target_buf = &mask_verts_;
		} else if (!visible_now) {
			target_buf = &hidden_verts_;
		} else if (layer.type == LayerType::Text) {
			target_buf = &text_verts_;
		}

		push_line(*target_buf, static_cast<float>(p0.first), static_cast<float>(p0.second),
			  static_cast<float>(p1.first), static_cast<float>(p1.second));
		push_line(*target_buf, static_cast<float>(p1.first), static_cast<float>(p1.second),
			  static_cast<float>(p2.first), static_cast<float>(p2.second));
		push_line(*target_buf, static_cast<float>(p2.first), static_cast<float>(p2.second),
			  static_cast<float>(p3.first), static_cast<float>(p3.second));
		push_line(*target_buf, static_cast<float>(p3.first), static_cast<float>(p3.second),
			  static_cast<float>(p0.first), static_cast<float>(p0.second));

		const double piv_cx = x0 + layer.origin[0] * layer.rest_bbox.width;
		const double piv_cy = y0 + layer.origin[1] * layer.rest_bbox.height;
		const auto piv = total_mat.apply(piv_cx, piv_cy);
		const float px = static_cast<float>(piv.first);
		const float py = static_cast<float>(piv.second);
		push_line(pivot_verts_, px - kPivotHalfSizePx, py, px + kPivotHalfSizePx, py);
		push_line(pivot_verts_, px, py - kPivotHalfSizePx, px, py + kPivotHalfSizePx);
	}

	// Pass 1: bounding boxes and origin crosshairs
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *solid_color = (solid != nullptr) ? gs_effect_get_param_by_name(solid, "color") : nullptr;
	if (solid != nullptr && solid_color != nullptr) {
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);

		auto draw_batch = [solid, solid_color, linear_srgb](const std::vector<DebugVertex> &verts, float r,
								    float g, float b, float a) {
			if (verts.empty()) {
				return;
			}
			const struct vec4 col = make_overlay_vec4(r, g, b, a, linear_srgb);
			gs_effect_set_vec4(solid_color, &col);
			while (gs_effect_loop(solid, "Solid")) {
				gs_render_start(true);
				for (const DebugVertex &v : verts) {
					gs_vertex2f(v.x, v.y);
				}
				gs_render_stop(GS_LINES);
			}
		};

		draw_batch(hidden_verts_, 0.55f, 0.65f, 0.75f, 0.30f);
		draw_batch(svg_verts_, 0.0f, 0.90f, 1.0f, 0.92f);
		draw_batch(text_verts_, 0.28f, 0.96f, 0.36f, 0.95f);
		draw_batch(mask_verts_, 1.0f, 0.28f, 0.96f, 0.88f);
		draw_batch(pivot_verts_, 1.0f, 0.82f, 0.25f, 0.95f);

		gs_blend_state_pop();
	}

	// Pass 2: cached layer ID labels & top-left HUD
	if (layer_effect != nullptr && draw_tech != nullptr && image_param != nullptr && opacity_param != nullptr) {
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

		const float max_x_bound = static_cast<float>(output_width);
		const float max_y_bound = static_cast<float>(output_height);

		for (std::size_t i = 0; i < layers.size() && i < label_slots_.size(); ++i) {
			const SceneLayer &layer = layers[i];
			const LabelTextureSlot &slot = label_slots_[i];
			if (layer.rest_bbox.is_empty() || slot.texture == nullptr) {
				continue;
			}

			const Mat2D total_mat = canvas_to_output * layer.world_matrix;
			const auto p0 = total_mat.apply(layer.rest_bbox.x, layer.rest_bbox.y);
			const auto p2 = total_mat.apply(layer.rest_bbox.x + layer.rest_bbox.width,
							layer.rest_bbox.y + layer.rest_bbox.height);
			const double span_x = std::abs(p2.first - p0.first);
			const double span_y = std::abs(p2.second - p0.second);
			if (span_x < 4.0 && span_y < 4.0) {
				continue;
			}
			if (layer.role != LayerRole::Mask &&
			    (!layer.effective_visible || layer.effective_opacity <= 0.01)) {
				continue;
			}

			const float lx =
				std::clamp(static_cast<float>(p0.first), 4.0f,
					   std::max(4.0f, max_x_bound - static_cast<float>(slot.width) - 4.0f));
			const float ly =
				std::clamp(static_cast<float>(p0.second) - static_cast<float>(slot.height) - 2.0f, 4.0f,
					   std::max(4.0f, max_y_bound - static_cast<float>(slot.height) - 4.0f));

			draw_sprite_at(slot.texture, slot.width, slot.height, lx, ly, image_param, opacity_param,
				       draw_tech);
		}

		if (hud_texture_ != nullptr) {
			draw_sprite_at(hud_texture_, hud_width_, hud_height_, kHudMarginPx, kHudMarginPx, image_param,
				       opacity_param, draw_tech);
		}

		gs_blend_state_pop();
	}
}

} // namespace naxtv::gc
