#include <stdlib.h>

#include "memory.h"
#include "wm.h"

struct tile {
	struct client	*client;
	struct geometry	g;
	int		grid;
	int		basew;
	int		baseh;
};

struct preset {
	const char	*label;
	int		count;
	int		columns;
	int		(*plan)(struct tile *);
};

static int	init_tile(struct tile *, struct client *);
static int	collect_tiles(int, struct tile *, int);
static int	fit_tile(struct tile *, int, int);
static int	equal_grid(struct tile *, int, int);
static int	large_left(struct tile *);
static int	layout(int, int, int);

/* Use equal cells in taskbar order unless a preset supplies its own plan. */
static const struct preset presets[] = {
	{"Side by side", 2, 2, NULL},
	{"Top and bottom", 2, 1, NULL},
	{"Main terminals", 3, 0, large_left},
	{"2x2 grid", 4, 2, NULL},
};

static int
init_tile(struct tile *t, struct client *c)
{
	const XSizeHints *h = &c->hints;

	t->client = c;
	if (!(h->flags & PResizeInc) || h->width_inc <= 1 || h->height_inc <= 1)
		return 1;

	/* Bound untrusted increments before multiplying by a cell count. */
	if (h->width_inc > WM_GEOMETRY_LIMIT ||
		h->height_inc > WM_GEOMETRY_LIMIT)
		return 0;
	t->grid = 1;
	if (h->flags & PBaseSize) {
		t->basew = h->base_width;
		t->baseh = h->base_height;
	} else if (h->flags & PMinSize) {
		t->basew = h->min_width;
		t->baseh = h->min_height;
	}

	return t->basew >= 0 && t->basew <= WM_GEOMETRY_LIMIT &&
		t->baseh >= 0 && t->baseh <= WM_GEOMETRY_LIMIT;
}

static int
collect_tiles(int desktop, struct tile *tiles, int count)
{
	struct client *c = NULL;
	int i = 0;

	for (c = wm.clients; c != NULL; c = c->next) {
		if (c->desktop != desktop || c->transient || c->dialog ||
			c->fullscreen || c->minimized ||
			!window_client_is_task(c))
			continue;
		if (i == count || !init_tile(&tiles[i], c))
			return 0;
		i++;
	}

	return i == count;
}

/* Fit within the available client area, preserving any fixed dimensions. */
static int
fit_tile(struct tile *t, int width, int height)
{
	const XSizeHints *h = &t->client->hints;
	int fixedw, fixedh;

	fixedw = t->g.w;
	fixedh = t->g.h;
	t->g.w = fixedw ? fixedw : width;
	t->g.h = fixedh ? fixedh : height;
	window_client_constrain_size(t->client, &t->g.w, &t->g.h);
	if (t->g.w > width || t->g.h > height || (fixedw && t->g.w != fixedw) ||
		(fixedh && t->g.h != fixedh))
		return 0;
	if (!t->grid)
		return 1;

	return t->g.w > t->basew && t->g.h > t->baseh &&
		(t->g.w - t->basew) % h->width_inc == 0 &&
		(t->g.h - t->baseh) % h->height_inc == 0;
}

static int
equal_grid(struct tile *tiles, int count, int columns)
{
	int gap, width, height, frameh, rows, i;

	gap = wm.config.position_gap;
	width = wm.width - gap;
	height = desktop_work_height() - gap;
	frameh = window_frame_top() + BORDER;
	rows = count / columns;

	for (i = 0; i < count; i++) {
		struct tile *t = &tiles[i];
		int col, row, right, bottom;

		/* Share boundaries to avoid losing pixels to rounding. */
		col = i % columns;
		row = i / columns;
		t->g.x = gap + col * width / columns;
		t->g.y = gap + row * height / rows;
		right = (col + 1) * width / columns - 2 * BORDER;
		bottom = (row + 1) * height / rows - frameh;
		if (!fit_tile(t, right - t->g.x, bottom - t->g.y))
			return 0;

		/* Leave spare pixels from resize increments between cells. */
		if (col && col == columns - 1)
			t->g.x = right - t->g.w;
		if (row && row == rows - 1)
			t->g.y = bottom - t->g.h;
	}

	return 1;
}

static int
large_left(struct tile *tiles)
{
	struct tile *left = &tiles[0], *top = &tiles[1], *bottom = &tiles[2];
	int gap, frameh, width, height, right, lower;

	gap = wm.config.position_gap;
	frameh = window_frame_top() + BORDER;
	width = wm.width - 3 * gap - 4 * BORDER;
	height = desktop_work_height() - 2 * gap - frameh;

	/* A grid on either side of the stack sets its width for both. */
	if (top->grid)
		top->g.w = top->basew + 80 * top->client->hints.width_inc;
	if (bottom->grid) {
		bottom->g.w =
			bottom->basew + 80 * bottom->client->hints.width_inc;
		bottom->g.h =
			bottom->baseh + 24 * bottom->client->hints.height_inc;
	}
	right = top->g.w > bottom->g.w ? top->g.w : bottom->g.w;
	if (!right)
		right = width * 2 / 5;
	if (!fit_tile(left, width - right, height))
		return 0;

	/* Align both outer edges. Leave spare pixels between the rows. */
	height = left->g.h - frameh - gap;
	lower = bottom->grid ? bottom->g.h : height * 2 / 5;
	if (!fit_tile(bottom, right, lower) ||
		!fit_tile(top, right, height - bottom->g.h))
		return 0;

	left->g.x = left->g.y = top->g.y = gap;
	top->g.x = wm.width - gap - 2 * BORDER - top->g.w;
	bottom->g.x = wm.width - gap - 2 * BORDER - bottom->g.w;
	bottom->g.y = gap + left->g.h - bottom->g.h;

	return 1;
}

int
window_layout_count(void)
{
	return sizeof(presets) / sizeof(*presets);
}

const char *
window_layout_label(int index)
{
	return presets[index].label;
}

static int
layout(int desktop, int index, int apply)
{
	const struct preset *preset = &presets[index];
	struct tile *tiles = NULL;
	int i, fits;

	tiles = allocate_array(preset->count, sizeof(*tiles));
	fits = collect_tiles(desktop, tiles, preset->count);
	if (fits) {
		if (preset->plan != NULL)
			fits = preset->plan(tiles);
		else
			fits = equal_grid(
				tiles, preset->count, preset->columns);
	}
	if (fits && apply)
		for (i = 0; i < preset->count; i++)
			window_client_place(tiles[i].client, tiles[i].g);
	free(tiles);

	return fits;
}

int
window_layout_available(int desktop, int index)
{
	return layout(desktop, index, 0);
}

void
window_layout_apply(int desktop, int index)
{
	/* A client may have closed or changed its hints with the menu open. */
	layout(desktop, index, 1);
}
