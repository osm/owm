#include "tray-widgets.h"
#include "wm.h"

static void	block(int, int, int, int, int, int);
static void	battery(int, int, int);
static void	network(int, int);

int
tray_icon_width(int icon)
{
	return taskbar_pixels(
		icon == TRAY_ICON_POWER || icon == TRAY_ICON_BATTERY ? 19 : 18);
}

/* Scale shared edges together so adjacent blocks stay flush. */
static void
block(int origin, int x, int y, int w, int h, int color)
{
	int left, top, offset;

	offset = (wm.config.taskbar_height + 1 - taskbar_pixels(14)) / 2;
	left = taskbar_pixels(x);
	top = taskbar_pixels(y);
	XSetForeground(wm.display, wm.gc, wm.colors[color]);
	XFillRectangle(wm.display, wm.taskbar, wm.gc, origin + left,
		offset + top, taskbar_pixels(x + w) - left,
		taskbar_pixels(y + h) - top);
}

static void
battery(int x, int plugged, int percentage)
{
	int i, segments;

	block(x, 0, 2, 17, 11, LIGHT);
	block(x, 0, 1, 17, 11, SHADOW);
	block(x, 1, 2, 16, 10, ACTIVE);
	block(x, 17, 4, 2, 6, SHADOW);

	if (plugged) {
		block(x, 9, 3, 3, 1, WHITE);
		block(x, 8, 4, 3, 1, WHITE);
		block(x, 7, 5, 3, 1, WHITE);
		block(x, 6, 6, 6, 1, WHITE);
		block(x, 8, 7, 3, 1, WHITE);
		block(x, 7, 8, 3, 1, WHITE);
		block(x, 6, 9, 3, 1, WHITE);
		block(x, 6, 10, 1, 1, WHITE);
		return;
	}

	segments = (percentage + 19) / 20;
	for (i = 0; i < 5; i++)
		block(x, 2 + i * 3, 4, 2, 6, i < segments ? LIGHT : STRIPE);
}

static void
network(int x, int icon)
{
	int color, i, left, screen;

	color = icon == TRAY_ICON_LINK_UP ? BLACK : SHADOW;
	screen = icon == TRAY_ICON_LINK_UP ? ACTIVE : LIGHT;
	for (i = 0; i < 2; i++) {
		left = i * 10;
		block(x, left, 2, 8, 7, LIGHT);
		block(x, left, 1, 8, 7, color);
		block(x, left + 1, 2, 6, 4, screen);
		block(x, left + 3, 8, 2, 4, color);
		block(x, left + 2, 11, 4, 1, color);
	}
	if (icon == TRAY_ICON_LINK_UP)
		block(x, 6, 11, 6, 1, color);
	else if (icon == TRAY_ICON_LINK_DOWN) {
		block(x, 6, 11, 2, 1, color);
		block(x, 10, 11, 2, 1, color);
	}
}

void
tray_icon_draw(int icon, int x, int percentage)
{
	if (icon == TRAY_ICON_POWER || icon == TRAY_ICON_BATTERY)
		battery(x, icon == TRAY_ICON_POWER, percentage);
	else
		network(x, icon);
}
