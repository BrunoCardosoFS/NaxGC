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

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include <QGuiApplication>

#include "modules/gc/core/manifest/manifest_validator.hpp"
#include "modules/gc/core/scene/scene.hpp"
#include "modules/gc/render/rasterizer_svg.hpp"
#include "modules/gc/render/rasterizer_text.hpp"

namespace {

std::filesystem::path source_root()
{
	return std::filesystem::u8path(NAXTV_SOURCE_DIR);
}

struct BgraPixel {
	uint8_t b{0};
	uint8_t g{0};
	uint8_t r{0};
	uint8_t a{0};
};

BgraPixel sample_pixel(const naxtv::gc::RasterizedBitmap &bmp, uint32_t x, uint32_t y)
{
	REQUIRE(x < bmp.width);
	REQUIRE(y < bmp.height);
	const std::size_t offset = (static_cast<std::size_t>(y) * bmp.width + x) * 4u;
	return BgraPixel{
		bmp.bgra_premultiplied[offset + 0],
		bmp.bgra_premultiplied[offset + 1],
		bmp.bgra_premultiplied[offset + 2],
		bmp.bgra_premultiplied[offset + 3],
	};
}

std::size_t count_non_transparent_pixels(const naxtv::gc::RasterizedBitmap &bmp)
{
	std::size_t count = 0;
	for (std::size_t i = 3; i < bmp.bgra_premultiplied.size(); i += 4) {
		if (bmp.bgra_premultiplied[i] > 0) {
			++count;
		}
	}
	return count;
}

} // namespace

TEST_CASE("svg_rasterizer_computes_bboxes_and_rasterizes_template_layers_in_1080p")
{
	const std::filesystem::path tpl_dir = source_root() / "templates" / "gc" / "default";
	const naxtv::gc::TemplateLoadResult res = naxtv::gc::load_template_package(tpl_dir);
	REQUIRE(res.is_ok());
	REQUIRE(res.loaded.has_value());

	naxtv::gc::Scene scene = naxtv::gc::Scene::from_template(*res.loaded, false);
	const naxtv::gc::SvgRasterizer svg_rast(*res.loaded);
	svg_rast.populate_scene_rest_bboxes(scene);

	CHECK(!svg_rast.has_implicit_background());

	// Verify rest bboxes of SVG and text frame layers in 1080p canvas coordinates
	const naxtv::gc::SceneLayer *gc_borda = scene.find_layer("gc_borda");
	const naxtv::gc::SceneLayer *gc_bg = scene.find_layer("gc_bg");
	const naxtv::gc::SceneLayer *gc_linha1 = scene.find_layer("gc_linha1");
	const naxtv::gc::SceneLayer *gc_logo = scene.find_layer("gc_logo");
	const naxtv::gc::SceneLayer *bug_live = scene.find_layer("bug_live");
	const naxtv::gc::SceneLayer *bug_dot = scene.find_layer("bug_live_dot");
	const naxtv::gc::SceneLayer *bug_txt = scene.find_layer("bug_live_txt");
	const naxtv::gc::SceneLayer *relogio_bg = scene.find_layer("relogio_bg");
	const naxtv::gc::SceneLayer *relogio_txt = scene.find_layer("relogio_txt");

	REQUIRE(gc_borda != nullptr);
	REQUIRE(gc_bg != nullptr);
	REQUIRE(gc_linha1 != nullptr);
	REQUIRE(gc_logo != nullptr);
	REQUIRE(bug_live != nullptr);
	REQUIRE(bug_dot != nullptr);
	REQUIRE(bug_txt != nullptr);
	REQUIRE(relogio_bg != nullptr);
	REQUIRE(relogio_txt != nullptr);

	CHECK(gc_borda->rest_bbox.x == doctest::Approx(80.0));
	CHECK(gc_borda->rest_bbox.y == doctest::Approx(872.0));
	CHECK(gc_borda->rest_bbox.width == doctest::Approx(1600.0));
	CHECK(gc_borda->rest_bbox.height == doctest::Approx(132.0));

	CHECK(gc_bg->rest_bbox.x == doctest::Approx(86.0));
	CHECK(gc_bg->rest_bbox.y == doctest::Approx(872.0));
	CHECK(gc_bg->rest_bbox.width == doctest::Approx(1594.0));
	CHECK(gc_bg->rest_bbox.height == doctest::Approx(128.0));

	CHECK(gc_linha1->rest_bbox.x == doctest::Approx(332.0));
	CHECK(gc_linha1->rest_bbox.y == doctest::Approx(888.0));
	CHECK(gc_linha1->rest_bbox.width == doctest::Approx(1316.0));
	CHECK(gc_linha1->rest_bbox.height == doctest::Approx(52.0));

	CHECK(gc_logo->rest_bbox.x == doctest::Approx(116.0));
	CHECK(gc_logo->rest_bbox.y == doctest::Approx(892.0));
	CHECK(gc_logo->rest_bbox.width == doctest::Approx(148.0));
	CHECK(gc_logo->rest_bbox.height == doctest::Approx(88.0));

	CHECK(bug_live->rest_bbox.x == doctest::Approx(72.0));
	CHECK(bug_live->rest_bbox.y == doctest::Approx(108.0));
	CHECK(bug_live->rest_bbox.width == doctest::Approx(152.0));
	CHECK(bug_live->rest_bbox.height == doctest::Approx(30.0));

	CHECK(bug_dot->rest_bbox.x == doctest::Approx(91.0));
	CHECK(bug_dot->rest_bbox.y == doctest::Approx(118.0));
	CHECK(bug_dot->rest_bbox.width == doctest::Approx(10.0));
	CHECK(bug_dot->rest_bbox.height == doctest::Approx(10.0));

	CHECK(bug_txt->rest_bbox.x == doctest::Approx(108.0));
	CHECK(bug_txt->rest_bbox.y == doctest::Approx(108.0));
	CHECK(bug_txt->rest_bbox.width == doctest::Approx(108.0));
	CHECK(bug_txt->rest_bbox.height == doctest::Approx(30.0));

	CHECK(relogio_bg->rest_bbox.x == doctest::Approx(1700.0));
	CHECK(relogio_bg->rest_bbox.y == doctest::Approx(48.0));
	CHECK(relogio_bg->rest_bbox.width == doctest::Approx(142.0));
	CHECK(relogio_bg->rest_bbox.height == doctest::Approx(52.0));

	CHECK(relogio_txt->rest_bbox.x == doctest::Approx(1704.0));
	CHECK(relogio_txt->rest_bbox.y == doctest::Approx(48.0));
	CHECK(relogio_txt->rest_bbox.width == doctest::Approx(134.0));
	CHECK(relogio_txt->rest_bbox.height == doctest::Approx(52.0));

	// Rasterize `gc_borda` (#00c2a8) with 2px AA padding -> 1604x136 at (78, 870)
	const naxtv::gc::RasterizedBitmap bmp_borda = svg_rast.rasterize_layer(*gc_borda);
	REQUIRE(!bmp_borda.empty());
	CHECK(bmp_borda.width == 1604);
	CHECK(bmp_borda.height == 136);
	CHECK(bmp_borda.canvas_rect.x == doctest::Approx(78.0));
	CHECK(bmp_borda.canvas_rect.y == doctest::Approx(870.0));

	const BgraPixel center_teal = sample_pixel(bmp_borda, bmp_borda.width / 2, bmp_borda.height / 2);
	CHECK(center_teal.r == 0x00);
	CHECK(center_teal.g == 0xc2);
	CHECK(center_teal.b == 0xa8);
	CHECK(center_teal.a == 0xff);

	// Change `gc_borda.fill` to `#e11d48` (tema_plantao) and verify re-rasterized color
	REQUIRE(scene.apply_state("tema_plantao").is_ok());
	const naxtv::gc::RasterizedBitmap bmp_borda_red = svg_rast.rasterize_layer(*scene.find_layer("gc_borda"));
	REQUIRE(!bmp_borda_red.empty());
	const BgraPixel center_red = sample_pixel(bmp_borda_red, bmp_borda_red.width / 2, bmp_borda_red.height / 2);
	CHECK(center_red.r == 0xe1);
	CHECK(center_red.g == 0x1d);
	CHECK(center_red.b == 0x48);
	CHECK(center_red.a == 0xff);

	// Verify child layer isolation: `bug_live` must NOT bake in the white circle `bug_live_dot` at (96, 123)
	const naxtv::gc::RasterizedBitmap bmp_bug = svg_rast.rasterize_layer(*bug_live);
	REQUIRE(!bmp_bug.empty());
	const uint32_t dot_x_in_bug = static_cast<uint32_t>(96.0 - bmp_bug.canvas_rect.x);
	const uint32_t dot_y_in_bug = static_cast<uint32_t>(123.0 - bmp_bug.canvas_rect.y);
	const BgraPixel bug_at_dot = sample_pixel(bmp_bug, dot_x_in_bug, dot_y_in_bug);
	CHECK(bug_at_dot.r == 0xe1);
	CHECK(bug_at_dot.g == 0x1d);
	CHECK(bug_at_dot.b == 0x48);
	CHECK(bug_at_dot.a == 0xff);

	// And `bug_live_dot` itself rasterizes the white circle
	const naxtv::gc::RasterizedBitmap bmp_dot = svg_rast.rasterize_layer(*bug_dot);
	REQUIRE(!bmp_dot.empty());
	const BgraPixel dot_center = sample_pixel(bmp_dot, bmp_dot.width / 2, bmp_dot.height / 2);
	CHECK(dot_center.r == 0xff);
	CHECK(dot_center.g == 0xff);
	CHECK(dot_center.b == 0xff);
	CHECK(dot_center.a == 0xff);
}

TEST_CASE("text_rasterizer_renders_package_font_and_overflow_modes")
{
	const std::filesystem::path tpl_dir = source_root() / "templates" / "gc" / "default";
	const naxtv::gc::TemplateLoadResult res = naxtv::gc::load_template_package(tpl_dir);
	REQUIRE(res.is_ok());
	REQUIRE(res.loaded.has_value());

	naxtv::gc::Scene scene = naxtv::gc::Scene::from_template(*res.loaded, false);
	const naxtv::gc::SvgRasterizer svg_rast(*res.loaded);
	svg_rast.populate_scene_rest_bboxes(scene);
	const naxtv::gc::TextRasterizer txt_rast(*res.loaded);

	// 1. `bug_live_txt` has static text "AO VIVO" -> non-empty 108x30 bitmap
	const naxtv::gc::SceneLayer *bug_txt = scene.find_layer("bug_live_txt");
	REQUIRE(bug_txt != nullptr);
	const naxtv::gc::RasterizedBitmap bmp_aovivo = txt_rast.rasterize_layer(*bug_txt);
	REQUIRE(!bmp_aovivo.empty());
	CHECK(bmp_aovivo.width == 108);
	CHECK(bmp_aovivo.height == 30);
	CHECK(count_non_transparent_pixels(bmp_aovivo) > 20);

	// 2. `gc_linha1` starts with empty text "" -> empty bitmap
	const naxtv::gc::SceneLayer *gc_linha1 = scene.find_layer("gc_linha1");
	REQUIRE(gc_linha1 != nullptr);
	const naxtv::gc::RasterizedBitmap bmp_empty = txt_rast.rasterize_layer(*gc_linha1);
	CHECK(bmp_empty.empty());

	// 3. Setting `gc_linha1.text` renders into 1316x52 frame (auto rasterScale = 1.15 from gc.linha1.enter_big)
	REQUIRE(scene.set_property_base("layers.gc_linha1.text", std::string("Maria Fernanda Oliveira")).is_ok());
	const naxtv::gc::RasterizedBitmap bmp_name = txt_rast.rasterize_layer(*scene.find_layer("gc_linha1"));
	REQUIRE(!bmp_name.empty());
	CHECK(bmp_name.width == 1513);
	CHECK(bmp_name.height == 60);
	CHECK(count_non_transparent_pixels(bmp_name) > 200);

	// 4. Test overflow modes: shrink, ellipsis, wrap, clip
	naxtv::gc::SceneLayer test_layer = *scene.find_layer("gc_linha1");
	test_layer.rest_bbox = naxtv::Rect2D{0.0, 0.0, 220.0, 80.0};
	test_layer.props.text.set_base(
		"Texto muito longo para testar o comportamento de overflow em quadros estreitos");

	test_layer.overflow = naxtv::gc::TextOverflow::Shrink;
	test_layer.min_size = 16.0;
	const naxtv::gc::RasterizedBitmap bmp_shrink = txt_rast.rasterize_layer(test_layer);
	CHECK(!bmp_shrink.empty());
	CHECK(count_non_transparent_pixels(bmp_shrink) > 50);

	test_layer.overflow = naxtv::gc::TextOverflow::Ellipsis;
	const naxtv::gc::RasterizedBitmap bmp_ellipsis = txt_rast.rasterize_layer(test_layer);
	CHECK(!bmp_ellipsis.empty());
	CHECK(count_non_transparent_pixels(bmp_ellipsis) > 50);

	test_layer.overflow = naxtv::gc::TextOverflow::Wrap;
	test_layer.max_lines = 2;
	const naxtv::gc::RasterizedBitmap bmp_wrap = txt_rast.rasterize_layer(test_layer);
	CHECK(!bmp_wrap.empty());
	CHECK(count_non_transparent_pixels(bmp_wrap) > count_non_transparent_pixels(bmp_ellipsis));

	test_layer.overflow = naxtv::gc::TextOverflow::Clip;
	const naxtv::gc::RasterizedBitmap bmp_clip = txt_rast.rasterize_layer(test_layer);
	CHECK(!bmp_clip.empty());
	CHECK(count_non_transparent_pixels(bmp_clip) > 50);

	// 5. Test TextOverflow::ScaleX and GPU width clamping in Scene::evaluate_transforms()
	test_layer.overflow = naxtv::gc::TextOverflow::ScaleX;
	const naxtv::gc::RasterizedBitmap bmp_scalex_long = txt_rast.rasterize_layer(test_layer);
	CHECK(!bmp_scalex_long.empty());
	CHECK(bmp_scalex_long.content_width == doctest::Approx(220.0));

	test_layer.props.text.set_base("Oi");
	const naxtv::gc::RasterizedBitmap bmp_scalex_short = txt_rast.rasterize_layer(test_layer);
	CHECK(!bmp_scalex_short.empty());
	CHECK(bmp_scalex_short.content_width > 0.0);
	CHECK(bmp_scalex_short.content_width < 220.0);

	// Simulate scale = 1.15 on an overflowing vs short ScaleX layer
	REQUIRE(scene.set_property_base("layers.gc_linha1.scale", 1.15).is_ok());
	naxtv::gc::SceneLayer *mut_l1 = scene.find_layer("gc_linha1");
	REQUIRE(mut_l1 != nullptr);
	mut_l1->overflow = naxtv::gc::TextOverflow::ScaleX;
	mut_l1->rest_bbox = naxtv::Rect2D{0.0, 0.0, 1000.0, 52.0};
	scene.set_layer_measured_text_width(mut_l1->index, 1000.0);
	scene.evaluate_transforms();
	CHECK(mut_l1->local_matrix.a == doctest::Approx(1.0));
	CHECK(mut_l1->local_matrix.d == doctest::Approx(1.15));

	scene.set_layer_measured_text_width(mut_l1->index, 400.0);
	scene.evaluate_transforms();
	CHECK(mut_l1->local_matrix.a == doctest::Approx(1.15));
	CHECK(mut_l1->local_matrix.d == doctest::Approx(1.15));
}

TEST_CASE("default_template_and_display_none_masks_rasterize_without_implicit_background")
{
	const std::filesystem::path tpl_dir = source_root() / "templates" / "gc" / "default";
	const naxtv::gc::TemplateLoadResult res = naxtv::gc::load_template_package(tpl_dir);
	REQUIRE(res.is_ok());
	REQUIRE(res.loaded.has_value());

	naxtv::gc::Scene scene = naxtv::gc::Scene::from_template(*res.loaded, false);
	const naxtv::gc::SvgRasterizer svg_rast(*res.loaded);
	svg_rast.populate_scene_rest_bboxes(scene);

	CHECK_FALSE(svg_rast.has_implicit_background());

	for (const char *mask_name :
	     {"gc_borda_mask", "gc_mask", "relogio_borda_mask", "relogio_mask", "bug_live_mask"}) {
		const naxtv::gc::SceneLayer *mask_layer = scene.find_layer(mask_name);
		REQUIRE(mask_layer != nullptr);
		CHECK(!mask_layer->rest_bbox.is_empty());
		const naxtv::gc::RasterizedBitmap bmp = svg_rast.rasterize_layer(*mask_layer);
		CHECK(!bmp.empty());
		CHECK(count_non_transparent_pixels(bmp) > 100);
	}

	// Regression check: masks authored with style="display:none" must still rasterize cleanly
	const std::filesystem::path temp_dir =
		std::filesystem::temp_directory_path() / "naxtv_gc_display_none_mask_test";
	std::filesystem::remove_all(temp_dir);
	std::filesystem::create_directories(temp_dir);
	{
		std::ofstream svg(temp_dir / "layout.svg");
		svg << R"(<svg xmlns="http://www.w3.org/2000/svg" width="1920" height="1080" viewBox="0 0 1920 1080">
  <rect id="bar" x="100" y="900" width="400" height="60" fill="#00c2a8"/>
  <g id="masks">
    <rect id="hidden_mask" style="display:none;fill:#ffffff" x="100" y="900" width="400" height="60"/>
  </g>
</svg>)";
		std::ofstream mf(temp_dir / "manifest.json");
		mf << R"({
  "schema": 1,
  "meta": { "id": "test.display-none-mask", "name": "Display None Mask" },
  "canvas": { "width": 1920, "height": 1080, "fps": 60 },
  "svg": "layout.svg",
  "layers": {
    "bar": { "type": "svg", "id": "bar", "mask": "hidden_mask", "maskMode": "alpha" },
    "hidden_mask": { "type": "svg", "id": "hidden_mask", "role": "mask" }
  }
})";
	}
	const naxtv::gc::TemplateLoadResult syn_res = naxtv::gc::load_template_package(temp_dir);
	std::filesystem::remove_all(temp_dir);
	REQUIRE(syn_res.is_ok());
	REQUIRE(syn_res.loaded.has_value());

	naxtv::gc::Scene syn_scene = naxtv::gc::Scene::from_template(*syn_res.loaded, false);
	const naxtv::gc::SvgRasterizer syn_svg(*syn_res.loaded);
	syn_svg.populate_scene_rest_bboxes(syn_scene);
	CHECK_FALSE(syn_svg.has_implicit_background());

	const naxtv::gc::SceneLayer *hidden_mask = syn_scene.find_layer("hidden_mask");
	REQUIRE(hidden_mask != nullptr);
	CHECK(!hidden_mask->rest_bbox.is_empty());
	const naxtv::gc::RasterizedBitmap hidden_bmp = syn_svg.rasterize_layer(*hidden_mask);
	CHECK(!hidden_bmp.empty());
	CHECK(count_non_transparent_pixels(hidden_bmp) > 100);
}

TEST_CASE("default_template_uppercase_and_transformed_text_bboxes")
{
	// Cross-platform uppercase rasterization and bbox check using templates/gc/default/
	const std::filesystem::path tpl_dir = source_root() / "templates" / "gc" / "default";
	const naxtv::gc::TemplateLoadResult tpl_res = naxtv::gc::load_template_package(tpl_dir);
	REQUIRE(tpl_res.is_ok());
	REQUIRE(tpl_res.loaded.has_value());

	naxtv::gc::Scene tpl_scene = naxtv::gc::Scene::from_template(*tpl_res.loaded, false);
	const naxtv::gc::SvgRasterizer tpl_svg(*tpl_res.loaded);
	tpl_svg.populate_scene_rest_bboxes(tpl_scene);
	const naxtv::gc::TextRasterizer tpl_txt(*tpl_res.loaded);

	const naxtv::gc::SceneLayer *l1 = tpl_scene.find_layer("gc_linha1");
	const naxtv::gc::SceneLayer *l2 = tpl_scene.find_layer("gc_linha2");
	REQUIRE(l1 != nullptr);
	REQUIRE(l2 != nullptr);
	CHECK(l1->rest_bbox.y == doctest::Approx(888.0));
	CHECK(l1->rest_bbox.height == doctest::Approx(52.0));
	CHECK(l1->uppercase == true);
	CHECK(l2->rest_bbox.y == doctest::Approx(942.0));
	CHECK(l2->rest_bbox.height == doctest::Approx(40.0));

	naxtv::gc::SceneLayer *mut_l1 = tpl_scene.find_layer("gc_linha1");
	REQUIRE(mut_l1 != nullptr);
	mut_l1->uppercase = true;
	mut_l1->props.text.set_base("manchete ação");
	const naxtv::gc::RasterizedBitmap bmp_lower = tpl_txt.rasterize_layer(*mut_l1);
	REQUIRE(!bmp_lower.empty());
	CHECK(count_non_transparent_pixels(bmp_lower) > 100);

	mut_l1->props.text.set_base("MANCHETE AÇÃO");
	const naxtv::gc::RasterizedBitmap bmp_upper = tpl_txt.rasterize_layer(*mut_l1);
	REQUIRE(bmp_upper.bgra_premultiplied.size() == bmp_lower.bgra_premultiplied.size());
	CHECK(bmp_upper.bgra_premultiplied == bmp_lower.bgra_premultiplied);

	// Regression check: text rect inheriting a group/element transform computes exact canvas bbox
	const std::filesystem::path temp_dir =
		std::filesystem::temp_directory_path() / "naxtv_gc_transformed_text_bbox_test";
	std::filesystem::remove_all(temp_dir);
	std::filesystem::create_directories(temp_dir);
	{
		std::ofstream svg(temp_dir / "layout.svg");
		svg << R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="1920" height="1080" viewBox="0 0 1920 1080">
  <g transform="translate(0, 3)">
    <rect id="txt_l1" x="400" y="935" width="1000" height="48" transform="translate(0, -6)" fill="none"/>
  </g>
</svg>)svg";
		std::ofstream mf(temp_dir / "manifest.json");
		mf << R"({
  "schema": 1,
  "meta": { "id": "test.transformed-text-bbox", "name": "Transformed Text BBox" },
  "canvas": { "width": 1920, "height": 1080, "fps": 60 },
  "svg": "layout.svg",
  "layers": {
    "l1": { "type": "text", "id": "txt_l1", "text": "", "size": 32, "color": "#ffffff" }
  }
})";
	}
	const naxtv::gc::TemplateLoadResult syn_res = naxtv::gc::load_template_package(temp_dir);
	std::filesystem::remove_all(temp_dir);
	REQUIRE(syn_res.is_ok());
	REQUIRE(syn_res.loaded.has_value());

	naxtv::gc::Scene syn_scene = naxtv::gc::Scene::from_template(*syn_res.loaded, false);
	const naxtv::gc::SvgRasterizer syn_svg(*syn_res.loaded);
	syn_svg.populate_scene_rest_bboxes(syn_scene);
	const naxtv::gc::SceneLayer *syn_l1 = syn_scene.find_layer("l1");
	REQUIRE(syn_l1 != nullptr);
	CHECK(syn_l1->rest_bbox.y == doctest::Approx(932.0).epsilon(1e-2));
	CHECK(syn_l1->rest_bbox.height == doctest::Approx(48.0).epsilon(1e-2));

	// Optional local verification when template_news/ is present on disk
	const std::filesystem::path local_news_dir = source_root() / "template_news";
	if (std::filesystem::exists(local_news_dir / "manifest.json")) {
		const naxtv::gc::TemplateLoadResult local_res = naxtv::gc::load_template_package(local_news_dir);
		REQUIRE(local_res.is_ok());
		REQUIRE(local_res.loaded.has_value());

		naxtv::gc::Scene local_scene = naxtv::gc::Scene::from_template(*local_res.loaded, false);
		const naxtv::gc::SvgRasterizer local_svg(*local_res.loaded);
		local_svg.populate_scene_rest_bboxes(local_scene);
		const naxtv::gc::TextRasterizer local_txt(*local_res.loaded);

		auto row_has_opaque_pixels = [](const naxtv::gc::RasterizedBitmap &bmp, uint32_t y) {
			const std::size_t row_offset = static_cast<std::size_t>(y) * bmp.width * 4u;
			for (uint32_t x = 0; x < bmp.width; ++x) {
				if (bmp.bgra_premultiplied[row_offset + x * 4u + 3u] > 0) {
					return true;
				}
			}
			return false;
		};

		REQUIRE(local_scene.set_property_base("layers.gc_linha1.text", std::string("manchete ação")).is_ok());
		const naxtv::gc::RasterizedBitmap local_bmp_l1 =
			local_txt.rasterize_layer(*local_scene.find_layer("gc_linha1"));
		REQUIRE(!local_bmp_l1.empty());
		CHECK(local_bmp_l1.height == 57);
		CHECK_FALSE(row_has_opaque_pixels(local_bmp_l1, 0));

		REQUIRE(local_scene.set_property_base("layers.gc_linha2.text", std::string("Edição especial gpqy"))
				.is_ok());
		const naxtv::gc::RasterizedBitmap local_bmp_l2 =
			local_txt.rasterize_layer(*local_scene.find_layer("gc_linha2"));
		REQUIRE(!local_bmp_l2.empty());
		CHECK(local_bmp_l2.height == 30);
		CHECK_FALSE(row_has_opaque_pixels(local_bmp_l2, 0));
	}
}
