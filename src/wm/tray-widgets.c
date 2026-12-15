#include <string.h>

#include "string-util.h"
#include "tray-widgets.h"
#include "tray-wireguard.h"
#include "wm.h"

static int	total_width(void);
static void	wireguard_update_widget(struct tray_widget *, double);
static int	measure_widget(const struct tray_widget *);
static int	update_widget(struct tray_widget *, double);

static struct tray_widget widgets[] = {
	{"", "", TRAY_ICON_NONE, 0, 0, 0, 20, tray_battery_update,
		&wm.config.tray_battery, NULL},
	{"", "", TRAY_ICON_UNKNOWN, 0, 0, 0, 1, wireguard_update_widget,
		&wm.config.tray_wireguard, NULL},
	{"", "", TRAY_ICON_NONE, 0, 0, 0, 1, tray_cpu_update,
		&wm.config.tray_cpu, tray_cpu_draw},
	{"", "", TRAY_ICON_NONE, 0, 0, 0, 1, tray_network_update,
		&wm.config.tray_network, tray_network_draw},
	{"", "", TRAY_ICON_NONE, 0, 0, 0, 1, tray_clock_update,
		&wm.config.tray_clock, NULL}};

void
tray_widgets_free(void)
{
	tray_wireguard_close();
	tray_network_free();
}

static void
wireguard_update_widget(struct tray_widget *widget, double now)
{
	tray_wireguard_update(widget->text, sizeof(widget->text), now);
	if (!strcmp(widget->text, "off")) {
		widget->icon = TRAY_ICON_LINK_DOWN;
		string_copy(widget->tooltip, "WireGuard off",
			sizeof(widget->tooltip));
	} else if (!strcmp(widget->text, "?") || !strcmp(widget->text, "...")) {
		widget->icon = TRAY_ICON_UNKNOWN;
		string_copy(widget->tooltip, "WireGuard status unknown",
			sizeof(widget->tooltip));
	} else {
		widget->icon = TRAY_ICON_LINK_UP;
		snprintf(widget->tooltip, sizeof(widget->tooltip),
			"WireGuard interface up (%s)", widget->text);
	}
}

static int
measure_widget(const struct tray_widget *widget)
{
	int width;

	if (*widget->text == '\0')
		return 0;

	width = font_width(wm.font, widget->text, (int)strlen(widget->text)) +
		taskbar_pixels(16);

	if (widget->icon >= 0)
		width += tray_icon_width(widget->icon) + taskbar_pixels(5);

	return width;
}

/* Return whether this widget changed the taskbar's visible content. */
static int
update_widget(struct tray_widget *widget, double now)
{
	int changed, old_icon;
	char old_text[sizeof(widget->text)];

	if (!*widget->enabled) {
		changed = widget->width != 0;
		widget->text[0] = widget->tooltip[0] = '\0';
		widget->width = 0;
		widget->next_update = 0;
		return changed;
	}

	if (now < widget->next_update)
		return 0;

	string_copy(old_text, widget->text, sizeof(old_text));
	old_icon = widget->icon;

	widget->update(widget, now);
	widget->next_update = now + widget->interval;

	if (widget->draw != NULL)
		return 1;

	if (strcmp(old_text, widget->text) == 0 && old_icon == widget->icon)
		return 0;

	widget->width = measure_widget(widget);

	return 1;
}

void
tray_widgets_update(double now)
{
	size_t i;
	int changed = 0, old_width;

	old_width = total_width();
	for (i = 0; i < sizeof(widgets) / sizeof(*widgets); i++)
		changed |= update_widget(&widgets[i], now);

	if (changed && wm.taskbar) {
		if (old_width != total_width())
			taskbar_draw();
		else
			taskbar_draw_tray();
	}
}

/* Zero means that no widget needs a timer. */
double
tray_widgets_deadline(void)
{
	size_t i;
	double next = 0;

	for (i = 0; i < sizeof(widgets) / sizeof(*widgets); i++) {
		if (!*widgets[i].enabled)
			continue;
		if (next == 0 || widgets[i].next_update < next)
			next = widgets[i].next_update;
	}

	return next;
}

static int
total_width(void)
{
	size_t i;
	int width = 0;

	for (i = 0; i < sizeof(widgets) / sizeof(*widgets); i++)
		width += widgets[i].width;

	return width;
}

int
tray_widgets_left(void)
{
	return wm.width - total_width() - 4;
}

void
tray_widgets_draw(void)
{
	size_t i;
	int height, x;

	x = tray_widgets_left();
	height = wm.config.taskbar_height;

	for (i = 0; i < sizeof(widgets) / sizeof(*widgets); i++) {
		int color, icon, inset, width;

		width = widgets[i].width;

		if (width == 0)
			continue;

		if (widgets[i].draw != NULL) {
			int top;

			inset = taskbar_pixels(4);
			top = height < 26 ? 6 : 7;
			XSetForeground(wm.display, wm.gc, wm.colors[ACTIVE]);
			XFillRectangle(wm.display, wm.taskbar, wm.gc, x + inset,
				top, width - 2 * inset, height + 1 - 2 * top);
			widgets[i].draw(x + inset + 2, top + 2,
				width - 2 * inset - 4, height - 3 - 2 * top);
			x += width;
			continue;
		}

		inset = 0;
		icon = widgets[i].icon;

		if (icon >= 0) {
			tray_icon_draw(icon, x + taskbar_pixels(8),
				widgets[i].percentage);
			inset = tray_icon_width(icon) + taskbar_pixels(5);
		}

		color = BLACK;
		if (icon == TRAY_ICON_LINK_DOWN || icon == TRAY_ICON_UNKNOWN)
			color = SHADOW;

		wm_draw_text(wm.taskbar, x + taskbar_pixels(8) + inset, 5,
			width - taskbar_pixels(16) - inset, height - 9,
			widgets[i].text, wm.colors[color]);
		x += width;
	}
}

/* Hit testing uses the same origin and widths as tray_widgets_draw. */
const char *
tray_widgets_tooltip(int x, int y)
{
	size_t i;
	int left;

	if (y < 4 || y >= wm.config.taskbar_height - 3)
		return NULL;

	left = tray_widgets_left();

	for (i = 0; i < sizeof(widgets) / sizeof(*widgets); i++) {
		if (x >= left && x < left + widgets[i].width)
			return (*widgets[i].tooltip != '\0')
				? widgets[i].tooltip
				: NULL;
		left += widgets[i].width;
	}

	return NULL;
}
