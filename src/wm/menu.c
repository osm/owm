#include <X11/keysym.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "memory.h"
#include "utf8.h"
#include "wm.h"

/*
 * The override_redirect flag keeps the popup out of client lists and saved
 * sessions.
 */
enum {
	PADDING = 3,
	SEPARATOR = 7
};

#define ROW_HEIGHT                                                             \
	(wm.font->ascent + wm.font->descent + 8 > 24                           \
			? wm.font->ascent + wm.font->descent + 8               \
			: 24)

struct menu {
	struct menu		*parent;
	Window			window;
	struct menu_item	*items;
	int			count;
	int			selected;
	int			pressed;
	int			failed;
	int			first;
	int			x;
	int			y;
	int			width;
	int			height;
};

static struct menu main_menu, desktop_menu;
static struct menu size_menu, position_menu, neighbor_menu;
static struct menu *leaf;
static Window target;
static int pager_desktop;
/* Borrowed clients while the neighbor list is open. See owm_menu_forget. */
static struct client **neighbors;
static struct menu_item window_items[] = {{"Size", "size"},
	{"Position", "positions"}, {"Send to desktop", "desktops"}, {"", ""},
	{"Close", "window_close"}};
static struct menu_item size_items[] = {{"Resize", "window_resize"},
	{"Maximize", "window_maximize"}, {"Minimize", "window_minimize"}};
static struct menu_item desktop_items[MAX_DESKTOPS];

static const struct {
	const char			*label;
	enum window_position_mode	mode;
} positions[] = {{"Center", POSITION_CENTER}, {"Top left", POSITION_TOP_LEFT},
	{"Top right", POSITION_TOP_RIGHT},
	{"Bottom left", POSITION_BOTTOM_LEFT},
	{"Bottom right", POSITION_BOTTOM_RIGHT}, {"Left of", POSITION_LEFT_OF},
	{"Above", POSITION_ABOVE}, {"Right of", POSITION_RIGHT_OF},
	{"Below", POSITION_BELOW}};

enum {
	POSITION_COUNT = sizeof(positions) / sizeof(*positions)
};

static const struct menu_item move_item = {"Move", "window_move"};
static const struct menu_item saved_position_items[] = {{"", ""},
	{"Remember position", "window_remember_position"},
	{"Forget position", "window_forget_position"}};

static const struct menu_item	*action_item(struct menu *, int);

static int		 is_pager_menu(const struct menu *);
static const char	*item_label(struct menu *, int);
static struct menu	*submenu(struct menu *, int);
static struct client	*next_neighbor(struct client *);
static int		 separator(struct menu *, int);
static int		 enabled(struct menu *, int);
static int		 row_height(struct menu *, int);
static int		 title_height(struct menu *);
static int		 row_y(struct menu *, int);
static int		 item_at(struct menu *, int, int);
static void		 choose(struct menu *, int);
static void		 draw_separator(struct menu *, int);
static void		 draw(struct menu *);
static void		 close_children(struct menu *);
static void		 prepare(struct menu *);
static void		 show(struct menu *, int, int, const char *);
static void		 prepare_neighbors(void);
static void		 show_submenu(struct menu *, struct menu *,
	const char *);
static void		 open_submenu(struct menu *, int);
static void		 open_popup(int, int, Time, const char *);
static void		 activate(struct menu *, int, Time);
static int		 contains(struct menu *, int, int);
static struct menu	*menu_at(int, int);
static int		 handle_expose(XExposeEvent *);
static void		 handle_motion(XMotionEvent *);
static void		 handle_button_press(XButtonEvent *);
static void		 handle_button_release(XButtonEvent *);
static void		 handle_key(XKeyEvent *);

static const struct menu_item *
action_item(struct menu *m, int index)
{
	if (m == &position_menu) {
		if (index == 0)
			return &move_item;
		if (index > POSITION_COUNT)
			return &saved_position_items[index - POSITION_COUNT -
				1];
	}

	return m->items != NULL ? &m->items[index] : NULL;
}

static int
is_pager_menu(const struct menu *m)
{
	/* Pager rows come from the layout presets instead of action strings. */
	return m == &main_menu && m->items == NULL;
}

static const char *
item_label(struct menu *m, int index)
{
	if (is_pager_menu(m))
		return window_layout_label(index);
	if (m == &size_menu &&
		strcmp(m->items[index].action, "window_maximize") == 0) {
		const struct client *c = window_client_find(target);

		if (c != NULL && (c->max_h || c->max_v))
			return "Restore";
	}
	if (m == &position_menu && index > 0 && index <= POSITION_COUNT)
		return positions[index - 1].label;
	if (m == &neighbor_menu)
		return *neighbors[index]->title ? neighbors[index]->title
						: "Untitled";

	return action_item(m, index)->label;
}

static struct menu *
submenu(struct menu *m, int index)
{
	if (!target || index < 0 || index >= m->count)
		return NULL;
	if (m == &position_menu && index > 0 && index <= POSITION_COUNT &&
		positions[index - 1].mode >= POSITION_LEFT_OF)
		return &neighbor_menu;
	if (m == &main_menu) {
		if (strcmp(m->items[index].action, "size") == 0)
			return &size_menu;
		if (strcmp(m->items[index].action, "positions") == 0)
			return &position_menu;
		if (strcmp(m->items[index].action, "desktops") == 0)
			return &desktop_menu;
	}

	return NULL;
}

static struct client *
next_neighbor(struct client *c)
{
	while (c != NULL && (c->window == target || !window_client_visible(c)))
		c = c->next;

	return c;
}

static int
separator(struct menu *m, int index)
{
	const struct menu_item *item = action_item(m, index);

	return item != NULL && *item->action == '\0';
}

static int
enabled(struct menu *m, int index)
{
	struct client *c = NULL;

	if (is_pager_menu(m))
		return window_layout_available(pager_desktop, index);
	c = target ? window_client_find(target) : NULL;
	if (m == &neighbor_menu) {
		struct geometry g;
		return window_client_position_geometry(c,
			positions[position_menu.selected - 1].mode,
			neighbors[index], &g);
	}
	if (m == &position_menu) {
		const struct menu_item *item = action_item(m, index);
		int x, y;

		if (item == NULL || item == &move_item)
			return c != NULL && !c->fullscreen &&
				(submenu(m, index) == NULL ||
					next_neighbor(wm.clients) != NULL);
		if (strcmp(item->action, "window_remember_position") == 0)
			return window_placement_eligible(c);

		return window_placement_get(c, &x, &y);
	}
	if (submenu(m, index) == &position_menu)
		return c != NULL &&
			(!c->fullscreen || window_placement_eligible(c));

	if (m == &size_menu &&
		strcmp(m->items[index].action, "window_resize") == 0)
		return c != NULL && !c->fullscreen;

	return target == None || c != NULL;
}

static int
row_height(struct menu *m, int index)
{
	return separator(m, index) ? SEPARATOR : ROW_HEIGHT;
}

static int
title_height(struct menu *m)
{
	return m == &main_menu && target == 0 ? ROW_HEIGHT + SEPARATOR : 0;
}

static int
row_y(struct menu *m, int index)
{
	int i, y;

	y = PADDING + title_height(m);

	if (m == &neighbor_menu)
		return y + (index - m->first) * ROW_HEIGHT;

	for (i = m->first; i < index; i++)
		y += row_height(m, i);

	return y;
}

static int
item_at(struct menu *m, int x, int y)
{
	int i;

	if (x < PADDING || x >= m->width - PADDING || y >= m->height - PADDING)
		return -1;

	for (i = m->first; i < m->count; i++) {
		int top = row_y(m, i);

		if (top + row_height(m, i) > m->height - PADDING)
			break;
		if (y < top + row_height(m, i))
			return y >= top && !separator(m, i) && enabled(m, i)
				? i
				: -1;
	}

	return -1;
}

static void
choose(struct menu *m, int direction)
{
	int count, i;

	count = m->count;

	for (i = 0; i < count; i++) {
		m->selected = (m->selected + direction + count) % count;

		if (!separator(m, m->selected) && enabled(m, m->selected))
			break;
	}

	if (i == count) {
		m->selected = -1;
		return;
	}

	if (m->selected < m->first)
		m->first = m->selected;

	while (m->first < m->selected &&
		row_y(m, m->selected) + ROW_HEIGHT > m->height - PADDING)
		m->first++;
}

static void
draw_separator(struct menu *m, int y)
{
	XSetForeground(wm.display, wm.gc, wm.colors[SHADOW]);
	XDrawLine(wm.display, m->window, wm.gc, 4, y, m->width - 5, y);
	XSetForeground(wm.display, wm.gc, wm.colors[WHITE]);
	XDrawLine(wm.display, m->window, wm.gc, 4, y + 1, m->width - 5, y + 1);
}

static void
draw(struct menu *m)
{
	int i;

	wm_draw_box(m->window, 0, 0, m->width, m->height, 0);

	if (m == &main_menu && target == 0) {
		const char *title = is_pager_menu(m) ? "Window layouts" : "owm";
		int title_width;

		title_width = font_width(wm.font, title, (int)strlen(title));

		wm_draw_text(m->window, (m->width - title_width) / 2, PADDING,
			title_width, ROW_HEIGHT, title, wm.colors[BLACK]);
		draw_separator(m, PADDING + ROW_HEIGHT + 3);
	}

	for (i = m->first; i < m->count; i++) {
		struct client *c = NULL;
		int active, inset;
		const char *text = NULL;

		if (row_y(m, i) + row_height(m, i) > m->height - PADDING)
			break;

		if (separator(m, i)) {
			draw_separator(m, row_y(m, i) + 3);
			continue;
		}

		active = i == m->selected;

		if (active) {
			wm_draw_surface(m->window, PADDING, row_y(m, i),
				m->width - 2 * PADDING, ROW_HEIGHT,
				wm.colors[ACTIVE], 0);
		}

		text = i == m->failed ? "Action failed; try again"
				: item_label(m, i);

		if (submenu(m, i) != NULL) {
			int x, y;
			XPoint arrow[3] = {0};

			x = m->width - 14;
			y = row_y(m, i) + ROW_HEIGHT / 2;
			arrow[0].x = x;
			arrow[0].y = y - 4;
			arrow[1].x = x + 4;
			arrow[1].y = y;
			arrow[2].x = x;
			arrow[2].y = y + 4;

			XSetForeground(wm.display, wm.gc,
				wm.colors[active ? WHITE : BLACK]);
			XFillPolygon(wm.display, m->window, wm.gc, arrow, 3,
				Convex, CoordModeOrigin);
		}

		inset = m == &desktop_menu ? 28 : 12;
		c = target ? window_client_find(target) : NULL;

		if (m == &desktop_menu && c != NULL &&
			desktop_for_client(c) == i)
			wm_draw_text(m->window, 10, row_y(m, i), 16, ROW_HEIGHT,
				"*", wm.colors[active ? WHITE : BLACK]);
		wm_draw_text(m->window, inset, row_y(m, i),
			m->width - inset -
				(m == &main_menu && target == 0 ? 12 : 24),
			ROW_HEIGHT, text,
			wm.colors[!enabled(m, i) ? SHADOW
					: active ? WHITE
						: BLACK]);
	}
}

static void
close_children(struct menu *parent)
{
	while (leaf != parent) {
		XUnmapWindow(wm.display, leaf->window);
		if (leaf == &neighbor_menu) {
			free(neighbors);
			neighbors = NULL;
			neighbor_menu.count = 0;
		}
		leaf = leaf->parent;
	}
}

void
owm_menu_close(void)
{
	if (leaf == NULL)
		return;

	close_children(&main_menu);
	leaf = NULL;
	XUngrabPointer(wm.display, CurrentTime);
	XUngrabKeyboard(wm.display, CurrentTime);
	XUnmapWindow(wm.display, main_menu.window);
	main_menu.selected = main_menu.pressed = -1;
	target = None;
}

void
owm_menu_free(void)
{
	owm_menu_close();
	if (main_menu.window)
		wm_draw_destroy_window(main_menu.window);
	if (desktop_menu.window)
		wm_draw_destroy_window(desktop_menu.window);
	if (size_menu.window)
		wm_draw_destroy_window(size_menu.window);
	if (position_menu.window)
		wm_draw_destroy_window(position_menu.window);
	if (neighbor_menu.window)
		wm_draw_destroy_window(neighbor_menu.window);
	main_menu.window = desktop_menu.window = size_menu.window = None;
	position_menu.window = neighbor_menu.window = None;
}

static void
prepare(struct menu *m)
{
	int i;

	m->first = 0;
	m->selected = m->pressed = m->failed = -1;
	m->height = 2 * PADDING + title_height(m);
	m->width = (m == &main_menu && m->items != NULL) || m == &position_menu
		? font_width(wm.font, "Action failed; try again", 23) +
			(m == &position_menu ? 40 : 28)
		: 0;

	for (i = 0; i < m->count; i++) {
		int size;
		size_t length;
		const char *label = NULL;

		m->height += row_height(m, i);
		label = item_label(m, i);
		/*
		 * Bound the title width calculation for arbitrary client
		 * titles.
		 */
		length = utf8_floor(label,
			strnlen(label, sizeof(window_items[0].label) - 1));
		size = font_width(wm.font, label, (int)length) +
			(m == &desktop_menu	 ? 52
					: target ? 40
						: 28);

		if (size > m->width)
			m->width = size;
	}

	if (m->height > desktop_work_height())
		m->height = desktop_work_height();
	if (m->width > wm.width)
		m->width = wm.width;
}

static void
show(struct menu *m, int x, int y, const char *name)
{
	if (m->window == 0) {
		XSetWindowAttributes a = {0};

		a.override_redirect = True;
		a.background_pixel = wm.colors[FACE];
		a.event_mask = ExposureMask | ButtonPressMask |
			ButtonReleaseMask | PointerMotionMask | KeyPressMask;

		m->window = XCreateWindow(wm.display, wm.root, 0, 0,
			(unsigned int)m->width, (unsigned int)m->height, 0,
			CopyFromParent, InputOutput, CopyFromParent,
			CWOverrideRedirect | CWBackPixel | CWEventMask, &a);
	}
	XStoreName(wm.display, m->window, name);
	if (x + m->width > wm.width)
		x = wm.width - m->width;
	if (y + m->height > desktop_work_height())
		y = desktop_work_height() - m->height;
	m->x = x < 0 ? 0 : x;
	m->y = y < 0 ? 0 : y;
	XMoveResizeWindow(wm.display, m->window, m->x, m->y,
		(unsigned int)m->width, (unsigned int)m->height);
	XMapRaised(wm.display, m->window);
	draw(m);
}

static void
prepare_neighbors(void)
{
	struct client *c = NULL;
	int i = 0;

	neighbor_menu.count = 0;
	for (c = next_neighbor(wm.clients); c != NULL;
		c = next_neighbor(c->next))
		neighbor_menu.count++;
	if (neighbor_menu.count == 0)
		return;
	neighbors = allocate_array(neighbor_menu.count, sizeof(*neighbors));
	for (c = next_neighbor(wm.clients); c != NULL;
		c = next_neighbor(c->next))
		neighbors[i++] = c;
}

static void
show_submenu(struct menu *parent, struct menu *child, const char *name)
{
	int left, right, open_left, space, x;

	child->parent = parent;
	prepare(child);
	left = parent->x;
	right = wm.width - parent->x - parent->width;
	open_left = parent->parent != NULL && left < parent->parent->x;
	if (child->width > (open_left ? left : right))
		open_left = left > right;
	space = open_left ? left : right;
	/* Keep long window titles from covering the parent menu. */
	if (child->width > space && space >= ROW_HEIGHT)
		child->width = space;
	x = open_left ? left - child->width : parent->x + parent->width;
	show(child, x, parent->y + row_y(parent, parent->selected) - PADDING,
		name);
	leaf = child;
}

static void
open_submenu(struct menu *parent, int keyboard)
{
	struct menu *child = NULL;
	const char *name = NULL;
	int i, initial = 0;

	child = submenu(parent, parent->selected);
	if (child == NULL || !enabled(parent, parent->selected))
		return;

	close_children(parent);
	if (child == &desktop_menu) {
		for (i = 0; i < wm.config.desktops; i++) {
			snprintf(desktop_items[i].label,
				sizeof(desktop_items[i].label), "Desktop %d",
				i + 1);
			snprintf(desktop_items[i].action,
				sizeof(desktop_items[i].action),
				"window_send_to_desktop %d", i + 1);
		}
		child->items = desktop_items;
		child->count = wm.config.desktops;
		name = "owm desktop submenu";
		initial = desktop_for_client(window_client_find(target));
	} else if (child == &size_menu) {
		child->items = size_items;
		child->count = sizeof(size_items) / sizeof(*size_items);
		name = "owm size submenu";
	} else if (child == &position_menu) {
		child->count = 1 + POSITION_COUNT +
			sizeof(saved_position_items) /
				sizeof(*saved_position_items);
		name = "owm position submenu";
	} else {
		prepare_neighbors();
		name = "owm window list";
	}
	show_submenu(parent, child, name);
	if (keyboard) {
		child->selected = initial > 0 ? initial - 1 : -1;
		choose(child, 1);
		draw(child);
	}
}

static void
open_popup(int x, int y, Time time, const char *name)
{
	int actionable, i;

	if (window_frame_drag_active() || window_move_active())
		return;

	actionable = 0;

	for (i = 0; i < main_menu.count; i++)
		actionable |= !separator(&main_menu, i);

	if (!actionable)
		return;

	prepare(&main_menu);
	show(&main_menu, x, y, name);
	if (XGrabPointer(wm.display, main_menu.window, False,
		ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
		GrabModeAsync, GrabModeAsync, None, wm.normal_cursor,
		time) != GrabSuccess) {
		XUnmapWindow(wm.display, main_menu.window);
		return;
	}
	if (XGrabKeyboard(wm.display, main_menu.window, False, GrabModeAsync,
		GrabModeAsync, time) != GrabSuccess) {
		XUngrabPointer(wm.display, time);
		XUnmapWindow(wm.display, main_menu.window);
		return;
	}
	leaf = &main_menu;
}

void
owm_menu_open(int x, int y, Time time)
{
	owm_menu_close();
	target = None;
	main_menu.items = wm.config.menu;
	main_menu.count = wm.config.menu_count;
	open_popup(x, y, time, "owm desktop menu");
}

void
owm_menu_open_pager(int desktop, int x, Time time)
{
	owm_menu_close();
	target = None;
	pager_desktop = desktop;
	main_menu.items = NULL;
	main_menu.count = window_layout_count();
	open_popup(x, desktop_work_height(), time, "owm pager menu");
}

void
owm_menu_open_window(struct client *c, int x, int y, Time time, int keyboard)
{
	if (c == NULL || !window_client_visible(c) ||
		window_frame_drag_active() || window_move_active())
		return;

	owm_menu_close();
	window_client_focus(c, time);
	target = c->window;
	main_menu.items = window_items;
	main_menu.count = sizeof(window_items) / sizeof(*window_items);
	open_popup(x, y, time, "owm window menu");
	if (leaf == NULL || !keyboard)
		return;

	choose(&main_menu, 1);
	draw(&main_menu);
}

void
owm_menu_forget(struct client *c)
{
	int i;

	if (target == c->window) {
		owm_menu_close();
		return;
	}
	for (i = 0; i < neighbor_menu.count; i++) {
		if (neighbors[i] == c) {
			close_children(&position_menu);
			return;
		}
	}
}

static void
activate(struct menu *m, int index, Time time)
{
	const struct menu_item *item = NULL;
	const char *action = NULL;

	if (index < 0 || index >= m->count || separator(m, index) ||
		!enabled(m, index))
		return;
	if (submenu(m, index) != NULL) {
		open_submenu(m, 1);
		return;
	}

	if (is_pager_menu(m)) {
		owm_menu_close();
		window_layout_apply(pager_desktop, index);
		return;
	}
	item = action_item(m, index);
	if (item == NULL) {
		struct client *c = window_client_find(target);
		struct client *other =
			m == &neighbor_menu ? neighbors[index] : NULL;
		enum window_position_mode mode;

		if (other != NULL)
			index = position_menu.selected;
		mode = positions[index - 1].mode;
		owm_menu_close();
		window_client_focus(c, time);
		window_client_position(c, mode, other);

		return;
	}
	action = item->action;
	if (target) {
		struct client *c = NULL;

		c = window_client_find(target);

		if (m == &position_menu && item != &move_item) {
			if (!window_placement_save(c,
				strcmp(action, "window_forget_position") ==
					0)) {
				m->failed = index;
				draw(m);
				return;
			}
			owm_menu_close();
			return;
		}

		/* Release grabs before entering another modal action. */
		owm_menu_close();
		if (c != NULL && window_client_visible(c)) {
			window_client_focus(c, time);
			owm_action_execute(action, 0, time);
		}

		return;
	}
	if (!owm_action_execute(action, 0, time)) {
		m->failed = index;
		draw(m);
		return;
	}
	owm_menu_close();
}

static int
contains(struct menu *m, int x, int y)
{
	return x >= m->x && x < m->x + m->width && y >= m->y &&
		y < m->y + m->height;
}

static struct menu *
menu_at(int x, int y)
{
	struct menu *m = NULL;

	for (m = leaf; m != NULL; m = m->parent)
		if (contains(m, x, y))
			return m;

	return NULL;
}

static int
handle_expose(XExposeEvent *event)
{
	struct menu *m = NULL;

	for (m = leaf; m != NULL; m = m->parent)
		if (m->window == event->window)
			break;
	if (m == NULL)
		return 0;
	if (event->count == 0)
		draw(m);

	return 1;
}

static void
handle_motion(XMotionEvent *event)
{
	struct menu *m = NULL;
	int item;

	m = menu_at(event->x_root, event->y_root);
	if (m == NULL)
		return;
	item = item_at(m, event->x_root - m->x, event->y_root - m->y);
	/* Keep the submenu open while crossing the parent's padding. */
	if (m != leaf && item < 0)
		return;
	if (m->selected != item) {
		close_children(m);
		m->selected = item;
		draw(m);
	}
	if (m == leaf)
		open_submenu(m, 0);
}

static void
handle_button_press(XButtonEvent *event)
{
	struct menu *m = NULL;

	for (m = leaf; m != NULL; m = m->parent)
		m->pressed = -1;
	m = menu_at(event->x_root, event->y_root);
	if (m == NULL || event->button == Button3) {
		owm_menu_close();
		return;
	}
	close_children(m);
	if (event->button == Button4 || event->button == Button5) {
		if (m->selected < 0 && event->button == Button4)
			m->selected = 0;
		choose(m, event->button == Button4 ? -1 : 1);
	} else if (event->button == Button1) {
		m->selected =
			item_at(m, event->x_root - m->x, event->y_root - m->y);
		m->pressed = m->selected;
	}
	draw(m);
}

static void
handle_button_release(XButtonEvent *event)
{
	struct menu *m = NULL;

	m = menu_at(event->x_root, event->y_root);
	if (m != NULL && event->button == Button1) {
		int index;

		index = item_at(m, event->x_root - m->x, event->y_root - m->y);
		if (index == m->pressed)
			activate(m, index, event->time);
	}
	for (m = leaf; m != NULL; m = m->parent)
		m->pressed = -1;
}

static void
handle_key(XKeyEvent *event)
{
	struct menu *m = NULL;
	KeySym key;

	key = XLookupKeysym(event, 0);
	m = leaf;
	switch (key) {
	case XK_Escape:
	case XK_Left:
		if (m->parent != NULL)
			close_children(m->parent);
		else if (key == XK_Escape)
			owm_menu_close();
		return;
	case XK_Right:
		open_submenu(m, 1);
		return;
	case XK_Return:
	case XK_KP_Enter:
	case XK_space:
		activate(m, m->selected, event->time);
		return;
	case XK_Down:
		choose(m, 1);
		break;
	case XK_Up:
		if (m->selected < 0)
			m->selected = 0;
		choose(m, -1);
		break;
	case XK_Home:
		m->selected = -1;
		choose(m, 1);
		break;
	case XK_End:
		m->selected = 0;
		choose(m, -1);
		break;
	default:
		break;
	}
	draw(m);
}

int
owm_menu_event(XEvent *e)
{
	if (leaf == NULL)
		return 0;
	if (target) {
		struct client *c = NULL;

		c = window_client_find(target);
		if (c == NULL || !window_client_visible(c)) {
			owm_menu_close();
			return 0;
		}
	}

	switch (e->type) {
	case Expose:
		return handle_expose(&e->xexpose);

	case MotionNotify:
		handle_motion(&e->xmotion);
		return 1;

	case ButtonPress:
		handle_button_press(&e->xbutton);
		return 1;

	case ButtonRelease:
		handle_button_release(&e->xbutton);
		return 1;

	case KeyPress:
		handle_key(&e->xkey);
		return 1;

	default:
		return 0;
	}
}
