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

#include "modules/gc/render/rasterizer_text.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <utility>

#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QImage>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QTextLayout>
#include <QTextOption>

namespace naxtv::gc {

namespace {

QFont build_qfont(const std::string &family_name, int weight, bool italic, double pixel_size, double letter_spacing)
{
	QFont font;
	if (!family_name.empty()) {
		font.setFamily(QString::fromUtf8(family_name.data(), static_cast<qsizetype>(family_name.size())));
	}
	font.setWeight(static_cast<QFont::Weight>(std::clamp(weight, 100, 900)));
	font.setItalic(italic);
	font.setPixelSize(std::max(1, static_cast<int>(std::lround(pixel_size))));
	font.setLetterSpacing(QFont::AbsoluteSpacing, letter_spacing);
	font.setStyleStrategy(QFont::PreferAntialias);
	return font;
}

QStringList wrap_text_into_lines(const QString &text, const QFont &font, double max_width, int max_lines)
{
	QStringList out_lines;
	if (text.isEmpty() || max_lines <= 0 || max_width <= 0.0) {
		return out_lines;
	}

	const QFontMetricsF fm(font);
	const QStringList paragraphs = text.split(u'\n');

	for (int p = 0; p < paragraphs.size() && out_lines.size() < max_lines; ++p) {
		const QString &para = paragraphs[p];
		if (para.isEmpty()) {
			out_lines.append(QString());
			continue;
		}

		QTextLayout layout(para, font);
		QTextOption opt;
		opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
		layout.setTextOption(opt);

		layout.beginLayout();
		while (out_lines.size() < max_lines) {
			QTextLine line = layout.createLine();
			if (!line.isValid()) {
				break;
			}
			line.setLineWidth(max_width);
			const int start = line.textStart();
			const int length = line.textLength();

			const bool is_last_allowed_line = (out_lines.size() + 1 == max_lines);
			const bool has_more_in_para = (start + length < para.size());
			const bool has_more_paras = (p + 1 < paragraphs.size());

			if (is_last_allowed_line && (has_more_in_para || has_more_paras)) {
				QString remaining = para.mid(start).trimmed();
				if (has_more_paras) {
					remaining += QStringLiteral(" …");
				}
				out_lines.append(fm.elidedText(remaining, Qt::ElideRight, max_width));
				break;
			}

			out_lines.append(para.mid(start, length).trimmed());
		}
		layout.endLayout();
	}

	return out_lines;
}

uint64_t hash_font_bytes(const std::string &bytes) noexcept
{
	uint64_t h = 14695981039346656037ull;
	for (unsigned char c : bytes) {
		h ^= static_cast<uint64_t>(c);
		h *= 1099511628211ull;
	}
	h ^= static_cast<uint64_t>(bytes.size());
	h *= 1099511628211ull;
	return h;
}

struct FontCacheKey {
	uint64_t hash{0};
	std::size_t size{0};

	bool operator==(const FontCacheKey &other) const noexcept { return hash == other.hash && size == other.size; }
};

struct FontCacheKeyHash {
	std::size_t operator()(const FontCacheKey &k) const noexcept
	{
		return static_cast<std::size_t>(k.hash ^ (k.size * 0x9e3779b97f4a7c15ull));
	}
};

struct GlobalFontRegistry {
	std::mutex mutex;
	std::unordered_map<FontCacheKey, std::string, FontCacheKeyHash> hash_to_family;
	std::atomic<uint64_t> generation{0};
};

GlobalFontRegistry &global_font_registry()
{
	static GlobalFontRegistry reg;
	return reg;
}

} // namespace

TextRasterizer::TextRasterizer(const LoadedTemplate &tpl)
{
	register_fonts_on_ui(tpl);
	refresh_aliases_from_cache(tpl);
}

TextRasterizer TextRasterizer::from_cached_aliases(const LoadedTemplate &tpl)
{
	TextRasterizer rast;
	rast.refresh_aliases_from_cache(tpl);
	return rast;
}

bool TextRasterizer::register_fonts_on_ui(const LoadedTemplate &tpl)
{
	GlobalFontRegistry &reg = global_font_registry();
	bool any_new = false;

	for (const auto &font_data : tpl.font_files) {
		if (font_data.bytes.empty()) {
			continue;
		}
		const FontCacheKey key{hash_font_bytes(font_data.bytes), font_data.bytes.size()};
		{
			std::lock_guard<std::mutex> lock(reg.mutex);
			if (reg.hash_to_family.find(key) != reg.hash_to_family.end()) {
				continue;
			}
		}

		const QByteArray raw(font_data.bytes.data(), static_cast<qsizetype>(font_data.bytes.size()));
		const int id = QFontDatabase::addApplicationFontFromData(raw);
		if (id != -1) {
			const QStringList families = QFontDatabase::applicationFontFamilies(id);
			std::string real_family = !families.isEmpty() ? families.first().toStdString()
								      : font_data.family;
			std::lock_guard<std::mutex> lock(reg.mutex);
			reg.hash_to_family.emplace(key, std::move(real_family));
			any_new = true;
		}
	}

	if (any_new) {
		reg.generation.fetch_add(1, std::memory_order_release);
	}
	return any_new;
}

uint64_t TextRasterizer::font_registry_generation() noexcept
{
	return global_font_registry().generation.load(std::memory_order_acquire);
}

void TextRasterizer::refresh_aliases_from_cache(const LoadedTemplate &tpl)
{
	family_alias_to_real_.clear();
	GlobalFontRegistry &reg = global_font_registry();
	std::lock_guard<std::mutex> lock(reg.mutex);
	for (const auto &font_data : tpl.font_files) {
		if (font_data.bytes.empty() || font_data.family.empty()) {
			continue;
		}
		const FontCacheKey key{hash_font_bytes(font_data.bytes), font_data.bytes.size()};
		auto it = reg.hash_to_family.find(key);
		if (it != reg.hash_to_family.end() && !it->second.empty()) {
			family_alias_to_real_[font_data.family] = it->second;
		}
	}
}

RasterizedBitmap TextRasterizer::rasterize_layer(const SceneLayer &layer, double canvas_scale_x,
						 double canvas_scale_y) const
{
	RasterizedBitmap out;
	if (layer.type != LayerType::Text || layer.rest_bbox.is_empty()) {
		return out;
	}

	out.canvas_rect = layer.rest_bbox;

	const std::string &raw_text = layer.props.text.effective();
	if (raw_text.empty()) {
		return out;
	}

	QString qtext = QString::fromUtf8(raw_text.data(), static_cast<qsizetype>(raw_text.size()));
	if (layer.uppercase) {
		qtext = qtext.toUpper();
	}

	const double fw = layer.rest_bbox.width;
	const double fh = layer.rest_bbox.height;

	const double eff_sx = std::max(0.05, canvas_scale_x * layer.effective_raster_scale);
	const double eff_sy = std::max(0.05, canvas_scale_y * layer.effective_raster_scale);

	const uint32_t bmp_w =
		std::clamp(static_cast<uint32_t>(std::lround(fw * eff_sx)), 1u, kMaxLayerTextureDimension);
	const uint32_t bmp_h =
		std::clamp(static_cast<uint32_t>(std::lround(fh * eff_sy)), 1u, kMaxLayerTextureDimension);

	std::string resolved_family = layer.font;
	auto alias_it = family_alias_to_real_.find(layer.font);
	if (alias_it != family_alias_to_real_.end()) {
		resolved_family = alias_it->second;
	}

	double target_size = std::max(1.0, layer.props.size.effective());
	const double min_size = std::clamp(layer.min_size, 1.0, target_size);

	QFont font = build_qfont(resolved_family, layer.weight, layer.italic, target_size, layer.letter_spacing);

	QStringList lines;
	if (layer.overflow == TextOverflow::Shrink) {
		QString single_line = qtext;
		single_line.replace(u'\n', u' ');
		if (target_size > min_size) {
			const QFontMetricsF fm_max(font);
			if (fm_max.horizontalAdvance(single_line) > fw) {
				const QFont min_font = build_qfont(resolved_family, layer.weight, layer.italic,
								   min_size, layer.letter_spacing);
				const QFontMetricsF fm_min(min_font);
				if (fm_min.horizontalAdvance(single_line) > fw) {
					target_size = min_size;
					font = min_font;
				} else {
					double lo = min_size;
					double hi = target_size;
					for (int iter = 0; iter < 8 && (hi - lo) > 0.5; ++iter) {
						const double mid = 0.5 * (lo + hi);
						const QFont test_font = build_qfont(resolved_family, layer.weight,
										    layer.italic, mid,
										    layer.letter_spacing);
						const QFontMetricsF fm_mid(test_font);
						if (fm_mid.horizontalAdvance(single_line) <= fw) {
							lo = mid;
						} else {
							hi = mid;
						}
					}
					target_size = std::floor(lo);
					target_size = std::clamp(target_size, min_size,
								 std::max(1.0, layer.props.size.effective()));
					font = build_qfont(resolved_family, layer.weight, layer.italic, target_size,
							   layer.letter_spacing);
				}
			}
		}
		lines.append(single_line);
	} else if (layer.overflow == TextOverflow::Ellipsis) {
		QString single_line = qtext;
		single_line.replace(u'\n', u' ');
		const QFontMetricsF fm(font);
		lines.append(fm.elidedText(single_line, Qt::ElideRight, fw));
	} else if (layer.overflow == TextOverflow::Wrap) {
		lines = wrap_text_into_lines(qtext, font, fw, std::max(1, layer.max_lines));
	} else {
		// TextOverflow::Clip or TextOverflow::ScaleX
		QString single_line = qtext;
		single_line.replace(u'\n', u' ');
		lines.append(single_line);
	}

	if (lines.isEmpty()) {
		return out;
	}

	QImage image(static_cast<int>(bmp_w), static_cast<int>(bmp_h), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);

	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::TextAntialiasing, true);

	// Scale painter so drawing coordinates match canvas frame units [0..fw, 0..fh]
	painter.scale(static_cast<double>(bmp_w) / fw, static_cast<double>(bmp_h) / fh);
	painter.setClipRect(QRectF(0.0, 0.0, fw, fh));
	painter.setFont(font);

	const Color c = layer.props.color.effective();
	painter.setPen(QColor(c.r, c.g, c.b, c.a));

	const QFontMetricsF fm(font);
	const double line_step = target_size * std::max(0.1, layer.line_height);
	const int n_lines = static_cast<int>(lines.size());
	const double total_block_h = fm.ascent() + fm.descent() + static_cast<double>(n_lines - 1) * line_step;

	double first_baseline_y = fm.ascent();
	switch (layer.valign) {
	case TextVAlign::Top:
		first_baseline_y = fm.ascent();
		break;
	case TextVAlign::Middle:
		first_baseline_y = (fh - total_block_h) * 0.5 + fm.ascent();
		break;
	case TextVAlign::Bottom:
		first_baseline_y = fh - total_block_h + fm.ascent();
		break;
	}

	double max_measured_width = 0.0;
	for (int i = 0; i < n_lines; ++i) {
		const QString &line_str = lines[i];
		if (line_str.isEmpty()) {
			continue;
		}
		const double adv = fm.horizontalAdvance(line_str);
		const double y = first_baseline_y + static_cast<double>(i) * line_step;
		if (layer.overflow == TextOverflow::ScaleX && adv > fw && adv > 0.0) {
			max_measured_width = fw;
			const double fit_sx = fw / adv;
			double anchor_x = 0.0;
			double draw_x = 0.0;
			switch (layer.align) {
			case TextAlign::Left:
				anchor_x = 0.0;
				draw_x = 0.0;
				break;
			case TextAlign::Center:
				anchor_x = fw * 0.5;
				draw_x = -adv * 0.5;
				break;
			case TextAlign::Right:
				anchor_x = fw;
				draw_x = -adv;
				break;
			}
			painter.save();
			painter.translate(anchor_x, 0.0);
			painter.scale(fit_sx, 1.0);
			painter.drawText(QPointF(draw_x, y), line_str);
			painter.restore();
		} else {
			max_measured_width = std::max(max_measured_width, std::min(adv, fw));
			double x = 0.0;
			switch (layer.align) {
			case TextAlign::Left:
				x = 0.0;
				break;
			case TextAlign::Center:
				x = (fw - adv) * 0.5;
				break;
			case TextAlign::Right:
				x = fw - adv;
				break;
			}
			painter.drawText(QPointF(x, y), line_str);
		}
	}

	painter.end();

	const std::size_t row_bytes = static_cast<std::size_t>(bmp_w) * 4u;
	out.bgra_premultiplied.resize(row_bytes * static_cast<std::size_t>(bmp_h));
	if (image.bytesPerLine() == static_cast<qsizetype>(row_bytes)) {
		std::memcpy(out.bgra_premultiplied.data(), image.constBits(),
			    row_bytes * static_cast<std::size_t>(bmp_h));
	} else {
		for (uint32_t y = 0; y < bmp_h; ++y) {
			std::memcpy(out.bgra_premultiplied.data() + static_cast<std::size_t>(y) * row_bytes,
				    image.constScanLine(static_cast<int>(y)), row_bytes);
		}
	}
	out.width = bmp_w;
	out.height = bmp_h;
	out.content_width = max_measured_width;
	return out;
}

} // namespace naxtv::gc
