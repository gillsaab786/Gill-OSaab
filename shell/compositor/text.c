/* Text rendered with Pango into a wlroots buffer (for title bars). */
#include <drm_fourcc.h>
#include <pango/pangocairo.h>
#include <math.h>
#include <stdlib.h>
#include <wlr/interfaces/wlr_buffer.h>
#include "text.h"

struct gs_text_buffer {
	struct wlr_buffer base;
	cairo_surface_t *surface;
};

static void text_buffer_destroy(struct wlr_buffer *wlr_buffer) {
	struct gs_text_buffer *buffer = wl_container_of(wlr_buffer, buffer, base);
	cairo_surface_destroy(buffer->surface);
	free(buffer);
}

static bool text_buffer_begin_access(struct wlr_buffer *wlr_buffer, uint32_t flags,
		void **data, uint32_t *format, size_t *stride) {
	struct gs_text_buffer *buffer = wl_container_of(wlr_buffer, buffer, base);
	if (flags & WLR_BUFFER_DATA_PTR_ACCESS_WRITE) {
		return false;
	}
	*data = cairo_image_surface_get_data(buffer->surface);
	*stride = cairo_image_surface_get_stride(buffer->surface);
	*format = DRM_FORMAT_ARGB8888;
	return true;
}

static void text_buffer_end_access(struct wlr_buffer *wlr_buffer) {
}

static const struct wlr_buffer_impl text_buffer_impl = {
	.destroy = text_buffer_destroy,
	.begin_data_ptr_access = text_buffer_begin_access,
	.end_data_ptr_access = text_buffer_end_access,
};

struct wlr_buffer *gs_text_render(const char *text, const char *font, const float color[4],
		int max_width, float scale, int *logical_w, int *logical_h) {
	if (text == NULL || text[0] == '\0' || max_width <= 0) {
		return NULL;
	}
	/* Measure */
	cairo_surface_t *probe = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
	cairo_t *cr = cairo_create(probe);
	PangoLayout *layout = pango_cairo_create_layout(cr);
	PangoFontDescription *desc = pango_font_description_from_string(font);
	pango_font_description_set_absolute_size(desc,
		pango_font_description_get_size(desc) * scale * 96.0 / 72.0);
	pango_layout_set_font_description(layout, desc);
	pango_layout_set_text(layout, text, -1);
	pango_layout_set_single_paragraph_mode(layout, TRUE);
	pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	pango_layout_set_width(layout, (int)(max_width * scale) * PANGO_SCALE);
	int w, h;
	pango_layout_get_pixel_size(layout, &w, &h);
	g_object_unref(layout);
	cairo_destroy(cr);
	cairo_surface_destroy(probe);
	if (w <= 0 || h <= 0) {
		pango_font_description_free(desc);
		return NULL;
	}

	/* Draw */
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cr = cairo_create(surface);
	cairo_font_options_t *options = cairo_font_options_create();
	cairo_font_options_set_antialias(options, CAIRO_ANTIALIAS_GRAY);
	cairo_font_options_set_hint_style(options, CAIRO_HINT_STYLE_SLIGHT);
	cairo_set_font_options(cr, options);
	layout = pango_cairo_create_layout(cr);
	pango_cairo_context_set_font_options(pango_layout_get_context(layout), options);
	pango_layout_set_font_description(layout, desc);
	pango_layout_set_text(layout, text, -1);
	pango_layout_set_single_paragraph_mode(layout, TRUE);
	pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	pango_layout_set_width(layout, (int)(max_width * scale) * PANGO_SCALE);
	cairo_set_source_rgba(cr, color[0], color[1], color[2], color[3]);
	pango_cairo_show_layout(cr, layout);
	g_object_unref(layout);
	cairo_font_options_destroy(options);
	cairo_destroy(cr);
	pango_font_description_free(desc);
	cairo_surface_flush(surface);

	struct gs_text_buffer *buffer = calloc(1, sizeof(*buffer));
	if (buffer == NULL) {
		cairo_surface_destroy(surface);
		return NULL;
	}
	buffer->surface = surface;
	wlr_buffer_init(&buffer->base, &text_buffer_impl, w, h);
	*logical_w = (int)(w / scale + 0.5f);
	*logical_h = (int)(h / scale + 0.5f);
	return &buffer->base;
}

/* The symbol drawn on a traffic-light button: 0 close (x), 1 minimise (-), 2 zoom (two arrows). */
struct wlr_buffer *gs_glyph_render(int kind, int size, float scale, const float color[4]) {
	int px = (int)(size * scale + 0.5f);
	if (px < 4) {
		return NULL;
	}
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, px, px);
	cairo_t *cr = cairo_create(surface);
	cairo_scale(cr, px / 24.0, px / 24.0);
	cairo_set_source_rgba(cr, color[0], color[1], color[2], color[3]);
	cairo_set_line_width(cr, 2.6);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	switch (kind) {
	case 0:
		cairo_move_to(cr, 7.5, 7.5); cairo_line_to(cr, 16.5, 16.5);
		cairo_move_to(cr, 16.5, 7.5); cairo_line_to(cr, 7.5, 16.5);
		cairo_stroke(cr);
		break;
	case 1:
		cairo_move_to(cr, 6.5, 12); cairo_line_to(cr, 17.5, 12);
		cairo_stroke(cr);
		break;
	default: /* zoom: two triangles pointing to opposite corners */
		cairo_move_to(cr, 7, 7); cairo_line_to(cr, 14.5, 7); cairo_line_to(cr, 7, 14.5); cairo_close_path(cr);
		cairo_move_to(cr, 17, 17); cairo_line_to(cr, 9.5, 17); cairo_line_to(cr, 17, 9.5); cairo_close_path(cr);
		cairo_fill(cr);
		break;
	}
	cairo_destroy(cr);
	cairo_surface_flush(surface);
	struct gs_text_buffer *buffer = calloc(1, sizeof(*buffer));
	if (buffer == NULL) {
		cairo_surface_destroy(surface);
		return NULL;
	}
	buffer->surface = surface;
	wlr_buffer_init(&buffer->base, &text_buffer_impl, px, px);
	return &buffer->base;
}

static void bin_mix(cairo_pattern_t *g, double off, double r, double gr, double b, double a, double red) {
	/* glass tinted towards a soft red as the bin opens for something */
	double k = red * 0.8;
	cairo_pattern_add_color_stop_rgba(g, off, r + (1.0 - r) * k, gr + (0.36 - gr) * k, b + (0.33 - b) * k, a);
}

static void bin_body_path(cairo_t *cr) {
	const double top = 40, bottom = 114, l0 = 20, r0 = 80, l1 = 27, r1 = 73;
	cairo_new_path(cr);
	cairo_move_to(cr, l0, top); cairo_line_to(cr, r0, top);
	cairo_line_to(cr, r1, bottom - 6); cairo_curve_to(cr, r1 - 0.5, bottom - 2, r1 - 3, bottom, r1 - 7, bottom);
	cairo_line_to(cr, l1 + 7, bottom); cairo_curve_to(cr, l1 + 3, bottom, l1 + 0.5, bottom - 2, l1, bottom - 6);
	cairo_close_path(cr);
}

static void bin_ellipse(cairo_t *cr, double cx, double cy, double rx, double ry) {
	cairo_save(cr);
	cairo_translate(cr, cx, cy);
	cairo_scale(cr, rx, ry);
	cairo_new_path(cr);
	cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
	cairo_restore(cr);
}

struct wlr_buffer *gs_bin_render(int size, float scale, double lid, double red) {
	int pw = (int)(size * scale + 0.5f), ph = (int)(size * 1.2 * scale + 0.5f);
	if (pw < 8) {
		return NULL;
	}
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
	cairo_t *cr = cairo_create(surface);
	cairo_scale(cr, pw / 100.0, ph / 120.0);
	/* frosted glass body with ribs */
	cairo_pattern_t *g = cairo_pattern_create_linear(20, 0, 80, 0);
	bin_mix(g, 0, 0.88, 0.91, 0.96, 0.80, red);
	bin_mix(g, 0.45, 0.98, 0.99, 1.0, 0.62, red);
	bin_mix(g, 1, 0.75, 0.78, 0.86, 0.85, red);
	bin_body_path(cr);
	cairo_set_source(cr, g);
	cairo_fill(cr);
	cairo_pattern_destroy(g);
	cairo_save(cr);
	bin_body_path(cr);
	cairo_clip(cr);
	for (int i = 0; i <= 10; i++) {
		double t = i / 10.0;
		cairo_move_to(cr, 20 + 60 * t, 40);
		cairo_line_to(cr, 27 + 46 * t, 114);
		if (i % 2) {
			cairo_set_source_rgba(cr, 1, 1, 1, 0.65);
			cairo_set_line_width(cr, 1.6);
		} else {
			cairo_set_source_rgba(cr, 0.51 - 0.1 * red, 0.57 - 0.3 * red, 0.67 - 0.35 * red, 0.35);
			cairo_set_line_width(cr, 1.0);
		}
		cairo_stroke(cr);
	}
	cairo_pattern_t *shade = cairo_pattern_create_linear(0, 40, 0, 114);
	cairo_pattern_add_color_stop_rgba(shade, 0, 1, 1, 1, 0.25);
	cairo_pattern_add_color_stop_rgba(shade, 1, 0.24, 0.27, 0.35, 0.22);
	cairo_set_source(cr, shade);
	cairo_paint(cr);
	cairo_pattern_destroy(shade);
	cairo_restore(cr);
	bin_body_path(cr);
	cairo_set_source_rgba(cr, 1, 1, 1, 0.9);
	cairo_set_line_width(cr, 1.2);
	cairo_stroke(cr);
	/* rim, and the dark mouth that shows when the lid lifts */
	bin_ellipse(cr, 50, 40, 33, 5);
	cairo_set_source_rgba(cr, 0.92, 0.94, 0.98, 0.98);
	cairo_fill(cr);
	bin_ellipse(cr, 50, 40.5, 29, 3.2);
	cairo_set_source_rgba(cr, 0.16 + 0.3 * red, 0.18, 0.24, 0.75);
	cairo_fill(cr);
	/* lid: hinged at the back left, swings up and back */
	cairo_save(cr);
	cairo_translate(cr, 15, 38);
	cairo_rotate(cr, -lid * 0.85);
	cairo_translate(cr, -15, -38);
	cairo_new_path(cr);
	cairo_move_to(cr, 14, 38);
	cairo_curve_to(cr, 16, 27, 84, 27, 86, 38);
	cairo_close_path(cr);
	cairo_pattern_t *lg = cairo_pattern_create_linear(0, 27, 0, 38);
	bin_mix(lg, 0, 0.99, 1.0, 1.0, 0.97, red);
	bin_mix(lg, 1, 0.70, 0.75, 0.84, 0.97, red);
	cairo_set_source(cr, lg);
	cairo_fill_preserve(cr);
	cairo_pattern_destroy(lg);
	cairo_set_source_rgba(cr, 1, 1, 1, 0.95);
	cairo_set_line_width(cr, 1.1);
	cairo_stroke(cr);
	/* handle */
	cairo_new_path(cr);
	cairo_move_to(cr, 42, 29.5); cairo_curve_to(cr, 42, 22, 58, 22, 58, 29.5);
	cairo_set_line_width(cr, 3.2);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	cairo_set_source_rgba(cr, 0.93 - 0.1 * red, 0.95 - 0.5 * red, 0.99 - 0.55 * red, 0.98);
	cairo_stroke(cr);
	cairo_restore(cr);
	cairo_destroy(cr);
	cairo_surface_flush(surface);
	struct gs_text_buffer *buffer = calloc(1, sizeof(*buffer));
	if (buffer == NULL) {
		cairo_surface_destroy(surface);
		return NULL;
	}
	buffer->surface = surface;
	wlr_buffer_init(&buffer->base, &text_buffer_impl, pw, ph);
	return &buffer->base;
}
