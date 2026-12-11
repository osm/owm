#include "cases.h"
#include "harness.h"

static Window	open_app(const char *);
static void	move_app(Window, int, int);
static void	destroy_app(Window);
static void	position_menu(int);
static void	open_positions(void);
static int	click_position(int);
static void	check_position(Window, XWindowAttributes, int, int);

void
test_center_window(void)
{
	Window app, frame;
	XWindowAttributes original, menu, sub;
	int setting, pass, i, x, y, row;

	for (setting = 0; setting < 2; setting++) {
		write_config("restore_session = false\n"
			"taskbar_height = %d\n"
			"font = \"Liberation Mono:size=%d\"\n"
			"bind = \"Super+c window_center\"\n",
			setting ? 70 : 34, setting ? 18 : 10);
		start_wm();
		app = open_app("centered");
		frame = parent_of(app);
		original = attributes(frame);
		x = (attributes(root).width - original.width) / 2;
		y = (attributes(taskbar_window()).y - original.height) / 2;

		/* Mouse entry, then keyboard entry from maximized state. */
		for (pass = 0; pass < 2; pass++) {
			if (pass) {
				shortcut(XK_m, Mod4Mask | ShiftMask);
				WAIT(state(
					app, "_NET_WM_STATE_MAXIMIZED_VERT"));
			}
			caption(app, CAPTION_MENU);
			WAIT(named_popup("owm window menu"));
			if (pass) {
				shortcut(XK_Home, 0);
				for (i = 0; i < 3; i++)
					shortcut(XK_Down, 0);
				shortcut(XK_Right, 0);
				WAIT(named_popup("owm position submenu"));
				shortcut(XK_Return, 0);
			} else {
				menu = attributes(
					named_popup("owm window menu"));
				row = (menu.height - 13) / 8;
				click(menu.x + menu.width / 2,
					menu.y + 3 + 3 * row + row / 2);
				WAIT(named_popup("owm position submenu"));
				sub = attributes(
					named_popup("owm position submenu"));
				click(sub.x + sub.width / 2,
					sub.y + 3 + row / 2);
			}
			WAIT(!named_popup("owm window menu"));
			WAIT(attributes(frame).x == x &&
				attributes(frame).y == y);
			CHECK(attributes(frame).width == original.width &&
				attributes(frame).height == original.height);
			CHECK(!state(app, "_NET_WM_STATE_MAXIMIZED_HORZ") &&
				!state(app, "_NET_WM_STATE_MAXIMIZED_VERT"));
		}

		/* A later maximize/restore keeps the centered position. */
		shortcut(XK_m, Mod4Mask | ShiftMask);
		WAIT(state(app, "_NET_WM_STATE_MAXIMIZED_VERT"));
		shortcut(XK_m, Mod4Mask | ShiftMask);
		WAIT(!state(app, "_NET_WM_STATE_MAXIMIZED_VERT"));
		CHECK(attributes(frame).x == x && attributes(frame).y == y);

		message(app, "_NET_WM_STATE", 1,
			atom("_NET_WM_STATE_FULLSCREEN"), 0);
		WAIT(state(app, "_NET_WM_STATE_FULLSCREEN"));
		shortcut(XK_c, Mod4Mask);
		check_fullscreen(app);
		message(app, "_NET_WM_STATE", 0,
			atom("_NET_WM_STATE_FULLSCREEN"), 0);
		WAIT(!state(app, "_NET_WM_STATE_FULLSCREEN"));
		move_app(app, 40, 60);
		shortcut(XK_c, Mod4Mask);
		WAIT(attributes(frame).x == x && attributes(frame).y == y);
		destroy_app(app);
		stop_wm();
	}
}

static void
open_positions(void)
{
	int i;

	shortcut(XK_w, Mod4Mask);
	WAIT(named_popup("owm window menu"));
	shortcut(XK_End, 0);
	for (i = 0; i < 4; i++)
		shortcut(XK_Up, 0);
	shortcut(XK_Right, 0);
	WAIT(named_popup("owm position submenu"));
}

static int
click_position(int index)
{
	XWindowAttributes menu;
	int row;

	open_positions();
	menu = attributes(named_popup("owm position submenu"));
	row = (menu.height - 13) / 11;
	click(menu.x + menu.width / 2, menu.y + 3 + index * row + row / 2);
	if (index >= 5)
		WAIT(named_popup("owm window list"));

	return row;
}

static void
check_position(Window frame, XWindowAttributes size, int x, int y)
{
	WAIT(!named_popup("owm window menu"));
	WAIT(attributes(frame).x == x && attributes(frame).y == y);
	CHECK(attributes(frame).width == size.width &&
		attributes(frame).height == size.height);
}

void
test_position_window(void)
{
	Window app, frame, other, hidden, first;
	XWindowAttributes size, anchor, list;
	int setting, gap, row, right, bottom;

	for (setting = 0; setting < 2; setting++) {
		gap = setting ? 19 : 10;
		write_config("restore_session = false\n"
			"focus_follows_mouse = false\n%s",
			setting ? "position_gap = 19\n" : "");
		start_wm();
		first = open_app("first");
		move_app(first, 0, 0);
		XStoreName(dpy, first, "First window");
		other = open_app("neighbor");
		XStoreName(dpy, other, "Reference window");
		XResizeWindow(dpy, other, 184, 124);
		move_app(other, 500, 330);
		anchor = attributes(parent_of(other));
		hidden = open_app("hidden");
		message(hidden, "_NET_WM_DESKTOP", 1, 0, 0);
		WAIT(attributes(parent_of(hidden)).map_state == IsUnmapped);
		app = open_app("position");
		frame = parent_of(app);
		if (setting) {
			XResizeWindow(dpy, app, 24, 160);
			XFlush(dpy);
			WAIT(attributes(app).width == 24);
		}
		size = attributes(frame);
		right = attributes(root).width - size.width - gap;
		bottom = attributes(taskbar_window()).y - size.height - gap;

		click_position(1);
		check_position(frame, size, gap, gap);
		click_position(2);
		check_position(frame, size, right, gap);
		click_position(3);
		check_position(frame, size, gap, bottom);
		click_position(4);
		check_position(frame, size, right, bottom);

		row = click_position(5);
		list = attributes(named_popup("owm window list"));
		CHECK(list.height == 6 + 2 * row);
		click(list.x + list.width / 2, list.y + 3 + row + row / 2);
		check_position(
			frame, size, anchor.x - size.width - gap, anchor.y);

		click_position(6);
		list = attributes(named_popup("owm window list"));
		/*
		 * Above the first window would place the titlebar off screen.
		 */
		click(list.x + list.width / 2, list.y + 3 + row / 2);
		CHECK(named_popup("owm window list"));
		click(list.x + list.width / 2, list.y + 3 + row + row / 2);
		check_position(
			frame, size, anchor.x, anchor.y - size.height - gap);

		click_position(7);
		shortcut(XK_End, 0);
		shortcut(XK_Return, 0);
		check_position(
			frame, size, anchor.x + anchor.width + gap, anchor.y);
		click_position(8);
		shortcut(XK_End, 0);
		shortcut(XK_Return, 0);
		check_position(
			frame, size, anchor.x, anchor.y + anchor.height + gap);

		XDestroyWindow(dpy, first);
		XFlush(dpy);
		WAIT(count_clients() == 3);

		/* Removing a listed window backs out one level safely. */
		click_position(8);
		XDestroyWindow(dpy, other);
		XFlush(dpy);
		WAIT(count_clients() == 2);
		CHECK(!named_popup("owm window list"));
		CHECK(named_popup("owm position submenu"));
		shortcut(XK_Right, 0);
		CHECK(!named_popup("owm window list"));
		shortcut(XK_Left, 0);
		CHECK(named_popup("owm window menu"));
		shortcut(XK_Escape, 0);
		WAIT(!named_popup("owm window menu"));
		XDestroyWindow(dpy, hidden);
		destroy_app(app);
		stop_wm();
	}
}

static Window
open_app(const char *instance)
{
	Window app;
	XSizeHints hints = {0};

	app = make_window(instance, "A different title on every launch", 0);
	/* Remembered placement overrides the app's initial position hint. */
	hints.flags = PPosition;
	hints.x = 40;
	hints.y = 60;
	XSetWMNormalHints(dpy, app, &hints);
	XMapWindow(dpy, app);
	XFlush(dpy);
	WAIT(value(root, "_NET_ACTIVE_WINDOW", XA_WINDOW) == app);

	return app;
}

static void
move_app(Window app, int x, int y)
{
	XMoveWindow(dpy, app, x, y);
	XFlush(dpy);
	WAIT(attributes(parent_of(app)).x == x &&
		attributes(parent_of(app)).y == y);
}

static void
destroy_app(Window app)
{
	XDestroyWindow(dpy, app);
	XFlush(dpy);
	WAIT(count_clients() == 0);
}

static void
position_menu(int forget)
{
	XWindowAttributes sub;
	int row, separator_y;

	open_positions();
	sub = attributes(named_popup("owm position submenu"));
	row = (sub.height - 13) / 11;
	separator_y = sub.y + 3 + 9 * row;
	click(sub.x + sub.width / 2, separator_y + 3);
	CHECK(named_popup("owm position submenu"));
	if (forget) {
		shortcut(XK_End, 0);
		screenshot("forget-position");
		shortcut(XK_Return, 0);
	} else {
		window_move_pointer(
			sub.x + sub.width / 2, separator_y + 7 + row / 2);
		screenshot("remember-position");
		click(sub.x + sub.width / 2, separator_y + 7 + row / 2);
	}
	WAIT(!named_popup("owm window menu"));
}

void
test_remember_position(void)
{
	Window app, dialog;
	XWindowAttributes a;

	write_config("restore_session = false\n");
	start_wm();
	app = open_app("remembered");
	XStoreName(dpy, app, "Original title");
	move_app(app, 321, 123);
	XResizeWindow(dpy, app, 500, 300);
	XFlush(dpy);
	WAIT(attributes(app).width == 500);
	position_menu(0);
	/*
	 * Later moves must not silently change the explicitly saved position.
	 */
	move_app(app, 50, 70);
	destroy_app(app);
	app = open_app("remembered");
	a = attributes(parent_of(app));
	CHECK(a.x == 321 && a.y == 123);
	CHECK(attributes(app).width == 324);

	/* Same identity on a transient must still use dialog placement. */
	dialog = make_window("remembered", "Dialog", 0);
	XSetTransientForHint(dpy, dialog, app);
	XResizeWindow(dpy, dialog, 164, 104);
	XMapWindow(dpy, dialog);
	XFlush(dpy);
	WAIT(count_clients() == 2);
	CHECK(attributes(parent_of(dialog)).x != 321);
	XDestroyWindow(dpy, dialog);
	XFlush(dpy);
	WAIT(count_clients() == 1);

	/* Capture normal placement when saving a maximized window. */
	move_app(app, 456, 234);
	shortcut(XK_m, Mod4Mask | ShiftMask);
	WAIT(state(app, "_NET_WM_STATE_MAXIMIZED_VERT"));
	position_menu(0);
	destroy_app(app);
	stop_wm();
	start_wm();
	app = open_app("remembered");
	a = attributes(parent_of(app));
	CHECK(a.x == 456 && a.y == 234);
	CHECK(!state(app, "_NET_WM_STATE_MAXIMIZED_VERT"));

	/* Adopting an existing window must preserve its current position. */
	move_app(app, 70, 90);
	stop_wm();
	start_wm();
	WAIT(count_clients() == 1);
	a = attributes(parent_of(app));
	CHECK(a.x == 70 && a.y == 90);
	destroy_app(app);
	app = open_app("other-instance");
	a = attributes(parent_of(app));
	CHECK(a.x == 40 && a.y == 60);
	destroy_app(app);
	app = open_app("remembered");
	CHECK(attributes(parent_of(app)).x == 456);
	message(app, "_NET_WM_STATE", 1, atom("_NET_WM_STATE_FULLSCREEN"), 0);
	WAIT(state(app, "_NET_WM_STATE_FULLSCREEN"));
	position_menu(1);
	check_fullscreen(app);
	destroy_app(app);
	stop_wm();
	start_wm();
	app = open_app("remembered");
	a = attributes(parent_of(app));
	CHECK(a.x == 40 && a.y == 60);
	destroy_app(app);
	stop_wm();
}
