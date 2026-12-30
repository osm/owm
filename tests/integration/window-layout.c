#include "cases.h"
#include "harness.h"

enum preset {
	SIDE_BY_SIDE,
	TOP_AND_BOTTOM,
	MAIN_TERMINALS,
	GRID,
	PRESET_COUNT
};

static void	pager_arrange(int, enum preset, int);
static Window	open_tile(const char *);
static void	check_frame(Window, int, int, int, int);
static void	check_terminal_layout(Window, Window, Window, int);

static void
pager_arrange(int index, enum preset preset, int enabled)
{
	XWindowAttributes bar, menu;
	int x, row;

	bar = attributes(taskbar_window());
	x = 4 + index * PAGER_CELL_WIDTH + PAGER_CELL_WIDTH / 2;
	right_click(x, bar.y + bar.height / 2);
	WAIT(named_popup("owm pager menu"));
	CHECK(!desktop_menu());
	menu = attributes(named_popup("owm pager menu"));
	CHECK(menu.y + menu.height == bar.y);
	if (enabled)
		screenshot("pager-menu");
	/* One title row, a separator and the preset rows. */
	row = (menu.height - 13) / (PRESET_COUNT + 1);
	click(x, menu.y + 10 + (1 + preset) * row + row / 2);
	if (!enabled) {
		CHECK(named_popup("owm pager menu"));
		shortcut(XK_Escape, 0);
	}
	WAIT(!named_popup("owm pager menu"));
}

static Window
open_tile(const char *name)
{
	Window window;

	window = make_window(name, name, 0);
	XDeleteProperty(dpy, window, XA_WM_NORMAL_HINTS);
	XMapWindow(dpy, window);

	return window;
}

static void
check_frame(Window window, int x, int y, int right, int bottom)
{
	XWindowAttributes frame = attributes(parent_of(window));

	CHECK(frame.x == x && frame.y == y);
	CHECK(frame.x + frame.width == right);
	CHECK(frame.y + frame.height == bottom);
}

void
test_grid_layouts(void)
{
	const int gap = 11;
	Window first, second, third, fourth;
	XSizeHints hints = {0};
	int right, bottom, x, y;

	write_config("restore_session = false\n"
		"taskbar_hide_single_desktop = false\n"
		"position_gap = %d\n",
		gap);
	start_wm();
	right = attributes(root).width - gap;
	bottom = attributes(taskbar_window()).y - gap;
	x = right / 2;
	y = bottom / 2;
	first = open_tile("Editor");
	second = open_tile("Browser");
	WAIT(count_clients() == 2);

	pager_arrange(0, SIDE_BY_SIDE, 1);
	check_frame(first, gap, gap, x, bottom);
	check_frame(second, x + gap, gap, right, bottom);

	pager_arrange(0, TOP_AND_BOTTOM, 1);
	check_frame(first, gap, gap, right, y);
	check_frame(second, gap, y + gap, right, bottom);

	/* If the second window cannot fit, neither window should move. */
	hints.flags = PMinSize;
	hints.min_width = x + 1;
	hints.min_height = 1;
	XSetWMNormalHints(dpy, second, &hints);
	pager_arrange(0, SIDE_BY_SIDE, 0);
	check_frame(first, gap, gap, right, y);
	check_frame(second, gap, y + gap, right, bottom);
	XDeleteProperty(dpy, second, XA_WM_NORMAL_HINTS);

	third = open_tile("Chat");
	WAIT(count_clients() == 3);
	pager_arrange(0, SIDE_BY_SIDE, 0);
	pager_arrange(0, GRID, 0);
	fourth = open_tile("Notes");
	WAIT(count_clients() == 4);
	pager_arrange(0, GRID, 1);
	check_frame(first, gap, gap, x, y);
	check_frame(second, x + gap, gap, right, y);
	check_frame(third, gap, y + gap, x, bottom);
	check_frame(fourth, x + gap, y + gap, right, bottom);
	stop_wm();
}

static void
check_terminal_layout(Window main, Window upper, Window lower, int gap)
{
	XWindowAttributes left, top, bottom, client;
	XSizeHints hints;
	int spare;

	left = attributes(parent_of(main));
	top = attributes(parent_of(upper));
	bottom = attributes(parent_of(lower));
	client = attributes(lower);
	hints = size_hints(lower);
	CHECK((hints.flags & PResizeInc) && (hints.flags & PBaseSize));
	CHECK(client.width == hints.base_width + 80 * hints.width_inc);
	CHECK(client.height == hints.base_height + 24 * hints.height_inc);
	CHECK(attributes(upper).width == client.width);
	CHECK(left.x == gap && left.y == gap && top.y == left.y);
	CHECK(top.x == bottom.x && top.width == bottom.width);
	CHECK(bottom.x + bottom.width == attributes(root).width - gap);
	CHECK(left.y + left.height == bottom.y + bottom.height);

	/* No further column or row fits without breaking a gap. */
	spare = top.x - left.x - left.width - gap;
	CHECK(spare >= 0 && spare < hints.width_inc);
	spare = bottom.y - top.y - top.height - gap;
	CHECK(spare >= 0 && spare < hints.height_inc);
	spare = attributes(taskbar_window()).y - left.y - left.height - gap;
	CHECK(spare >= 0 && spare < hints.height_inc);
}

void
test_arrange_terminals(void)
{
	Window other, extra, left, top, bottom;
	XWindowAttributes a, b;
	XSizeHints hints = {0};
	pid_t first, second, third;
	int spare;

	write_config("restore_session = false\n"
		"position_gap = 13\n"
		"titlebar_style = \"classic\"\n"
		"titlebar_height = 25\n");
	start_wm();
	other = make_window("st", "Desktop one", 0);
	XMapWindow(dpy, other);
	WAIT(count_clients() == 1);
	shortcut(XK_3, Mod4Mask);
	WAIT(value(root, "_NET_CURRENT_DESKTOP", XA_CARDINAL) == 2);

	first = start_xterm("main", "Main");
	WAIT((left = find_instance("main")) != None);
	second = start_xterm("misc", "Misc");
	WAIT((top = find_instance("misc")) != None);
	pager_arrange(1, MAIN_TERMINALS, 0);

	/* Keep the outside edges aligned after rounding to whole columns. */
	pager_arrange(1, SIDE_BY_SIDE, 1);
	a = attributes(parent_of(left));
	b = attributes(parent_of(top));
	CHECK(a.x == 13 && a.y == 13 && b.y == 13);
	CHECK(b.x + b.width == attributes(root).width - 13);
	CHECK(a.height == b.height);
	spare = b.x - a.x - a.width - 13;
	CHECK(spare >= 0 && spare < 2 * size_hints(top).width_inc);
	screenshot("side-by-side");

	/* An impossible 80x24 must leave all three windows untouched. */
	extra = make_window("terminal", "Limited terminal", 0);
	hints.flags = PResizeInc | PMaxSize;
	hints.width_inc = 8;
	hints.height_inc = 10;
	hints.max_width = 400;
	hints.max_height = 300;
	XSetWMNormalHints(dpy, extra, &hints);
	XMapWindow(dpy, extra);
	WAIT(count_clients() == 4);
	pager_arrange(1, MAIN_TERMINALS, 0);
	CHECK(attributes(parent_of(left)).width == a.width);

	third = start_xterm("shell", "Shell");
	WAIT((bottom = find_instance("shell")) != None);
	/* Four eligible windows make the three-window preset ambiguous. */
	XDeleteProperty(dpy, extra, XA_WM_NORMAL_HINTS);
	pager_arrange(1, MAIN_TERMINALS, 0);
	message(extra, "WM_CHANGE_STATE", IconicState, 0, 0);
	WAIT(state(extra, "_NET_WM_STATE_HIDDEN"));
	message(top, "_NET_WM_STATE", 1, atom("_NET_WM_STATE_MAXIMIZED_VERT"),
		atom("_NET_WM_STATE_MAXIMIZED_HORZ"));
	WAIT(state(top, "_NET_WM_STATE_MAXIMIZED_VERT"));

	/* Desktop 03 is the second pager button while 02 is empty. */
	pager_arrange(1, MAIN_TERMINALS, 1);
	WAIT(!state(top, "_NET_WM_STATE_MAXIMIZED_VERT"));
	check_terminal_layout(left, top, bottom, 13);
	CHECK(state(extra, "_NET_WM_STATE_HIDDEN"));
	screenshot("arranged-terminals");

	/*
	 * Reapply on an inactive desktop without switching or stealing focus.
	 */
	XMoveResizeWindow(dpy, bottom, 30, 40, 300, 180);
	WAIT(attributes(parent_of(bottom)).x == 30);
	click(15, attributes(taskbar_window()).y + 10);
	WAIT(value(root, "_NET_ACTIVE_WINDOW", XA_WINDOW) == other);
	pager_arrange(1, MAIN_TERMINALS, 1);
	check_terminal_layout(left, top, bottom, 13);
	CHECK(value(root, "_NET_CURRENT_DESKTOP", XA_CARDINAL) == 0);
	CHECK(value(root, "_NET_ACTIVE_WINDOW", XA_WINDOW) == other);
	CHECK(attributes(parent_of(bottom)).map_state == IsUnmapped);

	message(left, "_NET_CLOSE_WINDOW", CurrentTime, 0, 0);
	message(top, "_NET_CLOSE_WINDOW", CurrentTime, 0, 0);
	message(bottom, "_NET_CLOSE_WINDOW", CurrentTime, 0, 0);
	WAIT(count_clients() == 2);
	wait_exit(first);
	wait_exit(second);
	wait_exit(third);
	stop_wm();
}

void
test_window_layout(void)
{
	Window main, upper, lower, dialog;
	XWindowAttributes left, top, bottom, original;
	XSizeHints grid;
	int frameh, width, height;

	write_config("restore_session = false\n"
		"taskbar_hide_single_desktop = false\n"
		"position_gap = 0\n");
	start_wm();
	main = make_window("editor", "Editor", 0);
	upper = make_window("browser", "Browser", 0);
	lower = make_window("chat", "Chat", 0);
	grid = size_hints(lower);
	XDeleteProperty(dpy, main, XA_WM_NORMAL_HINTS);
	XDeleteProperty(dpy, upper, XA_WM_NORMAL_HINTS);
	XDeleteProperty(dpy, lower, XA_WM_NORMAL_HINTS);
	XMapWindow(dpy, main);
	XMapWindow(dpy, upper);
	XMapWindow(dpy, lower);
	dialog = make_window("dialog", "Preferences", 0);
	XSetTransientForHint(dpy, dialog, main);
	XMapWindow(dpy, dialog);
	WAIT(count_clients() == 4);
	original = attributes(parent_of(dialog));

	pager_arrange(0, MAIN_TERMINALS, 1);
	left = attributes(parent_of(main));
	top = attributes(parent_of(upper));
	bottom = attributes(parent_of(lower));
	frameh = bottom.height - attributes(lower).height;
	width = attributes(root).width - 4 * TAB_BORDER;
	height = attributes(taskbar_window()).y - 2 * frameh;
	CHECK(attributes(lower).width == width * 2 / 5);
	CHECK(attributes(lower).height == height * 2 / 5);
	CHECK(left.x == 0 && left.y == 0 && top.y == 0);
	CHECK(left.width == top.x && top.x == bottom.x);
	CHECK(top.width == bottom.width && top.height == bottom.y);
	CHECK(top.x + top.width == attributes(root).width);
	CHECK(left.height == bottom.y + bottom.height);
	CHECK(left.height == attributes(taskbar_window()).y);
	CHECK(attributes(parent_of(dialog)).x == original.x &&
		attributes(parent_of(dialog)).width == original.width);

	/* The lower window now uses a grid. The browser shares its width. */
	XSetWMNormalHints(dpy, lower, &grid);
	pager_arrange(0, MAIN_TERMINALS, 1);
	CHECK(attributes(lower).width == grid.base_width + 80 * grid.width_inc);
	CHECK(attributes(lower).height ==
		grid.base_height + 24 * grid.height_inc);
	CHECK(attributes(upper).width == attributes(lower).width);
	CHECK(attributes(parent_of(main)).width ==
		attributes(parent_of(lower)).x);
	stop_wm();
}
