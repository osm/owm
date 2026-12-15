#ifndef OWM_TRAY_WIDGETS_H
#define OWM_TRAY_WIDGETS_H

enum {
	TRAY_ICON_NONE = -1,
	TRAY_ICON_BATTERY,
	TRAY_ICON_POWER,
	TRAY_ICON_LINK_DOWN,
	TRAY_ICON_LINK_UP,
	TRAY_ICON_UNKNOWN
};

struct tray_widget;

struct tray_widget {
	char		text[64];
	char		tooltip[128];
	int		icon;
	int		percentage;
	int		width;
	double		next_update;
	int		interval;

	void		(*update)(struct tray_widget *, double);
	const int	*enabled;
	/* Custom widgets set their own width during update. */
	void		(*draw)(int, int, int, int);
};

int	tray_icon_width(int);
void	tray_icon_draw(int, int, int);
void	tray_battery_update(struct tray_widget *, double);
void	tray_cpu_update(struct tray_widget *, double);
void	tray_cpu_draw(int, int, int, int);
void	tray_network_update(struct tray_widget *, double);
void	tray_network_draw(int, int, int, int);
void	tray_network_free(void);
void	tray_clock_update(struct tray_widget *, double);

void	tray_widgets_free(void);
void	tray_widgets_update(double);
double	tray_widgets_deadline(void);
int	tray_widgets_left(void);
void	tray_widgets_draw(void);
/* Borrowed text remains valid until the next widget update or teardown. */
const char	*tray_widgets_tooltip(int, int);

#endif
