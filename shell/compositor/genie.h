/* The macOS "genie" effect, used when an app goes into the bin (header-only, unit-tested).
 * The window is cut into thin bands across its length; each band slides along a path into the
 * bin's mouth, and the path narrows in an S-curve, so the window pours in like a genie. */
#ifndef GOSAAB_GENIE_H
#define GOSAAB_GENIE_H

#include <math.h>
#include <stdbool.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

struct gs_genie {
	int axis;          /* 0: pours down (main = y), 1: pours right (main = x) */
	double m0, M;      /* the window along the main axis: start and length */
	double c0, C;      /* ...and across it */
	double tm, tc, tw; /* the bin's mouth: main position, cross centre, cross width */
};

static inline double gs_smooth(double x) {
	x = x < 0 ? 0 : (x > 1 ? 1 : x);
	return x * x * (3 - 2 * x);
}

/* Where the band a..b (fractions 0..1 of the window's length) and ca..cb (fractions of its width) is
 * at progress p (0..1). out = { main pos, main len, cross pos, cross len }. False once swallowed. */
static inline bool gs_genie_band(const struct gs_genie *g, double p, double a, double b, double ca, double cb,
		double out[4]) {
	double H = g->M, L = g->tm - (g->m0 + H);
	if (L < 40) {
		L = 40;
	}
	double total = H + L;
	double e1 = gs_smooth(p / 0.4);              /* the far end bends towards the bin first... */
	double q = (p - 0.15) / 0.85;
	q = q < 0 ? 0 : (q > 1 ? 1 : q);
	double e2 = q * q;                           /* ...then it all slides in, faster and faster */
	double ua = a * H + e2 * total, ub = b * H + e2 * total;
	if (ua >= total - 0.01) {
		return false;
	}
	if (ub > total) {
		ub = total;
	}
	double bend = H * (1 - 0.6 * e1);
	double mid = (ua + ub) / 2;
	double s = mid <= bend ? 0 : gs_smooth((mid - bend) / (total - bend));
	double width = g->C + (g->tw - g->C) * s;
	double centre = g->c0 + g->C / 2 + (g->tc - (g->c0 + g->C / 2)) * s;
	out[0] = g->m0 + ua;
	out[1] = ub - ua;
	out[2] = centre - width / 2 + ca * width;
	out[3] = (cb - ca) * width;
	return true;
}

#endif
