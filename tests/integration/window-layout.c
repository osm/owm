#include "cases.h"
#include "harness.h"

static void	pager_arrange(int, int);
static void	check_terminal_layout(Window, Window, Window, int);

static void
pager_arrange(int index, int enabled)
{
	XWindowAttributes bar, menu;
	int x;

	bar = attributes(taskbar_window());
	x = 4 + index * PAGER_CELL_WIDTH + PAGER_CELL_WIDTH / 2;
	right_click(x, bar.y + bar.height / 2);
	WAIT(named_popup("owm pager menu"));
	CHECK(!desktop_menu());
	menu = attributes(named_popup("owm pager menu"));
	CHECK(menu.y + menu.height == bar.y);
	if (enabled)
		screenshot("pager-menu");
	click(x, bar.y - 12);
	if (!enabled) {
		CHECK(named_popup("owm pager menu"));
		shortcut(XK_Escape, 0);
	}
	WAIT(!named_popup("owm pager menu"));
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
	XSizeHints hints = {0};
	pid_t first, second, third;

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
	pager_arrange(1, 0);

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
	pager_arrange(1, 0);
	CHECK(attributes(parent_of(left)).x != 13);

	third = start_xterm("shell", "Shell");
	WAIT((bottom = find_instance("shell")) != None);
	/* Four eligible windows make the three-window preset ambiguous. */
	XDeleteProperty(dpy, extra, XA_WM_NORMAL_HINTS);
	pager_arrange(1, 0);
	message(extra, "WM_CHANGE_STATE", IconicState, 0, 0);
	WAIT(state(extra, "_NET_WM_STATE_HIDDEN"));
	message(top, "_NET_WM_STATE", 1, atom("_NET_WM_STATE_MAXIMIZED_VERT"),
		atom("_NET_WM_STATE_MAXIMIZED_HORZ"));
	WAIT(state(top, "_NET_WM_STATE_MAXIMIZED_VERT"));

	/* Desktop 03 is the second pager button while 02 is empty. */
	pager_arrange(1, 1);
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
	pager_arrange(1, 1);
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

	pager_arrange(0, 1);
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
	pager_arrange(0, 1);
	CHECK(attributes(lower).width == grid.base_width + 80 * grid.width_inc);
	CHECK(attributes(lower).height ==
		grid.base_height + 24 * grid.height_inc);
	CHECK(attributes(upper).width == attributes(lower).width);
	CHECK(attributes(parent_of(main)).width ==
		attributes(parent_of(lower)).x);
	stop_wm();
}
