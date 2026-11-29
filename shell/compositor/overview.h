/* Mission Control layout for gosaab-wm (pure function, unit-tested).
 * Places n windows in a tidy grid inside an area, never enlarging them. */
#ifndef GOSAAB_OVERVIEW_H
#define GOSAAB_OVERVIEW_H

#include <math.h>

struct gs_slot {
	double cx, cy;  /* centre of the window in the overview */
	double scale;   /* <= 1 */
};

static inline void gs_overview_layout(int n, const int *w, const int *h,
		int ax, int ay, int aw, int ah, struct gs_slot *out) {
	if (n <= 0) {
		return;
	}
	/* pick the column count that wastes the least space for this screen's shape */
	int best_cols = 1;
	double best_score = -1;
	for (int cols = 1; cols <= n; cols++) {
		int rows = (n + cols - 1) / cols;
		double cw = (double)aw / cols, ch = (double)ah / rows;
		double score = 0;
		for (int i = 0; i < n; i++) {
			double s = fmin(1.0, fmin(cw * 0.86 / (w[i] > 0 ? w[i] : 1), ch * 0.86 / (h[i] > 0 ? h[i] : 1)));
			score += s * s * w[i] * h[i];
		}
		if (score > best_score + 1e-6) {
			best_score = score;
			best_cols = cols;
		}
	}
	int cols = best_cols, rows = (n + cols - 1) / cols;
	double cw = (double)aw / cols, ch = (double)ah / rows;
	for (int i = 0; i < n; i++) {
		int r = i / cols, c = i % cols;
		int in_row = (r == rows - 1) ? n - r * cols : cols; /* centre a short last row */
		double row_x = ax + (aw - in_row * cw) / 2.0;
		out[i].cx = row_x + c * cw + cw / 2.0;
		out[i].cy = ay + r * ch + ch / 2.0;
		out[i].scale = fmin(1.0, fmin(cw * 0.86 / (w[i] > 0 ? w[i] : 1), ch * 0.86 / (h[i] > 0 ? h[i] : 1)));
	}
}

/* Recent apps as cards, like Safari's tab overview: equal cards in a grid that scrolls vertically
 * without end (no pages), each window fitted inside its card. Cards keep their order, so closing one
 * slides the next into its place. scroll is how far the list is scrolled (px); the grid fills the
 * area's width, 2-4 columns depending on it. Returns the content height (for the scroll limit). */
#define GS_CARD_GAP 28
#define GS_CARD_LABEL 40
struct gs_cards {
	int cols;
	double card_w, card_h; /* the box each window is fitted into */
	double pitch;          /* card + label + gap, top to top */
};

static inline struct gs_cards gs_cards_grid(int aw) {
	struct gs_cards g;
	g.cols = aw / 470;
	if (g.cols < 2) g.cols = 2;
	if (g.cols > 4) g.cols = 4;
	g.card_w = (aw - GS_CARD_GAP * (g.cols - 1)) / (double)g.cols;
	g.card_h = g.card_w * 0.62;
	g.pitch = g.card_h + GS_CARD_LABEL + GS_CARD_GAP;
	return g;
}

static inline double gs_cards_layout(int n, const int *w, const int *h, int ax, int ay, int aw, double scroll,
		struct gs_slot *out) {
	struct gs_cards g = gs_cards_grid(aw);
	int rows = (n + g.cols - 1) / g.cols;
	for (int i = 0; i < n; i++) {
		int r = i / g.cols, c = i % g.cols;
		out[i].cx = ax + c * (g.card_w + GS_CARD_GAP) + g.card_w / 2.0;
		out[i].cy = ay + r * g.pitch + GS_CARD_LABEL + g.card_h / 2.0 - scroll; /* name above the card */
		double s = fmin(g.card_w / (w[i] > 0 ? w[i] : 1), g.card_h / (h[i] > 0 ? h[i] : 1));
		out[i].scale = fmin(1.0, s);
	}
	return rows > 0 ? rows * g.pitch - GS_CARD_GAP : 0;
}

#endif
