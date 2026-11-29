/*
 * gosaab-wm: the Gill(OS) window manager (Wayland compositor).
 *
 * Built on wlroots 0.20 + scenefx 0.5 (blur, rounded corners, shadows).
 * Started from scenefx's tinywl example (MIT) and grown into Gill(OS)'s own:
 *   - macOS-style window chrome: title bars with traffic-light buttons (on the right: green,
 *     yellow, red), symbols on hover, tooltips, the green button's layout menu, centred title,
 *     rounded corners, soft drop shadows, background blur, inactive windows dimmed
 *   - touch: after a finger touches the screen, title bars and buttons grow for fingers (for
 *     5/10/20/30 minutes or always, Settings), edge swipes, three-finger swipes, and the
 *     on-screen keyboard pops up when a text box is tapped
 *   - macOS/iOS-style motion: windows spring open and fade/shrink closed
 *   - layer-shell for the Gill(OS) bar, dock and wallpaper
 *   - new windows centred, zoom (maximise), minimise, fullscreen, Alt/Super+Tab
 *   - screencopy + xdg-output so screenshots (and tests) work
 *
 * Every window has a "frame": its scene tree sits at the frame's top-left corner;
 * the title bar (server-side windows only) is at the top, the app's content below it.
 *
 * Run:  gosaab-wm [-s "startup command"]
 * Keys: Super+Q close, Super+M minimise, Super+F zoom, Super+Ctrl+F full screen,
 *       Super+Return terminal, Alt/Super+Tab switch windows
 * Mouse: green = full screen, Alt+green or double-click the title bar = zoom; rest on green for
 *       the layout menu (halves, quarters, thirds, fill and arrange)
 * Test hooks: SIGUSR1 closes the focused window; SIGUSR2 minimises it;
 *             GOSAAB_TEST_CLICKS=<file> replays "x y" clicks written to that file;
 *             the socket name is written to $XDG_RUNTIME_DIR/gosaab-wm.socket;
 *             GOSAAB_ANIM_SLOWDOWN=10 plays animations 10x slower.
 */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <fcntl.h>
#include <getopt.h>
#include <math.h>
#include <execinfo.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <scenefx/render/fx_renderer/fx_renderer.h>
#include <scenefx/types/fx/clipped_region.h>
#include <scenefx/types/wlr_scene.h>
#include <wayland-server-core.h>
#include <linux/input-event-codes.h>
#include <wlr/backend.h>
#include <wlr/backend/headless.h>
#include <wlr/backend/libinput.h>
#include <libinput.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_data_control_v1.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_export_dmabuf_v1.h>
#include <wlr/types/wlr_foreign_toplevel_management_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_gamma_control_v1.h>
#include <wlr/types/wlr_idle_inhibit_v1.h>
#include <wlr/types/wlr_idle_notify_v1.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_output_management_v1.h>
#include <wlr/types/wlr_output_power_management_v1.h>
#include "wlr-output-power-management-unstable-v1-protocol.h"
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_pointer_constraints_v1.h>
#include <wlr/types/wlr_pointer_gestures_v1.h>
#include <wlr/types/wlr_touch.h>
#include <wlr/types/wlr_relative_pointer_v1.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_text_input_v3.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/edges.h>
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>

#include "anim.h"
#include "frame.h"
#include "overview.h"
#include "genie.h"
#include "text.h"

#define CORNER_RADIUS 16 /* Tahoe-style rounder windows */
#define SHADOW_SIGMA 22.0f
#define SHADOW_OFFSET_Y 8
#define OPEN_MS 280.0
#define CLOSE_MS 200.0
#define TITLE_FONT "Inter Semi-Bold 11"
#define DOUBLE_CLICK_MS 400
#define MINIMIZE_MS 380.0
#define OVERVIEW_MS 340.0
#define GENIE_MS 640.0  /* into the bin */
#define BOUNCE_MS 320.0 /* the hop before it, when flicked away */
#define OV_BIN_W 84     /* Mission Control's bin */
#define TOUCHPAD_SCROLL 1.4 /* two-finger scrolling, faster than 1:1 */
#define WORKSPACE_MS 360.0
#define GEO_MS 380.0      /* zoom / split screen / restore glide */
#define LAUNCH_MS 420.0   /* app opens out of its icon */
#define FOCUS_MS 180.0
#define FADE_MS 450.0
#define WORKSPACES 4

/* Colours (premultiplied alpha) */
static const float COLOR_TITLE_ACTIVE[4] = { 0.165f, 0.165f, 0.180f, 1.0f };
static const float COLOR_TITLE_INACTIVE[4] = { 0.125f, 0.125f, 0.137f, 1.0f };
static const float COLOR_TEXT_ACTIVE[4] = { 0.90f, 0.90f, 0.92f, 1.0f };
static const float COLOR_TEXT_INACTIVE[4] = { 0.55f, 0.55f, 0.59f, 1.0f };
static const float COLOR_BUTTONS[3][4] = {
	{ 1.000f, 0.373f, 0.341f, 1.0f }, /* close  #ff5f57 */
	{ 0.996f, 0.737f, 0.180f, 1.0f }, /* min    #febc2e */
	{ 0.157f, 0.784f, 0.251f, 1.0f }, /* zoom   #28c840 */
};
static const float COLOR_BUTTON_INACTIVE[4] = { 0.30f, 0.30f, 0.32f, 1.0f };

enum gs_cursor_mode { CURSOR_PASSTHROUGH, CURSOR_MOVE, CURSOR_RESIZE };

struct gs_server {
	struct wl_event_source *fps_caps_timer;
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct {
		struct wlr_scene_tree *background, *bottom, *dim, *toplevels, *closing, *top, *docked, *overlay;
		struct wlr_scene_rect *dim_rect; /* darkens the desktop behind Mission Control */
		struct wlr_scene_optimized_blur *blur;
		struct wlr_scene_rect *backdrop;
	} layers;

	struct wlr_xdg_shell *xdg_shell;
	struct wl_listener new_xdg_toplevel, new_xdg_popup;
	struct wl_list toplevels; /* gs_toplevel.link, most recently focused first */
	struct wl_list closing;   /* gs_closing.link */

	struct wlr_layer_shell_v1 *layer_shell;
	struct wl_listener new_layer_surface;
	struct wl_list layer_surfaces; /* gs_layer.link */

	struct wlr_xdg_decoration_manager_v1 *decoration_mgr;
	struct wl_listener new_decoration;

	struct wlr_foreign_toplevel_manager_v1 *foreign_mgr; /* lets the dock list and control windows */

	/* games: pointer lock + raw mouse motion */
	struct wlr_relative_pointer_manager_v1 *relative_pointer_mgr;
	struct wlr_pointer_constraints_v1 *pointer_constraints;
	struct wlr_pointer_constraint_v1 *active_constraint;
	struct wl_listener new_constraint, constraint_destroy;

	/* idle: screen dim/lock after inactivity, but never while a game or video says it's busy */
	struct wlr_idle_notifier_v1 *idle_notifier;
	struct wlr_idle_inhibit_manager_v1 *idle_inhibit;
	struct wl_listener new_inhibitor;
	int inhibitors;

	struct wlr_xdg_activation_v1 *xdg_activation;
	struct wl_listener request_activate;

	/* lock screen (ext-session-lock-v1) */
	struct wlr_session_lock_manager_v1 *lock_mgr;
	struct wl_listener new_lock, lock_new_surface, lock_unlock, lock_destroy;
	struct wlr_session_lock_v1 *lock;
	bool locked;
	struct wlr_scene_tree *lock_tree;
	struct wlr_scene_rect *lock_bg;

	struct wlr_cursor *cursor;
	struct wlr_xcursor_manager *cursor_mgr;
	struct wlr_cursor_shape_manager_v1 *cursor_shape_mgr;
	struct wl_listener cursor_motion, cursor_motion_absolute, cursor_button, cursor_axis, cursor_frame;
	struct wl_listener swipe_begin, swipe_update, swipe_end;
	struct wl_listener pinch_begin, pinch_update, pinch_end, hold_begin, hold_end;
	struct wl_listener touch_down, touch_up, touch_motion, touch_cancel, touch_frame;
	struct wlr_pointer_gestures_v1 *gestures; /* pinch-zoom etc. passed on to apps */
	bool has_touch;
	struct wlr_input_device *pointers[16]; /* to re-apply touchpad settings when they change */
	int npointers;
	int touch_grab_id;          /* finger dragging a title bar / resize edge, or -1 */
	struct wlr_scene_rect *snap_preview; /* where a dragged window will snap */
	int snap_zone;              /* enum gs_zone: where a dragged window will land */

	/* traffic lights: hover shows their symbols, a tooltip, and (green) the layout menu */
	struct gs_toplevel *hover_t;   /* window whose buttons the pointer is over */
	int hover_part;                /* GS_PART_CLOSE/MINIMIZE/ZOOM */
	struct wl_event_source *hover_timer;
	struct wlr_scene_tree *tip_tree;  /* tooltip: "Close", "Minimise", "Enter Full Screen" */
	struct wlr_scene_rect *tip_bg;
	struct wlr_scene_buffer *tip_text;
	struct wlr_buffer *tip_buffer;
	struct wlr_scene_tree *menu_tree; /* the green button's layout menu */
	struct gs_toplevel *menu_t;
	struct wlr_box menu_box;          /* layout coords */
	struct wlr_box menu_anchor;       /* the green button it hangs from */
	int menu_hover;                   /* item under the pointer, -1 none */

	/* touch: big title bars/buttons for a while after the screen is touched */
	bool touch_big;
	int touch_minutes;                /* 5/10/20/30, or 0 = always big */
	struct wl_event_source *touch_timer;
	double last_touch_ms, last_key_ms;
	struct { int32_t id; double x0, y0, x, y; bool used; } fingers[10];
	int nfingers;
	int edge_id;                      /* finger doing an edge swipe, or -1 */
	int edge_kind;                    /* 1 bottom, 2 top-left, 3 top-right, 4 top (full screen), 5 left, 6 right */
	struct wlr_scene_tree *back_tree; /* the back gesture's bulge and arrow, while a finger pulls it */
	double back_pull;                 /* how far it's pulled (px) */
	bool edge_done;
	bool three_finger;                /* three fingers on the screen: switch apps / Mission Control */
	double three_t0, three_dx, three_dy;
	int three_n;
	bool pressing_touch;              /* press_at() is handling a finger, not the mouse */
	struct gs_toplevel *title_tap;    /* a finger down on a title bar: a tap there = full screen */
	double title_tap_x, title_tap_y, title_tap_at;
	bool pull_pending;                /* title-bar drag on a zoomed/split window: not pulled out yet */
	double pull_x, pull_y;

	/* on-screen keyboard pops up when a text box is tapped (text-input-v3) */
	struct wlr_text_input_manager_v3 *text_input_mgr;
	struct wl_listener new_text_input;
	struct wl_list text_inputs;       /* gs_text_input.link */
	bool osk_auto_shown;
	struct wl_listener request_cursor_shape;

	struct wlr_seat *seat;
	struct wl_listener new_virtual_keyboard;
	struct wl_listener new_input, request_cursor, request_set_selection, request_set_primary_selection;
	struct wl_list keyboards;
	enum gs_cursor_mode cursor_mode;
	struct gs_toplevel *grabbed;
	double grab_x, grab_y;
	struct wlr_box grab_frame; /* frame box (layout coords) when a resize started */
	uint32_t resize_edges;
	struct gs_toplevel *last_click_toplevel;
	double last_click_ms;
	float scale; /* output scale, for crisp title text */

	bool shutting_down;         /* quitting: no animations or refocusing while clients go */
	pid_t xwayland_pid;
	/* workspaces (spaces): 0..WORKSPACES-1, slide sideways like macOS/iOS */
	int ws;                     /* the current space */
	double ws_view, ws_from;    /* animated position (ws_view == ws when still) */
	struct gs_anim ws_anim;
	double swipe_dx, swipe_dy;  /* three/four-finger touchpad swipe in progress */
	uint32_t swipe_fingers;

	struct wlr_scene_rect *fade_rect; /* fades the desktop in after sign-in and unlock */
	struct gs_anim fade_anim;
	bool switching;             /* Alt/Super+Tab switcher is up (the shell draws it) */

	bool overview;              /* Mission Control is showing */
	bool overview_entering;
	struct gs_anim overview_anim;
	double overview_t;          /* 0 = normal desktop, 1 = full Mission Control */
	double overview_from;
	/* recent apps (Mission Control) as Safari-style cards that scroll up and down */
	double ov_scroll, ov_scroll_max;
	struct gs_cards ov_grid;
	struct wlr_box ov_area;     /* where the cards go */
	int ov_next_order;
	struct wlr_scene_tree *ov_bin_tree; /* the bin on the right: tap it to clear all */
	struct wlr_scene_buffer *ov_bin_img;
	struct wlr_box ov_bin;      /* the bin and its "Clear all" label (layout coords) */
	double ov_bin_lid, ov_bin_red;
	double ov_bin_open_at, ov_bin_close_at; /* lid opens at..., shuts again at... */
	bool ov_clearing;           /* Clear all is pouring every app into the bin */
	double ov_exit_at;          /* no cards left: Mission Control closes once the last is in the bin */
	double ov_overscroll;       /* two fingers pulling down past the top: leave Mission Control */
	double two_acc;             /* two fingers on the touchpad over the desktop: up = recent apps */
	bool two_done;
	struct gs_toplevel *edge_t; /* the app following a finger up from the bottom edge */
	bool min_bounce;            /* the next minimise hops first (it was swiped away) */
	int32_t desk_id;            /* a finger on the wallpaper: down = Control Centre */
	bool desk_done;
	/* a finger on Mission Control: tap, scroll the cards, or flick a card up into the bin */
	int32_t ov_touch_id;
	int ov_touch_mode;          /* 0 undecided, 1 scroll, 2 flick a card away */
	double ov_touch_x0, ov_touch_y0, ov_touch_t0, ov_touch_scroll0, ov_touch_vy;
	double ov_touch_lasty, ov_touch_lastt;
	struct gs_toplevel *ov_touch_card;
	struct gs_toplevel *ov_x_pending; /* its close button just turned red; into the bin a moment later */
	double ov_x_at;
	struct wl_event_source *bin_timer; /* apps that didn't close after all come back */

	struct wlr_output_layout *output_layout;
	struct wl_list outputs;
	struct wl_listener new_output;
	struct wlr_output_manager_v1 *output_mgr; /* Display settings: resolution, scale, arrangement */
	struct wl_listener output_mgr_apply, output_mgr_test, layout_change;
	struct wlr_output_power_manager_v1 *power_mgr; /* screen off/on (idle, "Screen Off") */
	struct wl_listener output_power_set_mode;
};

struct gs_output {
	struct wl_list link;
	struct gs_server *server;
	struct wlr_output *wlr_output;
	struct wlr_box usable; /* layout coords, after bar/dock exclusive zones */
	struct wl_listener frame, request_state, destroy;
};

struct gs_titlebar {
	struct wlr_scene_tree *tree;
	struct wlr_scene_rect *bg;
	struct wlr_scene_rect *pill;       /* Liquid Glass capsule behind the buttons */
	struct wlr_scene_rect *buttons[3];
	struct wlr_scene_buffer *glyphs[3]; /* x, -, zoom arrows */
	struct wlr_scene_buffer *title;
	struct wlr_buffer *title_buffer; /* our reference; reused by the close animation */
	int title_w, title_h;
};

struct gs_toplevel {
	struct wl_list link;
	struct gs_server *server;
	struct wlr_xdg_toplevel *xdg_toplevel;
	struct wlr_scene_tree *tree;     /* at the frame's top-left corner */
	struct wlr_scene_tree *xdg_tree; /* client content */
	struct wlr_scene_shadow *shadow;
	struct wlr_scene_blur *blur;
	struct gs_titlebar tb;
	struct wl_listener map, unmap, commit, destroy, set_title, set_app_id;
	struct wlr_foreign_toplevel_handle_v1 *ftl;
	struct wl_listener ftl_activate, ftl_close, ftl_maximize, ftl_minimize, ftl_fullscreen, ftl_rectangle;
	struct wlr_box dock_rect;   /* where this app's Dock icon is (layout coords), for minimise */
	struct gs_anim min_anim;    /* minimise into / restore out of the Dock */
	struct gs_anim geo_anim;    /* glide from geo_from to the window's new place and size */
	struct wlr_box geo_from;    /* visual box (layout coords) the glide starts from */
	bool geo_pending;           /* waiting for the app to draw at its new size, then glide */
	bool launch_zoom;           /* geo glide is an app opening out of its Dock/Launchpad icon */
	double next_frame_ms;       /* frame-rate cap: when this app may draw its next frame */
	struct gs_anim focus_anim;  /* shadow deepens / lightens on focus change */
	struct gs_slot ov;          /* place in Mission Control */
	int ws;                     /* which space this window lives on */
	bool in_overview;           /* has a place in the current Mission Control */
	int ov_order;               /* its card's place, oldest first */
	struct gs_slot ov_from;     /* cards glide to their new place when one before them closes */
	struct gs_anim ov_move;
	double ov_lift, ov_lift_from; /* a card being flicked up by a finger (px, <= 0) */
	struct gs_anim ov_lift_anim;  /* ...and settling back if it wasn't flicked far enough */
	struct wlr_scene_rect *ov_bg; /* the card behind the window */
	struct wlr_scene_tree *ov_fg; /* its close button and name */
	struct wlr_scene_rect *ov_x;  /* the close button's circle (turns red when tapped) */
	double vis_x, vis_y, vis_s; /* where and how big the window is drawn right now */
	bool binned;                /* went into the bin; waiting for the app to close */
	bool genie_hidden;
	bool fs_by_app;             /* the app asked for full screen itself (it handles Escape then) */          /* opening/restoring: hidden while its genie pours out of the Dock */
	struct wlr_box genie_from;  /* opening: the icon it pours out of, once the app has drawn */
	bool genie_open_pending;
	double genie_pending_at;
	struct wlr_scene_tree *thumb; /* minimised: its picture in the Dock (the shell keeps a slot for it) */
	struct wlr_scene_buffer *thumb_buf;
	struct wlr_buffer *thumb_src;
	double thumb_after;         /* ...once the minimise genie has landed */
	double binned_at;
	double swipe_pull, swipe_from; /* one finger up from the bottom: the app follows it */
	struct gs_anim swipe_anim;
	struct wl_listener request_move, request_resize, request_maximize, request_minimize, request_fullscreen;
	bool mapped, placed, maximized, minimized, fullscreen, ssd, activated, tiled;
	int tile_zone;              /* enum gs_zone while tiled */
	bool clip_on;               /* content clipped to its geometry (server-side title bar) */
	struct wlr_box clip_box;
	bool reveal;                /* full screen: title bar shown because the pointer is at the top */
	struct wlr_box saved; /* frame box before zoom/fullscreen */
	struct wlr_xdg_toplevel_decoration_v1 *decoration;
	struct wlr_buffer *last_buffer; /* latest frame, kept for the close animation */
	int last_w, last_h;
	struct gs_anim open;
};

struct gs_closing_buffer {
	struct wlr_scene_buffer *buffer;
	int x, y, w, h; /* relative to the closing tree, unscaled */
};

struct gs_closing_rect {
	struct wlr_scene_rect *rect;
	int x, y, w, h, radius;
	float color[4];
	bool top_only;
};

struct gs_closing {
	struct wl_list link;
	struct gs_server *server;
	struct wlr_scene_tree *tree;
	struct wlr_scene_shadow *shadow;
	struct gs_closing_buffer bufs[2];
	struct gs_closing_rect rects[4];
	int nbufs, nrects, width, height;
	struct gs_anim anim;
	/* into the bin, genie style: the picture is cut into bands that pour into the bin's mouth */
	bool genie, bounce, reverse; /* reverse: pours out of the Dock (opening, restoring) */
	int bin;                    /* 0 the Dock's Trash, 1 Mission Control's bin */
	int kind;                   /* 0 closing, 1 minimising, 2 opening/restoring */
	struct gs_toplevel *owner;  /* kinds 1 and 2: the window, told when the genie is done */
	struct gs_genie g;
	struct gs_genie_piece {
		struct wlr_scene_buffer *buf;
		struct wlr_scene_rect *rect;
		float color[4];
		double a, b, ca, cb;    /* window fractions: along the pour, and across it */
		int corner;             /* 1 rounded top, 2 rounded bottom */
	} *pieces;
	int npieces;
	double radius;
};

struct gs_layer {
	struct wl_list link;
	struct gs_server *server;
	struct wlr_layer_surface_v1 *layer_surface;
	struct wlr_scene_layer_surface_v1 *scene;
	struct wlr_scene_blur *blur; /* frosted glass behind Gill(OS)'s own bar/dock/panels */
	struct wl_listener map, unmap, commit, destroy;
	bool mapped;
};

struct gs_popup {
	struct wlr_xdg_popup *xdg_popup;
	struct wl_listener commit, destroy;
};

struct gs_keyboard {
	struct wl_list link;
	struct gs_server *server;
	struct wlr_keyboard *wlr_keyboard;
	bool virtual; /* the on-screen keyboard */
	struct wl_listener modifiers, key, destroy;
};

struct gs_text_input {
	struct wl_list link;
	struct gs_server *server;
	struct wlr_text_input_v3 *input;
	struct wl_listener enable, disable, destroy;
};

struct gs_decoration {
	struct wlr_xdg_toplevel_decoration_v1 *decoration;
	struct wl_listener request_mode, destroy;
};

static void focus_toplevel(struct gs_toplevel *t);
static void set_maximized(struct gs_toplevel *t, bool maximized);
static void set_fullscreen(struct gs_toplevel *t, bool fullscreen);
static void request_frame_size(struct gs_toplevel *t, int w, int h);
static void close_toplevel(struct gs_toplevel *t);

static void text_inputs_focus(struct gs_server *server, struct wlr_surface *surface);
static void forget_toplevel(struct gs_server *server, struct gs_toplevel *t);
static void menu_close(struct gs_server *server);

static struct wlr_scene_tree *background_tree; /* wallpapers: always get frame callbacks */

/* the title bar look in use: Mac-sized, or big for fingers after the screen is touched */
static const struct gs_chrome *chrome = &GS_CHROME_MAC;

/* ------------------------------------------------------------------ helpers */

static double now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static double anim_ms(double ms) {
	static double factor = -1;
	if (factor < 0) {
		const char *env = getenv("GOSAAB_ANIM_SLOWDOWN");
		factor = env ? atof(env) : 1.0;
		if (factor <= 0) {
			factor = 1.0;
		}
	}
	return ms * factor;
}

static void scale_color(const float in[4], float alpha, float out[4]) {
	for (int i = 0; i < 4; i++) {
		out[i] = in[i] * alpha;
	}
}

static void schedule_frames(struct gs_server *server) {
	struct gs_output *output;
	wl_list_for_each(output, &server->outputs, link) {
		wlr_output_schedule_frame(output->wlr_output);
	}
}

static struct gs_output *first_output(struct gs_server *server) {
	if (wl_list_empty(&server->outputs)) {
		return NULL;
	}
	struct gs_output *output = wl_container_of(server->outputs.next, output, link);
	return output;
}

/* Several screens (e.g. handheld + XREAL glasses or a monitor): the screen at a point. */
static struct gs_output *output_at(struct gs_server *server, double x, double y) {
	struct wlr_output *wo = wlr_output_layout_output_at(server->output_layout, x, y);
	struct gs_output *output;
	wl_list_for_each(output, &server->outputs, link) {
		if (output->wlr_output == wo) {
			return output;
		}
	}
	return first_output(server);
}

static struct wlr_box full_area_of(struct gs_server *server, struct gs_output *output) {
	struct wlr_box box = { 0, 0, 1280, 720 };
	if (output) {
		wlr_output_layout_get_box(server->output_layout, output->wlr_output, &box);
	}
	return box;
}

static struct wlr_box usable_area_of(struct gs_server *server, struct gs_output *output) {
	if (output && output->usable.width > 0 && output->usable.height > 0) {
		return output->usable;
	}
	return full_area_of(server, output);
}

/* the screen the pointer is on: where new windows open, snapping, Mission Control */
static struct gs_output *current_output(struct gs_server *server) {
	return server->cursor ? output_at(server, server->cursor->x, server->cursor->y) : first_output(server);
}

static struct wlr_box output_full_area(struct gs_server *server) {
	return full_area_of(server, current_output(server));
}

static struct wlr_box output_usable_area(struct gs_server *server) {
	return usable_area_of(server, current_output(server));
}

/* all screens together */
static struct wlr_box layout_area(struct gs_server *server) {
	struct wlr_box box = { 0, 0, 1280, 720 };
	if (!wl_list_empty(&server->outputs)) {
		wlr_output_layout_get_box(server->output_layout, NULL, &box);
	}
	return box;
}

static struct gs_toplevel *focused_toplevel(struct gs_server *server) {
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (!t->minimized && t->ws == server->ws) {
			return t;
		}
	}
	return NULL;
}

/* ------------------------------------------------------------------ frame geometry */

static struct wlr_box *content_geo(struct gs_toplevel *t) {
	return &t->xdg_toplevel->base->geometry;
}

static int title_h(struct gs_toplevel *t) {
	return gs_title_height(chrome, t->ssd && !t->fullscreen);
}

static int frame_w(struct gs_toplevel *t) {
	return content_geo(t)->width;
}

static int frame_h(struct gs_toplevel *t) {
	return content_geo(t)->height + title_h(t);
}

/* the screen a window is mostly on */
static struct gs_output *toplevel_output(struct gs_toplevel *t) {
	return output_at(t->server, t->tree->node.x + frame_w(t) / 2.0, t->tree->node.y + frame_h(t) / 2.0);
}

/* widest the centred title may be without running into the buttons on the right */
static int title_max_w(struct gs_toplevel *t) {
	int w = frame_w(t);
	return 2 * (gs_buttons_left(chrome, w) - w / 2) - 16;
}

static struct fx_corner_radii content_corners(struct gs_toplevel *t) {
	if (t->maximized || t->fullscreen) {
		return corner_radii_none();
	}
	return title_h(t) > 0 ? corner_radii_bottom(CORNER_RADIUS) : corner_radii_all(CORNER_RADIUS);
}

/* ------------------------------------------------------------------ title bar */

static void titlebar_render_title(struct gs_toplevel *t) {
	struct gs_titlebar *tb = &t->tb;
	if (tb->title) {
		wlr_scene_node_destroy(&tb->title->node);
		tb->title = NULL;
	}
	if (tb->title_buffer) {
		wlr_buffer_drop(tb->title_buffer);
		tb->title_buffer = NULL;
	}
	const char *title = t->xdg_toplevel->title;
	if (title == NULL || title[0] == '\0') {
		title = t->xdg_toplevel->app_id;
	}
	int max_w = title_max_w(t);
	if (title == NULL || max_w < 20) {
		return;
	}
	float scale = t->server->scale > 0 ? t->server->scale : 1.0f;
	if (scale < 2.0f) {
		scale = 2.0f; /* supersample so text stays crisp when scaled during animations */
	}
	struct wlr_buffer *buffer = gs_text_render(title, TITLE_FONT,
		t->activated ? COLOR_TEXT_ACTIVE : COLOR_TEXT_INACTIVE, max_w, scale, &tb->title_w, &tb->title_h);
	if (buffer == NULL) {
		return;
	}
	tb->title = wlr_scene_buffer_create(tb->tree, buffer);
	tb->title_buffer = buffer; /* our own reference, dropped on re-render/destroy */
}

/* Lay out the title bar at the given scale/opacity (for animations), at (ox, oy).
 * Buttons on the right like this: (green) (yellow) (red). Like macOS, they are grey on windows in
 * the back and show their symbols (x, -, arrows) while the pointer is over them; with big touch
 * buttons the symbols always show, since a finger can't hover. */
static void titlebar_layout(struct gs_toplevel *t, int ox, int oy, float scale, float alpha) {
	struct gs_titlebar *tb = &t->tb;
	bool show = title_h(t) > 0 || (t->reveal && t->ssd);
	wlr_scene_node_set_enabled(&tb->tree->node, show);
	if (!show) {
		return;
	}
	int fw = frame_w(t);
	int w = (int)lroundf(fw * scale);
	int h = (int)lroundf(chrome->title_h * scale);
	wlr_scene_node_set_position(&tb->tree->node, ox, oy);
	if (t->reveal) {
		wlr_scene_node_raise_to_top(&tb->tree->node); /* over the full-screen app */
	}
	float c[4];
	scale_color(t->activated ? COLOR_TITLE_ACTIVE : COLOR_TITLE_INACTIVE, alpha, c);
	wlr_scene_rect_set_size(tb->bg, w, h);
	wlr_scene_rect_set_color(tb->bg, c);
	wlr_scene_rect_set_corner_radii(tb->bg, (t->maximized || t->fullscreen) ? corner_radii_none() :
		corner_radii_top((int)lroundf(CORNER_RADIUS * scale)));
	bool hover = t->server->hover_t == t;
	bool lit = t->activated || hover;
	bool symbols = hover || t->server->touch_big;
	int d = (int)lroundf(chrome->d * scale);
	/* touch: the buttons sit in a Liquid Glass capsule; Mac look: no capsule, like macOS */
	wlr_scene_node_set_enabled(&tb->pill->node, chrome->pill > 0);
	if (chrome->pill > 0) {
		int pad = (int)lroundf(chrome->pill * scale);
		int px0 = (int)lroundf((gs_button_cx(chrome, fw, 2) - chrome->d / 2.0) * scale) - pad;
		int px1 = (int)lroundf((gs_button_cx(chrome, fw, 0) + chrome->d / 2.0) * scale) + pad;
		int ph = d + pad * 2;
		float glass = t->activated ? 0.13f : 0.07f; /* colours are premultiplied: white at 13% */
		scale_color((float[4]){ glass, glass, glass, glass }, alpha, c);
		wlr_scene_rect_set_size(tb->pill, px1 - px0, ph);
		wlr_scene_rect_set_color(tb->pill, c);
		wlr_scene_rect_set_corner_radii(tb->pill, corner_radii_all(ph / 2));
		wlr_scene_node_set_position(&tb->pill->node, px0, (h - ph) / 2);
	}
	for (int i = 0; i < 3; i++) {
		scale_color(lit ? COLOR_BUTTONS[i] : COLOR_BUTTON_INACTIVE, alpha, c);
		wlr_scene_rect_set_size(tb->buttons[i], d, d);
		wlr_scene_rect_set_color(tb->buttons[i], c);
		wlr_scene_rect_set_corner_radii(tb->buttons[i], corner_radii_all(d / 2));
		int cx = (int)lroundf(gs_button_cx(chrome, fw, i) * scale);
		wlr_scene_node_set_position(&tb->buttons[i]->node, cx - d / 2, (h - d) / 2);
		if (tb->glyphs[i]) {
			wlr_scene_node_set_enabled(&tb->glyphs[i]->node, symbols && lit);
			wlr_scene_buffer_set_dest_size(tb->glyphs[i], d, d);
			wlr_scene_buffer_set_opacity(tb->glyphs[i], alpha);
			wlr_scene_node_set_position(&tb->glyphs[i]->node, cx - d / 2, (h - d) / 2);
		}
	}
	if (tb->title) {
		int tw = (int)lroundf(tb->title_w * scale), th = (int)lroundf(tb->title_h * scale);
		wlr_scene_buffer_set_dest_size(tb->title, tw, th);
		wlr_scene_buffer_set_opacity(tb->title, alpha);
		wlr_scene_node_set_position(&tb->title->node, (w - tw) / 2, (h - th) / 2);
	}
}

/* button symbols are drawn once and shared by every window */
static struct wlr_buffer *glyph_buffer(int i) {
	static struct wlr_buffer *glyphs[3];
	static const float ink[4] = { 0.30f * 0.6f, 0.0f, 0.0f, 0.6f }; /* dark, see-through ink */
	if (glyphs[i] == NULL) {
		glyphs[i] = gs_glyph_render(i, GS_CHROME_TOUCH.d, 3.0f, ink); /* sharp at both sizes */
	}
	return glyphs[i];
}

static void titlebar_create(struct gs_toplevel *t) {
	struct gs_titlebar *tb = &t->tb;
	tb->tree = wlr_scene_tree_create(t->tree);
	tb->bg = wlr_scene_rect_create(tb->tree, 0, 0, COLOR_TITLE_ACTIVE);
	tb->pill = wlr_scene_rect_create(tb->tree, 0, 0, (float[4]){ 0.13f, 0.13f, 0.13f, 0.13f });
	for (int i = 0; i < 3; i++) {
		tb->buttons[i] = wlr_scene_rect_create(tb->tree, chrome->d, chrome->d, COLOR_BUTTONS[i]);
		struct wlr_buffer *g = glyph_buffer(i);
		tb->glyphs[i] = g ? wlr_scene_buffer_create(tb->tree, g) : NULL;
	}
	wlr_scene_node_set_enabled(&tb->tree->node, false);
}

/* ------------------------------------------------------------------ visuals */

struct visual_args {
	struct gs_toplevel *toplevel;
	float scale, alpha;
	const struct wlr_box *clip; /* the window geometry shown under a Gill(OS) title bar, or NULL */
};

static void style_buffer(struct wlr_scene_buffer *buffer, int sx, int sy, void *data) {
	struct visual_args *args = data;
	struct wlr_scene_surface *scene_surface = wlr_scene_surface_try_from_buffer(buffer);
	if (scene_surface == NULL) {
		return;
	}
	struct wlr_surface *surface = scene_surface->surface;
	wlr_scene_buffer_set_opacity(buffer, args->alpha);
	struct wlr_xdg_surface *xdg = wlr_xdg_surface_try_from_wlr_surface(surface);
	if (wlr_subsurface_try_from_wlr_surface(surface) != NULL) {
		/* Apps that draw in subsurfaces (web views, video, some toolkits) must shrink with the window too:
		 * a Torrent Search card in recent apps stayed full size, spilling over the other cards. The buffer
		 * node sits at 0,0 in its surface's tree; move it so it lands where the scaled window puts it. */
		struct wlr_scene_node *xn = &args->toplevel->xdg_tree->node;
		double px = sx - buffer->node.x - xn->x, py = sy - buffer->node.y - xn->y;
		int w = surface->current.width, h = surface->current.height;
		if (buffer->buffer && buffer->src_box.width > 0 && buffer->src_box.height > 0 &&
				buffer->buffer->width > 0 && buffer->buffer->height > 0) { /* clipped to the window: that part */
			w = (int)lround(w * buffer->src_box.width / buffer->buffer->width);
			h = (int)lround(h * buffer->src_box.height / buffer->buffer->height);
		}
		if (args->scale < 0.999f) {
			wlr_scene_node_set_position(&buffer->node, (int)lround(px * args->scale - px),
				(int)lround(py * args->scale - py));
			wlr_scene_buffer_set_dest_size(buffer, (int)lroundf(w * args->scale), (int)lroundf(h * args->scale));
		} else if (buffer->node.x != 0 || buffer->node.y != 0 || buffer->dst_width != w || buffer->dst_height != h) {
			wlr_scene_node_set_position(&buffer->node, 0, 0);
			wlr_scene_buffer_set_dest_size(buffer, w, h);
		}
		return;
	}
	if (xdg && xdg->role == WLR_XDG_SURFACE_ROLE_TOPLEVEL) {
		wlr_scene_buffer_set_corner_radii(buffer, content_corners(args->toplevel));
		wlr_scene_blur_set_transparency_mask_source(args->toplevel->blur, buffer);
		int w = surface->current.width, h = surface->current.height;
		if (args->clip) { /* clipped to the window geometry: draw just that part */
			w = args->clip->width;
			h = args->clip->height;
		}
		if (args->scale < 0.999f) {
			wlr_scene_buffer_set_dest_size(buffer, (int)lroundf(w * args->scale), (int)lroundf(h * args->scale));
		} else {
			wlr_scene_buffer_set_dest_size(buffer, w, h);
		}
	}
}

/* Draw the whole window (title bar, content, shadow, blur) at a scale about its centre. */
static void apply_toplevel_visual(struct gs_toplevel *t, float scale, float alpha, double ox, double oy) {
	struct wlr_box *geo = content_geo(t);
	int fw = frame_w(t), fh = frame_h(t), th = title_h(t);
	int dx = (int)lroundf(fw * (1.0f - scale) / 2.0f + ox);
	int dy = (int)lroundf(fh * (1.0f - scale) / 2.0f + oy);
	int sw = (int)lroundf(fw * scale), sh = (int)lroundf(fh * scale);
	int sth = (int)lroundf(th * scale);
	t->vis_x = t->tree->node.x + dx;
	t->vis_y = t->tree->node.y + dy;
	t->vis_s = scale;

	titlebar_layout(t, dx, dy, scale, alpha);
	/* The xdg tree's origin is already the window geometry's corner: wlroots' scene xdg helper moves
	 * the surface by -geometry itself. Subtracting the geometry again put windows with shadow insets
	 * off their frame - Chromium/Brave (geometry 16,10) sat 16 px left of its title bar on a GPD. */
	wlr_scene_node_set_position(&t->xdg_tree->node, dx, dy + sth);
	bool clip_on = (title_h(t) > 0 || t->maximized || t->fullscreen) && geo->width > 0 && geo->height > 0;
	/* Show only the window geometry under a Gill(OS) title bar, so the app lines up with its frame
	 * (Brave/Chromium kept CSD-style insets around its page and stuck out past the frame on a GPD).
	 * The clip goes on the surface's subsurface tree: wlr_scene_xdg_surface_create() makes it the first
	 * child of the xdg tree (set_clip on the xdg tree itself silently did nothing). Client-decorated
	 * windows keep their own margins: they resize from there. */
	if (!wl_list_empty(&t->xdg_tree->children) && (clip_on != t->clip_on ||
			(clip_on && memcmp(&t->clip_box, geo, sizeof(*geo)) != 0))) {
		struct wlr_scene_node *surface_tree = wl_container_of(t->xdg_tree->children.next, surface_tree, link);
		wlr_scene_subsurface_tree_set_clip(surface_tree, clip_on ? geo : NULL);
		t->clip_on = clip_on;
		t->clip_box = *geo;
	}
	struct visual_args args = { t, scale, alpha, clip_on ? geo : NULL };
	wlr_scene_node_for_each_buffer(&t->xdg_tree->node, style_buffer, &args);

	bool flat = t->maximized || t->fullscreen;
	wlr_scene_node_set_enabled(&t->shadow->node, !flat && sw > 0 && sh > 0);
	wlr_scene_node_set_enabled(&t->blur->node, sw > 0 && sh > 0);
	if (sw <= 0 || sh <= 0) {
		return;
	}
	int sigma = (int)SHADOW_SIGMA;
	int radius = flat ? 0 : CORNER_RADIUS;
	int sradius = (int)lroundf(radius * scale);
	wlr_scene_blur_set_size(t->blur, sw, sh);
	wlr_scene_blur_set_corner_radii(t->blur, corner_radii_all(sradius));
	wlr_scene_blur_set_alpha(t->blur, alpha);
	wlr_scene_node_set_position(&t->blur->node, dx, dy);
	/* the front window's shadow deepens smoothly when it gets focus (and lightens when it loses it) */
	double fp = t->focus_anim.active ? gs_ease_in_out_cubic(gs_anim_progress(&t->focus_anim, now_ms())) : 1.0;
	float depth = t->activated ? (float)gs_lerp(0.35, 0.55, fp) : (float)gs_lerp(0.55, 0.35, fp);
	if (t->focus_anim.active && fp >= 1.0) {
		t->focus_anim.active = false;
	}
	float shadow_color[4] = { 0.0f, 0.0f, 0.0f, depth * alpha };
	wlr_scene_shadow_set_color(t->shadow, shadow_color);
	wlr_scene_shadow_set_size(t->shadow, sw + sigma * 2, sh + sigma * 2);
	wlr_scene_node_set_position(&t->shadow->node, dx - sigma, dy - sigma + SHADOW_OFFSET_Y);
	wlr_scene_shadow_set_clipped_region(t->shadow, (struct clipped_region){
		.corners = corner_radii_all(sradius),
		.area = { sigma, sigma - SHADOW_OFFSET_Y, sw, sh },
	});
}

static struct gs_slot ov_slot_now(struct gs_toplevel *t, double now);
static void overview_set(struct gs_server *server, bool on, struct gs_toplevel *pick);
static void ov_x_flush(struct gs_server *server);
static void ov_hover(struct gs_server *server, double lx, double ly);
static void ov_chrome_place(struct gs_toplevel *t, struct gs_slot s, double o);
static double ov_bin_lid_at(struct gs_server *server, double now);
static void ov_bin_draw(struct gs_server *server, double lid, double alpha);
static void ov_chrome_all_destroy(struct gs_server *server);
static bool tick_genie(struct gs_closing *c, double now);
static bool minimize_genie(struct gs_toplevel *t);
static bool open_genie(struct gs_toplevel *t, struct wlr_box from);
static void thumb_update(struct gs_toplevel *t);
static void thumb_destroy(struct gs_toplevel *t);
static void genie_forget(struct gs_toplevel *t);
static void genie_done(struct gs_closing *c);

/* Where a minimised window flies to: its Dock icon, or the bottom middle of the screen. */
static struct wlr_box minimize_target(struct gs_toplevel *t) {
	if (t->dock_rect.width > 0 && t->dock_rect.height > 0) {
		return t->dock_rect;
	}
	struct wlr_box full = full_area_of(t->server, toplevel_output(t));
	return (struct wlr_box){ full.x + full.width / 2 - 32, full.y + full.height - 72, 64, 64 };
}

/* Work out how a window should look right now from everything animating it
 * (opening, minimising/restoring, Mission Control) and draw it. Returns true while animating. */
static bool update_toplevel_visual(struct gs_toplevel *t, double now) {
	struct gs_server *server = t->server;
	double scale = 1, alpha = 1, ox = 0, oy = 0;
	bool running = false;
	int fw = frame_w(t), fh = frame_h(t);
	double cx = t->tree->node.x + fw / 2.0, cy = t->tree->node.y + fh / 2.0;
	if (t->open.active) {
		double p = gs_anim_progress(&t->open, now), e = gs_ease_spring(p);
		scale *= 0.94 + 0.06 * e;
		alpha *= fmin(1.0, e * 1.15);
		if (p >= 1.0) {
			t->open.active = false;
		} else {
			running = true;
		}
	}
	if (t->min_anim.active) {
		double p = gs_anim_progress(&t->min_anim, now);
		double m = t->minimized ? gs_ease_in_out_cubic(p) : 1.0 - gs_ease_spring(p);
		struct wlr_box r = minimize_target(t);
		double ts = fmin((double)r.width / (fw > 0 ? fw : 1), (double)r.height / (fh > 0 ? fh : 1));
		scale *= gs_lerp(1.0, ts, m);
		ox += (r.x + r.width / 2.0 - cx) * m;
		oy += (r.y + r.height / 2.0 - cy) * m;
		alpha *= 1.0 - 0.6 * m * m;
		if (p >= 1.0) {
			t->min_anim.active = false;
			if (t->minimized) {
				wlr_scene_node_set_enabled(&t->tree->node, false);
			}
		} else {
			running = true;
		}
	}
	if (t->geo_anim.active) { /* zoom, split screen, restore, open-from-icon: glide between boxes */
		double p = gs_anim_progress(&t->geo_anim, now), e = gs_ease_spring(p);
		struct wlr_box *f = &t->geo_from;
		double s = gs_lerp((double)f->width / (fw > 0 ? fw : 1), 1.0, e);
		scale *= s;
		ox += gs_lerp(f->x + f->width / 2.0, cx, e) - cx;
		oy += gs_lerp(f->y + f->height / 2.0, cy, e) - cy;
		if (t->launch_zoom) {
			alpha *= fmin(1.0, 0.25 + p * 2.0);
		}
		if (p >= 1.0) {
			t->geo_anim.active = false;
			t->launch_zoom = false;
		} else {
			running = true;
		}
	}
	/* spaces slide sideways; windows on spaces out of view are switched off */
	double ws_off = (t->ws - server->ws_view);
	struct wlr_box full = full_area_of(server, toplevel_output(t));
	ox += ws_off * full.width;
	bool hidden = (t->minimized && !t->min_anim.active) || t->binned || t->genie_hidden;
	/* one finger up from the bottom: the app shrinks and rises with it (let go high enough: into the bin) */
	double pull = t->swipe_pull;
	if (t->swipe_anim.active) {
		double p = gs_anim_progress(&t->swipe_anim, now);
		pull = t->swipe_from * (1 - gs_ease_spring(p));
		if (p >= 1.0) {
			t->swipe_anim.active = false;
		} else {
			running = true;
		}
	}
	if (pull > 0) {
		double k = fmin(1.0, pull / (full_area_of(server, toplevel_output(t)).height * 0.7));
		scale *= 1 - 0.45 * k;
		oy -= pull * 0.6;
	}
	wlr_scene_node_set_enabled(&t->tree->node, t->mapped && !hidden && fabs(ws_off) < 0.999);
	if (server->overview_t > 0 && !t->minimized && t->ws == server->ws && t->in_overview) {
		double o = server->overview_t;
		struct gs_slot sl = ov_slot_now(t, now);
		if (t->ov_move.active) {
			if (gs_anim_progress(&t->ov_move, now) >= 1.0) {
				t->ov_move.active = false;
			} else {
				running = true;
			}
		}
		double lift = t->ov_lift;
		if (t->ov_lift_anim.active) { /* a card that wasn't flicked far enough drops back */
			double p = gs_anim_progress(&t->ov_lift_anim, now);
			lift = t->ov_lift_from * (1 - gs_ease_spring(p));
			if (p >= 1.0) {
				t->ov_lift_anim.active = false;
			} else {
				running = true;
			}
		}
		sl.cy += lift;
		scale *= gs_lerp(1.0, sl.scale, o);
		ox += (sl.cx - cx) * o;
		oy += (sl.cy - cy) * o;
		ov_chrome_place(t, sl, o);
	}
	apply_toplevel_visual(t, (float)scale, (float)alpha, ox, oy);
	return running;
}

static void refresh_toplevel(struct gs_toplevel *t) {
	update_toplevel_visual(t, now_ms());
}

/* Advance every running animation; returns true while any is still running. */
static bool tick_animations(struct gs_server *server) {
	double now = now_ms();
	bool running = false;
	bool overview_moving = server->overview_anim.active;
	if (overview_moving) {
		double p = gs_anim_progress(&server->overview_anim, now);
		server->overview_t = gs_lerp(server->overview_from, server->overview_entering ? 1.0 : 0.0, gs_ease_spring(p));
		if (p >= 1.0) {
			server->overview_anim.active = false;
			server->overview_t = server->overview_entering ? 1.0 : 0.0;
		} else {
			running = true;
		}
		float dim[4] = { 0, 0, 0, (float)(0.45 * server->overview_t) };
		wlr_scene_rect_set_color(server->layers.dim_rect, dim);
		wlr_scene_node_set_enabled(&server->layers.dim_rect->node, server->overview_t > 0.001);
		if (!server->overview_anim.active && !server->overview) {
			ov_chrome_all_destroy(server); /* faded out with Mission Control */
		}
	}
	if (server->ov_bin_tree) { /* Mission Control's bin: fades with it; the lid opens while apps go in */
		double lid = ov_bin_lid_at(server, now);
		ov_bin_draw(server, lid, gs_smooth((server->overview_t - 0.7) / 0.3));
		if (now < server->ov_bin_close_at + 400) {
			running = true;
		}
	}
	if (server->ov_x_pending) {
		if (now >= server->ov_x_at) {
			ov_x_flush(server);
		}
		running = true;
	}
	if (server->overview && server->ov_exit_at > 0) {
		if (now >= server->ov_exit_at) {
			server->ov_exit_at = 0;
			server->ov_clearing = false;
			overview_set(server, false, NULL);
			running = true;
		} else {
			running = true;
		}
	}
	bool ws_moving = server->ws_anim.active;
	if (ws_moving) {
		double p = gs_anim_progress(&server->ws_anim, now);
		server->ws_view = gs_lerp(server->ws_from, server->ws, gs_ease_spring(p));
		if (p >= 1.0) {
			server->ws_anim.active = false;
			server->ws_view = server->ws;
		} else {
			running = true;
		}
	}
	if (server->fade_anim.active) {
		double p = gs_anim_progress(&server->fade_anim, now);
		float c[4] = { 0, 0, 0, (float)(1.0 - gs_ease_in_out_cubic(p)) };
		wlr_scene_rect_set_color(server->fade_rect, c);
		if (p >= 1.0) {
			server->fade_anim.active = false;
			wlr_scene_node_set_enabled(&server->fade_rect->node, false);
		} else {
			running = true;
		}
	}
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (t->open.active || t->min_anim.active || t->geo_anim.active || t->focus_anim.active ||
				t->ov_move.active || t->ov_lift_anim.active || t->swipe_anim.active ||
				overview_moving || ws_moving) {
			running = update_toplevel_visual(t, now) || running;
		}
	}
	struct gs_closing *c, *tmp;
	wl_list_for_each_safe(c, tmp, &server->closing, link) {
		if (c->genie) {
			if (tick_genie(c, now)) {
				running = true;
			} else {
				genie_done(c);
				wlr_scene_node_destroy(&c->tree->node);
				wl_list_remove(&c->link);
				free(c->pieces);
				free(c);
			}
			continue;
		}
		double p = gs_anim_progress(&c->anim, now);
		double e = gs_ease_in_cubic(p);
		float scale = (float)(1.0 - 0.07 * e), alpha = (float)(1.0 - e);
		int dx = (int)lroundf(c->width * (1.0f - scale) / 2.0f);
		int dy = (int)lroundf(c->height * (1.0f - scale) / 2.0f);
		for (int i = 0; i < c->nbufs; i++) {
			struct gs_closing_buffer *b = &c->bufs[i];
			wlr_scene_node_set_position(&b->buffer->node, dx + (int)lroundf(b->x * scale),
				dy + (int)lroundf(b->y * scale));
			wlr_scene_buffer_set_dest_size(b->buffer, (int)lroundf(b->w * scale), (int)lroundf(b->h * scale));
			wlr_scene_buffer_set_opacity(b->buffer, alpha);
		}
		for (int i = 0; i < c->nrects; i++) {
			struct gs_closing_rect *r = &c->rects[i];
			float col[4];
			scale_color(r->color, alpha, col);
			wlr_scene_rect_set_color(r->rect, col);
			wlr_scene_rect_set_size(r->rect, (int)lroundf(r->w * scale), (int)lroundf(r->h * scale));
			wlr_scene_node_set_position(&r->rect->node, dx + (int)lroundf(r->x * scale),
				dy + (int)lroundf(r->y * scale));
			int rad = (int)lroundf(r->radius * scale);
			wlr_scene_rect_set_corner_radii(r->rect, r->top_only ? corner_radii_top(rad) : corner_radii_all(rad));
		}
		float shadow_color[4] = { 0.0f, 0.0f, 0.0f, 0.55f * alpha };
		wlr_scene_shadow_set_color(c->shadow, shadow_color);
		if (p >= 1.0) {
			wlr_scene_node_destroy(&c->tree->node);
			wl_list_remove(&c->link);
			free(c);
		} else {
			running = true;
		}
	}
	return running;
}

/* ------------------------------------------------------------------ focus */

static void focus_surface(struct gs_server *server, struct wlr_surface *surface) {
	if (surface == NULL) {
		return;
	}
	if (server->locked && wlr_session_lock_surface_v1_try_from_wlr_surface(surface) == NULL) {
		return; /* while locked, only the lock screen gets the keyboard */
	}
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(server->seat);
	if (keyboard) {
		wlr_seat_keyboard_notify_enter(server->seat, surface, keyboard->keycodes,
			keyboard->num_keycodes, &keyboard->modifiers);
	} else {
		wlr_seat_keyboard_notify_enter(server->seat, surface, NULL, 0, NULL);
	}
	text_inputs_focus(server, surface);
}

static bool exclusive_layer_has_focus(struct gs_server *server) {
	struct gs_layer *l;
	wl_list_for_each(l, &server->layer_surfaces, link) {
		if (l->mapped && l->layer_surface->current.keyboard_interactive ==
				ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE &&
				l->layer_surface->current.layer >= ZWLR_LAYER_SHELL_V1_LAYER_TOP) {
			return true;
		}
	}
	return false;
}

static void set_activated(struct gs_toplevel *t, bool activated) {
	if (t->activated == activated) {
		return;
	}
	t->activated = activated;
	gs_anim_start(&t->focus_anim, now_ms(), anim_ms(FOCUS_MS));
	schedule_frames(t->server);
	wlr_xdg_toplevel_set_activated(t->xdg_toplevel, activated);
	if (t->ftl) {
		wlr_foreign_toplevel_handle_v1_set_activated(t->ftl, activated);
	}
	if (t->ssd && t->mapped) {
		titlebar_render_title(t);
	}
	refresh_toplevel(t);
}

static void workspace_switch(struct gs_server *server, int ws);

static void focus_toplevel(struct gs_toplevel *t) {
	if (t == NULL) {
		return;
	}
	struct gs_server *server = t->server;
	if (t->ws != server->ws) {
		workspace_switch(server, t->ws); /* e.g. picked from the Dock: go to its space */
	}
	if (t->minimized) {
		struct wlr_box from = t->thumb ? t->dock_rect : (struct wlr_box){ 0 };
		t->minimized = false;
		if (t->ftl) {
			wlr_foreign_toplevel_handle_v1_set_minimized(t->ftl, false);
		}
		thumb_destroy(t);
		wlr_scene_node_set_enabled(&t->tree->node, true);
		if (open_genie(t, from)) { /* out of its Dock thumbnail, genie style */
			wlr_log(WLR_INFO, "restore %s out of its Dock picture", t->xdg_toplevel->app_id ? t->xdg_toplevel->app_id : "?");
		} else {
			gs_anim_start(&t->min_anim, now_ms(), anim_ms(MINIMIZE_MS));
		}
		schedule_frames(server);
	}
	struct gs_toplevel *other;
	wl_list_for_each(other, &server->toplevels, link) {
		if (other != t) {
			set_activated(other, false);
		}
	}
	wlr_scene_node_raise_to_top(&t->tree->node);
	wl_list_remove(&t->link);
	wl_list_insert(&server->toplevels, &t->link);
	set_activated(t, true);
	if (!exclusive_layer_has_focus(server)) {
		focus_surface(server, t->xdg_toplevel->base->surface);
	}
}

static void focus_next_toplevel(struct gs_server *server) {
	struct gs_toplevel *t, *first = focused_toplevel(server);
	wl_list_for_each_reverse(t, &server->toplevels, link) {
		if (t != first && !t->minimized && t->ws == server->ws) {
			focus_toplevel(t);
			return;
		}
	}
}

static void minimize_toplevel(struct gs_toplevel *t) {
	if (t == NULL || t->minimized) {
		return;
	}
	struct gs_server *server = t->server;
	t->minimized = true;
	if (t->ftl) {
		wlr_foreign_toplevel_handle_v1_set_minimized(t->ftl, true);
	}
	set_activated(t, false);
	/* pour into the Dock, genie style, and stay there as a thumbnail (or fly into its icon) */
	if (!minimize_genie(t)) {
		gs_anim_start(&t->min_anim, now_ms(), anim_ms(MINIMIZE_MS));
	}
	schedule_frames(server);
	if (server->seat->keyboard_state.focused_surface == t->xdg_toplevel->base->surface) {
		wlr_seat_keyboard_clear_focus(server->seat);
	}
	/* move to the back of the focus order, then focus the next visible window */
	wl_list_remove(&t->link);
	wl_list_insert(server->toplevels.prev, &t->link);
	struct gs_toplevel *next = focused_toplevel(server);
	if (next) {
		focus_toplevel(next);
	}
}

/* ------------------------------------------------------------------ glides */

/* Remember where the window is now; when the app has redrawn at its new size, it glides there. */
static void begin_glide(struct gs_toplevel *t) {
	if (!t->mapped || frame_w(t) <= 0) {
		return;
	}
	t->geo_from = (struct wlr_box){ t->tree->node.x, t->tree->node.y, frame_w(t), frame_h(t) };
	t->geo_pending = true;
	schedule_frames(t->server);
}

/* ------------------------------------------------------------------ snapping (split screen) */

/* A layout zone (halves, quarters, thirds) on a screen's usable area, with small gaps */
static struct wlr_box snap_box(struct gs_server *server, struct gs_output *output, int zone) {
	struct wlr_box a = usable_area_of(server, output);
	int b[4];
	gs_zone_box(zone, a.x, a.y, a.width, a.height, 6, b);
	return (struct wlr_box){ b[0], b[1], b[2], b[3] };
}

/* Put a window in a zone (left half, top-right quarter, left third...) or back to its own
 * size (GS_ZONE_NONE). GS_ZONE_FILL zooms it to fill the screen. */
static void tile_toplevel(struct gs_toplevel *t, int zone) {
	if (t->fullscreen) {
		set_fullscreen(t, false);
	}
	if (zone == GS_ZONE_FILL) {
		if (t->tiled) {
			t->tiled = false;
			t->tile_zone = GS_ZONE_NONE;
		}
		set_maximized(t, true);
		wlr_xdg_surface_schedule_configure(t->xdg_toplevel->base);
		return;
	}
	if (t->maximized) {
		set_maximized(t, false);
	}
	if (zone == GS_ZONE_NONE) {
		if (t->tiled) {
			begin_glide(t);
			t->tiled = false;
			t->tile_zone = GS_ZONE_NONE;
			wlr_scene_node_set_position(&t->tree->node, t->saved.x, t->saved.y);
			request_frame_size(t, t->saved.width, t->saved.height);
		}
		return;
	}
	if (!t->tiled) {
		t->saved = (struct wlr_box){ t->tree->node.x, t->tree->node.y, frame_w(t), frame_h(t) };
	}
	begin_glide(t);
	t->tiled = true;
	t->tile_zone = zone;
	struct wlr_box b = snap_box(t->server, toplevel_output(t), zone);
	wlr_scene_node_set_position(&t->tree->node, b.x, b.y);
	request_frame_size(t, b.width, b.height);
	refresh_toplevel(t);
}

/* While dragging a window: which edge or corner is the pointer at? Shows a glass preview there. */
static void snap_track(struct gs_server *server) {
	struct gs_output *output = current_output(server);
	struct wlr_box a = full_area_of(server, output);
	int zone = gs_drag_zone(a.x, a.y, a.width, a.height, server->cursor->x, server->cursor->y);
	if (zone == server->snap_zone) {
		return;
	}
	server->snap_zone = zone;
	wlr_scene_node_set_enabled(&server->snap_preview->node, zone != GS_ZONE_NONE);
	if (zone != GS_ZONE_NONE) {
		struct wlr_box b = snap_box(server, output, zone);
		wlr_scene_node_set_position(&server->snap_preview->node, b.x, b.y);
		wlr_scene_rect_set_size(server->snap_preview, b.width, b.height);
		wlr_scene_node_raise_to_top(&server->snap_preview->node);
	}
}

/* End of a mouse/finger drag: drop into a snap zone if over one. */
static void release_grab(struct gs_server *server) {
	if (server->cursor_mode == CURSOR_MOVE && server->grabbed && server->snap_zone) {
		struct gs_toplevel *t = server->grabbed;
		server->cursor_mode = CURSOR_PASSTHROUGH; /* so zooming glides */
		tile_toplevel(t, server->snap_zone);
	}
	server->snap_zone = 0;
	server->pull_pending = false;
	wlr_scene_node_set_enabled(&server->snap_preview->node, false);
	server->cursor_mode = CURSOR_PASSTHROUGH;
	server->grabbed = NULL;
}

/* ------------------------------------------------------------------ spaces (workspaces) */

static void workspace_switch(struct gs_server *server, int ws) {
	if (ws < 0 || ws >= WORKSPACES || ws == server->ws) {
		return;
	}
	server->ws_from = server->ws_view;
	server->ws = ws;
	gs_anim_start(&server->ws_anim, now_ms(), anim_ms(WORKSPACE_MS));
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (t->mapped && !t->minimized && (t->ws == ws || fabs(t->ws - server->ws_from) < 1)) {
			wlr_scene_node_set_enabled(&t->tree->node, true); /* visible while sliding */
		}
	}
	wlr_seat_keyboard_clear_focus(server->seat);
	struct gs_toplevel *top = focused_toplevel(server);
	if (top) {
		wl_list_for_each(t, &server->toplevels, link) {
			if (t != top && t->ws == ws) {
				set_activated(t, false);
			}
		}
		set_activated(top, true);
		wlr_scene_node_raise_to_top(&top->tree->node);
		focus_surface(server, top->xdg_toplevel->base->surface);
	}
	wlr_log(WLR_INFO, "space %d", ws + 1);
	schedule_frames(server);
}

static void move_to_workspace(struct gs_toplevel *t, int ws) {
	if (t == NULL || ws < 0 || ws >= WORKSPACES || ws == t->ws) {
		return;
	}
	t->ws = ws;
	workspace_switch(t->server, ws); /* follow the window, like macOS */
	focus_toplevel(t);
}

static void shell_ipc(const char *call);
static void bin_toplevel(struct gs_toplevel *t, int bin, bool bounce, double delay);

/* ------------------------------------------------------------------ Mission Control (recent apps) */

/* Recent apps as Safari-style cards in a grid that scrolls up and down. Each card has a close button
 * at its top left: close one and the cards after it move up a place, so the next app's close button
 * lands under the pointer. The bin on the right ("Clear all") pours every app into it. */

static int ov_cards(struct gs_server *server, struct gs_toplevel **list) {
	int n = 0;
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (t->in_overview && t->mapped && !t->binned && n < 64) {
			list[n++] = t;
		}
	}
	for (int i = 1; i < n; i++) { /* by card order (focus changes while closing must not shuffle them) */
		struct gs_toplevel *k = list[i];
		int j = i - 1;
		while (j >= 0 && list[j]->ov_order > k->ov_order) {
			list[j + 1] = list[j];
			j--;
		}
		list[j + 1] = k;
	}
	return n;
}

static struct gs_slot ov_slot_now(struct gs_toplevel *t, double now) {
	struct gs_slot s = t->ov;
	if (t->ov_move.active) {
		double e = gs_ease_spring(gs_anim_progress(&t->ov_move, now));
		s.cx = gs_lerp(t->ov_from.cx, t->ov.cx, e);
		s.cy = gs_lerp(t->ov_from.cy, t->ov.cy, e);
		s.scale = gs_lerp(t->ov_from.scale, t->ov.scale, e);
	}
	return s;
}

/* Put every card in its place (animate: glide there, after a card before them closed) */
static void ov_layout(struct gs_server *server, bool animate) {
	struct gs_toplevel *list[64];
	int n = ov_cards(server, list);
	struct wlr_box a = server->ov_area;
	server->ov_grid = gs_cards_grid(a.width);
	if (n == 0) {
		server->ov_scroll = server->ov_scroll_max = 0;
		return;
	}
	int w[64], h[64];
	for (int i = 0; i < n; i++) {
		w[i] = frame_w(list[i]);
		h[i] = frame_h(list[i]);
	}
	struct gs_slot slots[64];
	double content = gs_cards_layout(n, w, h, a.x, a.y, a.width, server->ov_scroll, slots);
	server->ov_scroll_max = fmax(0, content - a.height);
	if (server->ov_scroll > server->ov_scroll_max) {
		server->ov_scroll = server->ov_scroll_max;
		gs_cards_layout(n, w, h, a.x, a.y, a.width, server->ov_scroll, slots);
	}
	double now = now_ms();
	for (int i = 0; i < n; i++) {
		struct gs_toplevel *t = list[i];
		if (animate && (t->ov.cx != slots[i].cx || t->ov.cy != slots[i].cy)) {
			t->ov_from = ov_slot_now(t, now);
			gs_anim_start(&t->ov_move, now, anim_ms(300));
		}
		t->ov = slots[i];
		update_toplevel_visual(t, now);
	}
	schedule_frames(server);
}

static void ov_scroll_by(struct gs_server *server, double d) {
	double before = server->ov_scroll;
	server->ov_scroll = fmin(fmax(server->ov_scroll + d, 0), server->ov_scroll_max);
	double moved = server->ov_scroll - before;
	if (moved == 0) {
		return;
	}
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		t->ov_from.cy -= moved; /* a glide in progress moves with the page */
	}
	ov_layout(server, false);
	ov_hover(server, server->cursor->x, server->cursor->y);
}

static void ov_chrome_destroy(struct gs_toplevel *t) {
	if (t->ov_bg) {
		wlr_scene_node_destroy(&t->ov_bg->node);
		t->ov_bg = NULL;
	}
	if (t->ov_fg) {
		wlr_scene_node_destroy(&t->ov_fg->node);
		t->ov_fg = NULL;
	}
	t->ov_x = NULL;
	if (t->server->ov_x_pending == t) {
		t->server->ov_x_pending = NULL;
	}
}

static void ov_chrome_create(struct gs_toplevel *t) {
	struct gs_server *server = t->server;
	ov_chrome_destroy(t);
	int cw = (int)server->ov_grid.card_w, ch = (int)server->ov_grid.card_h;
	/* the card: frosted glass behind the window (it fills the card's width or height) */
	t->ov_bg = wlr_scene_rect_create(t->tree->node.parent, cw, ch, (float[4]){ 0, 0, 0, 0 });
	wlr_scene_rect_set_corner_radii(t->ov_bg, corner_radii_all(18));
	wlr_scene_node_place_below(&t->ov_bg->node, &t->tree->node);
	t->ov_fg = wlr_scene_tree_create(server->layers.closing);
	struct wlr_scene_rect *x = wlr_scene_rect_create(t->ov_fg, 30, 30, (float[4]){ 0.08f * 0.82f, 0.08f * 0.82f, 0.1f * 0.82f, 0.82f });
	wlr_scene_rect_set_corner_radii(x, corner_radii_all(15));
	wlr_scene_node_set_position(&x->node, cw - 40, 10); /* top right of the card */
	t->ov_x = x;
	static const float white[4] = { 1, 1, 1, 1 };
	struct wlr_buffer *g = gs_glyph_render(0, 22, 2.0f, white);
	if (g) {
		struct wlr_scene_buffer *gb = wlr_scene_buffer_create(t->ov_fg, g);
		wlr_buffer_drop(g);
		if (gb) {
			wlr_scene_buffer_set_dest_size(gb, 22, 22);
			wlr_scene_node_set_position(&gb->node, cw - 36, 14);
		}
	}
	const char *title = t->xdg_toplevel->title && *t->xdg_toplevel->title ? t->xdg_toplevel->title :
		(t->xdg_toplevel->app_id ? t->xdg_toplevel->app_id : "App");
	/* above the card, top left: the app's icon and its window's name (like iOS's app switcher) */
	int icon = 0;
	struct wlr_buffer *ib = gs_app_icon_render(t->xdg_toplevel->app_id, 28, 2.0f);
	if (ib) {
		struct wlr_scene_buffer *i = wlr_scene_buffer_create(t->ov_fg, ib);
		wlr_buffer_drop(ib);
		if (i) {
			wlr_scene_buffer_set_dest_size(i, 28, 28);
			wlr_scene_node_set_position(&i->node, 2, -GS_CARD_LABEL + 4);
			icon = 36;
		}
	}
	int lw = 0, lh = 0;
	struct wlr_buffer *lb = gs_text_render(title, "Inter Semi-Bold 12", white, cw - icon - 50, 2.0f, &lw, &lh);
	if (lb) {
		struct wlr_scene_buffer *l = wlr_scene_buffer_create(t->ov_fg, lb);
		wlr_buffer_drop(lb);
		if (l) {
			wlr_scene_buffer_set_dest_size(l, lw, lh);
			wlr_scene_node_set_position(&l->node, icon + 2, -GS_CARD_LABEL + 4 + (28 - lh) / 2);
		}
	}
}

/* Move a card's glass, close button and name with it; they fade in as Mission Control settles */
static void ov_chrome_place(struct gs_toplevel *t, struct gs_slot s, double o) {
	if (t->ov_bg == NULL || t->ov_fg == NULL) {
		return;
	}
	struct gs_server *server = t->server;
	double cw = server->ov_grid.card_w, ch = server->ov_grid.card_h;
	int x = (int)lround(s.cx - cw / 2), y = (int)lround(s.cy - ch / 2);
	float a = (float)gs_smooth((o - 0.7) / 0.3);
	wlr_scene_node_set_position(&t->ov_bg->node, x, y);
	wlr_scene_rect_set_color(t->ov_bg, (float[4]){ 0.2f * 0.5f * a, 0.21f * 0.5f * a, 0.25f * 0.5f * a, 0.5f * a });
	wlr_scene_node_set_position(&t->ov_fg->node, x, y);
	wlr_scene_node_set_enabled(&t->ov_fg->node, a > 0.02);
	wlr_scene_node_set_enabled(&t->ov_bg->node, a > 0.02);
}

static void ov_bin_draw(struct gs_server *server, double lid, double alpha) {
	if (server->ov_bin_tree == NULL) {
		return;
	}
	if (fabs(lid - server->ov_bin_lid) > 0.004 || server->ov_bin_img == NULL) {
		struct wlr_buffer *b = gs_bin_render(OV_BIN_W, 2.0f, lid, lid);
		if (b) {
			if (server->ov_bin_img == NULL) {
				server->ov_bin_img = wlr_scene_buffer_create(server->ov_bin_tree, b);
			} else {
				wlr_scene_buffer_set_buffer(server->ov_bin_img, b);
			}
			wlr_buffer_drop(b);
			if (server->ov_bin_img) {
				wlr_scene_buffer_set_dest_size(server->ov_bin_img, OV_BIN_W, (int)(OV_BIN_W * 1.2));
			}
		}
		server->ov_bin_lid = lid;
	}
	if (server->ov_bin_img) {
		wlr_scene_buffer_set_opacity(server->ov_bin_img, (float)alpha);
	}
	wlr_scene_node_set_enabled(&server->ov_bin_tree->node, alpha > 0.02);
}

/* The bin's lid: opens as the first app comes, stays open while they pour in, shuts with a little bounce */
static double ov_bin_lid_at(struct gs_server *server, double now) {
	if (now < server->ov_bin_open_at) {
		return 0;
	}
	if (now < server->ov_bin_close_at) {
		return gs_smooth((now - server->ov_bin_open_at) / 170.0);
	}
	double q = (now - server->ov_bin_close_at) / 380.0;
	return q >= 1 ? 0 : fabs(cos(q * M_PI * 1.5)) * (1 - q) * (1 - q);
}

static void ov_bin_create(struct gs_server *server) {
	if (server->ov_bin_tree) {
		wlr_scene_node_destroy(&server->ov_bin_tree->node);
	}
	server->ov_bin_tree = wlr_scene_tree_create(server->layers.closing);
	server->ov_bin_img = NULL;
	server->ov_bin_lid = -1;
	wlr_scene_node_set_position(&server->ov_bin_tree->node, server->ov_bin.x, server->ov_bin.y);
	static const float white[4] = { 1, 1, 1, 0.92f };
	int lw = 0, lh = 0;
	struct wlr_buffer *lb = gs_text_render("Clear all", "Inter Medium 12", white, 200, 2.0f, &lw, &lh);
	if (lb) {
		struct wlr_scene_buffer *l = wlr_scene_buffer_create(server->ov_bin_tree, lb);
		wlr_buffer_drop(lb);
		if (l) {
			wlr_scene_buffer_set_dest_size(l, lw, lh);
			wlr_scene_node_set_position(&l->node, (OV_BIN_W - lw) / 2, (int)(OV_BIN_W * 1.2) + 8);
		}
	}
	ov_bin_draw(server, 0, 0);
}

static void ov_chrome_all_destroy(struct gs_server *server) {
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		ov_chrome_destroy(t);
	}
	if (server->ov_bin_tree) {
		wlr_scene_node_destroy(&server->ov_bin_tree->node);
		server->ov_bin_tree = NULL;
		server->ov_bin_img = NULL;
	}
}

/* No cards left: leave Mission Control once the last one is in the bin */
static void ov_check_empty(struct gs_server *server) {
	struct gs_toplevel *list[64];
	if (server->overview && ov_cards(server, list) == 0) {
		server->ov_exit_at = fmax(now_ms() + 60, server->ov_bin_close_at + 200);
		schedule_frames(server);
	}
}

static void ov_clear_all(struct gs_server *server) {
	struct gs_toplevel *list[64];
	int n = ov_cards(server, list);
	if (n == 0 || server->ov_clearing) {
		return;
	}
	server->ov_clearing = true;
	wlr_log(WLR_INFO, "overview: clear all (%d apps)", n);
	double step = fmin(70.0, 700.0 / n);
	for (int i = 0; i < n; i++) {
		bin_toplevel(list[i], 1, false, i * step);
	}
	shell_ipc("shell haptic success");
	ov_check_empty(server);
}

/* Show every window as a card (or go back). `pick` gets focus when leaving. */
static void overview_set(struct gs_server *server, bool on, struct gs_toplevel *pick) {
	if (on) {
		menu_close(server);
	} else if (server->overview) {
		ov_x_flush(server); /* a close button just tapped still closes its app */
	}
	if (server->overview == on) {
		return;
	}
	if (on) {
		struct gs_toplevel *t;
		int n = 0;
		wl_list_for_each(t, &server->toplevels, link) { /* most recently used first */
			t->in_overview = false;
			if (t->mapped && !t->minimized && !t->binned && t->ws == server->ws &&
					toplevel_output(t) == current_output(server) && n < 64) {
				t->in_overview = true;
				t->ov_order = n++;
				t->ov_move.active = false;
				t->ov_lift = 0;
				t->ov_lift_anim.active = false;
			}
		}
		if (n == 0) {
			return;
		}
		struct wlr_box area = output_usable_area(server);
		server->ov_bin = (struct wlr_box){ area.x + area.width - 40 - OV_BIN_W,
			area.y + area.height / 2 - (int)(OV_BIN_W * 1.2 + 40) / 2, OV_BIN_W, (int)(OV_BIN_W * 1.2) + 40 };
		int left = area.x + 48, top = area.y + 44;
		server->ov_area = (struct wlr_box){ left, top, server->ov_bin.x - 48 - left, area.y + area.height - 24 - top };
		server->ov_scroll = 0;
		server->ov_clearing = false;
		server->ov_exit_at = 0;
		server->ov_bin_open_at = server->ov_bin_close_at = 0;
		ov_chrome_all_destroy(server);
		ov_layout(server, false);
		wl_list_for_each(t, &server->toplevels, link) {
			if (t->in_overview) {
				ov_chrome_create(t);
				wlr_log(WLR_INFO, "overview card %d: %s at %.0f,%.0f (card %.0fx%.0f)", t->ov_order,
					t->xdg_toplevel->app_id ? t->xdg_toplevel->app_id : "?", t->ov.cx, t->ov.cy,
					server->ov_grid.card_w, server->ov_grid.card_h);
			}
		}
		ov_bin_create(server);
		wlr_log(WLR_INFO, "overview bin at %d,%d %dx%d", server->ov_bin.x, server->ov_bin.y,
			server->ov_bin.width, server->ov_bin.height);
		wlr_seat_pointer_clear_focus(server->seat);
		server->cursor_mode = CURSOR_PASSTHROUGH;
		server->grabbed = NULL;
	}
	server->overview = on;
	server->overview_entering = on;
	server->ov_touch_id = -1;
	/* start from wherever the previous animation got to, so quick toggles don't jump */
	server->overview_from = server->overview_t;
	gs_anim_start(&server->overview_anim, now_ms(), anim_ms(OVERVIEW_MS));
	if (!on && pick) {
		focus_toplevel(pick);
	}
	schedule_frames(server);
}

/* The close button under the pointer turns red (like macOS's red button); the others go back to grey */
static void ov_hover(struct gs_server *server, double lx, double ly) {
	struct gs_toplevel *list[64];
	int n = ov_cards(server, list);
	double cw = server->ov_grid.card_w, ch = server->ov_grid.card_h;
	(void)ch;
	for (int i = 0; i < n; i++) {
		if (list[i]->ov_x == NULL || list[i] == server->ov_x_pending) {
			continue;
		}
		struct gs_slot s = list[i]->ov; /* where it is going: a card gliding up lights up as it arrives */
		double x = s.cx - cw / 2, y = s.cy - ch / 2;
		bool over = lx >= x + cw - 46 && lx <= x + cw - 4 && ly >= y + 4 && ly <= y + 46;
		wlr_scene_rect_set_color(list[i]->ov_x, over ? (float[4]){ 1.0f, 0.23f, 0.19f, 1.0f } :
			(float[4]){ 0.08f * 0.82f, 0.08f * 0.82f, 0.1f * 0.82f, 0.82f });
	}
	schedule_frames(server);
}

/* The card whose close button turned red goes into the bin; the cards after it move up a place */
static void ov_x_flush(struct gs_server *server) {
	struct gs_toplevel *t = server->ov_x_pending;
	if (t == NULL) {
		return;
	}
	server->ov_x_pending = NULL;
	bin_toplevel(t, 1, false, 0);
	ov_layout(server, true);
	ov_check_empty(server);
	if (!server->pressing_touch) {
		ov_hover(server, server->cursor->x, server->cursor->y); /* the next card's button is under it now */
	}
}

/* A click or tap in Mission Control: a close button, the bin, a card (open it) or the space around */
static void ov_press(struct gs_server *server, double lx, double ly) {
	if (server->ov_exit_at > 0 || server->ov_clearing) {
		return;
	}
	ov_x_flush(server); /* a quick second tap: the first card goes now, the next is already in its place */
	struct gs_toplevel *list[64];
	int n = ov_cards(server, list);
	double now = now_ms(), cw = server->ov_grid.card_w, ch = server->ov_grid.card_h;
	for (int i = 0; i < n; i++) {
		struct gs_slot s = ov_slot_now(list[i], now);
		double x = s.cx - cw / 2, y = s.cy - ch / 2;
		if (lx >= x + cw - 52 && lx <= x + cw && ly >= y && ly <= y + 52) { /* the close button (room for a finger) */
			wlr_log(WLR_INFO, "overview: close %s", list[i]->xdg_toplevel->app_id ? list[i]->xdg_toplevel->app_id : "?");
			if (list[i]->ov_x) { /* it lights up red, then the app pours into the bin */
				wlr_scene_rect_set_color(list[i]->ov_x, (float[4]){ 1.0f, 0.23f, 0.19f, 1.0f });
			}
			server->ov_x_pending = list[i];
			server->ov_x_at = now + anim_ms(140);
			shell_ipc("shell haptic tick");
			schedule_frames(server);
			return;
		}
	}
	struct wlr_box *b = &server->ov_bin;
	if (lx >= b->x - 16 && lx <= b->x + b->width + 16 && ly >= b->y - 16 && ly <= b->y + b->height + 16) {
		ov_clear_all(server);
		return;
	}
	for (int i = 0; i < n; i++) {
		struct gs_slot s = ov_slot_now(list[i], now);
		if (lx >= s.cx - cw / 2 && lx <= s.cx + cw / 2 && ly >= s.cy - ch / 2 - GS_CARD_LABEL && ly <= s.cy + ch / 2) {
			overview_set(server, false, list[i]);
			return;
		}
	}
	overview_set(server, false, NULL);
}

/* The card under a point, if any */
static struct gs_toplevel *ov_card_at(struct gs_server *server, double lx, double ly) {
	struct gs_toplevel *list[64];
	int n = ov_cards(server, list);
	double now = now_ms(), cw = server->ov_grid.card_w, ch = server->ov_grid.card_h;
	for (int i = 0; i < n; i++) {
		struct gs_slot s = ov_slot_now(list[i], now);
		if (lx >= s.cx - cw / 2 && lx <= s.cx + cw / 2 && ly >= s.cy - ch / 2 && ly <= s.cy + ch / 2) {
			return list[i];
		}
	}
	return NULL;
}

/* ------------------------------------------------------------------ layer shell */

static void arrange_layers(struct gs_server *server) {
	struct gs_output *output;
	wl_list_for_each(output, &server->outputs, link) {
	struct wlr_box full = full_area_of(server, output);
	struct wlr_box usable = full;
	for (int pass = 0; pass < 2; pass++) {
		for (int layer = ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY; layer >= ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND; layer--) {
			struct gs_layer *l;
			wl_list_for_each(l, &server->layer_surfaces, link) {
				struct wlr_layer_surface_v1 *ls = l->layer_surface;
				if (!ls->initialized || (int)ls->current.layer != layer || ls->output != output->wlr_output) {
					continue;
				}
				bool exclusive = ls->current.exclusive_zone > 0;
				if ((pass == 0) != exclusive) {
					continue;
				}
				wlr_scene_layer_surface_v1_configure(l->scene, &full, &usable);
			}
		}
	}
	output->usable = usable;
	}
	struct wlr_box all = layout_area(server);
	wlr_scene_rect_set_size(server->fade_rect, all.width, all.height);
	wlr_scene_node_set_position(&server->fade_rect->node, all.x, all.y);
	wlr_scene_rect_set_size(server->layers.backdrop, all.width, all.height);
	wlr_scene_node_set_position(&server->layers.backdrop->node, all.x, all.y);
	wlr_scene_rect_set_size(server->layers.dim_rect, all.width, all.height);
	wlr_scene_node_set_position(&server->layers.dim_rect->node, all.x, all.y);
}

static struct wlr_scene_tree *layer_tree(struct gs_server *server, enum zwlr_layer_shell_v1_layer layer) {
	switch (layer) {
	case ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND: return server->layers.background;
	case ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM: return server->layers.bottom;
	case ZWLR_LAYER_SHELL_V1_LAYER_TOP: return server->layers.top;
	default: return server->layers.overlay;
	}
}

static void find_surface_buffer(struct wlr_scene_buffer *buffer, int sx, int sy, void *data) {
	struct wlr_scene_buffer **out = data;
	if (*out == NULL && wlr_scene_surface_try_from_buffer(buffer) != NULL) {
		*out = buffer;
	}
}

/* Gill(OS)'s own panels (namespace "gosaab-*") get frosted glass behind them. The blur
 * follows the panel's own shape (its transparent pixels mask it), so rounded docks work.
 * An optional ":r<radius>" suffix in the namespace rounds the blur's corners too. */
static void layer_update_blur(struct gs_layer *l) {
	struct wlr_layer_surface_v1 *ls = l->layer_surface;
	if (ls->namespace == NULL || strncmp(ls->namespace, "gosaab-", 7) != 0 ||
			ls->current.layer == ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND) {
		return;
	}
	if (l->blur == NULL) {
		l->blur = wlr_scene_blur_create(l->scene->tree, 0, 0);
		wlr_scene_node_lower_to_bottom(&l->blur->node);
	}
	wlr_scene_blur_set_size(l->blur, ls->surface->current.width, ls->surface->current.height);
	const char *r = strstr(ls->namespace, ":r");
	if (r) {
		wlr_scene_blur_set_corner_radii(l->blur, corner_radii_all(atoi(r + 2)));
	}
	/* Liquid Glass: the glass bends the picture behind it near its edges (not the full-screen
	 * Launchpad/Spotlight backdrops, only floating panels: bar, Dock, menus, notifications) */
	bool floating = strncmp(ls->namespace, "gosaab-launchpad", 16) != 0 &&
		strncmp(ls->namespace, "gosaab-spotlight", 16) != 0 && strncmp(ls->namespace, "gosaab-dismiss", 14) != 0;
	wlr_scene_blur_set_lens(l->blur, floating && !getenv("GOSAAB_NO_LENS") ? 18.0f : 0.0f);
	struct wlr_scene_buffer *buffer = NULL;
	wlr_scene_node_for_each_buffer(&l->scene->tree->node, find_surface_buffer, &buffer);
	if (buffer) {
		wlr_scene_blur_set_transparency_mask_source(l->blur, buffer);
	}
}

static void layer_commit(struct wl_listener *listener, void *data) {
	struct gs_layer *l = wl_container_of(listener, l, commit);
	struct wlr_layer_surface_v1 *ls = l->layer_surface;
	if (ls->current.committed & WLR_LAYER_SURFACE_V1_STATE_LAYER) {
		wlr_scene_node_reparent(&l->scene->tree->node, layer_tree(l->server, ls->current.layer));
	}
	if (ls->initial_commit || ls->current.committed) {
		arrange_layers(l->server);
	}
	if (l->mapped) {
		layer_update_blur(l);
	}
	/* A wallpaper asking for its next frame (a live wallpaper) gets one, even when the scene
	 * thinks it's hidden behind something: otherwise it never hears "draw now" and freezes. */
	if (l->mapped && ls->current.layer == ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND &&
			!wl_list_empty(&ls->surface->current.frame_callback_list)) {
		schedule_frames(l->server);
	}
}

static void shell_ipc(const char *call);

/* the on-screen keyboard (wvkbd) showing or hiding: the shell floats a "Hide keyboard" button above it */
static void osk_tell_shell(struct gs_layer *l, bool shown) {
	const char *ns = l->layer_surface->namespace;
	if (ns && strncmp(ns, "wvkbd", 5) == 0) {
		char call[64];
		snprintf(call, sizeof(call), "shell osk %d", shown ? (int)l->layer_surface->current.actual_height : 0);
		shell_ipc(call);
	}
}

static void layer_map(struct wl_listener *listener, void *data) {
	struct gs_layer *l = wl_container_of(listener, l, map);
	l->mapped = true;
	osk_tell_shell(l, true);
	arrange_layers(l->server);
	layer_update_blur(l);
	if (l->layer_surface->current.keyboard_interactive != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE &&
			l->layer_surface->current.layer >= ZWLR_LAYER_SHELL_V1_LAYER_TOP) {
		focus_surface(l->server, l->layer_surface->surface);
	}
}

static void layer_unmap(struct wl_listener *listener, void *data) {
	struct gs_layer *l = wl_container_of(listener, l, unmap);
	l->mapped = false;
	osk_tell_shell(l, false);
	arrange_layers(l->server);
	struct gs_server *server = l->server;
	if (server->seat->keyboard_state.focused_surface == l->layer_surface->surface) {
		wlr_seat_keyboard_clear_focus(server->seat);
		struct gs_toplevel *t = focused_toplevel(server);
		if (t) {
			focus_surface(server, t->xdg_toplevel->base->surface);
		}
	}
}

static void layer_destroy(struct wl_listener *listener, void *data) {
	struct gs_layer *l = wl_container_of(listener, l, destroy);
	wl_list_remove(&l->link);
	wl_list_remove(&l->map.link);
	wl_list_remove(&l->unmap.link);
	wl_list_remove(&l->commit.link);
	wl_list_remove(&l->destroy.link);
	struct gs_server *server = l->server;
	free(l);
	arrange_layers(server);
}

static void server_new_layer_surface(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_layer_surface);
	struct wlr_layer_surface_v1 *ls = data;
	struct gs_output *output = current_output(server);
	if (ls->output == NULL) {
		if (output == NULL) {
			wlr_layer_surface_v1_destroy(ls);
			return;
		}
		ls->output = output->wlr_output;
	}
	struct gs_layer *l = calloc(1, sizeof(*l));
	l->server = server;
	l->layer_surface = ls;
	l->scene = wlr_scene_layer_surface_v1_create(layer_tree(server, ls->pending.layer), ls);
	ls->data = l->scene->tree; /* parent tree for this surface's popups */
	l->map.notify = layer_map;
	wl_signal_add(&ls->surface->events.map, &l->map);
	l->unmap.notify = layer_unmap;
	wl_signal_add(&ls->surface->events.unmap, &l->unmap);
	l->commit.notify = layer_commit;
	wl_signal_add(&ls->surface->events.commit, &l->commit);
	l->destroy.notify = layer_destroy;
	wl_signal_add(&ls->events.destroy, &l->destroy);
	wl_list_insert(&server->layer_surfaces, &l->link);
}

/* ------------------------------------------------------------------ toplevels */

static void place_centered(struct gs_toplevel *t) {
	struct wlr_box area = output_usable_area(t->server);
	int x = area.x + (area.width - frame_w(t)) / 2;
	int y = area.y + (area.height - frame_h(t)) / 2;
	if (y < area.y) {
		y = area.y;
	}
	wlr_scene_node_set_position(&t->tree->node, x, y);
}

/* Ask the client for a content size that makes the frame w x h. */
static void request_frame_size(struct gs_toplevel *t, int w, int h) {
	int ch = h - title_h(t);
	wlr_xdg_toplevel_set_size(t->xdg_toplevel, w > 1 ? w : 1, ch > 1 ? ch : 1);
}

static void set_maximized(struct gs_toplevel *t, bool maximized) {
	if (t->maximized == maximized) {
		return;
	}
	if (t->server->cursor_mode != CURSOR_MOVE) { /* not while dragging it off the top edge */
		begin_glide(t);
	}
	if (maximized) {
		t->saved = (struct wlr_box){ t->tree->node.x, t->tree->node.y, frame_w(t), frame_h(t) };
		struct wlr_box area = usable_area_of(t->server, toplevel_output(t));
		wlr_scene_node_set_position(&t->tree->node, area.x, area.y);
		t->maximized = true;
		request_frame_size(t, area.width, area.height);
	} else {
		wlr_scene_node_set_position(&t->tree->node, t->saved.x, t->saved.y);
		t->maximized = false;
		request_frame_size(t, t->saved.width, t->saved.height);
	}
	wlr_xdg_toplevel_set_maximized(t->xdg_toplevel, maximized);
	if (t->ftl) {
		wlr_foreign_toplevel_handle_v1_set_maximized(t->ftl, maximized);
	}
	refresh_toplevel(t);
}

static void set_fullscreen(struct gs_toplevel *t, bool fullscreen) {
	if (t->fullscreen == fullscreen) {
		return;
	}
	t->reveal = false;
	t->fs_by_app = false;
	if (t->server->cursor_mode != CURSOR_MOVE) {
		begin_glide(t); /* grows to fill the screen (and back) instead of jumping */
	}
	if (fullscreen) {
		struct wlr_box full = full_area_of(t->server, toplevel_output(t));
		t->saved = (struct wlr_box){ t->tree->node.x, t->tree->node.y, frame_w(t), frame_h(t) };
		t->fullscreen = true;
		wlr_scene_node_reparent(&t->tree->node, t->server->layers.overlay);
		wlr_scene_node_set_position(&t->tree->node, full.x, full.y);
		wlr_xdg_toplevel_set_size(t->xdg_toplevel, full.width, full.height);
	} else {
		t->fullscreen = false;
		wlr_scene_node_reparent(&t->tree->node, t->server->layers.toplevels);
		wlr_scene_node_set_position(&t->tree->node, t->saved.x, t->saved.y);
		request_frame_size(t, t->saved.width, t->saved.height);
	}
	wlr_xdg_toplevel_set_fullscreen(t->xdg_toplevel, fullscreen);
	if (t->ftl) {
		wlr_foreign_toplevel_handle_v1_set_fullscreen(t->ftl, fullscreen);
	}
	refresh_toplevel(t);
}

static void toplevel_set_title(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, set_title);
	if (t->ftl && t->xdg_toplevel->title) {
		wlr_foreign_toplevel_handle_v1_set_title(t->ftl, t->xdg_toplevel->title);
	}
	if (t->ssd && t->mapped) {
		titlebar_render_title(t);
		refresh_toplevel(t);
	}
}

static void toplevel_set_app_id(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, set_app_id);
	if (t->ftl && t->xdg_toplevel->app_id) {
		wlr_foreign_toplevel_handle_v1_set_app_id(t->ftl, t->xdg_toplevel->app_id);
	}
}

/* ---- requests from the dock / task switcher (wlr-foreign-toplevel-management) */

static void ftl_activate(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, ftl_activate);
	focus_toplevel(t);
}

static void ftl_close(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, ftl_close);
	close_toplevel(t);
}

static void ftl_maximize(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, ftl_maximize);
	struct wlr_foreign_toplevel_handle_v1_maximized_event *event = data;
	set_maximized(t, event->maximized);
	wlr_xdg_surface_schedule_configure(t->xdg_toplevel->base);
}

static void ftl_minimize(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, ftl_minimize);
	struct wlr_foreign_toplevel_handle_v1_minimized_event *event = data;
	if (event->minimized) {
		minimize_toplevel(t);
	} else {
		focus_toplevel(t);
	}
}

static void ftl_fullscreen(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, ftl_fullscreen);
	struct wlr_foreign_toplevel_handle_v1_fullscreen_event *event = data;
	set_fullscreen(t, event->fullscreen);
	wlr_xdg_surface_schedule_configure(t->xdg_toplevel->base);
}

static void ftl_rectangle(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, ftl_rectangle);
	struct wlr_foreign_toplevel_handle_v1_set_rectangle_event *event = data;
	t->dock_rect = (struct wlr_box){0};
	if (event->surface == NULL || event->width <= 0 || event->height <= 0) {
		return;
	}
	struct wlr_layer_surface_v1 *ls = wlr_layer_surface_v1_try_from_wlr_surface(event->surface);
	struct wlr_scene_tree *tree = ls ? ls->data : NULL;
	int lx, ly;
	if (tree && wlr_scene_node_coords(&tree->node, &lx, &ly)) {
		t->dock_rect = (struct wlr_box){ lx + event->x, ly + event->y, event->width, event->height };
	}
	if (t->minimized) {
		thumb_update(t);
	}
}

static void ftl_create(struct gs_toplevel *t) {
	struct gs_server *server = t->server;
	t->ftl = wlr_foreign_toplevel_handle_v1_create(server->foreign_mgr);
	if (t->ftl == NULL) {
		return;
	}
	if (t->xdg_toplevel->title) {
		wlr_foreign_toplevel_handle_v1_set_title(t->ftl, t->xdg_toplevel->title);
	}
	if (t->xdg_toplevel->app_id) {
		wlr_foreign_toplevel_handle_v1_set_app_id(t->ftl, t->xdg_toplevel->app_id);
	}
	struct gs_output *output = first_output(server);
	if (output) {
		wlr_foreign_toplevel_handle_v1_output_enter(t->ftl, output->wlr_output);
	}
	t->ftl_activate.notify = ftl_activate;
	wl_signal_add(&t->ftl->events.request_activate, &t->ftl_activate);
	t->ftl_close.notify = ftl_close;
	wl_signal_add(&t->ftl->events.request_close, &t->ftl_close);
	t->ftl_maximize.notify = ftl_maximize;
	wl_signal_add(&t->ftl->events.request_maximize, &t->ftl_maximize);
	t->ftl_minimize.notify = ftl_minimize;
	wl_signal_add(&t->ftl->events.request_minimize, &t->ftl_minimize);
	t->ftl_fullscreen.notify = ftl_fullscreen;
	wl_signal_add(&t->ftl->events.request_fullscreen, &t->ftl_fullscreen);
	t->ftl_rectangle.notify = ftl_rectangle;
	wl_signal_add(&t->ftl->events.set_rectangle, &t->ftl_rectangle);
}

static void ftl_destroy(struct gs_toplevel *t) {
	if (t->ftl == NULL) {
		return;
	}
	wl_list_remove(&t->ftl_activate.link);
	wl_list_remove(&t->ftl_close.link);
	wl_list_remove(&t->ftl_maximize.link);
	wl_list_remove(&t->ftl_minimize.link);
	wl_list_remove(&t->ftl_fullscreen.link);
	wl_list_remove(&t->ftl_rectangle.link);
	wlr_foreign_toplevel_handle_v1_destroy(t->ftl);
	t->ftl = NULL;
}

static void toplevel_commit(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, commit);
	if (t->xdg_toplevel->base->initial_commit) {
		if (t->decoration) {
			bool csd = getenv("GOSAAB_CSD") != NULL;
			wlr_xdg_toplevel_decoration_v1_set_mode(t->decoration, csd ?
				WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE : WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
			t->ssd = !csd;
		}
		wlr_xdg_toplevel_set_wm_capabilities(t->xdg_toplevel, WLR_XDG_TOPLEVEL_WM_CAPABILITIES_MAXIMIZE |
			WLR_XDG_TOPLEVEL_WM_CAPABILITIES_MINIMIZE | WLR_XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN);
		wlr_xdg_toplevel_set_size(t->xdg_toplevel, 0, 0);
		return;
	}
	struct wlr_surface *surface = t->xdg_toplevel->base->surface;
	if (surface->buffer != NULL && t->last_buffer != &surface->buffer->base) {
		if (t->last_buffer) {
			wlr_buffer_unlock(t->last_buffer);
		}
		t->last_buffer = wlr_buffer_lock(&surface->buffer->base);
	}
	if (surface->buffer != NULL) {
		t->last_w = surface->current.width;
		t->last_h = surface->current.height;
	}
	if (t->mapped && !t->placed && content_geo(t)->width > 0) {
		place_centered(t);
		t->placed = true;
	}
	if (t->geo_pending && (frame_w(t) != t->geo_from.width || frame_h(t) != t->geo_from.height)) {
		t->geo_pending = false;
		gs_anim_start(&t->geo_anim, now_ms(), anim_ms(GEO_MS));
		schedule_frames(t->server);
	}
	if (t->minimized && t->thumb) {
		thumb_update(t); /* the Dock thumbnail follows what the app draws */
	}
	if (t->genie_open_pending && t->mapped && t->placed && t->last_buffer) {
		t->genie_open_pending = false;
		if (!open_genie(t, t->genie_from)) {
			t->genie_hidden = false;
			gs_anim_start(&t->open, now_ms(), anim_ms(OPEN_MS));
		}
	}
	if (t->ssd && t->mapped) {
		/* re-render the title when the width changes enough to matter */
		int max_w = title_max_w(t);
		if (t->tb.title == NULL || t->tb.title_w > max_w || t->tb.title_w + 4 < max_w) {
			titlebar_render_title(t);
		}
	}
	refresh_toplevel(t);
}

/* The shell writes "x y w h" of the icon that was tapped to $XDG_RUNTIME_DIR/gosaab-launch-origin
 * just before starting an app; the next window to open within a few seconds grows out of it. */
static bool launch_origin(struct wlr_box *box) {
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	char path[512];
	snprintf(path, sizeof(path), "%s/gosaab-launch-origin", runtime ? runtime : "/tmp");
	FILE *f = fopen(path, "r");
	if (f == NULL) {
		return false;
	}
	int x, y, w, h;
	bool ok = fscanf(f, "%d %d %d %d", &x, &y, &w, &h) == 4 && w > 0 && h > 0;
	fclose(f);
	struct stat st;
	ok = ok && stat(path, &st) == 0 && time(NULL) - st.st_mtime <= 8;
	unlink(path); /* use once */
	if (ok) {
		*box = (struct wlr_box){ x, y, w, h };
	}
	return ok;
}

/* XREAL glasses + handheld: an emulator's second screen (3DS/DS bottom screen, Wii U GamePad view)
 * belongs on the built-in touchscreen while the game plays in the glasses. */
static bool contains_ci(const char *hay, const char *needle) {
	if (!hay || !needle) {
		return false;
	}
	size_t n = strlen(needle);
	for (; *hay; hay++) {
		if (strncasecmp(hay, needle, n) == 0) {
			return true;
		}
	}
	return false;
}

static bool second_screen_window(struct gs_toplevel *t) {
	const char *app = t->xdg_toplevel->app_id, *title = t->xdg_toplevel->title;
	static const char *emulators[] = { "citra", "azahar", "lime3ds", "melonds", "desmume", "cemu", NULL };
	static const char *titles[] = { "secondary", "bottom screen", "lower screen", "gamepad view", "window 2", NULL };
	bool emu = false;
	for (int i = 0; emulators[i]; i++) {
		emu = emu || contains_ci(app, emulators[i]) || contains_ci(title, emulators[i]);
	}
	if (!emu) {
		return false;
	}
	for (int i = 0; titles[i]; i++) {
		if (contains_ci(title, titles[i])) {
			return true;
		}
	}
	return false;
}

/* the built-in screen, only when another screen (the glasses) is also on */
static struct gs_output *internal_output_with_glasses(struct gs_server *server) {
	struct gs_output *o, *internal = NULL;
	int enabled = 0;
	wl_list_for_each(o, &server->outputs, link) {
		if (!o->wlr_output->enabled) {
			continue;
		}
		enabled++;
		const char *n = o->wlr_output->name;
		if (!internal && (strncmp(n, "eDP", 3) == 0 || strncmp(n, "DSI", 3) == 0 || strncmp(n, "LVDS", 4) == 0)) {
			internal = o;
		}
	}
	return enabled >= 2 ? internal : NULL;
}

static void toplevel_map(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, map);
	{
		const struct wlr_box *g = &t->xdg_toplevel->base->geometry;
		const struct wlr_surface *srf = t->xdg_toplevel->base->surface;
		wlr_log(WLR_INFO, "map %s: geometry %d,%d %dx%d, surface %dx%d", t->xdg_toplevel->app_id ? t->xdg_toplevel->app_id : "?",
			g->x, g->y, g->width, g->height, srf->current.width, srf->current.height);
	}
	overview_set(t->server, false, NULL);
	t->mapped = true;
	wlr_scene_node_set_enabled(&t->tree->node, true);
	if (!t->placed) {
		place_centered(t);
		t->placed = true;
	}
	struct gs_output *touch = second_screen_window(t) ? internal_output_with_glasses(t->server) : NULL;
	if (touch) {
		struct wlr_box full = full_area_of(t->server, touch);
		wlr_scene_node_set_position(&t->tree->node, full.x, full.y);
		set_fullscreen(t, true);
	}
	wl_list_insert(&t->server->toplevels, &t->link);
	ftl_create(t);
	struct wlr_box origin;
	if (launch_origin(&origin) && frame_w(t) > 0) { /* opened from the Dock/Launchpad: pours out of the icon */
		if (t->placed && t->last_buffer) {
			if (!open_genie(t, origin)) {
				t->geo_from = origin;
				t->launch_zoom = true;
				gs_anim_start(&t->geo_anim, now_ms(), anim_ms(LAUNCH_MS));
			}
		} else { /* once it has drawn and has its place */
			t->genie_from = origin;
			t->genie_open_pending = true;
			t->genie_pending_at = now_ms();
			t->genie_hidden = true;
			if (t->server->bin_timer) {
				wl_event_source_timer_update(t->server->bin_timer, 1200); /* never drew? show it anyway */
			}
		}
	} else {
		gs_anim_start(&t->open, now_ms(), anim_ms(OPEN_MS));
	}
	focus_toplevel(t);
	if (t->ssd) {
		titlebar_render_title(t);
	}
	update_toplevel_visual(t, now_ms());
	schedule_frames(t->server);
}

static void closing_add_rect(struct gs_closing *c, int x, int y, int w, int h, int radius,
		const float color[4], bool top_only) {
	if (c->nrects >= (int)(sizeof(c->rects) / sizeof(c->rects[0]))) {
		return;
	}
	struct gs_closing_rect *r = &c->rects[c->nrects++];
	r->rect = wlr_scene_rect_create(c->tree, w, h, color);
	r->x = x; r->y = y; r->w = w; r->h = h; r->radius = radius; r->top_only = top_only;
	memcpy(r->color, color, sizeof(r->color));
	wlr_scene_node_set_position(&r->rect->node, x, y);
}

/* Keep a picture of the window and let it fade/shrink away (macOS-style close). */
static void start_close_animation(struct gs_toplevel *t) {
	struct gs_server *server = t->server;
	int fw = frame_w(t), fh = frame_h(t), th = title_h(t);
	if (fw <= 0 || fh <= 0 || t->minimized) {
		return;
	}
	struct gs_closing *c = calloc(1, sizeof(*c));
	c->server = server;
	c->tree = wlr_scene_tree_create(server->layers.closing);
	wlr_scene_node_set_position(&c->tree->node, t->tree->node.x, t->tree->node.y);
	c->width = fw;
	c->height = fh;
	int sigma = (int)SHADOW_SIGMA;
	c->shadow = wlr_scene_shadow_create(c->tree, fw + sigma * 2, fh + sigma * 2,
		CORNER_RADIUS, SHADOW_SIGMA, (float[4]){ 0.0f, 0.0f, 0.0f, 0.55f });
	wlr_scene_node_set_position(&c->shadow->node, -sigma, -sigma + SHADOW_OFFSET_Y);
	if (th > 0) {
		closing_add_rect(c, 0, 0, fw, th, CORNER_RADIUS,
			t->activated ? COLOR_TITLE_ACTIVE : COLOR_TITLE_INACTIVE, true);
		for (int i = 0; i < 3; i++) {
			int d = chrome->d;
			closing_add_rect(c, gs_button_cx(chrome, fw, i) - d / 2, (th - d) / 2, d, d, d / 2,
				t->activated ? COLOR_BUTTONS[i] : COLOR_BUTTON_INACTIVE, false);
		}
		if (t->tb.title_buffer) {
			struct wlr_scene_buffer *title = wlr_scene_buffer_create(c->tree, t->tb.title_buffer);
			if (title) {
				int x = (fw - t->tb.title_w) / 2, y = (th - t->tb.title_h) / 2;
				c->bufs[c->nbufs++] = (struct gs_closing_buffer){ title, x, y, t->tb.title_w, t->tb.title_h };
			}
		}
	}
	struct wlr_box *geo = content_geo(t);
	if (t->last_buffer != NULL && t->last_w > 0 && t->last_h > 0) {
		struct wlr_scene_buffer *copy = wlr_scene_buffer_create(c->tree, t->last_buffer);
		if (copy != NULL) {
			wlr_scene_buffer_set_corner_radii(copy, content_corners(t));
			c->bufs[c->nbufs++] = (struct gs_closing_buffer){ copy, -geo->x, th - geo->y, t->last_w, t->last_h };
		}
	}
	gs_anim_start(&c->anim, now_ms(), anim_ms(CLOSE_MS));
	wl_list_insert(&server->closing, &c->link);
	tick_animations(server);
	schedule_frames(server);
}

/* ------------------------------------------------------------------ into the bin (genie) */


static void ov_chrome_destroy(struct gs_toplevel *t);
static void ov_layout(struct gs_server *server, bool animate);
static void ov_check_empty(struct gs_server *server);

/* Where the Dock's Trash is: the shell writes "cx cy size" (layout coords) to $XDG_RUNTIME_DIR/gosaab-trash
 * whenever the Dock moves. No Dock: the bottom middle of the screen. */
static void trash_spot_ex(struct gs_server *server, struct gs_output *o, double *cx, double *cy, double *size,
		double *mx, double *my);
static void trash_spot(struct gs_server *server, struct gs_output *o, double *cx, double *cy, double *size) {
	double mx, my;
	trash_spot_ex(server, o, cx, cy, size, &mx, &my);
}

/* ...and where a newly minimised window's thumbnail will go (the shell writes "cx cy size mx my") */
static void trash_spot_ex(struct gs_server *server, struct gs_output *o, double *cx, double *cy, double *size,
		double *mx, double *my) {
	struct wlr_box full = full_area_of(server, o);
	*cx = full.x + full.width / 2.0;
	*cy = full.y + full.height - 44;
	*size = 56;
	*mx = *cx;
	*my = *cy;
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	char path[512];
	snprintf(path, sizeof(path), "%s/gosaab-trash", runtime ? runtime : "/tmp");
	FILE *f = fopen(path, "r");
	if (f == NULL) {
		return;
	}
	double x, y, s, a, b;
	int got = fscanf(f, "%lf %lf %lf %lf %lf", &x, &y, &s, &a, &b);
	if (got >= 3 && s > 8 &&
			x >= full.x && x <= full.x + full.width && y >= full.y && y <= full.y + full.height) {
		*cx = x;
		*cy = y;
		*size = s;
		*mx = got == 5 ? a : x;
		*my = got == 5 ? b : y;
	}
	fclose(f);
}

static void genie_add(struct gs_closing *c, int fw, int fh, int n, double ex, double ey, double ew, double eh,
		struct wlr_buffer *buffer, struct wlr_fbox src, const float color[4], int corners) {
	/* keep only what's inside the frame (apps' own shadow margins stay out) */
	double x0 = fmax(ex, 0), y0 = fmax(ey, 0), x1 = fmin(ex + ew, fw), y1 = fmin(ey + eh, fh);
	if (x1 - x0 < 1 || y1 - y0 < 1 || ew <= 0 || eh <= 0) {
		return;
	}
	if (buffer) {
		src = (struct wlr_fbox){ src.x + (x0 - ex) / ew * src.width, src.y + (y0 - ey) / eh * src.height,
			(x1 - x0) / ew * src.width, (y1 - y0) / eh * src.height };
	}
	bool down = c->g.axis == 0;
	double m0 = (down ? y0 : x0) / (down ? fh : fw), m1 = (down ? y1 : x1) / (down ? fh : fw);
	double ca = (down ? x0 : y0) / (down ? fw : fh), cb = (down ? x1 : y1) / (down ? fw : fh);
	for (int k = 0; k < n; k++) {
		double a = fmax(m0, (double)k / n), b = fmin(m1, (double)(k + 1) / n);
		if (b - a <= 1e-9) {
			continue;
		}
		struct gs_genie_piece *pc = &c->pieces[c->npieces++];
		memset(pc, 0, sizeof(*pc));
		pc->a = a; pc->b = b; pc->ca = ca; pc->cb = cb;
		if (down && (corners & 1) && k == 0) {
			pc->corner = 1;
		} else if (down && (corners & 2) && b >= m1 - 1e-9 && m1 >= 1 - 1e-9) {
			pc->corner = 2;
		}
		if (buffer) {
			pc->buf = wlr_scene_buffer_create(c->tree, buffer);
			if (pc->buf == NULL) {
				c->npieces--;
				continue;
			}
			double f0 = (a - m0) / (m1 - m0), f1 = (b - m0) / (m1 - m0);
			struct wlr_fbox s = src;
			if (down) {
				s.y = src.y + f0 * src.height;
				s.height = (f1 - f0) * src.height;
			} else {
				s.x = src.x + f0 * src.width;
				s.width = (f1 - f0) * src.width;
			}
			wlr_scene_buffer_set_source_box(pc->buf, &s);
		} else {
			memcpy(pc->color, color, sizeof(pc->color));
			pc->rect = wlr_scene_rect_create(c->tree, 1, 1, color);
		}
	}
}

static bool tick_genie(struct gs_closing *c, double now) {
	double p = gs_anim_progress(&c->anim, now);
	double gp = p, lift = 0, swell = 1;
	if (c->bounce) { /* a little hop up first, like iOS when a card is flicked away */
		double bf = BOUNCE_MS / (BOUNCE_MS + GENIE_MS);
		if (p < bf) {
			lift = sin(M_PI * p / bf) * 54;
			swell = 1 + 0.05 * sin(M_PI * p / bf);
			gp = 0;
		} else {
			gp = (p - bf) / (1 - bf);
		}
	}
	if (c->reverse) {
		gp = 1.0 - gp;
	}
	float alpha = (float)(1.0 - gs_smooth((gp - 0.8) / 0.2));
	for (int i = 0; i < c->npieces; i++) {
		struct gs_genie_piece *pc = &c->pieces[i];
		struct wlr_scene_node *node = pc->buf ? &pc->buf->node : pc->rect ? &pc->rect->node : NULL;
		if (node == NULL) {
			continue;
		}
		double o[4];
		if (!gs_genie_band(&c->g, gp, pc->a, pc->b, pc->ca, pc->cb, o)) {
			wlr_scene_node_set_enabled(node, false);
			continue;
		}
		double x, y, w, h;
		if (c->g.axis == 0) {
			x = o[2]; y = o[0]; w = o[3]; h = o[1];
		} else {
			x = o[0]; y = o[2]; w = o[1]; h = o[3];
		}
		if (swell != 1) { /* the hop swells it a touch about its middle */
			double cx = c->g.axis == 0 ? c->g.c0 + c->g.C / 2 : c->g.m0 + c->g.M / 2;
			double cy = c->g.axis == 0 ? c->g.m0 + c->g.M / 2 : c->g.c0 + c->g.C / 2;
			x = cx + (x - cx) * swell;
			y = cy + (y - cy) * swell;
			w *= swell;
			h *= swell;
		}
		y -= lift;
		int ix = (int)lround(x), iy = (int)lround(y);
		int iw = (int)lround(x + w) - ix, ih = (int)lround(y + h) - iy;
		if (iw < 1 || ih < 1) {
			wlr_scene_node_set_enabled(node, false);
			continue;
		}
		wlr_scene_node_set_enabled(node, true);
		wlr_scene_node_set_position(node, ix, iy);
		int r = 0;
		if (pc->corner) {
			double full = c->g.C * (pc->cb - pc->ca);
			r = (int)lround(c->radius * fmin(1.0, full > 0 ? w / full : 1));
			r = r > ih ? ih : r;
			r = r > iw / 2 ? iw / 2 : r;
		}
		if (pc->buf) {
			wlr_scene_buffer_set_dest_size(pc->buf, iw, ih);
			wlr_scene_buffer_set_opacity(pc->buf, alpha);
			wlr_scene_buffer_set_corner_radii(pc->buf, pc->corner == 1 ? corner_radii_top(r) :
				pc->corner == 2 ? corner_radii_bottom(r) : corner_radii_all(0));
		} else {
			float col[4];
			scale_color(pc->color, alpha, col);
			wlr_scene_rect_set_size(pc->rect, iw, ih);
			wlr_scene_rect_set_color(pc->rect, col);
			wlr_scene_rect_set_corner_radii(pc->rect, pc->corner == 1 ? corner_radii_top(r) : corner_radii_all(0));
		}
	}
	return p < 1.0;
}

static int bin_timer_tick(void *data);

/* Send a window into a bin, genie style (the Dock's Trash, or Mission Control's bin), then ask the app to
 * close. `bounce`: hop up first (it was flicked away). `delay`: Clear all pours them in one after another. */
/* A genie picture of the window: pours into (tx, ty), a mouth tw wide, or (reverse) pours out of it.
 * kind: 0 closing, 1 minimising (a Dock thumbnail shows after), 2 opening/restoring (the window shows after). */
static struct gs_closing *genie_start(struct gs_toplevel *t, double tx, double ty, double tw, bool bounce,
		double delay, bool reverse, int kind) {
	struct gs_server *server = t->server;
	int fw = frame_w(t), fh = frame_h(t), th = title_h(t);
	if (fw <= 0 || fh <= 0 || t->last_buffer == NULL || server->shutting_down) {
		return NULL;
	}
	update_toplevel_visual(t, now_ms()); /* vis_* = where it is drawn right now */
	double s0 = t->vis_s > 0.01 ? t->vis_s : 1.0;
	double X = t->vis_x, Y = t->vis_y, W = fw * s0, H = fh * s0;
	struct gs_closing *c = calloc(1, sizeof(*c));
	c->server = server;
	c->tree = wlr_scene_tree_create(server->layers.closing);
	c->genie = true;
	c->bounce = bounce;
	c->reverse = reverse;
	c->kind = kind;
	c->owner = kind ? t : NULL;
	c->radius = CORNER_RADIUS * s0;
	bool down = !(ty < Y + H * 0.75 && tx > X + W); /* bin off to the right: pour sideways */
	c->g = down ? (struct gs_genie){ 0, Y, H, X, W, ty, tx, tw } : (struct gs_genie){ 1, X, W, Y, H, tx, ty, tw };
	int n = (int)(c->g.M / 4); /* thin bands: they stretch out along the curve */
	n = n < 24 ? 24 : (n > 160 ? 160 : n);
	c->pieces = calloc((size_t)n * 6, sizeof(*c->pieces));
	struct wlr_fbox none = { 0 };
	if (th > 0) {
		genie_add(c, fw, fh, n, 0, 0, fw, th, NULL, none,
			t->activated ? COLOR_TITLE_ACTIVE : COLOR_TITLE_INACTIVE, 1);
		for (int i = 0; i < 3; i++) {
			int d = chrome->d;
			genie_add(c, fw, fh, n, gs_button_cx(chrome, fw, i) - d / 2.0, (th - d) / 2.0, d, d, NULL, none,
				t->activated ? COLOR_BUTTONS[i] : COLOR_BUTTON_INACTIVE, 0);
		}
		if (t->tb.title_buffer) {
			genie_add(c, fw, fh, n, (fw - t->tb.title_w) / 2.0, (th - t->tb.title_h) / 2.0, t->tb.title_w,
				t->tb.title_h, t->tb.title_buffer,
				(struct wlr_fbox){ 0, 0, t->tb.title_buffer->width, t->tb.title_buffer->height }, NULL, 0);
		}
	}
	struct wlr_box *geo = content_geo(t);
	if (t->last_w > 0 && t->last_h > 0) {
		genie_add(c, fw, fh, n, -geo->x, th - geo->y, t->last_w, t->last_h, t->last_buffer,
			(struct wlr_fbox){ 0, 0, t->last_buffer->width, t->last_buffer->height }, NULL, th > 0 ? 2 : 3);
	}
	double now = now_ms();
	double dur = anim_ms((reverse ? GENIE_MS * 0.8 : GENIE_MS) + (bounce ? BOUNCE_MS : 0));
	gs_anim_start(&c->anim, now + delay, dur);
	wl_list_insert(&server->closing, &c->link);
	tick_genie(c, now);
	schedule_frames(server);
	return c;
}

/* Where the bin's mouth is: Mission Control's, or the Dock's Trash */
static void bin_mouth(struct gs_toplevel *t, int bin, double *tx, double *ty, double *tw) {
	struct gs_server *server = t->server;
	if (bin == 1) {
		*tx = server->ov_bin.x + OV_BIN_W / 2.0;
		*ty = server->ov_bin.y + OV_BIN_W * 0.4;
		*tw = OV_BIN_W * 0.5;
	} else {
		double cx, cy, size;
		trash_spot(server, toplevel_output(t), &cx, &cy, &size);
		*tx = cx;
		*ty = cy - size * 0.22;
		*tw = size * 0.45;
	}
}

static void bin_toplevel(struct gs_toplevel *t, int bin, bool bounce, double delay) {
	if (t == NULL || t->binned || !t->mapped) {
		return;
	}
	struct gs_server *server = t->server;
	double tx, ty, tw;
	bin_mouth(t, bin, &tx, &ty, &tw);
	struct gs_closing *c = t->minimized ? NULL : genie_start(t, tx, ty, tw, bounce, delay, false, 0);
	if (c == NULL) {
		close_toplevel(t);
		return;
	}
	c->bin = bin;
	double now = now_ms();
	double dur = c->anim.duration_ms;
	wlr_log(WLR_INFO, "into the bin (%s): %s", bin == 1 ? "Mission Control" : "Trash",
		t->xdg_toplevel->app_id ? t->xdg_toplevel->app_id : "?");
	/* the bin's lid opens (and it blushes red) while the window pours in, then shuts */
	double land = now + delay + dur;
	if (bin == 1) {
		if (server->ov_bin_close_at < now) {
			server->ov_bin_open_at = now + delay + (bounce ? anim_ms(BOUNCE_MS) : 0);
		}
		server->ov_bin_close_at = fmax(server->ov_bin_close_at, land + 80);
	} else {
		char call[64];
		snprintf(call, sizeof(call), "shell trashGulp %d", (int)(delay + dur + 80));
		shell_ipc(call);
	}
	shell_ipc("shell haptic tick");
	t->binned = true;
	t->binned_at = now;
	if (t->in_overview) {
		t->in_overview = false;
		ov_chrome_destroy(t);
	}
	update_toplevel_visual(t, now);
	close_toplevel(t);
	if (server->bin_timer) {
		wl_event_source_timer_update(server->bin_timer, 3500);
	}
	schedule_frames(server);
}

/* ---- minimised windows live in the Dock as small pictures (macOS style), after the divider */

static void thumb_destroy(struct gs_toplevel *t) {
	if (t->thumb) {
		wlr_scene_node_destroy(&t->thumb->node);
		t->thumb = NULL;
		t->thumb_buf = NULL;
		t->thumb_src = NULL;
	}
}

/* Draw (or move) a minimised window's thumbnail into its Dock slot, with the app's icon on its corner */
static void thumb_update(struct gs_toplevel *t) {
	struct wlr_box r = t->dock_rect;
	bool show = t->minimized && t->mapped && !t->min_anim.active && r.width > 8 && r.height > 8 &&
		t->last_buffer && t->last_w > 0 && now_ms() >= t->thumb_after;
	if (!show) {
		thumb_destroy(t);
		return;
	}
	struct wlr_box *geo = content_geo(t);
	double gw = geo->width > 0 ? geo->width : t->last_w, gh = geo->height > 0 ? geo->height : t->last_h;
	double w = r.width * 0.96, h = w * gh / gw;
	if (h > r.height * 0.78) {
		h = r.height * 0.78;
		w = h * gw / gh;
	}
	int x = (int)lround(r.x + (r.width - w) / 2), y = (int)lround(r.y + (r.height - h) / 2);
	if (t->thumb == NULL) {
		t->thumb = wlr_scene_tree_create(t->server->layers.docked);
		struct wlr_scene_shadow *sh = wlr_scene_shadow_create(t->thumb, (int)w + 12, (int)h + 12, 6, 6,
			(float[4]){ 0, 0, 0, 0.35f });
		if (sh) {
			wlr_scene_node_set_position(&sh->node, -6, -4);
		}
		t->thumb_buf = wlr_scene_buffer_create(t->thumb, t->last_buffer);
		t->thumb_src = t->last_buffer;
		struct wlr_buffer *ib = gs_app_icon_render(t->xdg_toplevel->app_id, 22, 2.0f);
		if (ib) {
			struct wlr_scene_buffer *badge = wlr_scene_buffer_create(t->thumb, ib);
			wlr_buffer_drop(ib);
			if (badge) {
				wlr_scene_buffer_set_dest_size(badge, 22, 22);
				wlr_scene_node_set_position(&badge->node, (int)w - 15, (int)h - 15);
			}
		}
		wlr_log(WLR_INFO, "dock thumbnail: %s at %d,%d %dx%d", t->xdg_toplevel->app_id ? t->xdg_toplevel->app_id : "?",
			x, y, (int)w, (int)h);
	} else if (t->thumb_src != t->last_buffer && t->thumb_buf) {
		wlr_scene_buffer_set_buffer(t->thumb_buf, t->last_buffer);
		t->thumb_src = t->last_buffer;
	}
	if (t->thumb_buf) {
		double sc = (double)t->last_buffer->width / t->last_w;
		struct wlr_fbox src = { geo->x * sc, geo->y * sc, gw * sc, gh * sc };
		if (geo->width <= 0) {
			src = (struct wlr_fbox){ 0, 0, t->last_buffer->width, t->last_buffer->height };
		}
		wlr_scene_buffer_set_source_box(t->thumb_buf, &src);
		wlr_scene_buffer_set_dest_size(t->thumb_buf, (int)w, (int)h);
		wlr_scene_buffer_set_corner_radii(t->thumb_buf, corner_radii_all(5));
	}
	wlr_scene_node_set_position(&t->thumb->node, x, y);
	schedule_frames(t->server);
}

static void genie_done(struct gs_closing *c) {
	struct gs_toplevel *t = c->owner;
	if (t == NULL) {
		return;
	}
	if (c->kind == 2) { /* out of the Dock: now the real window */
		t->genie_hidden = false;
		update_toplevel_visual(t, now_ms());
	} else if (c->kind == 1) { /* landed in the Dock: its thumbnail takes over */
		t->thumb_after = 0;
		thumb_update(t);
	}
}

/* A window going away: genie pictures that would tell it they're done forget it */
static void genie_forget(struct gs_toplevel *t) {
	struct gs_closing *c;
	wl_list_for_each(c, &t->server->closing, link) {
		if (c->owner == t) {
			c->owner = NULL;
		}
	}
	t->genie_hidden = false;
	t->genie_open_pending = false;
	thumb_destroy(t);
}

/* Minimise: pour into the Dock, where the window stays as a thumbnail */
static bool minimize_genie(struct gs_toplevel *t) {
	double cx, cy, size, mx, my;
	trash_spot_ex(t->server, toplevel_output(t), &cx, &cy, &size, &mx, &my);
	struct gs_closing *c = genie_start(t, mx, my - size * 0.3, size * 0.9, t->server->min_bounce, 0, false, 1);
	if (c == NULL) {
		return false;
	}
	t->thumb_after = now_ms() + c->anim.duration_ms;
	return true;
}

/* Restore or open: pour out of a box in the Dock (or the icon tapped) into the window's place */
static bool open_genie(struct gs_toplevel *t, struct wlr_box from) {
	if (from.width <= 0 || t->last_buffer == NULL || frame_w(t) <= 0) {
		return false;
	}
	t->genie_hidden = false; /* measure where it will be */
	struct gs_closing *c = genie_start(t, from.x + from.width / 2.0, from.y + from.height * 0.35,
		from.width * 0.8, false, 0, true, 2);
	if (c == NULL) {
		return false;
	}
	t->genie_hidden = true;
	update_toplevel_visual(t, now_ms());
	return true;
}

/* An app that didn't close after all (it asked "Save changes?") comes back out of the bin */
static int bin_timer_tick(void *data) {
	struct gs_server *server = data;
	double now = now_ms();
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (t->genie_open_pending && now - t->genie_pending_at > 1000) {
			t->genie_open_pending = false;
			t->genie_hidden = false;
			gs_anim_start(&t->open, now, anim_ms(OPEN_MS));
			update_toplevel_visual(t, now);
		}
		if (t->binned && t->mapped && now - t->binned_at > 3000) {
			t->binned = false;
			gs_anim_start(&t->open, now, anim_ms(OPEN_MS));
			if (server->overview) {
				t->in_overview = true;
				ov_layout(server, true);
			}
			update_toplevel_visual(t, now);
		}
	}
	schedule_frames(server);
	return 0;
}

static void toplevel_unmap(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, unmap);
	struct gs_server *server = t->server;
	bool card = t->in_overview;
	t->in_overview = false;
	ov_chrome_destroy(t);
	genie_forget(t);
	if (server->edge_t == t) {
		server->edge_t = NULL;
	}
	if (server->title_tap == t) {
		server->title_tap = NULL;
	}
	if (server->ov_touch_card == t) {
		server->ov_touch_card = NULL;
	}
	forget_toplevel(server, t);
	if (!server->shutting_down && !t->binned) {
		start_close_animation(t);
	}
	t->binned = false;
	t->swipe_pull = 0;
	t->swipe_anim.active = false;
	ftl_destroy(t);
	t->min_anim.active = false;
	t->mapped = false;
	t->placed = false;
	t->minimized = false;
	t->activated = false;
	t->open.active = false;
	wlr_scene_node_set_enabled(&t->tree->node, false);
	if (t == server->grabbed) {
		server->cursor_mode = CURSOR_PASSTHROUGH;
		server->grabbed = NULL;
	}
	if (server->last_click_toplevel == t) {
		server->last_click_toplevel = NULL;
	}
	bool was_focused = server->seat->keyboard_state.focused_surface == t->xdg_toplevel->base->surface;
	wl_list_remove(&t->link);
	if (was_focused && !server->shutting_down) {
		wlr_seat_keyboard_clear_focus(server->seat);
		focus_toplevel(focused_toplevel(server));
	}
	if (card && server->overview) { /* closed some other way: the cards after it move up */
		ov_layout(server, true);
		ov_check_empty(server);
	}
}

static void toplevel_destroy(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, destroy);
	ftl_destroy(t);
	struct wl_listener *listeners[] = { &t->map, &t->unmap, &t->commit, &t->destroy, &t->set_title,
		&t->set_app_id,
		&t->request_move, &t->request_resize, &t->request_maximize, &t->request_minimize,
		&t->request_fullscreen };
	for (size_t i = 0; i < sizeof(listeners) / sizeof(listeners[0]); i++) {
		wl_list_remove(&listeners[i]->link);
	}
	if (t->last_buffer) {
		wlr_buffer_unlock(t->last_buffer);
	}
	/* the decoration object can outlive us by a moment (it is destroyed right after the
	 * toplevel): make sure it can't find this freed window through the xdg surface */
	t->xdg_toplevel->base->data = NULL;
	wlr_scene_node_destroy(&t->tree->node);
	if (t->tb.title_buffer) {
		wlr_buffer_drop(t->tb.title_buffer);
	}
	free(t);
}

/* Dragging a split-screen or zoomed window's title bar pulls it out to its own size under the
 * pointer. Only once the pointer really moves: a click or double-click mustn't un-zoom it. */
static void pull_out(struct gs_server *server, struct gs_toplevel *t) {
	double rel = (server->pull_x - t->tree->node.x) / (frame_w(t) > 0 ? frame_w(t) : 1);
	if (t->tiled) {
		t->tiled = false;
		t->tile_zone = GS_ZONE_NONE;
		request_frame_size(t, t->saved.width, t->saved.height);
	} else if (t->maximized) {
		set_maximized(t, false);
	}
	wlr_scene_node_set_position(&t->tree->node, (int)(server->cursor->x - rel * t->saved.width),
		(int)server->cursor->y - chrome->title_h / 2);
	server->grab_x = server->cursor->x - t->tree->node.x;
	server->grab_y = server->cursor->y - t->tree->node.y;
}

static void begin_interactive(struct gs_toplevel *t, enum gs_cursor_mode mode, uint32_t edges) {
	struct gs_server *server = t->server;
	server->pull_pending = mode == CURSOR_MOVE && (t->tiled || t->maximized);
	server->pull_x = server->cursor->x;
	server->pull_y = server->cursor->y;
	server->grabbed = t;
	server->cursor_mode = mode;
	if (mode == CURSOR_MOVE) {
		server->grab_x = server->cursor->x - t->tree->node.x;
		server->grab_y = server->cursor->y - t->tree->node.y;
	} else {
		struct wlr_box frame = { t->tree->node.x, t->tree->node.y, frame_w(t), frame_h(t) };
		double bx = frame.x + ((edges & WLR_EDGE_RIGHT) ? frame.width : 0);
		double by = frame.y + ((edges & WLR_EDGE_BOTTOM) ? frame.height : 0);
		server->grab_x = server->cursor->x - bx;
		server->grab_y = server->cursor->y - by;
		server->grab_frame = frame;
		server->resize_edges = edges;
	}
}

static void toplevel_request_move(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, request_move);
	begin_interactive(t, CURSOR_MOVE, 0);
}

static void toplevel_request_resize(struct wl_listener *listener, void *data) {
	struct wlr_xdg_toplevel_resize_event *event = data;
	struct gs_toplevel *t = wl_container_of(listener, t, request_resize);
	begin_interactive(t, CURSOR_RESIZE, event->edges);
}

static void toplevel_request_maximize(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, request_maximize);
	if (t->xdg_toplevel->base->initialized) {
		set_maximized(t, t->xdg_toplevel->requested.maximized);
		wlr_xdg_surface_schedule_configure(t->xdg_toplevel->base);
	}
}

static void toplevel_request_minimize(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, request_minimize);
	if (t->mapped && t->xdg_toplevel->requested.minimized) {
		minimize_toplevel(t);
	}
}

static void toplevel_request_fullscreen(struct wl_listener *listener, void *data) {
	struct gs_toplevel *t = wl_container_of(listener, t, request_fullscreen);
	if (t->xdg_toplevel->base->initialized) {
		set_fullscreen(t, t->xdg_toplevel->requested.fullscreen);
		t->fs_by_app = t->fullscreen;
		wlr_xdg_surface_schedule_configure(t->xdg_toplevel->base);
	}
}

static void server_new_xdg_toplevel(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_xdg_toplevel);
	struct wlr_xdg_toplevel *xdg_toplevel = data;
	struct gs_toplevel *t = calloc(1, sizeof(*t));
	t->server = server;
	t->ws = server->ws;
	t->xdg_toplevel = xdg_toplevel;
	t->tree = wlr_scene_tree_create(server->layers.toplevels);
	t->tree->node.data = t;
	wlr_scene_node_set_enabled(&t->tree->node, false);
	t->blur = wlr_scene_blur_create(t->tree, 0, 0);
	wlr_scene_blur_set_should_only_blur_bottom_layer(t->blur, true);
	t->shadow = wlr_scene_shadow_create(t->tree, 0, 0, CORNER_RADIUS, SHADOW_SIGMA,
		(float[4]){ 0.0f, 0.0f, 0.0f, 0.55f });
	t->xdg_tree = wlr_scene_xdg_surface_create(t->tree, xdg_toplevel->base);
	xdg_toplevel->base->data = t->xdg_tree;
	titlebar_create(t);
	wlr_scene_node_lower_to_bottom(&t->shadow->node);
	wlr_scene_node_lower_to_bottom(&t->blur->node);

	t->map.notify = toplevel_map;
	wl_signal_add(&xdg_toplevel->base->surface->events.map, &t->map);
	t->unmap.notify = toplevel_unmap;
	wl_signal_add(&xdg_toplevel->base->surface->events.unmap, &t->unmap);
	t->commit.notify = toplevel_commit;
	wl_signal_add(&xdg_toplevel->base->surface->events.commit, &t->commit);
	t->destroy.notify = toplevel_destroy;
	wl_signal_add(&xdg_toplevel->events.destroy, &t->destroy);
	t->set_title.notify = toplevel_set_title;
	wl_signal_add(&xdg_toplevel->events.set_title, &t->set_title);
	t->set_app_id.notify = toplevel_set_app_id;
	wl_signal_add(&xdg_toplevel->events.set_app_id, &t->set_app_id);
	t->request_move.notify = toplevel_request_move;
	wl_signal_add(&xdg_toplevel->events.request_move, &t->request_move);
	t->request_resize.notify = toplevel_request_resize;
	wl_signal_add(&xdg_toplevel->events.request_resize, &t->request_resize);
	t->request_maximize.notify = toplevel_request_maximize;
	wl_signal_add(&xdg_toplevel->events.request_maximize, &t->request_maximize);
	t->request_minimize.notify = toplevel_request_minimize;
	wl_signal_add(&xdg_toplevel->events.request_minimize, &t->request_minimize);
	t->request_fullscreen.notify = toplevel_request_fullscreen;
	wl_signal_add(&xdg_toplevel->events.request_fullscreen, &t->request_fullscreen);
}

/* A popup's parent can be unknown when it is created: layer-shell popups (menus of the shell,
 * key previews of the on-screen keyboard) get their parent right after. Resolve it at commit. */
static struct wlr_scene_tree *popup_parent_tree(struct wlr_xdg_popup *xdg_popup) {
	if (xdg_popup->parent == NULL) {
		return NULL;
	}
	struct wlr_xdg_surface *parent = wlr_xdg_surface_try_from_wlr_surface(xdg_popup->parent);
	if (parent != NULL) {
		return parent->data;
	}
	struct wlr_layer_surface_v1 *ls = wlr_layer_surface_v1_try_from_wlr_surface(xdg_popup->parent);
	return ls != NULL ? ls->data : NULL;
}

static void popup_commit(struct wl_listener *listener, void *data) {
	struct gs_popup *popup = wl_container_of(listener, popup, commit);
	struct wlr_xdg_surface *base = popup->xdg_popup->base;
	if (base->data == NULL) {
		struct wlr_scene_tree *tree = popup_parent_tree(popup->xdg_popup);
		if (tree != NULL) {
			base->data = wlr_scene_xdg_surface_create(tree, base);
		}
	}
	if (base->initial_commit) {
		wlr_xdg_surface_schedule_configure(base);
	}
}

static void popup_destroy(struct wl_listener *listener, void *data) {
	struct gs_popup *popup = wl_container_of(listener, popup, destroy);
	wl_list_remove(&popup->commit.link);
	wl_list_remove(&popup->destroy.link);
	free(popup);
}

static void server_new_xdg_popup(struct wl_listener *listener, void *data) {
	struct wlr_xdg_popup *xdg_popup = data;
	struct wlr_scene_tree *parent_tree = popup_parent_tree(xdg_popup);
	struct gs_popup *popup = calloc(1, sizeof(*popup));
	popup->xdg_popup = xdg_popup;
	xdg_popup->base->data = parent_tree ? wlr_scene_xdg_surface_create(parent_tree, xdg_popup->base) : NULL;
	popup->commit.notify = popup_commit;
	wl_signal_add(&xdg_popup->base->surface->events.commit, &popup->commit);
	popup->destroy.notify = popup_destroy;
	wl_signal_add(&xdg_popup->events.destroy, &popup->destroy);
}

/* ------------------------------------------------------------------ decorations */

static struct gs_toplevel *toplevel_from_xdg(struct wlr_xdg_toplevel *xdg_toplevel) {
	struct wlr_scene_tree *xdg_tree = xdg_toplevel->base->data;
	if (xdg_tree == NULL || xdg_tree->node.parent == NULL) {
		return NULL;
	}
	return xdg_tree->node.parent->node.data;
}

/* Gill(OS) draws the title bar (server-side) unless GOSAAB_CSD is set. The mode may only
 * be sent once the toplevel has made its initial commit. */
static void decoration_apply(struct gs_decoration *d) {
	if (!d->decoration->toplevel->base->initialized) {
		return;
	}
	bool csd = getenv("GOSAAB_CSD") != NULL;
	wlr_xdg_toplevel_decoration_v1_set_mode(d->decoration, csd ?
		WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE : WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}

static void decoration_request_mode(struct wl_listener *listener, void *data) {
	struct gs_decoration *d = wl_container_of(listener, d, request_mode);
	decoration_apply(d);
}

static void decoration_destroy(struct wl_listener *listener, void *data) {
	struct gs_decoration *d = wl_container_of(listener, d, destroy);
	struct gs_toplevel *t = toplevel_from_xdg(d->decoration->toplevel);
	if (t && t->decoration == d->decoration) {
		t->decoration = NULL;
		t->ssd = false;
		if (t->mapped) {
			refresh_toplevel(t);
		}
	}
	wl_list_remove(&d->request_mode.link);
	wl_list_remove(&d->destroy.link);
	free(d);
}

static void handle_new_decoration(struct wl_listener *listener, void *data) {
	struct wlr_xdg_toplevel_decoration_v1 *decoration = data;
	struct gs_decoration *d = calloc(1, sizeof(*d));
	d->decoration = decoration;
	struct gs_toplevel *t = toplevel_from_xdg(decoration->toplevel);
	if (t) {
		t->decoration = decoration;
	}
	d->request_mode.notify = decoration_request_mode;
	wl_signal_add(&decoration->events.request_mode, &d->request_mode);
	d->destroy.notify = decoration_destroy;
	wl_signal_add(&decoration->events.destroy, &d->destroy);
	decoration_apply(d);
}

/* ------------------------------------------------------------------ fade the whole screen in */

static void fade_in(struct gs_server *server) {
	if (getenv("GOSAAB_NO_FADE")) {
		wlr_scene_node_set_enabled(&server->fade_rect->node, false);
		return;
	}
	wlr_scene_node_set_enabled(&server->fade_rect->node, true);
	wlr_scene_node_raise_to_top(&server->fade_rect->node);
	gs_anim_start(&server->fade_anim, now_ms(), FADE_MS); /* not slowed down by tests */
	schedule_frames(server);
}

/* ------------------------------------------------------------------ lock screen */

struct gs_lock_surface {
	struct gs_server *server;
	struct wlr_session_lock_surface_v1 *lock_surface;
	struct wlr_scene_tree *tree;
	struct wl_listener map, destroy;
};

static void lock_surface_map(struct wl_listener *listener, void *data) {
	struct gs_lock_surface *ls = wl_container_of(listener, ls, map);
	focus_surface(ls->server, ls->lock_surface->surface);
	schedule_frames(ls->server);
}

static void lock_surface_destroy(struct wl_listener *listener, void *data) {
	struct gs_lock_surface *ls = wl_container_of(listener, ls, destroy);
	wl_list_remove(&ls->map.link);
	wl_list_remove(&ls->destroy.link);
	free(ls);
}

static void lock_new_surface(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, lock_new_surface);
	struct wlr_session_lock_surface_v1 *lock_surface = data;
	struct gs_lock_surface *ls = calloc(1, sizeof(*ls));
	ls->server = server;
	ls->lock_surface = lock_surface;
	ls->tree = wlr_scene_subsurface_tree_create(server->lock_tree, lock_surface->surface);
	struct wlr_box box;
	wlr_output_layout_get_box(server->output_layout, lock_surface->output, &box);
	wlr_scene_node_set_position(&ls->tree->node, box.x, box.y);
	wlr_session_lock_surface_v1_configure(lock_surface, box.width, box.height);
	ls->map.notify = lock_surface_map;
	wl_signal_add(&lock_surface->surface->events.map, &ls->map);
	ls->destroy.notify = lock_surface_destroy;
	wl_signal_add(&lock_surface->events.destroy, &ls->destroy);
}

static void lock_release(struct gs_server *server) {
	wl_list_remove(&server->lock_new_surface.link);
	wl_list_remove(&server->lock_unlock.link);
	wl_list_remove(&server->lock_destroy.link);
	server->lock = NULL;
}

static void lock_unlock(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, lock_unlock);
	lock_release(server);
	server->locked = false;
	wlr_scene_node_set_enabled(&server->lock_tree->node, false);
	fade_in(server); /* the desktop fades in from dark, like unlocking a Mac */
	wlr_seat_keyboard_clear_focus(server->seat);
	struct gs_toplevel *t = focused_toplevel(server);
	if (t) {
		focus_surface(server, t->xdg_toplevel->base->surface);
	}
	schedule_frames(server);
}

/* The lock screen app quit without unlocking: stay locked (blank) until a new one locks. */
static void lock_destroy(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, lock_destroy);
	lock_release(server);
}

static void handle_new_lock(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_lock);
	struct wlr_session_lock_v1 *lock = data;
	if (server->lock != NULL) {
		wlr_session_lock_v1_destroy(lock); /* already locked by someone else */
		return;
	}
	overview_set(server, false, NULL);
	server->lock = lock;
	server->locked = true;
	struct wlr_box full = layout_area(server);
	wlr_scene_rect_set_size(server->lock_bg, full.width, full.height);
	wlr_scene_node_set_position(&server->lock_bg->node, full.x, full.y);
	wlr_scene_node_set_enabled(&server->lock_tree->node, true);
	wlr_scene_node_raise_to_top(&server->lock_tree->node);
	wlr_seat_keyboard_clear_focus(server->seat);
	wlr_seat_pointer_clear_focus(server->seat);
	server->lock_new_surface.notify = lock_new_surface;
	wl_signal_add(&lock->events.new_surface, &server->lock_new_surface);
	server->lock_unlock.notify = lock_unlock;
	wl_signal_add(&lock->events.unlock, &server->lock_unlock);
	server->lock_destroy.notify = lock_destroy;
	wl_signal_add(&lock->events.destroy, &server->lock_destroy);
	wlr_session_lock_v1_send_locked(lock);
	schedule_frames(server);
}

/* ------------------------------------------------------------------ pointer lock for games */

struct gs_constraint {
	struct gs_server *server;
	struct wlr_pointer_constraint_v1 *constraint;
	struct wl_listener destroy;
};

static void check_constraint(struct gs_server *server, struct wlr_surface *surface) {
	struct wlr_pointer_constraint_v1 *c = surface ?
		wlr_pointer_constraints_v1_constraint_for_surface(server->pointer_constraints, surface, server->seat) : NULL;
	if (c == server->active_constraint) {
		return;
	}
	if (server->active_constraint) {
		wlr_pointer_constraint_v1_send_deactivated(server->active_constraint);
	}
	server->active_constraint = c;
	if (c) {
		wlr_pointer_constraint_v1_send_activated(c);
	}
}

static void constraint_destroy(struct wl_listener *listener, void *data) {
	struct gs_constraint *gc = wl_container_of(listener, gc, destroy);
	if (gc->server->active_constraint == gc->constraint) {
		gc->server->active_constraint = NULL;
	}
	wl_list_remove(&gc->destroy.link);
	free(gc);
}

static void handle_new_constraint(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_constraint);
	struct wlr_pointer_constraint_v1 *constraint = data;
	struct gs_constraint *gc = calloc(1, sizeof(*gc));
	gc->server = server;
	gc->constraint = constraint;
	gc->destroy.notify = constraint_destroy;
	wl_signal_add(&constraint->events.destroy, &gc->destroy);
	if (server->seat->pointer_state.focused_surface == constraint->surface) {
		check_constraint(server, constraint->surface);
	}
}

static void handle_request_activate(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, request_activate);
	struct wlr_xdg_activation_v1_request_activate_event *event = data;
	struct wlr_xdg_toplevel *xdg = wlr_xdg_toplevel_try_from_wlr_surface(event->surface);
	struct gs_toplevel *t = xdg ? toplevel_from_xdg(xdg) : NULL;
	if (t && t->mapped && !server->locked) {
		focus_toplevel(t);
	}
}

/* ------------------------------------------------------------------ idle */

struct gs_inhibitor {
	struct gs_server *server;
	struct wl_listener destroy;
};

static void inhibitor_destroy(struct wl_listener *listener, void *data) {
	struct gs_inhibitor *in = wl_container_of(listener, in, destroy);
	struct gs_server *server = in->server;
	server->inhibitors--;
	wlr_idle_notifier_v1_set_inhibited(server->idle_notifier, server->inhibitors > 0);
	wl_list_remove(&in->destroy.link);
	free(in);
}

static void handle_new_inhibitor(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_inhibitor);
	struct wlr_idle_inhibitor_v1 *inhibitor = data;
	struct gs_inhibitor *in = calloc(1, sizeof(*in));
	in->server = server;
	in->destroy.notify = inhibitor_destroy;
	wl_signal_add(&inhibitor->events.destroy, &in->destroy);
	server->inhibitors++;
	wlr_idle_notifier_v1_set_inhibited(server->idle_notifier, true);
}

static void user_activity(struct gs_server *server) {
	wlr_idle_notifier_v1_notify_activity(server->idle_notifier, server->seat);
}

/* ------------------------------------------------------------------ input */

static pid_t spawn(const char *cmd) {
	if (cmd == NULL || cmd[0] == '\0') {
		return -1;
	}
	pid_t pid = fork();
	if (pid == 0) {
		/* apps must not inherit our signal setup: the event loop blocks signals and we ignore
		 * SIGCHLD, and both survive exec (apps would then fail to wait for their own children) */
		sigset_t all;
		sigemptyset(&all);
		sigprocmask(SIG_SETMASK, &all, NULL);
		signal(SIGCHLD, SIG_DFL);
		signal(SIGPIPE, SIG_DFL);
		signal(SIGSEGV, SIG_DFL);
		signal(SIGABRT, SIG_DFL);
		setsid();
		execl("/bin/sh", "/bin/sh", "-c", cmd, (void *)NULL);
		_exit(127);
	}
	return pid;
}

static void close_toplevel(struct gs_toplevel *t) {
	if (t) {
		wlr_xdg_toplevel_send_close(t->xdg_toplevel);
	}
}

/* Ask the Gill(OS) shell (Quickshell) to do something, e.g. "spotlight toggle" */
static void shell_ipc(const char *call) {
	const char *ipc = getenv("GOSAAB_SHELL_IPC");
	char cmd[512];
	snprintf(cmd, sizeof(cmd), "%s %s", ipc ? ipc : "qs -c gill-osaab ipc call", call);
	spawn(cmd);
}

/* ------------------------------------------------------------------ traffic lights: hover, tooltips, layout menu */

#define HOVER_TIP_MS 900  /* red/yellow: a tooltip says what the button does */
#define HOVER_MENU_MS 550 /* green: the layout menu opens, like macOS Sequoia */

static void tooltip_hide(struct gs_server *server) {
	if (server->tip_tree) {
		wlr_scene_node_set_enabled(&server->tip_tree->node, false);
	}
}

static void tooltip_show(struct gs_server *server, struct gs_toplevel *t, int part) {
	const char *text = part == GS_PART_CLOSE ? "Close" : part == GS_PART_MINIMIZE ? "Minimise" :
		t->fullscreen ? "Exit Full Screen" : "Enter Full Screen";
	if (server->tip_tree == NULL) {
		server->tip_tree = wlr_scene_tree_create(server->layers.overlay);
		server->tip_bg = wlr_scene_rect_create(server->tip_tree, 0, 0,
			(float[4]){ 0.15f * 0.94f, 0.15f * 0.94f, 0.17f * 0.94f, 0.94f });
	}
	if (server->tip_text) {
		wlr_scene_node_destroy(&server->tip_text->node);
		server->tip_text = NULL;
	}
	if (server->tip_buffer) {
		wlr_buffer_drop(server->tip_buffer);
		server->tip_buffer = NULL;
	}
	int tw = 0, th = 0;
	server->tip_buffer = gs_text_render(text, "Inter 10", COLOR_TEXT_ACTIVE, 240, 2.0f, &tw, &th);
	if (server->tip_buffer == NULL) {
		return;
	}
	server->tip_text = wlr_scene_buffer_create(server->tip_tree, server->tip_buffer);
	wlr_scene_buffer_set_dest_size(server->tip_text, tw, th);
	int bw = tw + 16, bh = th + 8;
	wlr_scene_rect_set_size(server->tip_bg, bw, bh);
	wlr_scene_rect_set_corner_radii(server->tip_bg, corner_radii_all(6));
	wlr_scene_node_set_position(&server->tip_text->node, 8, 4);
	int fw = frame_w(t);
	int i = part - GS_PART_CLOSE;
	struct wlr_box full = full_area_of(server, toplevel_output(t));
	int x = t->tree->node.x + gs_button_cx(chrome, fw, i) - bw / 2;
	int y = t->tree->node.y + chrome->title_h + 4;
	if (x + bw > full.x + full.width - 4) {
		x = full.x + full.width - 4 - bw;
	}
	if (x < full.x + 4) {
		x = full.x + 4;
	}
	wlr_scene_node_set_position(&server->tip_tree->node, x, y);
	wlr_scene_node_raise_to_top(&server->tip_tree->node);
	wlr_scene_node_set_enabled(&server->tip_tree->node, true);
	schedule_frames(server);
}

/* ---- the green button's layout menu: halves, quarters, thirds, fill and arrange, full screen */
enum { MI_ZONE, MI_ARRANGE, MI_FULLSCREEN };
struct gs_menu_item {
	int kind, arg;
	struct wlr_box box; /* layout coords */
	struct wlr_scene_rect *bg;
};
#define MENU_MAX 20
static struct gs_menu_item menu_items[MENU_MAX];
static int menu_n;

static const float MENU_ITEM_BG[4] = { 0.10f, 0.10f, 0.10f, 0.10f };
static const float MENU_ITEM_HOVER[4] = { 0.24f, 0.24f, 0.24f, 0.24f };
static const float MENU_ACCENT[4] = { 0.039f, 0.518f, 1.0f, 1.0f }; /* #0a84ff */

/* the windows "Fill & Arrange" places: this one plus the next ones on the same screen */
static const int arrange_zones[5][4] = {
	{ 0 }, { GS_ZONE_FILL }, { GS_ZONE_LEFT, GS_ZONE_RIGHT },
	{ GS_ZONE_LEFT, GS_ZONE_TR, GS_ZONE_BR }, { GS_ZONE_TL, GS_ZONE_TR, GS_ZONE_BL, GS_ZONE_BR },
};

static void menu_close(struct gs_server *server) {
	if (server->menu_tree) {
		wlr_scene_node_destroy(&server->menu_tree->node);
		server->menu_tree = NULL;
		schedule_frames(server);
	}
	server->menu_t = NULL;
	server->menu_hover = -1;
	menu_n = 0;
}

static void menu_text(struct wlr_scene_tree *tree, const char *text, const char *font, const float color[4],
		int x, int y) {
	int tw = 0, th = 0;
	struct wlr_buffer *b = gs_text_render(text, font, color, 400, 2.0f, &tw, &th);
	if (b == NULL) {
		return;
	}
	struct wlr_scene_buffer *sb = wlr_scene_buffer_create(tree, b);
	wlr_buffer_drop(b); /* the scene buffer keeps it */
	if (sb) {
		wlr_scene_buffer_set_dest_size(sb, tw, th);
		wlr_scene_node_set_position(&sb->node, x, y);
	}
}

/* Windows 11 snap layouts: each picture is a screen split into zones; click the zone the window should
 * fill (the zone under the pointer lights up in blue). Click the green button itself for full screen. */
static const int snap_layouts[6][4] = {
	{ GS_ZONE_LEFT, GS_ZONE_RIGHT, -1 },                        /* 50 | 50 */
	{ GS_ZONE_LEFT23, GS_ZONE_RIGHT3, -1 },                     /* 66 | 33 */
	{ GS_ZONE_LEFT3, GS_ZONE_CENTRE3, GS_ZONE_RIGHT3, -1 },     /* 33 | 33 | 33 */
	{ GS_ZONE_LEFT, GS_ZONE_TR, GS_ZONE_BR, -1 },               /* 50 | 25/25 */
	{ GS_ZONE_TL, GS_ZONE_TR, GS_ZONE_BL, GS_ZONE_BR },         /* quarters */
	{ GS_ZONE_LEFT4, GS_ZONE_CENTRE2, GS_ZONE_RIGHT4, -1 },     /* 25 | 50 | 25 */
};
static const float SNAP_ZONE[4] = { 0.55f * 0.5f, 0.55f * 0.5f, 0.57f * 0.5f, 0.5f };
static const float SNAP_TILE[4] = { 0.06f, 0.06f, 0.06f, 0.06f };

static void menu_open(struct gs_server *server, struct gs_toplevel *t) {
	menu_close(server);
	tooltip_hide(server);
	if (t == NULL || !t->mapped) {
		return;
	}
	bool big = server->touch_big;
	int iw = big ? 104 : 86, ih = big ? 66 : 54, gap = big ? 12 : 9, pad = big ? 14 : 12;
	int label_h = big ? 26 : 22, fs_h = big ? 44 : 32;
	const char *label_font = big ? "Inter Semi-Bold 11" : "Inter Semi-Bold 9";
	const char *item_font = big ? "Inter 13" : "Inter 11";
	int w = pad * 2 + iw * 3 + gap * 2;
	int h = pad + label_h + (ih + gap) * 2 + 6 + fs_h + pad - 4;
	int fw = frame_w(t);
	int gx = t->tree->node.x + gs_button_cx(chrome, fw, 2);
	int gy = t->tree->node.y + chrome->title_h / 2;
	server->menu_anchor = (struct wlr_box){ gx - chrome->d / 2 - chrome->gap / 2, gy - chrome->d / 2 - 4,
		chrome->d + chrome->gap, chrome->d + 8 };
	struct wlr_box full = full_area_of(server, toplevel_output(t));
	int x = gx - w / 2, y = t->tree->node.y + chrome->title_h + 2;
	if (x + w > full.x + full.width - 6) {
		x = full.x + full.width - 6 - w;
	}
	if (x < full.x + 6) {
		x = full.x + 6;
	}
	if (y + h > full.y + full.height - 6) {
		y = full.y + full.height - 6 - h;
	}
	server->menu_box = (struct wlr_box){ x, y, w, h };
	server->menu_t = t;
	server->menu_hover = -1;
	server->menu_tree = wlr_scene_tree_create(server->layers.overlay);
	wlr_scene_node_set_position(&server->menu_tree->node, x, y);
	/* Liquid Glass panel: blurred desktop behind, dark tint, rounded */
	struct wlr_scene_blur *blur = wlr_scene_blur_create(server->menu_tree, w, h);
	wlr_scene_blur_set_corner_radii(blur, corner_radii_all(14));
	struct wlr_scene_rect *bg = wlr_scene_rect_create(server->menu_tree, w, h,
		(float[4]){ 0.11f * 0.82f, 0.11f * 0.82f, 0.13f * 0.82f, 0.82f });
	wlr_scene_rect_set_corner_radii(bg, corner_radii_all(14));
	static const float label_color[4] = { 0.62f, 0.62f, 0.66f, 1.0f };
	int cy = pad;
	menu_text(server->menu_tree, "Snap layouts", label_font, label_color, pad + 2, cy);
	cy += label_h;
	for (int l = 0; l < 6; l++) {
		int tx = pad + (l % 3) * (iw + gap), ty = cy + (l / 3) * (ih + gap);
		struct wlr_scene_rect *tile = wlr_scene_rect_create(server->menu_tree, iw, ih, SNAP_TILE);
		wlr_scene_rect_set_corner_radii(tile, corner_radii_all(8));
		wlr_scene_node_set_position(&tile->node, tx, ty);
		for (int z = 0; z < 4 && snap_layouts[l][z] >= 0 && menu_n < MENU_MAX; z++) {
			int b[4];
			gs_zone_box(snap_layouts[l][z], tx + 5, ty + 5, iw - 10, ih - 10, 3, b);
			struct gs_menu_item *it = &menu_items[menu_n++];
			it->kind = MI_ZONE;
			it->arg = snap_layouts[l][z];
			it->box = (struct wlr_box){ x + b[0], y + b[1], b[2], b[3] };
			it->bg = wlr_scene_rect_create(server->menu_tree, b[2], b[3], SNAP_ZONE);
			wlr_scene_rect_set_corner_radii(it->bg, corner_radii_all(4));
			wlr_scene_node_set_position(&it->bg->node, b[0], b[1]);
		}
	}
	cy += (ih + gap) * 2 + 2;
	struct wlr_scene_rect *line = wlr_scene_rect_create(server->menu_tree, w - pad * 2, 1,
		(float[4]){ 0.14f, 0.14f, 0.14f, 0.14f });
	wlr_scene_node_set_position(&line->node, pad, cy - 4);
	if (menu_n < MENU_MAX) {
		struct gs_menu_item *it = &menu_items[menu_n++];
		it->kind = MI_FULLSCREEN;
		it->arg = 0;
		it->box = (struct wlr_box){ x + pad - 4, y + cy, w - pad * 2 + 8, fs_h };
		it->bg = wlr_scene_rect_create(server->menu_tree, it->box.width, fs_h, (float[4]){ 0, 0, 0, 0 });
		wlr_scene_rect_set_corner_radii(it->bg, corner_radii_all(8));
		wlr_scene_node_set_position(&it->bg->node, pad - 4, cy);
		menu_text(server->menu_tree, t->fullscreen ? "Exit Full Screen" : "Full Screen", item_font,
			COLOR_TEXT_ACTIVE, pad + 6, cy + (big ? 11 : 8));
	}
	schedule_frames(server);
}

static int menu_item_at(struct gs_server *server, double lx, double ly) {
	for (int i = 0; i < menu_n; i++) {
		if (wlr_box_contains_point(&menu_items[i].box, lx, ly)) {
			return i;
		}
	}
	return -1;
}

static void menu_set_hover(struct gs_server *server, int idx) {
	if (idx == server->menu_hover) {
		return;
	}
	for (int i = 0; i < menu_n; i++) {
		bool on = i == idx;
		if (menu_items[i].kind == MI_FULLSCREEN) {
			wlr_scene_rect_set_color(menu_items[i].bg, on ? MENU_ACCENT : (float[4]){ 0, 0, 0, 0 });
		} else if (menu_items[i].kind == MI_ZONE) {
			wlr_scene_rect_set_color(menu_items[i].bg, on ? MENU_ACCENT : SNAP_ZONE); /* the zone lights up */
		} else {
			wlr_scene_rect_set_color(menu_items[i].bg, on ? MENU_ITEM_HOVER : MENU_ITEM_BG);
		}
	}
	server->menu_hover = idx;
	schedule_frames(server);
}

static bool box_contains_grown(const struct wlr_box *b, int grow, double x, double y) {
	return x >= b->x - grow && y >= b->y - grow && x < b->x + b->width + grow && y < b->y + b->height + grow;
}

/* Pointer moved while the menu is open: highlight the item under it; leaving the menu (and the
 * green button) closes it. Returns true when the pointer is over the menu. */
static bool menu_motion(struct gs_server *server, double lx, double ly) {
	if (server->menu_t == NULL) {
		return false;
	}
	if (box_contains_grown(&server->menu_box, 0, lx, ly)) {
		menu_set_hover(server, menu_item_at(server, lx, ly));
		return true;
	}
	menu_set_hover(server, -1);
	/* a little slack around the menu and the button, and the gap between them, so a shaky hand
	 * on the way down doesn't close it */
	bool bridge = lx >= server->menu_anchor.x - 10 && lx < server->menu_anchor.x + server->menu_anchor.width + 10 &&
		ly >= server->menu_anchor.y && ly < server->menu_box.y + 4;
	if (!server->pressing_touch && !box_contains_grown(&server->menu_box, 14, lx, ly) &&
			!box_contains_grown(&server->menu_anchor, 6, lx, ly) && !bridge) {
		menu_close(server);
	}
	return false;
}

static void arrange_windows(struct gs_server *server, struct gs_toplevel *t, int n) {
	struct gs_toplevel *list[4] = { t };
	int count = 1;
	struct gs_output *out = toplevel_output(t);
	struct gs_toplevel *o;
	wl_list_for_each(o, &server->toplevels, link) {
		if (count >= n) {
			break;
		}
		if (o != t && o->mapped && !o->minimized && o->ws == server->ws && toplevel_output(o) == out) {
			list[count++] = o;
		}
	}
	for (int i = 0; i < count; i++) {
		tile_toplevel(list[i], count == 1 ? GS_ZONE_FILL : arrange_zones[count][i]);
	}
	focus_toplevel(t);
}

static void menu_activate(struct gs_server *server, int idx) {
	struct gs_toplevel *t = server->menu_t;
	if (t == NULL || idx < 0 || idx >= menu_n) {
		return;
	}
	struct gs_menu_item it = menu_items[idx];
	menu_close(server);
	switch (it.kind) {
	case MI_ZONE:
		tile_toplevel(t, it.arg);
		break;
	case MI_ARRANGE:
		arrange_windows(server, t, it.arg);
		break;
	case MI_FULLSCREEN:
		set_fullscreen(t, !t->fullscreen);
		break;
	}
}

/* A press (mouse or finger) while the menu is open. Returns true if the menu took it. */
static bool menu_press(struct gs_server *server, double lx, double ly) {
	if (server->menu_t == NULL) {
		return false;
	}
	int idx = menu_item_at(server, lx, ly);
	if (idx >= 0) {
		menu_activate(server, idx);
		return true;
	}
	if (box_contains_grown(&server->menu_box, 0, lx, ly)) {
		return true;
	}
	menu_close(server);
	return false;
}

/* The pointer is over a window's traffic lights (or left them). */
static void hover_set(struct gs_server *server, struct gs_toplevel *t, int part) {
	if (t == server->hover_t && part == server->hover_part) {
		return;
	}
	struct gs_toplevel *old = server->hover_t;
	server->hover_t = t;
	server->hover_part = part;
	tooltip_hide(server);
	if (old && old != t && old->mapped) {
		refresh_toplevel(old);
	}
	if (t) {
		refresh_toplevel(t);
	}
	if (server->hover_timer) {
		wl_event_source_timer_update(server->hover_timer,
			t && part ? (part == GS_PART_ZOOM ? HOVER_MENU_MS : HOVER_TIP_MS) : 0);
	}
	schedule_frames(server);
}

static int hover_tick(void *data) {
	struct gs_server *server = data;
	struct gs_toplevel *t = server->hover_t;
	if (t == NULL || !t->mapped || server->menu_t || server->cursor_mode != CURSOR_PASSTHROUGH) {
		return 0;
	}
	if (server->hover_part == GS_PART_ZOOM) {
		menu_open(server, t);
	} else if (server->hover_part) {
		tooltip_show(server, t, server->hover_part);
	}
	return 0;
}

/* A window is going away: drop every pointer to it. */
static void forget_toplevel(struct gs_server *server, struct gs_toplevel *t) {
	if (server->hover_t == t) {
		server->hover_t = NULL;
		server->hover_part = 0;
		tooltip_hide(server);
	}
	if (server->menu_t == t) {
		menu_close(server);
	}
}

/* Full screen, like macOS: move the pointer to the top of the screen and the title bar (with
 * the buttons to leave full screen) slides over the app; move away and it hides again. */
static void reveal_update(struct gs_server *server) {
	struct gs_toplevel *f = focused_toplevel(server), *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (t->reveal && (t != f || !t->fullscreen)) {
			t->reveal = false;
			refresh_toplevel(t);
		}
	}
	if (f == NULL || !f->fullscreen || !f->ssd || server->active_constraint || server->overview) {
		return;
	}
	struct wlr_box full = full_area_of(server, toplevel_output(f));
	double x = server->cursor->x, y = server->cursor->y - full.y;
	bool on_screen = x >= full.x && x < full.x + full.width;
	bool want = f->reveal ? (on_screen && y < chrome->title_h + 30) || server->menu_t == f : on_screen && y <= 2;
	if (want != f->reveal) {
		f->reveal = want;
		refresh_toplevel(f);
		schedule_frames(server);
	}
}

/* ------------------------------------------------------------------ touch mode */

/* Settings > Device > Touch: how long title bars stay big after a touch (input.conf
 * touch_buttons=5|10|20|30|always). Returns minutes, 0 for always. */
/* Settings > Appearance > On-screen keyboard: 0 automatic (after a tap, not while typing on a real
 * keyboard), 1 whenever a text box is selected, 2 never by itself (Control Centre still opens it) */
enum { OSK_AUTO, OSK_ALWAYS, OSK_OFF };
static int osk_setting(void) {
	const char *home = getenv("HOME");
	char path[512], line[128];
	snprintf(path, sizeof(path), "%s/.config/gill-osaab/input.conf", home ? home : "/");
	int mode = OSK_AUTO;
	FILE *f = fopen(path, "r");
	if (f) {
		while (fgets(line, sizeof(line), f)) {
			if (strncmp(line, "osk=", 4) == 0) {
				mode = strncmp(line + 4, "always", 6) == 0 ? OSK_ALWAYS : strncmp(line + 4, "off", 3) == 0 ? OSK_OFF : OSK_AUTO;
			}
		}
		fclose(f);
	}
	return mode;
}

static int touch_setting_minutes(void) {
	const char *home = getenv("HOME");
	char path[512], line[128];
	snprintf(path, sizeof(path), "%s/.config/gill-osaab/input.conf", home ? home : "/");
	int minutes = 10;
	FILE *f = fopen(path, "r");
	if (f) {
		while (fgets(line, sizeof(line), f)) {
			if (strncmp(line, "touch_buttons=", 14) == 0) {
				minutes = strncmp(line + 14, "always", 6) == 0 ? 0 : atoi(line + 14);
				if (minutes < 0 || minutes > 240) {
					minutes = 10;
				}
			}
		}
		fclose(f);
	}
	return minutes;
}

/* Switch every title bar between the Mac look and the big touch look. Windows that fill the
 * screen or a zone keep filling it exactly (the app is asked for its new size). */
static void chrome_set(struct gs_server *server, bool big) {
	if (server->touch_big == big) {
		return;
	}
	server->touch_big = big;
	chrome = big ? &GS_CHROME_TOUCH : &GS_CHROME_MAC;
	menu_close(server);
	tooltip_hide(server);
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (!t->mapped) {
			continue;
		}
		if (t->maximized) {
			struct wlr_box a = usable_area_of(server, toplevel_output(t));
			request_frame_size(t, a.width, a.height);
		} else if (t->tiled) {
			struct wlr_box b = snap_box(server, toplevel_output(t), t->tile_zone);
			request_frame_size(t, b.width, b.height);
		}
		if (t->ssd) {
			titlebar_render_title(t);
		}
		refresh_toplevel(t);
	}
	schedule_frames(server);
}

static int touch_timer_tick(void *data) {
	struct gs_server *server = data;
	if (server->touch_minutes > 0) {
		chrome_set(server, false);
	}
	return 0;
}

static void touch_activity(struct gs_server *server) {
	server->last_touch_ms = now_ms();
	chrome_set(server, true);
	if (server->touch_minutes > 0 && server->touch_timer) {
		wl_event_source_timer_update(server->touch_timer, server->touch_minutes * 60000);
	}
}

static void touch_settings_load(struct gs_server *server) {
	server->touch_minutes = touch_setting_minutes();
	if (server->touch_minutes == 0) {
		chrome_set(server, true);
	} else if (server->touch_big && server->touch_timer) {
		wl_event_source_timer_update(server->touch_timer, server->touch_minutes * 60000);
	}
}

/* ------------------------------------------------------------------ on-screen keyboard */

#define OSK_CMD "wvkbd-mobintl -L 300 -H 260 -R 12 --bg 1c1c1ed9 --fg 48484af2 --fg-sp 2c2c2ef2 " \
	"--press 0a84ffff --press-sp 0a84ffff --text ffffffff --text-sp ffffffff --fn 'Inter 18'"

/* Like Windows' touch keyboard: it pops up only when a text box is *tapped* on the touch screen (an
 * app focusing a box by itself, or a click with the mouse, never shows it), and not at all while a
 * real keyboard is being typed on (letters typed in the last 30 minutes). */
#define OSK_TAP_MS 1500
#define OSK_TYPED_MS (30 * 60 * 1000)
static void osk_show(struct gs_server *server) {
	double now = now_ms();
	int mode = osk_setting();
	if (mode == OSK_OFF || getenv("GOSAAB_NO_OSK")) {
		return;
	}
	if (mode == OSK_ALWAYS) {
		server->osk_auto_shown = true;
		spawn("pkill --signal USR2 -x wvkbd-mobintl || exec " OSK_CMD);
		return;
	}
	if (!server->has_touch || server->last_touch_ms <= 0 || now - server->last_touch_ms > OSK_TAP_MS ||
			(server->last_key_ms > 0 && now - server->last_key_ms < OSK_TYPED_MS) || getenv("GOSAAB_NO_OSK")) {
		return;
	}
	server->osk_auto_shown = true;
	spawn("pkill --signal USR2 -x wvkbd-mobintl || exec " OSK_CMD);
}

static void osk_hide(struct gs_server *server) {
	if (!server->osk_auto_shown) {
		return;
	}
	server->osk_auto_shown = false;
	spawn("pkill --signal USR1 -x wvkbd-mobintl");
}

static void text_input_enable(struct wl_listener *listener, void *data) {
	struct gs_text_input *ti = wl_container_of(listener, ti, enable);
	osk_show(ti->server);
}

static void text_input_disable(struct wl_listener *listener, void *data) {
	struct gs_text_input *ti = wl_container_of(listener, ti, disable);
	osk_hide(ti->server);
}

static void text_input_destroy(struct wl_listener *listener, void *data) {
	struct gs_text_input *ti = wl_container_of(listener, ti, destroy);
	if (ti->input->current_enabled) {
		osk_hide(ti->server);
	}
	wl_list_remove(&ti->enable.link);
	wl_list_remove(&ti->disable.link);
	wl_list_remove(&ti->destroy.link);
	wl_list_remove(&ti->link);
	free(ti);
}

/* Tell each app's text inputs whether that app has the keyboard */
static void text_inputs_focus(struct gs_server *server, struct wlr_surface *surface) {
	struct wl_client *client = surface ? wl_resource_get_client(surface->resource) : NULL;
	struct gs_text_input *ti;
	wl_list_for_each(ti, &server->text_inputs, link) {
		struct wlr_text_input_v3 *in = ti->input;
		if (in->focused_surface && in->focused_surface != surface) {
			wlr_text_input_v3_send_leave(in);
		}
		if (surface && in->focused_surface != surface && wl_resource_get_client(in->resource) == client) {
			wlr_text_input_v3_send_enter(in, surface);
		}
	}
	if (surface == NULL) {
		osk_hide(server);
	}
}

static void handle_new_text_input(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_text_input);
	struct wlr_text_input_v3 *in = data;
	if (in->seat != server->seat) {
		return;
	}
	struct gs_text_input *ti = calloc(1, sizeof(*ti));
	ti->server = server;
	ti->input = in;
	ti->enable.notify = text_input_enable;
	wl_signal_add(&in->events.enable, &ti->enable);
	ti->disable.notify = text_input_disable;
	wl_signal_add(&in->events.disable, &ti->disable);
	ti->destroy.notify = text_input_destroy;
	wl_signal_add(&in->events.destroy, &ti->destroy);
	wl_list_insert(&server->text_inputs, &ti->link);
	struct wlr_surface *focused = server->seat->keyboard_state.focused_surface;
	if (focused && wl_resource_get_client(focused->resource) == wl_resource_get_client(in->resource)) {
		wlr_text_input_v3_send_enter(in, focused);
	}
}

static bool handle_keybinding(struct gs_server *server, uint32_t mods, xkb_keysym_t sym) {
	if (server->locked) {
		return false; /* every key goes to the lock screen */
	}
	bool super = mods & WLR_MODIFIER_LOGO;
	bool alt = mods & WLR_MODIFIER_ALT;
	if ((super || alt) && sym == XKB_KEY_Tab) {
		if (getenv("GOSAAB_NO_SHELL")) {
			focus_next_toplevel(server);
		} else { /* the shell shows the app switcher; letting go of Alt/Super picks the app */
			shell_ipc((mods & WLR_MODIFIER_SHIFT) ? "switcher previous" : "switcher next");
			server->switching = true;
		}
		return true;
	}
	if (server->menu_t && sym == XKB_KEY_Escape) {
		menu_close(server);
		return true;
	}
	if (sym == XKB_KEY_Escape && !super) { /* Esc leaves full screen that Gill(OS) made (green button, tap) */
		struct gs_toplevel *t = focused_toplevel(server);
		if (t && t->fullscreen && !t->fs_by_app) {
			set_fullscreen(t, false);
			return true;
		}
	}
	if (super && (mods & WLR_MODIFIER_CTRL) && sym == XKB_KEY_f) { /* full screen, like Ctrl+Cmd+F */
		struct gs_toplevel *t = focused_toplevel(server);
		if (t) {
			set_fullscreen(t, !t->fullscreen);
		}
		return true;
	}
	if (server->overview && (sym == XKB_KEY_Escape || sym == XKB_KEY_Return)) {
		overview_set(server, false, sym == XKB_KEY_Return ? focused_toplevel(server) : NULL);
		return true;
	}
	if (super && (mods & WLR_MODIFIER_CTRL) && (sym == XKB_KEY_Left || sym == XKB_KEY_Right)) {
		workspace_switch(server, server->ws + (sym == XKB_KEY_Right ? 1 : -1));
		return true;
	}
	if (super && !(mods & WLR_MODIFIER_CTRL) && (sym == XKB_KEY_Left || sym == XKB_KEY_Right || sym == XKB_KEY_Down)) {
		struct gs_toplevel *t = focused_toplevel(server);
		if (t) {
			tile_toplevel(t, sym == XKB_KEY_Left ? 1 : sym == XKB_KEY_Right ? 2 : 0);
		}
		return true;
	}
	if (super && sym >= XKB_KEY_1 && sym <= XKB_KEY_1 + WORKSPACES - 1) {
		workspace_switch(server, sym - XKB_KEY_1);
		return true;
	}
	{ /* Super+Shift+1..4: take the window to that space */
		static const xkb_keysym_t shifted[] = { XKB_KEY_exclam, XKB_KEY_at, XKB_KEY_numbersign, XKB_KEY_dollar };
		for (int i = 0; super && i < WORKSPACES; i++) {
			if (sym == shifted[i]) {
				move_to_workspace(focused_toplevel(server), i);
				return true;
			}
		}
	}
	/* volume and brightness keys (and handhelds' volume rocker): change it and show the bezel */
	switch (sym) {
	case XKB_KEY_XF86AudioRaiseVolume: shell_ipc("osd volume up"); return true;
	case XKB_KEY_XF86AudioLowerVolume: shell_ipc("osd volume down"); return true;
	case XKB_KEY_XF86AudioMute: shell_ipc("osd volume mute"); return true;
	case XKB_KEY_XF86MonBrightnessUp: shell_ipc("osd brightness up"); return true;
	case XKB_KEY_XF86MonBrightnessDown: shell_ipc("osd brightness down"); return true;
	default: break;
	}
	if (sym == XKB_KEY_XF86LaunchA || (super && sym == XKB_KEY_Up)) { /* F3 / Super+Up: Mission Control */
		overview_set(server, !server->overview, NULL);
		return true;
	}
	if (sym == XKB_KEY_XF86LaunchB) {
		shell_ipc("launchpad toggle");
		return true;
	}
	if (!super) {
		return false;
	}
	struct gs_toplevel *t = focused_toplevel(server);
	switch (sym) {
	case XKB_KEY_q:
		bin_toplevel(t, 0, false, 0);
		return true;
	case XKB_KEY_m:
		minimize_toplevel(t);
		return true;
	case XKB_KEY_f:
		if (t) {
			set_maximized(t, !t->maximized);
		}
		return true;
	case XKB_KEY_space:
		shell_ipc("spotlight toggle");
		return true;
	case XKB_KEY_l:
		shell_ipc("lock lock");
		return true;
	case XKB_KEY_g:
		shell_ipc("launchpad toggle");
		return true;
	case XKB_KEY_a:
		shell_ipc("controlcenter toggle");
		return true;
	case XKB_KEY_n:
		shell_ipc("notifications toggle");
		return true;
	case XKB_KEY_Return: {
		const char *term = getenv("GOSAAB_TERMINAL");
		spawn(term ? term : "foot");
		return true;
	}
	case XKB_KEY_Escape:
		if (getenv("GOSAAB_WM_DEBUG")) {
			wl_display_terminate(server->display);
			return true;
		}
		return false;
	default:
		return false;
	}
}

static void keyboard_modifiers(struct wl_listener *listener, void *data) {
	struct gs_keyboard *kb = wl_container_of(listener, kb, modifiers);
	uint32_t mods = wlr_keyboard_get_modifiers(kb->wlr_keyboard);
	if (kb->server->switching && !(mods & (WLR_MODIFIER_ALT | WLR_MODIFIER_LOGO))) {
		kb->server->switching = false;
		shell_ipc("switcher done");
	}
	wlr_seat_set_keyboard(kb->server->seat, kb->wlr_keyboard);
	wlr_seat_keyboard_notify_modifiers(kb->server->seat, &kb->wlr_keyboard->modifiers);
}

static void keyboard_key(struct wl_listener *listener, void *data) {
	struct gs_keyboard *kb = wl_container_of(listener, kb, key);
	struct gs_server *server = kb->server;
	struct wlr_keyboard_key_event *event = data;
	user_activity(server);
	uint32_t k = event->keycode; /* evdev codes: digits, letter rows, space */
	bool typing = (k >= 2 && k <= 11) || (k >= 16 && k <= 25) || (k >= 30 && k <= 38) || (k >= 44 && k <= 50) || k == 57;
	if (!kb->virtual && typing && event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		/* someone typed on a real keyboard: don't pop up the on-screen one (handheld buttons and
		 * volume keys don't count) */
		server->last_key_ms = now_ms();
	}
	uint32_t keycode = event->keycode + 8;
	const xkb_keysym_t *syms;
	int nsyms = xkb_state_key_get_syms(kb->wlr_keyboard->xkb_state, keycode, &syms);
	bool handled = false;
	uint32_t mods = wlr_keyboard_get_modifiers(kb->wlr_keyboard);
	if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		for (int i = 0; i < nsyms; i++) {
			handled = handle_keybinding(server, mods, syms[i]) || handled;
		}
	}
	if (!handled) {
		wlr_seat_set_keyboard(server->seat, kb->wlr_keyboard);
		wlr_seat_keyboard_notify_key(server->seat, event->time_msec, event->keycode, event->state);
	}
}

static void keyboard_destroy(struct wl_listener *listener, void *data) {
	struct gs_keyboard *kb = wl_container_of(listener, kb, destroy);
	wl_list_remove(&kb->modifiers.link);
	wl_list_remove(&kb->key.link);
	wl_list_remove(&kb->destroy.link);
	wl_list_remove(&kb->link);
	free(kb);
}

static void new_keyboard(struct gs_server *server, struct wlr_input_device *device, bool virtual) {
	struct wlr_keyboard *wlr_keyboard = wlr_keyboard_from_input_device(device);
	struct gs_keyboard *kb = calloc(1, sizeof(*kb));
	kb->server = server;
	kb->wlr_keyboard = wlr_keyboard;
	kb->virtual = virtual;
	if (!virtual) { /* an on-screen keyboard brings its own keymap */
		struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
		struct xkb_keymap *keymap = xkb_keymap_new_from_names(context, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS);
		wlr_keyboard_set_keymap(wlr_keyboard, keymap);
		xkb_keymap_unref(keymap);
		xkb_context_unref(context);
	}
	wlr_keyboard_set_repeat_info(wlr_keyboard, 30, 400);
	kb->modifiers.notify = keyboard_modifiers;
	wl_signal_add(&wlr_keyboard->events.modifiers, &kb->modifiers);
	kb->key.notify = keyboard_key;
	wl_signal_add(&wlr_keyboard->events.key, &kb->key);
	kb->destroy.notify = keyboard_destroy;
	wl_signal_add(&device->events.destroy, &kb->destroy);
	wlr_seat_set_keyboard(server->seat, wlr_keyboard);
	wl_list_insert(&server->keyboards, &kb->link);
}

/* Touchpad feel, from ~/.config/gill-osaab/input.conf (Settings > Touchpad):
 * tap-to-click and natural (Mac-style) scrolling on by default, ignore the touchpad while typing. */
static bool input_setting(const char *key, bool fallback) {
	const char *home = getenv("HOME");
	char path[512], line[128];
	snprintf(path, sizeof(path), "%s/.config/gill-osaab/input.conf", home ? home : "/");
	FILE *f = fopen(path, "r");
	bool value = fallback;
	if (f) {
		size_t n = strlen(key);
		while (fgets(line, sizeof(line), f)) {
			if (strncmp(line, key, n) == 0 && line[n] == '=') {
				value = strncmp(line + n + 1, "on", 2) == 0;
			}
		}
		fclose(f);
	}
	return value;
}

static void configure_pointer(struct wlr_input_device *device) {
	if (!wlr_input_device_is_libinput(device)) {
		return;
	}
	struct libinput_device *li = wlr_libinput_get_device_handle(device);
	if (libinput_device_config_tap_get_finger_count(li) > 0) {
		libinput_device_config_tap_set_enabled(li, input_setting("tap_to_click", true) ?
			LIBINPUT_CONFIG_TAP_ENABLED : LIBINPUT_CONFIG_TAP_DISABLED);
		libinput_device_config_tap_set_drag_enabled(li, LIBINPUT_CONFIG_DRAG_ENABLED);
		libinput_device_config_dwt_set_enabled(li, LIBINPUT_CONFIG_DWT_ENABLED);
	}
	if (libinput_device_config_scroll_has_natural_scroll(li)) {
		libinput_device_config_scroll_set_natural_scroll_enabled(li, input_setting("natural_scroll", true));
	}
}

/* On-screen keyboard (wvkbd): its keys arrive as a keyboard of their own. */
static void server_new_virtual_keyboard(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_virtual_keyboard);
	struct wlr_virtual_keyboard_v1 *vk = data;
	new_keyboard(server, &vk->keyboard.base, true);
	wlr_seat_set_capabilities(server->seat, WL_SEAT_CAPABILITY_POINTER | WL_SEAT_CAPABILITY_KEYBOARD |
		(server->has_touch ? WL_SEAT_CAPABILITY_TOUCH : 0));
}

/* Security: apps in a sandbox (Gill(OS)'s app sandbox, Flatpak) run in their own process
 * namespace. They must not see the protocols that read the screen or clipboard, type keys into
 * other apps, draw over everything (fake lock screens) or change displays. The shell, portals
 * and the on-screen keyboard run outside any sandbox and keep them. */
static ino_t own_pid_ns;

static bool client_sandboxed(const struct wl_client *client) {
	pid_t pid;
	uid_t uid;
	gid_t gid;
	wl_client_get_credentials((struct wl_client *)client, &pid, &uid, &gid);
	char path[64];
	snprintf(path, sizeof(path), "/proc/%d/ns/pid", (int)pid);
	struct stat st;
	if (pid <= 0 || stat(path, &st) != 0) {
		return true; /* can't tell: treat as untrusted */
	}
	return st.st_ino != own_pid_ns || uid != getuid();
}

static bool global_filter(const struct wl_client *client, const struct wl_global *global, void *data) {
	static const char *privileged[] = {
		"zwlr_layer_shell_v1", "zwlr_screencopy_manager_v1", "zwlr_export_dmabuf_manager_v1",
		"zwlr_data_control_manager_v1", "ext_data_control_manager_v1", "zwlr_gamma_control_manager_v1",
		"zwlr_output_manager_v1", "zwlr_output_power_manager_v1", "zwlr_foreign_toplevel_manager_v1",
		"ext_session_lock_manager_v1", "zwp_virtual_keyboard_manager_v1", "zwlr_virtual_pointer_manager_v1",
		"ext_image_copy_capture_manager_v1", "ext_output_image_capture_source_manager_v1",
		"ext_foreign_toplevel_list_v1", NULL,
	};
	const char *name = wl_global_get_interface(global)->name;
	for (int i = 0; privileged[i]; i++) {
		if (strcmp(name, privileged[i]) == 0) {
			return !client_sandboxed(client);
		}
	}
	return true;
}

static void server_new_input(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_input);
	struct wlr_input_device *device = data;
	switch (device->type) {
	case WLR_INPUT_DEVICE_KEYBOARD:
		new_keyboard(server, device, false);
		break;
	case WLR_INPUT_DEVICE_POINTER:
		configure_pointer(device);
		wlr_cursor_attach_input_device(server->cursor, device);
		if (server->npointers < 16) {
			server->pointers[server->npointers++] = device;
		}
		break;
	case WLR_INPUT_DEVICE_TOUCH:
		wlr_cursor_attach_input_device(server->cursor, device);
		server->has_touch = true;
		break;
	default:
		break;
	}
	uint32_t caps = WL_SEAT_CAPABILITY_POINTER;
	if (!wl_list_empty(&server->keyboards)) {
		caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	}
	if (server->has_touch) {
		caps |= WL_SEAT_CAPABILITY_TOUCH;
	}
	wlr_seat_set_capabilities(server->seat, caps);
}

static void seat_request_cursor(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, request_cursor);
	struct wlr_seat_pointer_request_set_cursor_event *event = data;
	if (server->seat->pointer_state.focused_client == event->seat_client) {
		wlr_cursor_set_surface(server->cursor, event->surface, event->hotspot_x, event->hotspot_y);
	}
}

static void request_cursor_shape(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, request_cursor_shape);
	struct wlr_cursor_shape_manager_v1_request_set_shape_event *event = data;
	if (server->seat->pointer_state.focused_client == event->seat_client) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, wlr_cursor_shape_v1_name(event->shape));
	}
}

static void seat_request_set_selection(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, request_set_selection);
	struct wlr_seat_request_set_selection_event *event = data;
	wlr_seat_set_selection(server->seat, event->source, event->serial);
}

static void seat_request_set_primary_selection(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, request_set_primary_selection);
	struct wlr_seat_request_set_primary_selection_event *event = data;
	wlr_seat_set_primary_selection(server->seat, event->source, event->serial);
}

/* What is under a layout point: a client surface, a window frame part, or nothing. */
struct gs_hit {
	struct wlr_surface *surface;
	double sx, sy;
	struct gs_toplevel *toplevel;
	enum gs_frame_part part;
	unsigned edges;
};

static struct gs_hit hit_test(struct gs_server *server, double lx, double ly) {
	struct gs_hit hit = {0};
	double sx, sy;
	struct wlr_scene_node *node = wlr_scene_node_at(&server->scene->tree.node, lx, ly, &sx, &sy);
	if (node != NULL && node->type == WLR_SCENE_NODE_BUFFER) {
		struct wlr_scene_surface *scene_surface =
			wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));
		if (scene_surface) {
			hit.surface = scene_surface->surface;
			hit.sx = sx;
			hit.sy = sy;
		}
	}
	/* Walk up to a window's frame tree (only trust trees we know are ours) */
	for (struct wlr_scene_tree *tree = node ? node->parent : NULL; tree && !hit.toplevel;
			tree = tree->node.parent) {
		struct gs_toplevel *t;
		wl_list_for_each(t, &server->toplevels, link) {
			if (t->tree == tree) {
				hit.toplevel = t;
				break;
			}
		}
	}
	if (hit.toplevel && !hit.surface) {
		struct gs_toplevel *t = hit.toplevel;
		hit.part = gs_frame_hit(chrome, frame_w(t), content_geo(t)->height, title_h(t) > 0 || t->reveal,
			lx - t->tree->node.x, ly - t->tree->node.y, &hit.edges);
		return hit;
	}
	bool on_desktop = node == NULL; /* only the wallpaper or desktop widgets under the pointer */
	for (struct wlr_scene_tree *tree = node ? node->parent : NULL; tree && !hit.toplevel; tree = tree->node.parent) {
		if (tree == server->layers.background || tree == server->layers.bottom) {
			on_desktop = true;
			break;
		}
	}
	if (hit.surface && !on_desktop) {
		hit.part = hit.toplevel ? GS_PART_CONTENT : GS_PART_NONE;
		return hit;
	}
	/* Over the desktop, maybe just outside a server-side window's edge (resize grip). The wallpaper is
	 * a surface too, so without this check the grips never worked on a real desktop. */
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (t->minimized || !t->mapped || t->ws != server->ws || t->maximized || t->fullscreen || title_h(t) == 0) {
			continue;
		}
		unsigned edges;
		enum gs_frame_part part = gs_frame_hit(chrome, frame_w(t), content_geo(t)->height, true,
			lx - t->tree->node.x, ly - t->tree->node.y, &edges);
		if (part == GS_PART_RESIZE) {
			hit.toplevel = t;
			hit.surface = NULL;
			hit.part = part;
			hit.edges = edges;
			return hit;
		}
	}
	hit.part = GS_PART_NONE;
	return hit;
}

static const char *resize_cursor(unsigned edges) {
	switch (edges) {
	case GS_EDGE_TOP: return "n-resize";
	case GS_EDGE_BOTTOM: return "s-resize";
	case GS_EDGE_LEFT: return "w-resize";
	case GS_EDGE_RIGHT: return "e-resize";
	case GS_EDGE_TOP | GS_EDGE_LEFT: return "nw-resize";
	case GS_EDGE_TOP | GS_EDGE_RIGHT: return "ne-resize";
	case GS_EDGE_BOTTOM | GS_EDGE_LEFT: return "sw-resize";
	case GS_EDGE_BOTTOM | GS_EDGE_RIGHT: return "se-resize";
	default: return "default";
	}
}

static void process_cursor_resize(struct gs_server *server) {
	struct gs_toplevel *t = server->grabbed;
	double bx = server->cursor->x - server->grab_x;
	double by = server->cursor->y - server->grab_y;
	int min_w = 160, min_h = 80 + title_h(t);
	int left = server->grab_frame.x, right = server->grab_frame.x + server->grab_frame.width;
	int top = server->grab_frame.y, bottom = server->grab_frame.y + server->grab_frame.height;
	if (server->resize_edges & WLR_EDGE_TOP) {
		top = by < bottom - min_h ? by : bottom - min_h;
	} else if (server->resize_edges & WLR_EDGE_BOTTOM) {
		bottom = by > top + min_h ? by : top + min_h;
	}
	if (server->resize_edges & WLR_EDGE_LEFT) {
		left = bx < right - min_w ? bx : right - min_w;
	} else if (server->resize_edges & WLR_EDGE_RIGHT) {
		right = bx > left + min_w ? bx : left + min_w;
	}
	wlr_scene_node_set_position(&t->tree->node, left, top);
	request_frame_size(t, right - left, bottom - top);
}

static void process_cursor_motion(struct gs_server *server, uint32_t time) {
	if (server->cursor_mode == CURSOR_MOVE) {
		struct gs_toplevel *t = server->grabbed;
		if (server->pull_pending) {
			if (fabs(server->cursor->x - server->pull_x) + fabs(server->cursor->y - server->pull_y) < 8) {
				return;
			}
			server->pull_pending = false;
			pull_out(server, t);
		}
		wlr_scene_node_set_position(&t->tree->node, server->cursor->x - server->grab_x,
			server->cursor->y - server->grab_y);
		snap_track(server);
		return;
	}
	if (server->cursor_mode == CURSOR_RESIZE) {
		process_cursor_resize(server);
		return;
	}
	if (server->overview) {
		hover_set(server, NULL, 0);
		ov_hover(server, server->cursor->x, server->cursor->y); /* close buttons light up red under the pointer */
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
		wlr_seat_pointer_clear_focus(server->seat);
		check_constraint(server, NULL);
		return;
	}
	if (menu_motion(server, server->cursor->x, server->cursor->y)) { /* over the layout menu */
		hover_set(server, NULL, 0);
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
		wlr_seat_pointer_clear_focus(server->seat);
		return;
	}
	struct gs_hit hit = hit_test(server, server->cursor->x, server->cursor->y);
	{ /* over a window's traffic lights? (symbols, tooltip, green's layout menu) */
		bool button = hit.toplevel && !hit.surface && hit.part >= GS_PART_CLOSE && hit.part <= GS_PART_ZOOM &&
			!server->locked;
		if (server->menu_t && server->menu_t == hit.toplevel && hit.part == GS_PART_ZOOM) {
			button = true; /* stay on green while its menu is open */
		}
		hover_set(server, button ? hit.toplevel : NULL, button ? (int)hit.part : 0);
	}
	if (server->locked && hit.surface && wlr_session_lock_surface_v1_try_from_wlr_surface(hit.surface) == NULL) {
		hit.surface = NULL; /* nothing but the lock screen is reachable while locked */
	}
	if (hit.surface == NULL) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr,
			hit.part == GS_PART_RESIZE && !server->locked ? resize_cursor(hit.edges) : "default");
		wlr_seat_pointer_clear_focus(server->seat);
		check_constraint(server, NULL);
		return;
	}
	wlr_seat_pointer_notify_enter(server->seat, hit.surface, hit.sx, hit.sy);
	check_constraint(server, hit.surface);
	wlr_seat_pointer_notify_motion(server->seat, time, hit.sx, hit.sy);
}

static void cursor_motion(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, cursor_motion);
	struct wlr_pointer_motion_event *event = data;
	user_activity(server);
	/* games read raw mouse movement, even when the pointer is locked */
	wlr_relative_pointer_manager_v1_send_relative_motion(server->relative_pointer_mgr, server->seat,
		(uint64_t)event->time_msec * 1000, event->delta_x, event->delta_y, event->unaccel_dx, event->unaccel_dy);
	struct wlr_pointer_constraint_v1 *c = server->active_constraint;
	if (c && !server->locked && server->cursor_mode == CURSOR_PASSTHROUGH) {
		if (c->type == WLR_POINTER_CONSTRAINT_V1_LOCKED) {
			return; /* pointer stays put (mouse-look in games) */
		}
		/* confined: only move while staying on the game's surface */
		struct gs_hit hit = hit_test(server, server->cursor->x + event->delta_x, server->cursor->y + event->delta_y);
		if (hit.surface != c->surface) {
			return;
		}
	}
	wlr_cursor_move(server->cursor, &event->pointer->base, event->delta_x, event->delta_y);
	reveal_update(server);
	process_cursor_motion(server, event->time_msec);
}

static void cursor_motion_absolute(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, cursor_motion_absolute);
	struct wlr_pointer_motion_absolute_event *event = data;
	user_activity(server);
	wlr_cursor_warp_absolute(server->cursor, &event->pointer->base, event->x, event->y);
	reveal_update(server);
	process_cursor_motion(server, event->time_msec);
}

/* Handle a press at a layout point (also used by the test hook). */
static void press_at(struct gs_server *server, double lx, double ly) {
	if (server->locked) {
		return;
	}
	if (menu_press(server, lx, ly)) {
		return;
	}
	{ /* a minimised window's picture in the Dock (drawn here, over the Dock): bring it back */
		struct gs_toplevel *m;
		wl_list_for_each(m, &server->toplevels, link) {
			struct wlr_box *r = &m->dock_rect;
			if (m->thumb && lx >= r->x && lx < r->x + r->width && ly >= r->y && ly < r->y + r->height) {
				focus_toplevel(m);
				shell_ipc("shell haptic tick");
				return;
			}
		}
	}
	tooltip_hide(server);
	struct gs_hit hit = hit_test(server, lx, ly);
	if (server->overview) { /* a close button, the bin, a card - by where cards sit, not by what's drawn on top:
		 * on a GPD a shell or keyboard layer over the windows made every pick go back to the app you were in */
		ov_press(server, lx, ly);
		return;
	}
	struct gs_toplevel *t = hit.toplevel;
	if (t == NULL) {
		if (hit.surface) {
			struct wlr_layer_surface_v1 *ls = wlr_layer_surface_v1_try_from_wlr_surface(hit.surface);
			if (ls && ls->current.keyboard_interactive != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE) {
				focus_surface(server, hit.surface);
			}
		}
		return;
	}
	focus_toplevel(t);
	double now = now_ms();
	switch (hit.part) {
	case GS_PART_CLOSE: /* into the Dock's Trash, genie style */
		bin_toplevel(t, 0, false, 0);
		break;
	case GS_PART_MINIMIZE:
		minimize_toplevel(t);
		break;
	case GS_PART_ZOOM: {
		/* like macOS: green = full screen, Option(Alt)+green = zoom to fill the screen.
		 * A finger can't hover, so a tap shows the layout menu (it has Full Screen too). */
		struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
		bool alt = kb && (wlr_keyboard_get_modifiers(kb) & WLR_MODIFIER_ALT);
		if (server->pressing_touch && !t->fullscreen) {
			menu_open(server, t);
		} else if (alt) {
			if (t->fullscreen) {
				set_fullscreen(t, false);
			}
			if (t->tiled) {
				tile_toplevel(t, GS_ZONE_NONE);
			}
			set_maximized(t, !t->maximized);
		} else {
			set_fullscreen(t, !t->fullscreen);
		}
		break;
	}
	case GS_PART_TITLE:
		if (server->pressing_touch) {
			server->title_tap = t;
			server->title_tap_x = lx;
			server->title_tap_y = ly;
			server->title_tap_at = now;
		}
		if (!server->pressing_touch && server->last_click_toplevel == t && now - server->last_click_ms < DOUBLE_CLICK_MS) {
			set_maximized(t, !t->maximized); /* double-click the title bar to zoom, like macOS */
			server->last_click_toplevel = NULL;
			return;
		}
		begin_interactive(t, CURSOR_MOVE, 0);
		break;
	case GS_PART_RESIZE:
		begin_interactive(t, CURSOR_RESIZE, hit.edges);
		break;
	default:
		break;
	}
	server->last_click_toplevel = t;
	server->last_click_ms = now;
}

static void cursor_button(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, cursor_button);
	struct wlr_pointer_button_event *event = data;
	user_activity(server);
	if (event->state == WL_POINTER_BUTTON_STATE_RELEASED) {
		wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
		release_grab(server);
		return;
	}
	struct gs_hit hit = hit_test(server, server->cursor->x, server->cursor->y);
	if (hit.surface && !server->overview) {
		wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
	}
	press_at(server, server->cursor->x, server->cursor->y);
}

static void cursor_axis(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, cursor_axis);
	struct wlr_pointer_axis_event *event = data;
	user_activity(server);
	bool finger = event->source == WL_POINTER_AXIS_SOURCE_FINGER;
	bool vertical = event->orientation == WL_POINTER_AXIS_VERTICAL_SCROLL;
	if (server->overview) {
		/* the cards scroll; two fingers pulled down past the top leave Mission Control */
		if (vertical) {
			if (event->delta == 0 && finger) {
				server->ov_overscroll = 0; /* fingers lifted */
			} else {
				double d = event->delta * (finger ? TOUCHPAD_SCROLL * 1.3 : 3.0);
				if (server->ov_scroll <= 0 && d < 0 && finger) {
					server->ov_overscroll += d;
					if (server->ov_overscroll < -160) {
						server->ov_overscroll = 0;
						overview_set(server, false, NULL);
					}
				} else {
					server->ov_overscroll = 0;
				}
				ov_scroll_by(server, d);
			}
		}
		return;
	}
	/* two fingers scroll quicker than libinput's 1:1 everywhere (browsers, lists, Launchpad) */
	double delta = finger ? event->delta * TOUCHPAD_SCROLL : event->delta;
	wlr_seat_pointer_notify_axis(server->seat, event->time_msec, event->orientation, delta,
		event->delta_discrete, event->source, event->relative_direction);
}

/* Touchpad: three fingers up opens recent apps (or puts them away again), down puts them away.
 * Four or more fingers go to the app under the pointer. */
/* Home: every window on this space pours into the Dock (minimised), the desktop shows */
static void home_screen(struct gs_server *server) {
	struct gs_toplevel *list[64];
	int n = 0;
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		if (t->mapped && !t->minimized && !t->binned && t->ws == server->ws && n < 64) {
			list[n++] = t;
		}
	}
	for (int i = 0; i < n; i++) {
		minimize_toplevel(list[i]);
	}
	if (server->overview) {
		overview_set(server, false, NULL);
	}
	wlr_log(WLR_INFO, "home screen: %d apps into the Dock", n);
}

/* Three fingers on the touchpad: up = recent apps; up again = home screen; down = back to the app */
static void three_finger_swipe(struct gs_server *server, double dx, double dy) {
	if (fabs(dy) < 60 || fabs(dy) < fabs(dx)) {
		return;
	}
	if (dy < 0 && server->overview) {
		wlr_log(WLR_INFO, "three-finger swipe up: home screen");
		home_screen(server);
	} else if (dy < 0) {
		wlr_log(WLR_INFO, "three-finger swipe up: recent apps open");
		overview_set(server, true, NULL);
	} else if (server->overview) {
		wlr_log(WLR_INFO, "three-finger swipe down: recent apps closed");
		overview_set(server, false, NULL);
	}
}

static void swipe_begin(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, swipe_begin);
	struct wlr_pointer_swipe_begin_event *e = data;
	user_activity(server);
	server->swipe_fingers = e->fingers;
	server->swipe_dx = server->swipe_dy = 0;
	if (e->fingers != 3) {
		wlr_pointer_gestures_v1_send_swipe_begin(server->gestures, server->seat, e->time_msec, e->fingers);
	}
}

static void swipe_update(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, swipe_update);
	struct wlr_pointer_swipe_update_event *e = data;
	server->swipe_dx += e->dx;
	server->swipe_dy += e->dy;
	if (server->swipe_fingers != 3) {
		wlr_pointer_gestures_v1_send_swipe_update(server->gestures, server->seat, e->time_msec, e->dx, e->dy);
	}
}

static void swipe_end(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, swipe_end);
	struct wlr_pointer_swipe_end_event *e = data;
	if (server->swipe_fingers != 3) {
		wlr_pointer_gestures_v1_send_swipe_end(server->gestures, server->seat, e->time_msec, e->cancelled);
		return;
	}
	if (e->cancelled || server->locked) {
		return;
	}
	three_finger_swipe(server, server->swipe_dx, server->swipe_dy);
}

/* Pinch (zoom) and hold go to the app under the pointer: pinch-zoom in browsers, maps, photos */
static void pinch_begin(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, pinch_begin);
	struct wlr_pointer_pinch_begin_event *e = data;
	wlr_pointer_gestures_v1_send_pinch_begin(server->gestures, server->seat, e->time_msec, e->fingers);
}
static void pinch_update(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, pinch_update);
	struct wlr_pointer_pinch_update_event *e = data;
	wlr_pointer_gestures_v1_send_pinch_update(server->gestures, server->seat, e->time_msec, e->dx, e->dy,
		e->scale, e->rotation);
}
static void pinch_end(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, pinch_end);
	struct wlr_pointer_pinch_end_event *e = data;
	wlr_pointer_gestures_v1_send_pinch_end(server->gestures, server->seat, e->time_msec, e->cancelled);
}
static void hold_begin(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, hold_begin);
	struct wlr_pointer_hold_begin_event *e = data;
	wlr_pointer_gestures_v1_send_hold_begin(server->gestures, server->seat, e->time_msec, e->fingers);
}
static void hold_end(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, hold_end);
	struct wlr_pointer_hold_end_event *e = data;
	wlr_pointer_gestures_v1_send_hold_end(server->gestures, server->seat, e->time_msec, e->cancelled);
}

/* ---- touchscreen: fingers go to apps; on title bars and buttons a finger acts like the mouse */
static void touch_press_normal(struct gs_server *server, int32_t id, uint32_t time, double lx, double ly) {
	if (server->menu_t && !box_contains_grown(&server->menu_box, 0, lx, ly)) {
		struct gs_hit h = hit_test(server, lx, ly);
		if (!(h.toplevel == server->menu_t && h.part == GS_PART_ZOOM)) {
			menu_close(server); /* a tap anywhere else closes the layout menu */
		}
	}
	struct gs_hit hit = hit_test(server, lx, ly);
	{ /* a full-screen title bar shown by an edge swipe hides on a tap anywhere else */
		struct gs_toplevel *t;
		wl_list_for_each(t, &server->toplevels, link) {
			if (t->reveal && !(hit.toplevel == t && !hit.surface) && server->menu_t != t) {
				t->reveal = false;
				refresh_toplevel(t);
			}
		}
	}
	if (hit.surface && !server->overview && !server->menu_t &&
			(!server->locked || wlr_session_lock_surface_v1_try_from_wlr_surface(hit.surface))) {
		if (hit.toplevel) {
			focus_toplevel(hit.toplevel);
		}
		wlr_seat_touch_notify_down(server->seat, hit.surface, time, id, hit.sx, hit.sy);
		return;
	}
	if (server->touch_grab_id < 0) { /* title bar, traffic lights, edges, desktop, layout menu */
		server->touch_grab_id = id;
		wlr_cursor_warp(server->cursor, NULL, lx, ly);
		server->pressing_touch = true;
		press_at(server, lx, ly);
		server->pressing_touch = false;
	}
}

static void touch_release_normal(struct gs_server *server, int32_t id, uint32_t time) {
	if (id == server->touch_grab_id) {
		server->touch_grab_id = -1;
		release_grab(server);
		struct gs_toplevel *tap = server->title_tap;
		server->title_tap = NULL;
		if (tap && tap->mapped && now_ms() - server->title_tap_at < 450) { /* a tap on the title bar */
			wlr_log(WLR_INFO, "title bar tapped: full screen %s", tap->fullscreen ? "off" : "on");
			set_fullscreen(tap, !tap->fullscreen);
		}
		return;
	}
	if (wlr_seat_touch_get_point(server->seat, id)) {
		wlr_seat_touch_notify_up(server->seat, time, id);
	}
}

static int finger_find(struct gs_server *server, int32_t id) {
	for (int i = 0; i < server->nfingers; i++) {
		if (server->fingers[i].id == id) {
			return i;
		}
	}
	return -1;
}

static void finger_remove(struct gs_server *server, int i) {
	if (i < 0) {
		return;
	}
	server->fingers[i] = server->fingers[--server->nfingers];
}

#define EDGE_BAND 14    /* px from the screen edge where an edge swipe starts */
#define EDGE_TRIGGER 60 /* px a finger travels inward to trigger it */

/* iPad-style edge swipes: up from the bottom = Mission Control, down from the top left =
 * notifications, down from the top right = Control Centre, down from the top of a full-screen
 * app = its title bar */
static int edge_kind_at(struct gs_server *server, double lx, double ly) {
	struct gs_output *o = output_at(server, lx, ly);
	struct wlr_box full = full_area_of(server, o);
	if (ly >= full.y + full.height - EDGE_BAND) {
		/* the bottom right corner: Activity (downloads and installs) */
		return lx > full.x + full.width * 0.88 ? 7 : 1;
	}
	/* left and right edges, away from the corners: Android-style "back" */
	if (ly > full.y + full.height * 0.12 && ly < full.y + full.height * 0.88) {
		if (lx <= full.x + EDGE_BAND) {
			return 5;
		}
		if (lx >= full.x + full.width - EDGE_BAND) {
			return 6;
		}
	}
	if (ly <= full.y + EDGE_BAND - 4) {
		if (lx < full.x + full.width * 0.3) {
			return 2;
		}
		if (lx > full.x + full.width * 0.7) {
			return 3;
		}
		struct gs_toplevel *f = focused_toplevel(server);
		if (f && f->fullscreen && f->ssd) {
			return 4;
		}
	}
	return 0;
}

/* ---- back gesture: pull a finger in from the left or right edge, like Android. A glass bulge with an
 * arrow follows the finger; let go once it's pulled far enough and the app gets "Back" (the browser's
 * back, Settings' back, Escape-like "go back" in apps that know the Back key). */
#define BACK_TRIGGER 90  /* px to pull before it counts */
#define BACK_MAX 130

static void back_visual(struct gs_server *server, int side, double y, double pull) {
	if (server->back_tree) {
		wlr_scene_node_destroy(&server->back_tree->node);
		server->back_tree = NULL;
	}
	if (pull <= 4) {
		schedule_frames(server);
		return;
	}
	struct wlr_box full = full_area_of(server, output_at(server, side == 5 ? 0 : 1e6, y));
	double k = pull > BACK_MAX ? 1.0 : pull / BACK_MAX;
	bool ready = pull >= BACK_TRIGGER;
	int w = (int)(14 + 40 * k), h = (int)(150 + 30 * k);
	int x = side == 5 ? full.x - w / 2 : full.x + full.width - w / 2;
	int yy = (int)y - h / 2;
	server->back_tree = wlr_scene_tree_create(server->layers.overlay);
	wlr_scene_node_set_position(&server->back_tree->node, x, yy);
	struct wlr_scene_blur *blur = wlr_scene_blur_create(server->back_tree, w, h);
	wlr_scene_blur_set_corner_radii(blur, corner_radii_all(w / 2));
	float a = 0.55f + 0.35f * (float)k;
	struct wlr_scene_rect *bg = wlr_scene_rect_create(server->back_tree, w, h,
		ready ? (float[4]){ 0.04f * a, 0.52f * a, 1.0f * a, a } : (float[4]){ 0.12f * a, 0.12f * a, 0.15f * a, a });
	wlr_scene_rect_set_corner_radii(bg, corner_radii_all(w / 2));
	/* the arrow sits on the visible half of the bulge and grows as it's pulled */
	static const float white[4] = { 1, 1, 1, 1 };
	char font[32];
	snprintf(font, sizeof(font), "Inter Bold %d", (int)(12 + 8 * k));
	int ax = side == 5 ? w / 2 + (int)(4 * k) : (int)(4 - 4 * k);
	menu_text(server->back_tree, side == 5 ? "\u2039" : "\u203a", font, white, ax + 2, h / 2 - (int)(12 + 6 * k));
	schedule_frames(server);
}

static void send_back(struct gs_server *server) {
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	wlr_log(WLR_INFO, "back gesture: Back key sent to the focused app%s",
		kb && server->seat->keyboard_state.focused_surface ? "" : " (none has the keyboard)");
	if (kb == NULL || server->seat->keyboard_state.focused_surface == NULL) {
		return;
	}
	uint32_t t = (uint32_t)now_ms();
	wlr_seat_keyboard_notify_key(server->seat, t, KEY_BACK, WL_KEYBOARD_KEY_STATE_PRESSED);
	wlr_seat_keyboard_notify_key(server->seat, t + 1, KEY_BACK, WL_KEYBOARD_KEY_STATE_RELEASED);
	shell_ipc("shell haptic tick");
}

static void edge_action(struct gs_server *server, int kind) {
	switch (kind) {
	case 1:
		overview_set(server, !server->overview, NULL);
		break;
	case 2:
		shell_ipc("notifications toggle");
		break;
	case 3:
		shell_ipc("controlcenter toggle");
		break;
	case 4: {
		struct gs_toplevel *f = focused_toplevel(server);
		if (f && f->fullscreen) {
			f->reveal = true;
			refresh_toplevel(f);
			schedule_frames(server);
		}
		break;
	}
	}
}

#define CLOSE_PULL 0.38 /* of the screen's height: let go above this and the app is minimised into the Dock */

/* The app that follows a finger up from the bottom edge: the front-most one above the finger (so either half
 * of a split screen can be swiped away, and full-screen apps too), else the one in front */
static struct gs_toplevel *edge_app(struct gs_server *server, double lx) {
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) { /* front-most first */
		if (t->mapped && !t->minimized && !t->binned && t->ws == server->ws &&
				lx >= t->tree->node.x && lx < t->tree->node.x + frame_w(t)) {
			return t;
		}
	}
	struct gs_toplevel *f = focused_toplevel(server);
	if (f && f->mapped && !f->minimized && !f->binned && f->ws == server->ws) {
		return f;
	}
	return NULL;
}

/* Is this the bare desktop (the wallpaper, nothing on it)? */
static bool desk_at(struct gs_server *server, double lx, double ly) {
	struct gs_hit h = hit_test(server, lx, ly);
	if (h.toplevel) {
		return false;
	}
	if (h.surface == NULL) {
		return true;
	}
	struct wlr_layer_surface_v1 *ls = wlr_layer_surface_v1_try_from_wlr_surface(h.surface);
	return ls && ls->current.layer <= ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM;
}

/* ---- a finger on Mission Control: tap (close button, bin, card), drag to scroll the cards, or flick a card
 * up and it hops and pours into the bin */
#define FLICK_SPEED 0.55 /* px/ms upward, early in the drag: a flick, not a scroll */
#define FLICK_AWAY 80    /* px a card must be pulled up to go */

static void ov_touch_move(struct gs_server *server, double lx, double ly) {
	double now = now_ms();
	double dx = lx - server->ov_touch_x0, dy = ly - server->ov_touch_y0;
	double dt = now - server->ov_touch_lastt;
	if (dt > 0) {
		server->ov_touch_vy = (ly - server->ov_touch_lasty) / dt;
	}
	server->ov_touch_lasty = ly;
	server->ov_touch_lastt = now;
	if (server->ov_touch_mode == 0 && hypot(dx, dy) > 14) {
		double speed = -dy / fmax(1.0, now - server->ov_touch_t0);
		server->ov_touch_mode = server->ov_touch_card && dy < 0 && fabs(dy) > fabs(dx) * 1.2 &&
			(speed > FLICK_SPEED || server->ov_scroll_max <= 0) ? 2 : 1;
	}
	if (server->ov_touch_mode == 1) {
		ov_scroll_by(server, server->ov_touch_scroll0 - dy - server->ov_scroll);
	} else if (server->ov_touch_mode == 2 && server->ov_touch_card) {
		struct gs_toplevel *t = server->ov_touch_card;
		t->ov_lift_anim.active = false;
		t->ov_lift = dy < 0 ? dy : dy * 0.2;
		update_toplevel_visual(t, now);
		schedule_frames(server);
	}
}

static void ov_touch_release(struct gs_server *server) {
	int mode = server->ov_touch_mode;
	struct gs_toplevel *t = server->ov_touch_card;
	server->ov_touch_id = -1;
	server->ov_touch_card = NULL;
	if (mode == 0) {
		ov_press(server, server->ov_touch_x0, server->ov_touch_y0);
	} else if (mode == 2 && t) {
		if (t->ov_lift < -FLICK_AWAY || server->ov_touch_vy < -0.8) {
			bin_toplevel(t, 1, true, 0);
			t->ov_lift = 0;
			ov_layout(server, true);
			ov_check_empty(server);
		} else {
			t->ov_lift_from = t->ov_lift;
			t->ov_lift = 0;
			gs_anim_start(&t->ov_lift_anim, now_ms(), anim_ms(320));
			schedule_frames(server);
		}
	}
}

static void touch_press(struct gs_server *server, int32_t id, uint32_t time, double lx, double ly) {
	user_activity(server);
	touch_activity(server);
	if (server->nfingers == 0) {
		server->three_t0 = now_ms();
	}
	if (server->nfingers < 10 && finger_find(server, id) < 0) {
		int i = server->nfingers++;
		server->fingers[i].id = id;
		server->fingers[i].x0 = server->fingers[i].x = lx;
		server->fingers[i].y0 = server->fingers[i].y = ly;
		server->fingers[i].used = false;
	}
	if (!server->locked && server->edge_id < 0 && server->nfingers == 1) {
		int kind = edge_kind_at(server, lx, ly);
		if (kind) {
			server->edge_id = id;
			server->edge_kind = kind;
			server->edge_done = false;
			server->edge_t = kind == 1 && !server->overview ? edge_app(server, lx) : NULL;
			return;
		}
	}
	if (server->overview && server->nfingers == 1 && server->ov_touch_id < 0 && !server->locked) {
		server->ov_touch_id = id;
		server->ov_touch_mode = 0;
		server->ov_touch_x0 = lx;
		server->ov_touch_y0 = server->ov_touch_lasty = ly;
		server->ov_touch_t0 = server->ov_touch_lastt = now_ms();
		server->ov_touch_vy = 0;
		server->ov_touch_scroll0 = server->ov_scroll;
		server->ov_touch_card = ov_card_at(server, lx, ly);
		return;
	}
	if (!server->overview && !server->locked && server->nfingers == 1 && server->desk_id < 0 &&
			server->touch_grab_id < 0 && desk_at(server, lx, ly)) {
		server->desk_id = id; /* down = Control Centre; a tap goes to the wallpaper on lift */
		server->desk_done = false;
		return;
	}
	touch_press_normal(server, id, time, lx, ly);
}

static void touch_move(struct gs_server *server, int32_t id, uint32_t time, double lx, double ly) {
	user_activity(server);
	if (server->title_tap && hypot(lx - server->title_tap_x, ly - server->title_tap_y) > 12) {
		server->title_tap = NULL; /* dragging the window, not tapping */
	}
	int fi = finger_find(server, id);
	if (fi >= 0) {
		server->fingers[fi].x = lx;
		server->fingers[fi].y = ly;
	}
	if (id == server->edge_id && (server->edge_kind == 5 || server->edge_kind == 6)) {
		if (fi >= 0) {
			double dx = lx - server->fingers[fi].x0;
			double pull = server->edge_kind == 5 ? dx : -dx;
			bool was = server->back_pull >= BACK_TRIGGER;
			server->back_pull = pull < 0 ? 0 : pull;
			if (server->back_pull > 6) {
				server->edge_done = true; /* a pull, not a tap */
			}
			if (was != (server->back_pull >= BACK_TRIGGER) && server->back_pull >= BACK_TRIGGER) {
				shell_ipc("shell haptic tick"); /* far enough: let go to go back */
			}
			back_visual(server, server->edge_kind, ly, server->back_pull);
		}
		return;
	}
	if (id == server->edge_id && server->edge_kind == 1) { /* up from the bottom */
		if (fi < 0) {
			return;
		}
		double pull = server->fingers[fi].y0 - ly;
		pull = pull < 0 ? 0 : pull;
		if (server->overview) { /* recent apps showing: swipe up again to put them away */
			if (!server->edge_done && pull > EDGE_TRIGGER) {
				server->edge_done = true;
				overview_set(server, false, NULL);
			}
			return;
		}
		struct gs_toplevel *t = server->edge_t;
		if (t == NULL) { /* nothing open: recent apps (there may be some on other screens later) */
			if (!server->edge_done && pull > EDGE_TRIGGER) {
				server->edge_done = true;
				overview_set(server, true, NULL);
			}
			return;
		}
		double limit = full_area_of(server, toplevel_output(t)).height * CLOSE_PULL;
		if (pull > 6) {
			server->edge_done = true;
		}
		if ((t->swipe_pull >= limit) != (pull >= limit)) {
			shell_ipc("shell haptic tick"); /* far enough: let go and it goes into the bin */
		}
		t->swipe_anim.active = false;
		t->swipe_pull = pull;
		update_toplevel_visual(t, now_ms());
		schedule_frames(server);
		return;
	}
	if (id == server->edge_id && server->edge_kind == 7) { /* up from the bottom right corner */
		if (!server->edge_done && fi >= 0 && server->fingers[fi].y0 - ly > EDGE_TRIGGER) {
			server->edge_done = true;
			wlr_log(WLR_INFO, "swipe up from the corner: Activity");
			shell_ipc("shell activity");
		}
		return;
	}
	if (id == server->edge_id) {
		if (!server->edge_done && fi >= 0) {
			double dy = ly - server->fingers[fi].y0;
			if (dy > EDGE_TRIGGER) {
				server->edge_done = true;
				edge_action(server, server->edge_kind);
			}
		}
		return;
	}
	if (id == server->ov_touch_id) {
		ov_touch_move(server, lx, ly);
		return;
	}
	if (id == server->desk_id) {
		if (!server->desk_done && fi >= 0 && ly - server->fingers[fi].y0 > EDGE_TRIGGER) {
			server->desk_done = true;
			wlr_log(WLR_INFO, "desktop swipe down: Control Centre");
			shell_ipc("controlcenter toggle");
		}
		return;
	}
	if (id == server->touch_grab_id) {
		wlr_cursor_warp(server->cursor, NULL, lx, ly);
		process_cursor_motion(server, time);
		return;
	}
	struct wlr_touch_point *point = wlr_seat_touch_get_point(server->seat, id);
	if (point && point->surface) {
		struct gs_hit hit = hit_test(server, lx, ly);
		double sx = hit.surface == point->surface ? hit.sx : lx, sy = hit.surface == point->surface ? hit.sy : ly;
		wlr_seat_touch_notify_motion(server->seat, time, id, sx, sy);
	}
}

static void touch_release(struct gs_server *server, int32_t id, uint32_t time) {
	int fi = finger_find(server, id);
	if (id == server->edge_id) {
		server->edge_id = -1;
		struct gs_toplevel *et = server->edge_t;
		server->edge_t = NULL;
		if (server->edge_kind == 1 && et && !server->overview) {
			double pull = et->swipe_pull;
			double limit = full_area_of(server, toplevel_output(et)).height * CLOSE_PULL;
			if (pull >= limit) { /* high enough: it hops and pours into the Dock, minimised (close it from recent apps) */
				wlr_log(WLR_INFO, "swipe up: minimising %s", et->xdg_toplevel->app_id ? et->xdg_toplevel->app_id : "?");
				server->min_bounce = true;
				minimize_toplevel(et);
				server->min_bounce = false;
				et->swipe_pull = 0;
			} else if (pull > 0) { /* drops back into place; far enough for recent apps */
				et->swipe_from = pull;
				et->swipe_pull = 0;
				gs_anim_start(&et->swipe_anim, now_ms(), anim_ms(340));
				if (pull >= EDGE_TRIGGER) {
					overview_set(server, true, NULL);
				}
				schedule_frames(server);
			}
		}
		if (server->edge_kind == 5 || server->edge_kind == 6) {
			bool go = server->back_pull >= BACK_TRIGGER;
			server->back_pull = 0;
			back_visual(server, server->edge_kind, 0, 0);
			if (go) {
				send_back(server);
			}
		}
		if (!server->edge_done && fi >= 0) { /* it was just a tap near the edge: give it to whatever is there */
			touch_press_normal(server, id, time, server->fingers[fi].x0, server->fingers[fi].y0);
			touch_release_normal(server, id, time);
		}
		finger_remove(server, fi);
		return;
	}
	if (id == server->ov_touch_id) {
		finger_remove(server, fi);
		ov_touch_release(server);
		return;
	}
	if (id == server->desk_id) {
		server->desk_id = -1;
		if (!server->desk_done && fi >= 0) { /* just a tap: give it to the wallpaper (desktop widgets) */
			touch_press_normal(server, id, time, server->fingers[fi].x0, server->fingers[fi].y0);
			touch_release_normal(server, id, time);
		}
		finger_remove(server, fi);
		return;
	}
	finger_remove(server, fi);
	touch_release_normal(server, id, time);
}

static void touch_down(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, touch_down);
	struct wlr_touch_down_event *e = data;
	double lx, ly;
	wlr_cursor_absolute_to_layout_coords(server->cursor, &e->touch->base, e->x, e->y, &lx, &ly);
	touch_press(server, e->touch_id, e->time_msec, lx, ly);
}

static void touch_motion(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, touch_motion);
	struct wlr_touch_motion_event *e = data;
	double lx, ly;
	wlr_cursor_absolute_to_layout_coords(server->cursor, &e->touch->base, e->x, e->y, &lx, &ly);
	touch_move(server, e->touch_id, e->time_msec, lx, ly);
}

static void touch_up(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, touch_up);
	struct wlr_touch_up_event *e = data;
	touch_release(server, e->touch_id, e->time_msec);
}

static void touch_cancel(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, touch_cancel);
	struct wlr_touch_cancel_event *e = data;
	touch_release(server, e->touch_id, e->time_msec);
}

static void touch_frame(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, touch_frame);
	wlr_seat_touch_notify_frame(server->seat);
}

static void cursor_frame(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, cursor_frame);
	wlr_seat_pointer_notify_frame(server->seat);
}

/* ------------------------------------------------------------------ outputs */

/* Frame-rate caps per app (e.g. 30 FPS for a 3DS game on 60 Hz glasses: each frame shows twice,
 * evenly). The shell writes "app-id fps" lines to $XDG_RUNTIME_DIR/gosaab-fps-cap; read once a second
 * when it changes. A capped app is told "draw now" only every 1/fps seconds. */
#define FPS_CAPS_MAX 32
static struct { char app[128]; int fps; } fps_caps[FPS_CAPS_MAX];
static int fps_caps_n;
static time_t fps_caps_mtime;

static void fps_caps_reload(void) {
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	char path[512];
	snprintf(path, sizeof(path), "%s/gosaab-fps-cap", runtime ? runtime : "/tmp");
	struct stat st;
	if (stat(path, &st) != 0) {
		fps_caps_n = 0;
		fps_caps_mtime = 0;
		return;
	}
	if (st.st_mtime == fps_caps_mtime) {
		return;
	}
	fps_caps_mtime = st.st_mtime;
	fps_caps_n = 0;
	FILE *f = fopen(path, "r");
	if (!f) {
		return;
	}
	char app[128];
	int fps;
	while (fps_caps_n < FPS_CAPS_MAX && fscanf(f, "%127s %d", app, &fps) == 2) {
		if (fps >= 10 && fps <= 240) {
			snprintf(fps_caps[fps_caps_n].app, sizeof(fps_caps[0].app), "%s", app);
			fps_caps[fps_caps_n++].fps = fps;
		}
	}
	fclose(f);
}

static int fps_cap_for(struct gs_toplevel *t) {
	const char *app = t->xdg_toplevel ? t->xdg_toplevel->app_id : NULL;
	if (!app) {
		return 0;
	}
	for (int i = 0; i < fps_caps_n; i++) {
		if (strcasecmp(fps_caps[i].app, app) == 0) {
			return fps_caps[i].fps;
		}
	}
	return 0;
}

static int fps_caps_tick(void *data) {
	struct gs_server *server = data;
	fps_caps_reload();
	wl_event_source_timer_update(server->fps_caps_timer, 1000);
	return 0;
}

/* like wlr_scene_output_send_frame_done, but holds back capped apps until their next frame is due */

static bool send_frame_done_capped(struct wlr_scene_node *node, struct wlr_scene_output *so,
		struct timespec *now, double now_msv, bool held, bool background) {
	if (!node->enabled) {
		return held;
	}
	if (node->type == WLR_SCENE_NODE_BUFFER) {
		struct wlr_scene_frame_done_event event = { .output = so, .when = *now };
		struct wlr_scene_buffer *buffer = wlr_scene_buffer_from_node(node);
		if (background) {
			/* A live wallpaper must keep drawing even where the scene thinks it can't be seen
			 * (desktop widgets and panels over it): otherwise the app stops getting frame
			 * callbacks, its toolkit decides it's hidden, and the wallpaper freezes. */
			wl_signal_emit_mutable(&buffer->events.frame_done, &event);
		} else {
			wlr_scene_buffer_send_frame_done(buffer, &event);
		}
		return held;
	}
	if (node->type != WLR_SCENE_NODE_TREE) {
		return held;
	}
	struct gs_toplevel *t = node->data;
	if (t && fps_caps_n > 0) {
		int cap = fps_cap_for(t);
		if (cap > 0) {
			if (now_msv < t->next_frame_ms) {
				return true; /* not yet: skip this app's frame callbacks this time */
			}
			double period = 1000.0 / cap;
			t->next_frame_ms = (now_msv - t->next_frame_ms < period) ? t->next_frame_ms + period : now_msv + period;
		}
	}
	struct wlr_scene_node *child;
	wl_list_for_each(child, &wlr_scene_tree_from_node(node)->children, link) {
		held = send_frame_done_capped(child, so, now, now_msv, held,
			background || wlr_scene_tree_from_node(node) == background_tree);
	}
	return held;
}

static void output_frame(struct wl_listener *listener, void *data) {
	struct gs_output *output = wl_container_of(listener, output, frame);
	struct gs_server *server = output->server;
	bool animating = tick_animations(server);
	struct wlr_scene_output *scene_output = wlr_scene_get_scene_output(server->scene, output->wlr_output);
	wlr_scene_output_commit(scene_output, NULL);
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	/* wallpapers get frame callbacks unless an app fills the screen (no point drawing then) */
	background_tree = server->layers.background;
	struct gs_toplevel *ft;
	wl_list_for_each(ft, &server->toplevels, link) {
		if (ft->mapped && !ft->minimized && ft->ws == server->ws && (ft->maximized || ft->fullscreen)) {
			background_tree = NULL;
			break;
		}
	}
	bool held = send_frame_done_capped(&server->scene->tree.node, scene_output, &now, now_ms(), false, false);
	if (animating || held) { /* a capped app is waiting: keep frames coming until it is due */
		wlr_output_schedule_frame(output->wlr_output);
	}
}

static void output_request_state(struct wl_listener *listener, void *data) {
	struct gs_output *output = wl_container_of(listener, output, request_state);
	const struct wlr_output_event_request_state *event = data;
	wlr_output_commit_state(output->wlr_output, event->state);
	wlr_scene_optimized_blur_set_size(output->server->layers.blur, output->wlr_output->width,
		output->wlr_output->height);
	arrange_layers(output->server);
}

/* ---- several screens: Display settings (wlr-output-management) and unplugging */

static void update_output_config(struct gs_server *server) {
	struct wlr_output_configuration_v1 *config = wlr_output_configuration_v1_create();
	struct gs_output *output;
	wl_list_for_each(output, &server->outputs, link) {
		struct wlr_output_configuration_head_v1 *head =
			wlr_output_configuration_head_v1_create(config, output->wlr_output);
		struct wlr_box box;
		wlr_output_layout_get_box(server->output_layout, output->wlr_output, &box);
		head->state.enabled = output->wlr_output->enabled;
		head->state.x = box.x;
		head->state.y = box.y;
	}
	wlr_output_manager_v1_set_configuration(server->output_mgr, config);
}

/* windows left on a screen that went away (glasses unplugged) come back to the main screen */
static void rescue_windows(struct gs_server *server) {
	struct gs_toplevel *t;
	wl_list_for_each(t, &server->toplevels, link) {
		double cx = t->tree->node.x + frame_w(t) / 2.0, cy = t->tree->node.y + frame_h(t) / 2.0;
		if (t->mapped && wlr_output_layout_output_at(server->output_layout, cx, cy) == NULL) {
			struct wlr_box area = usable_area_of(server, first_output(server));
			wlr_scene_node_set_position(&t->tree->node, area.x + (area.width - frame_w(t)) / 2,
				area.y + (area.height - frame_h(t)) / 2);
			t->maximized = t->tiled = false;
		}
	}
}

static void layout_change(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, layout_change);
	arrange_layers(server);
	rescue_windows(server);
	update_output_config(server);
	schedule_frames(server);
}

static void output_mgr_apply_or_test(struct gs_server *server, struct wlr_output_configuration_v1 *config, bool test) {
	bool ok = true;
	struct wlr_output_configuration_head_v1 *head;
	wl_list_for_each(head, &config->heads, link) {
		struct wlr_output *wo = head->state.output;
		struct wlr_output_state state;
		wlr_output_state_init(&state);
		wlr_output_head_v1_state_apply(&head->state, &state);
		ok = ok && (test ? wlr_output_test_state(wo, &state) : wlr_output_commit_state(wo, &state));
		wlr_output_state_finish(&state);
		if (ok && !test && wo->scale > server->scale) {
			server->scale = wo->scale; /* title text drawn sharp at the new scale */
		}
		if (ok && !test) {
			if (head->state.enabled) {
				wlr_output_layout_add(server->output_layout, wo, head->state.x, head->state.y);
			} else {
				wlr_output_layout_remove(server->output_layout, wo);
			}
		}
	}
	if (ok) {
		wlr_output_configuration_v1_send_succeeded(config);
	} else {
		wlr_output_configuration_v1_send_failed(config);
	}
	wlr_output_configuration_v1_destroy(config);
	if (!test) {
		update_output_config(server);
	}
}

static void output_mgr_apply(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, output_mgr_apply);
	output_mgr_apply_or_test(server, data, false);
}

static void output_mgr_test(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, output_mgr_test);
	output_mgr_apply_or_test(server, data, true);
}

static void output_power_set_mode(struct wl_listener *listener, void *data) {
	struct wlr_output_power_v1_set_mode_event *event = data;
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, event->mode == ZWLR_OUTPUT_POWER_V1_MODE_ON);
	wlr_output_commit_state(event->output, &state);
	wlr_output_state_finish(&state);
	if (event->mode == ZWLR_OUTPUT_POWER_V1_MODE_ON) {
		wlr_output_schedule_frame(event->output);
	}
}

static void output_destroy(struct wl_listener *listener, void *data) {
	struct gs_output *output = wl_container_of(listener, output, destroy);
	wl_list_remove(&output->frame.link);
	wl_list_remove(&output->request_state.link);
	wl_list_remove(&output->destroy.link);
	wl_list_remove(&output->link);
	free(output);
}

static void server_new_output(struct wl_listener *listener, void *data) {
	struct gs_server *server = wl_container_of(listener, server, new_output);
	struct wlr_output *wlr_output = data;
	wlr_output_init_render(wlr_output, server->allocator, server->renderer);
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	struct wlr_output_mode *mode = wlr_output_preferred_mode(wlr_output);
	if (mode != NULL) {
		wlr_output_state_set_mode(&state, mode);
	} else if (wlr_output_is_headless(wlr_output)) {
		const char *size = getenv("GOSAAB_HEADLESS_SIZE");
		int w = 1920, h = 1080;
		if (size) {
			sscanf(size, "%dx%d", &w, &h);
		}
		wlr_output_state_set_custom_mode(&state, w, h, 60000);
	}
	/* Screen scale: what you picked in Settings > Display (GOSAAB_SCALE), else chosen from the screen's
	 * size like Windows' recommended scale (a 10" 2560x1600 GPD was unreadable at 100%) */
	{
		int pw = mode ? mode->width : wlr_output->width, ph = mode ? mode->height : wlr_output->height;
		const char *want = getenv("GOSAAB_SCALE");
		float sc = want && atof(want) >= 1.0 ? (float)atof(want) : 0;
		if (sc <= 0) {
			const char *n = wlr_output->name ? wlr_output->name : "";
			bool internal = strncmp(n, "eDP", 3) == 0 || strncmp(n, "LVDS", 4) == 0 || strncmp(n, "DSI", 3) == 0;
			sc = gs_auto_scale(pw, ph, wlr_output->phys_width, wlr_output->phys_height, internal);
		}
		if (sc > 1.0f) {
			wlr_output_state_set_scale(&state, sc);
			wlr_log(WLR_INFO, "%s: %dx%d, %dx%d mm -> scale %.2f", wlr_output->name, pw, ph,
				wlr_output->phys_width, wlr_output->phys_height, sc);
		}
	}
	if (getenv("GOSAAB_VRR") && wlr_output->adaptive_sync_supported) { /* VRR / FreeSync when switched on */
		wlr_output_state_set_adaptive_sync_enabled(&state, true);
		if (!wlr_output_test_state(wlr_output, &state)) {
			wlr_output_state_set_adaptive_sync_enabled(&state, false);
		}
	}
	wlr_output_commit_state(wlr_output, &state);
	wlr_output_state_finish(&state);
	if (wlr_output->scale > server->scale) {
		server->scale = wlr_output->scale;
	}

	struct gs_output *output = calloc(1, sizeof(*output));
	output->wlr_output = wlr_output;
	output->server = server;
	output->frame.notify = output_frame;
	wl_signal_add(&wlr_output->events.frame, &output->frame);
	output->request_state.notify = output_request_state;
	wl_signal_add(&wlr_output->events.request_state, &output->request_state);
	output->destroy.notify = output_destroy;
	wl_signal_add(&wlr_output->events.destroy, &output->destroy);
	wl_list_insert(&server->outputs, &output->link);

	struct wlr_output_layout_output *l_output = wlr_output_layout_add_auto(server->output_layout, wlr_output);
	struct wlr_scene_output *scene_output = wlr_scene_output_create(server->scene, wlr_output);
	wlr_scene_output_layout_add_output(server->scene_layout, l_output, scene_output);
	wlr_scene_optimized_blur_set_size(server->layers.blur, wlr_output->width, wlr_output->height);
	arrange_layers(server);
	if (wl_list_length(&server->outputs) == 1) {
		fade_in(server); /* signing in: the desktop fades in */
	}
}

/* ------------------------------------------------------------------ signals and test hooks */

static int handle_sigusr1(int sig, void *data) {
	close_toplevel(focused_toplevel(data));
	return 0;
}

static int handle_sigusr2(int sig, void *data) {
	minimize_toplevel(focused_toplevel(data));
	return 0;
}

static int handle_sigoverview(int sig, void *data) {
	struct gs_server *server = data;
	overview_set(server, !server->overview, NULL);
	return 0;
}

/* On a crash, write where it happened to the log (helps fix bugs reported from real devices). */
static void crash_handler(int sig) {
	void *frames[48];
	int n = backtrace(frames, 48);
	dprintf(2, "gosaab-wm crashed (signal %d). Backtrace:\n", sig);
	backtrace_symbols_fd(frames, n, 2);
	signal(sig, SIG_DFL);
	raise(sig);
}

/* Settings changed the touchpad options (it sends SIGRTMIN+2) */
static int handle_input_settings(int sig, void *data) {
	struct gs_server *server = data;
	for (int i = 0; i < server->npointers; i++) {
		configure_pointer(server->pointers[i]);
	}
	touch_settings_load(server); /* how long the big touch buttons stay */
	return 0;
}

static int handle_sigterm(int sig, void *data) {
	struct gs_server *server = data;
	wl_display_terminate(server->display);
	return 0;
}

/* GOSAAB_TEST_CLICKS: a file the test appends "x y" lines to; each new line is one click. */
static struct wl_event_source *test_click_timer;
static long test_click_offset;

static int test_click_tick(void *data) {
	struct gs_server *server = data;
	FILE *f = fopen(getenv("GOSAAB_TEST_CLICKS"), "r");
	if (f) {
		fseek(f, test_click_offset, SEEK_SET);
		char line[128];
		while (fgets(line, sizeof(line), f) != NULL && strchr(line, '\n') != NULL) {
			double x, y, x2, y2;
			int n;
			if (strncmp(line, "overview", 8) == 0) {
				overview_set(server, !server->overview, NULL);
			} else if (sscanf(line, "swipe3 %lf", &y) == 1) { /* a three-finger touchpad swipe, dy */
				three_finger_swipe(server, 0, y);
			} else if (sscanf(line, "ws %d", &n) == 1) {
				workspace_switch(server, n - 1);
			} else if (sscanf(line, "movews %d", &n) == 1) {
				move_to_workspace(focused_toplevel(server), n - 1);
			} else if (sscanf(line, "move %lf %lf", &x, &y) == 2) { /* the mouse moves there (hover) */
				wlr_cursor_warp(server->cursor, NULL, x, y);
				reveal_update(server);
				process_cursor_motion(server, (uint32_t)now_ms());
				wlr_seat_pointer_notify_frame(server->seat); /* apps act on pointer events at the frame */
				wlr_log(WLR_INFO, "test move %.0f,%.0f: pointer focus %p, caps %u", x, y,
					(void *)server->seat->pointer_state.focused_surface, server->seat->capabilities);
			} else if (strncmp(line, "touchreset", 10) == 0) { /* the touch buttons' time ran out */
				chrome_set(server, false);
			} else if (sscanf(line, "swipe %lf %lf %lf %lf", &x, &y, &x2, &y2) == 4) { /* one finger swipe */
				touch_press(server, 8, 0, x, y);
				for (int i = 1; i <= 10; i++) {
					touch_move(server, 8, 0, x + (x2 - x) * i / 10, y + (y2 - y) * i / 10);
				}
				touch_release(server, 8, 0);
			} else if (sscanf(line, "swipehold %lf %lf %lf %lf", &x, &y, &x2, &y2) == 4) { /* ...and keep it down */
				touch_press(server, 8, 0, x, y);
				for (int i = 1; i <= 10; i++) {
					touch_move(server, 8, 0, x + (x2 - x) * i / 10, y + (y2 - y) * i / 10);
				}
			} else if (strncmp(line, "lift", 4) == 0) {
				touch_release(server, 8, 0);
			} else if (sscanf(line, "tap %lf %lf", &x, &y) == 2) { /* a finger tap on the touchscreen */
				touch_press(server, 7, 0, x, y);
				touch_release(server, 7, 0);
			} else if (sscanf(line, "drag %lf %lf %lf %lf", &x, &y, &x2, &y2) == 4) { /* mouse drag */
				wlr_cursor_warp(server->cursor, NULL, x, y);
				press_at(server, x, y);
				for (int i = 1; i <= 10; i++) {
					wlr_cursor_warp(server->cursor, NULL, x + (x2 - x) * i / 10, y + (y2 - y) * i / 10);
					process_cursor_motion(server, 0);
				}
				release_grab(server);
			} else if (sscanf(line, "%lf %lf", &x, &y) == 2) {
				wlr_cursor_warp(server->cursor, NULL, x, y);
				press_at(server, x, y);
				server->cursor_mode = CURSOR_PASSTHROUGH;
				server->grabbed = NULL;
			}
			schedule_frames(server);
			test_click_offset = ftell(f);
		}
		fclose(f);
	}
	wl_event_source_timer_update(test_click_timer, 100);
	return 0;
}

/* X11 apps (Steam, Wine, older games) run through xwayland-satellite, which turns each X11
 * window into a normal Wayland window, so they get Gill(OS) title bars and animations too. */
static bool in_path(const char *program) {
	const char *path = getenv("PATH");
	if (path == NULL) {
		path = "/usr/local/bin:/usr/bin:/bin";
	}
	char dirs[4096];
	snprintf(dirs, sizeof(dirs), "%s", path);
	for (char *save = NULL, *dir = strtok_r(dirs, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
		char full[4352];
		snprintf(full, sizeof(full), "%s/%s", dir, program);
		if (access(full, X_OK) == 0) {
			return true;
		}
	}
	return false;
}

static pid_t start_xwayland(void) {
	/* (not system(): SIGCHLD is ignored, so system() can't report the result) */
	if (getenv("GOSAAB_NO_XWAYLAND") || !in_path("xwayland-satellite")) {
		return -1;
	}
	for (int n = 0; n < 32; n++) {
		char sock[64], lock[64];
		snprintf(sock, sizeof(sock), "/tmp/.X11-unix/X%d", n);
		snprintf(lock, sizeof(lock), "/tmp/.X%d-lock", n);
		if (access(sock, F_OK) == 0 || access(lock, F_OK) == 0) {
			continue;
		}
		char display[16], cmd[64];
		snprintf(display, sizeof(display), ":%d", n);
		snprintf(cmd, sizeof(cmd), "exec xwayland-satellite %s", display);
		setenv("DISPLAY", display, true);
		pid_t pid = spawn(cmd);
		const char *runtime = getenv("XDG_RUNTIME_DIR");
		if (runtime) { /* lets tests and helper scripts find the X11 display */
			char path[512];
			snprintf(path, sizeof(path), "%s/gosaab-wm.display", runtime);
			FILE *f = fopen(path, "w");
			if (f) {
				fprintf(f, "%s\n", display);
				fclose(f);
			}
		}
		wlr_log(WLR_INFO, "X11 apps: xwayland-satellite on DISPLAY=%s", display);
		return pid;
	}
	return -1;
}

static void write_socket_file(const char *socket) {
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	if (runtime == NULL) {
		return;
	}
	char path[512];
	snprintf(path, sizeof(path), "%s/gosaab-wm.socket", runtime);
	FILE *f = fopen(path, "w");
	if (f) {
		fprintf(f, "%s\n", socket);
		fclose(f);
	}
}

/* ------------------------------------------------------------------ main */

int main(int argc, char *argv[]) {
	wlr_log_init(getenv("GOSAAB_WM_DEBUG") ? WLR_DEBUG : WLR_INFO, NULL);
	char *startup_cmd = NULL;
	int c;
	while ((c = getopt(argc, argv, "s:hv")) != -1) {
		switch (c) {
		case 's':
			startup_cmd = optarg;
			break;
		case 'v':
			printf("gosaab-wm %s\n", GOSAAB_WM_VERSION);
			return 0;
		default:
			printf("Usage: %s [-s startup command]\n", argv[0]);
			return 0;
		}
	}

	struct gs_server server = {0};
	server.scale = 1.0f;
	server.display = wl_display_create();
	struct wl_event_loop *loop = wl_display_get_event_loop(server.display);
	server.fps_caps_timer = wl_event_loop_add_timer(loop, fps_caps_tick, &server);
	wl_event_source_timer_update(server.fps_caps_timer, 1000);
	server.backend = wlr_backend_autocreate(loop, NULL);
	if (server.backend == NULL) {
		wlr_log(WLR_ERROR, "failed to create backend");
		return 1;
	}
	/* GOSAAB_RENDER_CARD lets tests render on a virtual KMS card (vkms) */
	const char *card = getenv("GOSAAB_RENDER_CARD");
	if (card != NULL) {
		int fd = open(card, O_RDWR | O_CLOEXEC);
		server.renderer = fd >= 0 ? fx_renderer_create_with_drm_fd(fd) : NULL;
	} else {
		server.renderer = fx_renderer_create(server.backend);
	}
	if (server.renderer == NULL) {
		wlr_log(WLR_ERROR, "failed to create renderer");
		return 1;
	}
	wlr_renderer_init_wl_display(server.renderer, server.display);
	server.allocator = wlr_allocator_autocreate(server.backend, server.renderer);
	if (server.allocator == NULL) {
		wlr_log(WLR_ERROR, "failed to create allocator");
		return 1;
	}

	wlr_compositor_create(server.display, 6, server.renderer);
	wlr_subcompositor_create(server.display);
	wlr_data_device_manager_create(server.display);
	wlr_primary_selection_v1_device_manager_create(server.display);
	struct stat ns_st;
	own_pid_ns = stat("/proc/self/ns/pid", &ns_st) == 0 ? ns_st.st_ino : 0;
	wl_display_set_global_filter(server.display, global_filter, NULL);
	wlr_data_control_manager_v1_create(server.display);
	struct wlr_virtual_keyboard_manager_v1 *vkbd_mgr = wlr_virtual_keyboard_manager_v1_create(server.display);
	wlr_viewporter_create(server.display);
	wlr_single_pixel_buffer_manager_v1_create(server.display);
	wlr_fractional_scale_manager_v1_create(server.display, 1);
	wlr_presentation_create(server.display, server.backend, 2);
	wlr_export_dmabuf_manager_v1_create(server.display);
	wlr_screencopy_manager_v1_create(server.display);
	wlr_gamma_control_manager_v1_create(server.display);
	server.idle_notifier = wlr_idle_notifier_v1_create(server.display);
	server.idle_inhibit = wlr_idle_inhibit_v1_create(server.display);
	server.new_inhibitor.notify = handle_new_inhibitor;
	wl_signal_add(&server.idle_inhibit->events.new_inhibitor, &server.new_inhibitor);

	server.output_layout = wlr_output_layout_create(server.display);
	server.layout_change.notify = layout_change;
	wl_signal_add(&server.output_layout->events.change, &server.layout_change);
	server.output_mgr = wlr_output_manager_v1_create(server.display);
	server.output_mgr_apply.notify = output_mgr_apply;
	wl_signal_add(&server.output_mgr->events.apply, &server.output_mgr_apply);
	server.output_mgr_test.notify = output_mgr_test;
	wl_signal_add(&server.output_mgr->events.test, &server.output_mgr_test);
	server.power_mgr = wlr_output_power_manager_v1_create(server.display);
	server.output_power_set_mode.notify = output_power_set_mode;
	wl_signal_add(&server.power_mgr->events.set_mode, &server.output_power_set_mode);
	wlr_xdg_output_manager_v1_create(server.display, server.output_layout);
	wl_list_init(&server.outputs);
	server.new_output.notify = server_new_output;
	wl_signal_add(&server.backend->events.new_output, &server.new_output);

	/* Scene layers, bottom to top */
	server.scene = wlr_scene_create();
	server.scene_layout = wlr_scene_attach_output_layout(server.scene, server.output_layout);
	/* macOS-like frosted glass: soft, slightly darkened, colours a little more vivid */
	wlr_scene_set_blur_data(server.scene, 3, 6, 0.02f, 0.92f, 0.92f, 1.35f);
	server.layers.background = wlr_scene_tree_create(&server.scene->tree);
	server.layers.backdrop = wlr_scene_rect_create(server.layers.background, 0, 0,
		(float[4]){ 0.04f, 0.05f, 0.10f, 1.0f });
	server.layers.bottom = wlr_scene_tree_create(&server.scene->tree);
	server.layers.dim = wlr_scene_tree_create(&server.scene->tree);
	server.layers.dim_rect = wlr_scene_rect_create(server.layers.dim, 0, 0, (float[4]){ 0, 0, 0, 0 });
	wlr_scene_node_set_enabled(&server.layers.dim_rect->node, false);
	server.layers.blur = wlr_scene_optimized_blur_create(&server.scene->tree, 0, 0);
	server.layers.toplevels = wlr_scene_tree_create(&server.scene->tree);
	server.layers.closing = wlr_scene_tree_create(&server.scene->tree);
	server.snap_preview = wlr_scene_rect_create(server.layers.closing, 0, 0, (float[4]){ 0.10f, 0.10f, 0.12f, 0.18f });
	wlr_scene_rect_set_corner_radii(server.snap_preview, corner_radii_all(CORNER_RADIUS));
	wlr_scene_node_set_enabled(&server.snap_preview->node, false);
	server.layers.top = wlr_scene_tree_create(&server.scene->tree);
	server.layers.docked = wlr_scene_tree_create(&server.scene->tree); /* minimised windows' Dock thumbnails */
	server.layers.overlay = wlr_scene_tree_create(&server.scene->tree);
	server.lock_tree = wlr_scene_tree_create(&server.scene->tree);
	server.fade_rect = wlr_scene_rect_create(&server.scene->tree, 0, 0, (float[4]){ 0, 0, 0, 1 });
	server.lock_bg = wlr_scene_rect_create(server.lock_tree, 0, 0, (float[4]){ 0.02f, 0.02f, 0.04f, 1.0f });
	wlr_scene_node_set_enabled(&server.lock_tree->node, false);

	wl_list_init(&server.toplevels);
	wl_list_init(&server.closing);
	server.xdg_shell = wlr_xdg_shell_create(server.display, 6);
	server.new_xdg_toplevel.notify = server_new_xdg_toplevel;
	wl_signal_add(&server.xdg_shell->events.new_toplevel, &server.new_xdg_toplevel);
	server.new_xdg_popup.notify = server_new_xdg_popup;
	wl_signal_add(&server.xdg_shell->events.new_popup, &server.new_xdg_popup);

	wl_list_init(&server.layer_surfaces);
	server.layer_shell = wlr_layer_shell_v1_create(server.display, 4);
	server.new_layer_surface.notify = server_new_layer_surface;
	wl_signal_add(&server.layer_shell->events.new_surface, &server.new_layer_surface);

	server.foreign_mgr = wlr_foreign_toplevel_manager_v1_create(server.display);
	server.relative_pointer_mgr = wlr_relative_pointer_manager_v1_create(server.display);
	server.pointer_constraints = wlr_pointer_constraints_v1_create(server.display);
	server.new_constraint.notify = handle_new_constraint;
	wl_signal_add(&server.pointer_constraints->events.new_constraint, &server.new_constraint);
	server.xdg_activation = wlr_xdg_activation_v1_create(server.display);
	server.request_activate.notify = handle_request_activate;
	wl_signal_add(&server.xdg_activation->events.request_activate, &server.request_activate);
	server.lock_mgr = wlr_session_lock_manager_v1_create(server.display);
	server.new_lock.notify = handle_new_lock;
	wl_signal_add(&server.lock_mgr->events.new_lock, &server.new_lock);
	server.decoration_mgr = wlr_xdg_decoration_manager_v1_create(server.display);
	server.new_decoration.notify = handle_new_decoration;
	wl_signal_add(&server.decoration_mgr->events.new_toplevel_decoration, &server.new_decoration);

	server.cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(server.cursor, server.output_layout);
	server.cursor_mgr = wlr_xcursor_manager_create(getenv("XCURSOR_THEME"), 24);
	server.cursor_shape_mgr = wlr_cursor_shape_manager_v1_create(server.display, 1);
	server.request_cursor_shape.notify = request_cursor_shape;
	wl_signal_add(&server.cursor_shape_mgr->events.request_set_shape, &server.request_cursor_shape);
	server.cursor_motion.notify = cursor_motion;
	wl_signal_add(&server.cursor->events.motion, &server.cursor_motion);
	server.cursor_motion_absolute.notify = cursor_motion_absolute;
	wl_signal_add(&server.cursor->events.motion_absolute, &server.cursor_motion_absolute);
	server.cursor_button.notify = cursor_button;
	wl_signal_add(&server.cursor->events.button, &server.cursor_button);
	server.cursor_axis.notify = cursor_axis;
	wl_signal_add(&server.cursor->events.axis, &server.cursor_axis);
	server.cursor_frame.notify = cursor_frame;
	wl_signal_add(&server.cursor->events.frame, &server.cursor_frame);
	server.swipe_begin.notify = swipe_begin;
	wl_signal_add(&server.cursor->events.swipe_begin, &server.swipe_begin);
	server.swipe_update.notify = swipe_update;
	wl_signal_add(&server.cursor->events.swipe_update, &server.swipe_update);
	server.swipe_end.notify = swipe_end;
	wl_signal_add(&server.cursor->events.swipe_end, &server.swipe_end);
	server.gestures = wlr_pointer_gestures_v1_create(server.display);
	server.pinch_begin.notify = pinch_begin;
	wl_signal_add(&server.cursor->events.pinch_begin, &server.pinch_begin);
	server.pinch_update.notify = pinch_update;
	wl_signal_add(&server.cursor->events.pinch_update, &server.pinch_update);
	server.pinch_end.notify = pinch_end;
	wl_signal_add(&server.cursor->events.pinch_end, &server.pinch_end);
	server.hold_begin.notify = hold_begin;
	wl_signal_add(&server.cursor->events.hold_begin, &server.hold_begin);
	server.hold_end.notify = hold_end;
	wl_signal_add(&server.cursor->events.hold_end, &server.hold_end);
	server.touch_grab_id = -1;
	server.edge_id = -1;
	server.ov_touch_id = -1;
	server.desk_id = -1;
	server.bin_timer = wl_event_loop_add_timer(loop, bin_timer_tick, &server);
	server.menu_hover = -1;
	server.hover_timer = wl_event_loop_add_timer(loop, hover_tick, &server);
	server.touch_timer = wl_event_loop_add_timer(loop, touch_timer_tick, &server);
	touch_settings_load(&server);
	wl_list_init(&server.text_inputs);
	server.text_input_mgr = wlr_text_input_manager_v3_create(server.display);
	server.new_text_input.notify = handle_new_text_input;
	wl_signal_add(&server.text_input_mgr->events.new_text_input, &server.new_text_input);
	server.touch_down.notify = touch_down;
	wl_signal_add(&server.cursor->events.touch_down, &server.touch_down);
	server.touch_up.notify = touch_up;
	wl_signal_add(&server.cursor->events.touch_up, &server.touch_up);
	server.touch_motion.notify = touch_motion;
	wl_signal_add(&server.cursor->events.touch_motion, &server.touch_motion);
	server.touch_cancel.notify = touch_cancel;
	wl_signal_add(&server.cursor->events.touch_cancel, &server.touch_cancel);
	server.touch_frame.notify = touch_frame;
	wl_signal_add(&server.cursor->events.touch_frame, &server.touch_frame);

	wl_list_init(&server.keyboards);
	server.new_virtual_keyboard.notify = server_new_virtual_keyboard;
	wl_signal_add(&vkbd_mgr->events.new_virtual_keyboard, &server.new_virtual_keyboard);
	server.new_input.notify = server_new_input;
	wl_signal_add(&server.backend->events.new_input, &server.new_input);
	server.seat = wlr_seat_create(server.display, "seat0");
	/* a pointer from the start (a mouse or touchpad can arrive any time; headless CI has none, and
	 * without it no app ever got hover - the Dock's zoom couldn't be tested) */
	wlr_seat_set_capabilities(server.seat, WL_SEAT_CAPABILITY_POINTER);
	server.request_cursor.notify = seat_request_cursor;
	wl_signal_add(&server.seat->events.request_set_cursor, &server.request_cursor);
	server.request_set_selection.notify = seat_request_set_selection;
	wl_signal_add(&server.seat->events.request_set_selection, &server.request_set_selection);
	server.request_set_primary_selection.notify = seat_request_set_primary_selection;
	wl_signal_add(&server.seat->events.request_set_primary_selection, &server.request_set_primary_selection);

	wl_event_loop_add_signal(loop, SIGUSR1, handle_sigusr1, &server);
	wl_event_loop_add_signal(loop, SIGUSR2, handle_sigusr2, &server);
	wl_event_loop_add_signal(loop, SIGRTMIN + 1, handle_sigoverview, &server);
	wl_event_loop_add_signal(loop, SIGRTMIN + 2, handle_input_settings, &server); /* the shell asks for Mission Control */
	wl_event_loop_add_signal(loop, SIGTERM, handle_sigterm, &server);
	wl_event_loop_add_signal(loop, SIGINT, handle_sigterm, &server);
	signal(SIGCHLD, SIG_IGN);
	signal(SIGPIPE, SIG_IGN); /* a client vanishing mid-write must never take the desktop down */
	signal(SIGSEGV, crash_handler);
	signal(SIGABRT, crash_handler);
	if (getenv("GOSAAB_TEST_CLICKS")) {
		test_click_timer = wl_event_loop_add_timer(loop, test_click_tick, &server);
		wl_event_source_timer_update(test_click_timer, 100);
	}

	const char *socket = wl_display_add_socket_auto(server.display);
	if (!socket) {
		wlr_backend_destroy(server.backend);
		return 1;
	}
	if (!wlr_backend_start(server.backend)) {
		wlr_backend_destroy(server.backend);
		wl_display_destroy(server.display);
		return 1;
	}
	setenv("WAYLAND_DISPLAY", socket, true);
	setenv("XDG_CURRENT_DESKTOP", "Gill-OSaab", true);
	server.xwayland_pid = start_xwayland();
	write_socket_file(socket);
	spawn(startup_cmd);
	wlr_log(WLR_INFO, "gosaab-wm %s running on WAYLAND_DISPLAY=%s", GOSAAB_WM_VERSION, socket);
	wl_display_run(server.display);

	if (test_click_timer) {
		wl_event_source_remove(test_click_timer);
	}
	server.shutting_down = true;
	if (server.xwayland_pid > 0) {
		kill(server.xwayland_pid, SIGTERM);
	}
	wl_display_destroy_clients(server.display);
	struct wl_listener *server_listeners[] = {
		&server.new_xdg_toplevel, &server.new_xdg_popup, &server.new_layer_surface, &server.new_decoration,
		&server.cursor_motion, &server.cursor_motion_absolute, &server.cursor_button, &server.cursor_axis,
		&server.cursor_frame, &server.request_cursor_shape, &server.new_input, &server.new_virtual_keyboard, &server.request_cursor,
		&server.request_set_selection, &server.request_set_primary_selection, &server.new_output,
		&server.new_constraint, &server.request_activate, &server.new_lock, &server.new_inhibitor,
		&server.swipe_begin, &server.swipe_update, &server.swipe_end, &server.pinch_begin, &server.pinch_update,
		&server.pinch_end, &server.hold_begin, &server.hold_end, &server.touch_down, &server.touch_up,
		&server.touch_motion, &server.touch_cancel, &server.touch_frame, &server.new_text_input,
		&server.layout_change, &server.output_mgr_apply, &server.output_mgr_test, &server.output_power_set_mode,
	};
	for (size_t i = 0; i < sizeof(server_listeners) / sizeof(server_listeners[0]); i++) {
		wl_list_remove(&server_listeners[i]->link);
	}
	wlr_scene_node_destroy(&server.scene->tree.node);
	wlr_xcursor_manager_destroy(server.cursor_mgr);
	wlr_cursor_destroy(server.cursor);
	wlr_allocator_destroy(server.allocator);
	wlr_renderer_destroy(server.renderer);
	wlr_backend_destroy(server.backend);
	wl_display_destroy(server.display);
	return 0;
}
