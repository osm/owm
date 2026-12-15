#include <stdio.h>

#include "tray-graph.h"
#include "tray-widgets.h"
#include "wm.h"

static double history[TRAY_SAMPLES];
static double last_busy, last_idle;

static void	record_sample(double, double);

static void
record_sample(double busy, double idle)
{
	double work, wait, usage = 0;

	work = busy - last_busy;
	wait = idle - last_idle;

	if (last_busy + last_idle > 0 && work >= 0 && wait >= 0 &&
		work + wait > 0)
		usage = 100 * work / (work + wait);
	tray_graph_push(history, usage);
	last_busy = busy;
	last_idle = idle;
}

void
tray_cpu_update(struct tray_widget *widget, double now)
{
	FILE *file = NULL;
	double user, nice, system, idle, wait, irq, softirq, steal;
	int fields;

	(void)now;
	file = fopen("/proc/stat", "r");
	fields = 0;
	if (file != NULL) {
		/* Guest ticks are already included in user and nice. */
		fields = fscanf(file, "cpu %lf %lf %lf %lf %lf %lf %lf %lf",
			&user, &nice, &system, &idle, &wait, &irq, &softirq,
			&steal);
		fclose(file);
	}
	if (fields != 8) {
		widget->width = 0;
		return;
	}

	record_sample(
		user + nice + system + irq + softirq + steal, idle + wait);
	widget->width = taskbar_pixels(TRAY_GRAPH_WIDTH);
	snprintf(widget->tooltip, sizeof(widget->tooltip), "CPU usage");
}

void
tray_cpu_draw(int x, int y, int width, int height)
{
	tray_graph_draw(x, y, width, height, history, NULL, 100);
}
