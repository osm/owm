#include <string.h>

#include "tray-graph.h"
#include "wm.h"

static void	draw_series(int, int, int, int, const double *, double);

void
tray_graph_push(double *samples, double value)
{
	memmove(samples, samples + 1, (TRAY_SAMPLES - 1) * sizeof(*samples));
	samples[TRAY_SAMPLES - 1] = value;
}

/* Keep short spikes visible when several samples share a column. */
double
tray_graph_peak(const double *samples, int column, int width)
{
	double peak;
	int end, i;

	i = column * TRAY_SAMPLES / width;
	end = (column + 1) * TRAY_SAMPLES / width;
	peak = samples[i];
	while (++i < end)
		if (samples[i] > peak)
			peak = samples[i];

	return peak;
}

/* A negative height draws upwards from the baseline. */
static void
draw_series(int x, int base, int width, int height, const double *samples,
	double scale)
{
	int direction, i, pass;

	direction = height < 0 ? -1 : 1;
	height *= direction;
	/* Batch the fill and the ivory outline by color. */
	for (pass = 0; pass < 2; pass++) {
		XSetForeground(
			wm.display, wm.gc, wm.colors[pass ? WHITE : STRIPE]);
		for (i = 0; i < width; i++) {
			double value;
			int pixels, tip;

			value = tray_graph_peak(samples, i, width);
			if (value <= 0)
				continue;
			pixels = (int)(value / scale * height + 0.5);
			if (pixels < 1)
				pixels = 1;
			tip = base + (pixels - 1) * direction;
			if (pass)
				XDrawPoint(wm.display, wm.taskbar, wm.gc, x + i,
					tip);
			else
				XDrawLine(wm.display, wm.taskbar, wm.gc, x + i,
					base, x + i, tip);
		}
	}
}

void
tray_graph_draw(int x, int y, int width, int height, const double *upper,
	const double *lower, double scale)
{
	int i, middle;

	middle = y + height / 2;
	XSetForeground(wm.display, wm.gc, wm.colors[STRIPE]);
	for (i = 0; i < width; i += 3)
		XDrawPoint(wm.display, wm.taskbar, wm.gc, x + i, middle);
	if (lower == NULL) {
		draw_series(x, y + height - 1, width, -height, upper, scale);
		return;
	}
	draw_series(x, middle - 1, width, -(height / 2), upper, scale);
	draw_series(x, middle + 1, width, (height - 1) / 2, lower, scale);
}
