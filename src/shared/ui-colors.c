#include "ui-colors.h"

const char *
ui_color(int color)
{
	static const char *palette[COLOR_COUNT] = {"#3e515b", "#aca99f",
		"#f6f3e8", "#d6d2c7", "#65655e", "#252722", "#526b78",
		"#77909b", "#324b58",
		/* The inactive tab and frame share their shadow. */
		"#606060", "#909090", "#404040", "#a0a0a0", "#505050",
		"#707070"};

	return palette[color];
}
