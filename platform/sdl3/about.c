/*
 * D2D: About D2D (main menu). Who made it and where it lives.
 */
#include <stdio.h>
#include "types.h"
#include "gr.h"		/* leaves #pragma pack(1) on: newmenu_item must match the engine */
#include "newmenu.h"

#ifndef D2D_VERSION
#define D2D_VERSION "dev"
#endif
#define D2D_URL "https://github.com/wootbeer/D2D"

int platform_open_url(const char *url);

void d2d_about(void)
{
	int choice;

	do {
		choice = nm_messagebox("About D2D", 2, "Ok", "Open GitHub",
			"D2D  (build " D2D_VERSION ")\n"
			"Descent's levels, top-down.\n\n"
			"Made by wootbeer\n"
			"github.com/wootbeer/D2D\n\n"
			"Based on the Descent source code\n"
			"by Parallax Software. You need your\n"
			"own copy of Descent's game files.");
		if (choice == 1 && !platform_open_url(D2D_URL))
			nm_messagebox(NULL, 1, "Ok", "Couldn't open a browser.\n\n" D2D_URL);
	} while (choice == 1);
}
