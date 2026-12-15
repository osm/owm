#include <net/if.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "memory.h"
#include "tray-graph.h"
#include "tray-widgets.h"
#include "wm.h"

struct counters {
	char		name[IFNAMSIZ];
	double		rx;
	double		tx;
	struct counters	*next;
};

static struct counters *interfaces;
static double received[TRAY_SAMPLES], sent[TRAY_SAMPLES], last_time;

static void	sample_network(FILE *, double);

void
tray_network_free(void)
{
	struct counters *next = NULL;

	while (interfaces) {
		next = interfaces->next;
		free(interfaces);
		interfaces = next;
	}
	last_time = 0;
}

/* Reuse counters by name. New or reset interfaces need a fresh baseline. */
static void
sample_network(FILE *file, double now)
{
	struct counters *current = NULL;
	double elapsed = now - last_time;
	double incoming = 0, outgoing = 0;
	char line[512];

	while (fgets(line, sizeof(line), file)) {
		struct counters **link = NULL, *entry = NULL;
		double rx, tx;
		char name[IFNAMSIZ];

		if (sscanf(line,
			" %15[^:]: %lf %*s %*s %*s %*s %*s %*s %*s %lf",
			name, &rx, &tx) != 3 ||
			!strcmp(name, "lo"))
			continue;
		link = &interfaces;
		while (*link && strcmp((*link)->name, name))
			link = &(*link)->next;
		entry = *link;
		if (entry) {
			*link = entry->next;
			if (elapsed > 0) {
				if (rx >= entry->rx)
					incoming += (rx - entry->rx) / elapsed;
				if (tx >= entry->tx)
					outgoing += (tx - entry->tx) / elapsed;
			}
		} else {
			entry = allocate(sizeof(*entry));
			strcpy(entry->name, name);
		}
		entry->rx = rx;
		entry->tx = tx;
		entry->next = current;
		current = entry;
	}

	tray_network_free();
	interfaces = current;
	last_time = now;
	tray_graph_push(received, incoming);
	tray_graph_push(sent, outgoing);
}

void
tray_network_update(struct tray_widget *widget, double now)
{
	FILE *file = NULL;

	file = fopen("/proc/net/dev", "r");
	if (!file) {
		tray_network_free();
		widget->width = 0;
		return;
	}
	sample_network(file, now);
	fclose(file);
	widget->width = taskbar_pixels(TRAY_GRAPH_WIDTH);
	snprintf(widget->tooltip, sizeof(widget->tooltip), "Network usage");
}

void
tray_network_draw(int x, int y, int width, int height)
{
	double scale = 1024;
	int i;

	for (i = 0; i < TRAY_SAMPLES; i++) {
		if (received[i] > scale)
			scale = received[i];
		if (sent[i] > scale)
			scale = sent[i];
	}
	tray_graph_draw(x, y, width, height, received, sent, scale);
}
