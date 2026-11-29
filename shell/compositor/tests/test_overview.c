/* Unit tests for the Mission Control layout. */
#include <stdio.h>
#include "../anim.h"
#include "../overview.h"
#include "../genie.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
	struct gs_slot s[9];
	int w1[] = { 800 }, h1[] = { 500 };
	gs_overview_layout(1, w1, h1, 0, 0, 1920, 1080, s);
	EXPECT(s[0].scale == 1.0 && s[0].cx == 960 && s[0].cy == 540); /* one small window: centred, not enlarged */

	int w4[] = { 1920, 1920, 1000, 600 }, h4[] = { 1080, 1080, 700, 400 };
	gs_overview_layout(4, w4, h4, 0, 0, 1920, 1080, s);
	for (int i = 0; i < 4; i++) {
		EXPECT(s[i].scale > 0.2 && s[i].scale <= 1.0);
		double hw = w4[i] * s[i].scale / 2, hh = h4[i] * s[i].scale / 2;
		EXPECT(s[i].cx - hw >= 0 && s[i].cx + hw <= 1920 && s[i].cy - hh >= 0 && s[i].cy + hh <= 1080);
		for (int j = 0; j < i; j++) { /* no two windows overlap */
			double hw2 = w4[j] * s[j].scale / 2, hh2 = h4[j] * s[j].scale / 2;
			int apart = s[i].cx + hw <= s[j].cx - hw2 || s[j].cx + hw2 <= s[i].cx - hw ||
				s[i].cy + hh <= s[j].cy - hh2 || s[j].cy + hh2 <= s[i].cy - hh;
			EXPECT(apart);
		}
	}
	int w3[] = { 900, 900, 900 }, h3[] = { 600, 600, 600 };
	gs_overview_layout(3, w3, h3, 0, 30, 1920, 960, s);
	EXPECT(s[0].cy >= 30);

	/* recent-apps cards: equal cards, same order, continuous vertical scroll */
	int wc[7], hc[7];
	for (int i = 0; i < 7; i++) { wc[i] = i % 2 ? 1920 : 800; hc[i] = i % 2 ? 1080 : 1000; }
	struct gs_slot c[7];
	struct gs_cards g = gs_cards_grid(1600);
	EXPECT(g.cols == 3);
	EXPECT(gs_cards_grid(1000).cols == 2 && gs_cards_grid(5000).cols == 4);
	double content = gs_cards_layout(7, wc, hc, 100, 50, 1600, 0, c);
	EXPECT(content > 2 * g.pitch && content < 3 * g.pitch);  /* 3 rows */
	for (int i = 0; i < 7; i++) {
		EXPECT(wc[i] * c[i].scale <= g.card_w + 0.5 && hc[i] * c[i].scale <= g.card_h + 0.5); /* fits its card */
	}
	EXPECT(c[0].cy == c[1].cy && c[1].cx > c[0].cx && c[3].cy > c[0].cy && c[3].cx == c[0].cx); /* rows, in order */
	struct gs_slot c2[6];
	gs_cards_layout(6, wc + 1, hc + 1, 100, 50, 1600, 0, c2); /* the first card closed: the rest move up one place */
	EXPECT(c2[0].cx == c[0].cx && c2[0].cy == c[0].cy);
	struct gs_slot c3[7];
	gs_cards_layout(7, wc, hc, 100, 50, 1600, 120, c3);
	EXPECT(c3[0].cy == c[0].cy - 120); /* scrolled */

	/* genie: starts as the window itself, ends swallowed by the bin's mouth */
	struct gs_genie gg = { 0, 100, 600, 200, 800, 1000, 1200, 40 };
	double o[4];
	EXPECT(gs_genie_band(&gg, 0, 0, 0.1, 0, 1, o) && fabs(o[0] - 100) < 1e-6 && fabs(o[1] - 60) < 1e-6 &&
		fabs(o[2] - 200) < 1e-6 && fabs(o[3] - 800) < 1e-6);
	EXPECT(gs_genie_band(&gg, 0, 0.9, 1, 0.5, 1, o) && fabs(o[2] - 600) < 1e-6);
	for (int k = 0; k < 10; k++) {
		EXPECT(!gs_genie_band(&gg, 1, k / 10.0, (k + 1) / 10.0, 0, 1, o));
	}
	EXPECT(gs_genie_band(&gg, 0.45, 0, 0.05, 0, 1, o));
	double topw = o[3];
	EXPECT(gs_genie_band(&gg, 0.45, 0.9, 0.95, 0, 1, o) && o[3] < topw); /* narrower nearer the bin */
	EXPECT(o[2] + o[3] / 2 > 600);                                     /* ...and leaning towards it */

	EXPECT(gs_ease_in_out_cubic(0) == 0 && gs_ease_in_out_cubic(1) == 1);
	EXPECT(gs_ease_in_out_cubic(0.5) > 0.49 && gs_ease_in_out_cubic(0.5) < 0.51);
	EXPECT(gs_lerp(10, 20, 0.25) == 12.5);
	if (!failures) {
		printf("all overview tests passed\n");
	}
	return failures ? 1 : 0;
}
