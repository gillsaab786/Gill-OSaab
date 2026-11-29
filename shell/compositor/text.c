#define _POSIX_C_SOURCE 200809L
/* Text rendered with Pango into a wlroots buffer (for title bars). */
#include <drm_fourcc.h>
#include <pango/pangocairo.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <wlr/interfaces/wlr_buffer.h>
#include "text.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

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

/* ---- app icons (Mission Control cards): app id -> .desktop Icon= -> a file in the icon themes */
#include <ctype.h>
#include <dirent.h>
#include <glob.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#ifdef HAVE_RSVG
#include <librsvg/rsvg.h>
#endif

static void data_dirs(char out[][512], int *n) {
	const char *home = getenv("HOME");
	const char *dh = getenv("XDG_DATA_HOME");
	*n = 0;
	if (dh && *dh) {
		snprintf(out[(*n)++], 512, "%s", dh);
	} else if (home) {
		snprintf(out[(*n)++], 512, "%s/.local/share", home);
	}
	if (home) {
		snprintf(out[(*n)++], 512, "%s/.local/share/flatpak/exports/share", home);
	}
	snprintf(out[(*n)++], 512, "/var/lib/flatpak/exports/share");
	const char *dd = getenv("XDG_DATA_DIRS");
	char buf[2048];
	snprintf(buf, sizeof(buf), "%s", dd && *dd ? dd : "/usr/local/share:/usr/share");
	for (char *save = NULL, *p = strtok_r(buf, ":", &save); p && *n < 12; p = strtok_r(NULL, ":", &save)) {
		snprintf(out[(*n)++], 512, "%s", p);
	}
}

/* Icon= of a .desktop file, if it is for this app (by name, or StartupWMClass) */
static bool desktop_icon(const char *path, const char *wmclass, char *icon, size_t len) {
	FILE *f = fopen(path, "r");
	if (f == NULL) {
		return false;
	}
	char line[1024], found[512] = "";
	bool match = wmclass == NULL, in_entry = false;
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '[') {
			in_entry = strcmp(line, "[Desktop Entry]") == 0;
			continue;
		}
		if (!in_entry) {
			continue;
		}
		if (strncmp(line, "Icon=", 5) == 0) {
			snprintf(found, sizeof(found), "%s", line + 5);
		} else if (wmclass && strncmp(line, "StartupWMClass=", 15) == 0 && strcasecmp(line + 15, wmclass) == 0) {
			match = true;
		}
	}
	fclose(f);
	if (match && found[0]) {
		snprintf(icon, len, "%s", found);
		return true;
	}
	return false;
}

static bool icon_name_for(const char *app_id, char *icon, size_t len) {
	char dirs[12][512];
	int n;
	data_dirs(dirs, &n);
	char lower[256];
	snprintf(lower, sizeof(lower), "%s", app_id);
	for (char *c = lower; *c; c++) {
		*c = (char)tolower((unsigned char)*c);
	}
	for (int i = 0; i < n; i++) {
		char path[1024];
		snprintf(path, sizeof(path), "%s/applications/%s.desktop", dirs[i], app_id);
		if (desktop_icon(path, NULL, icon, len)) {
			return true;
		}
		snprintf(path, sizeof(path), "%s/applications/%s.desktop", dirs[i], lower);
		if (desktop_icon(path, NULL, icon, len)) {
			return true;
		}
	}
	for (int i = 0; i < n; i++) { /* apps whose window class isn't their file name */
		char d[600];
		snprintf(d, sizeof(d), "%s/applications", dirs[i]);
		DIR *dir = opendir(d);
		if (dir == NULL) {
			continue;
		}
		struct dirent *e;
		bool ok = false;
		while (!ok && (e = readdir(dir)) != NULL) {
			size_t l = strlen(e->d_name);
			if (l < 9 || strcmp(e->d_name + l - 8, ".desktop") != 0) {
				continue;
			}
			char path[1200];
			snprintf(path, sizeof(path), "%s/%s", d, e->d_name);
			ok = desktop_icon(path, app_id, icon, len);
		}
		closedir(dir);
		if (ok) {
			return true;
		}
	}
	snprintf(icon, len, "%s", lower); /* many apps' icons are named after them */
	return true;
}

static bool icon_file_for(const char *name, char *file, size_t len) {
	if (name[0] == '/') {
		snprintf(file, len, "%s", name);
		return access(file, R_OK) == 0;
	}
	char dirs[12][512];
	int n;
	data_dirs(dirs, &n);
	static const char *sizes[] = { "scalable", "512x512", "256x256", "192x192", "128x128", "96x96", "64x64", "48x48" };
	static const char *exts[] = { "svg", "png" };
	for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
		for (int i = 0; i < n; i++) {
			for (int x = 0; x < 2; x++) {
				char pat[1024];
				snprintf(pat, sizeof(pat), "%s/icons/*/%s/apps/%s.%s", dirs[i], sizes[s], name, exts[x]);
				glob_t g;
				if (glob(pat, 0, NULL, &g) == 0 && g.gl_pathc > 0) {
					snprintf(file, len, "%s", g.gl_pathv[0]);
					globfree(&g);
					return true;
				}
				globfree(&g);
			}
		}
	}
	for (int x = 0; x < 2; x++) {
		snprintf(file, len, "/usr/share/pixmaps/%s.%s", name, exts[x]);
		if (access(file, R_OK) == 0) {
			return true;
		}
	}
	return false;
}

struct wlr_buffer *gs_app_icon_render(const char *app_id, int size, float scale) {
	int px = (int)(size * scale + 0.5f);
	if (app_id == NULL || *app_id == 0 || px < 4) {
		return NULL;
	}
	char name[512], file[1024];
	if (!icon_name_for(app_id, name, sizeof(name)) || !icon_file_for(name, file, sizeof(file))) {
		return NULL;
	}
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, px, px);
	cairo_t *cr = cairo_create(surface);
	bool drawn = false;
	size_t fl = strlen(file);
	if (fl > 4 && strcasecmp(file + fl - 4, ".png") == 0) {
		cairo_surface_t *img = cairo_image_surface_create_from_png(file);
		if (cairo_surface_status(img) == CAIRO_STATUS_SUCCESS) {
			int w = cairo_image_surface_get_width(img), h = cairo_image_surface_get_height(img);
			if (w > 0 && h > 0) {
				double k = (double)px / (w > h ? w : h);
				cairo_scale(cr, k, k);
				cairo_set_source_surface(cr, img, ((w > h ? w : h) - w) / 2.0, ((w > h ? w : h) - h) / 2.0);
				cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
				cairo_paint(cr);
				drawn = true;
			}
		}
		cairo_surface_destroy(img);
	}
#ifdef HAVE_RSVG
	else if (fl > 4 && strcasecmp(file + fl - 4, ".svg") == 0) {
		RsvgHandle *h = rsvg_handle_new_from_file(file, NULL);
		if (h) {
			RsvgRectangle vp = { 0, 0, px, px };
			drawn = rsvg_handle_render_document(h, cr, &vp, NULL);
			g_object_unref(h);
		}
	}
#endif
	cairo_destroy(cr);
	cairo_surface_flush(surface);
	if (!drawn) {
		cairo_surface_destroy(surface);
		return NULL;
	}
	struct gs_text_buffer *buffer = calloc(1, sizeof(*buffer));
	if (buffer == NULL) {
		cairo_surface_destroy(surface);
		return NULL;
	}
	buffer->surface = surface;
	wlr_buffer_init(&buffer->base, &text_buffer_impl, px, px);
	return &buffer->base;
}
