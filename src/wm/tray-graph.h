#ifndef OWM_TRAY_GRAPH_H
#define OWM_TRAY_GRAPH_H

#define TRAY_SAMPLES 60
#define TRAY_GRAPH_WIDTH 52

void	tray_graph_push(double *, double);
double	tray_graph_peak(const double *, int, int);
/* A second history draws below the midpoint using the same scale. */
void	tray_graph_draw(int, int, int, int, const double *, const double *,
	double);

#endif
