#ifndef GOSAAB_TEXT_H
#define GOSAAB_TEXT_H

#include <wlr/types/wlr_buffer.h>

/* Render one line of text (ellipsised to max_width logical px) at the given scale.
 * Returns a buffer the caller owns (drop it after handing it to the scene), or NULL. */
struct wlr_buffer *gs_text_render(const char *text, const char *font, const float color[4],
	int max_width, float scale, int *logical_w, int *logical_h);

/* A traffic-light button symbol (0 close, 1 minimise, 2 zoom), size logical px, owned by caller. */
struct wlr_buffer *gs_glyph_render(int kind, int size, float scale, const float color[4]);

/* Gill(OS)'s glass bin (Mission Control's "Clear all"): size logical px wide, 1.2x as tall.
 * lid 0 = shut .. 1 = open; red 0..1 tints it while something goes in. Owned by caller. */
struct wlr_buffer *gs_bin_render(int size, float scale, double lid, double red);

/* An app's own icon (from its .desktop file and the icon themes), size logical px square; NULL if none */
struct wlr_buffer *gs_app_icon_render(const char *app_id, int size, float scale);

#endif
