/* SPDX-License-Identifier: GPL-2.0-or-later */
#define YQ2OSTYPE "test"
#define YQ2ARCH "test"
#include "../../src/client/header/client.h"
#include "../../src/client/menu/header/qmenu.h"

static const char *menu_move_sound = "move", *menu_out_sound = "out";
static char saved[80], command[80];
static bool open_menu;
viddef_t viddef = {.width = 1280, .height = 960};
int Key_GetMenuKey(int key) { return key; }
void M_PopMenu(void) { open_menu = false; }
void M_ForceMenuOff(void) { open_menu = false; }
void M_PushMenu(menuframework_s *menu) { open_menu = true; }
int Q_strlcpy(char *dst, const char *src, int size) { return snprintf(dst, size, "%s", src); }
cvar_t *Cvar_Get(const char *name, const char *value, int flags)
{
	static cvar_t last = {.string = saved};
	assert(!strcmp(name, "vr_last_server") && flags == CVAR_ARCHIVE);
	return &last;
}
cvar_t *Cvar_Set(const char *name, const char *value)
{
	assert(!strcmp(name, "vr_last_server"));
	Q_strlcpy(saved, value, sizeof(saved));
	return NULL;
}
char *va(const char *format, ...)
{
	static char text[80];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	return text;
}
void Cbuf_AddText(char *text) { Q_strlcpy(command, text, sizeof(command)); }
void Draw_Fill(int x, int y, int w, int h, int color)
{
	assert(x >= 0 && y >= 0 && x + w <= viddef.width && y + h <= viddef.height);
}
void DrawStringScaled(int x, int y, const char *s, float scale)
{
	assert(x >= 0 && y >= 0 && x + strlen(s) * 8 * scale <= viddef.width);
	assert(y + 8 * scale <= viddef.height);
}
void DrawAltStringScaled(int x, int y, const char *s, float scale) { DrawStringScaled(x, y, s, scale); }

#include "../../src/client/menu/vr_join.inc"

int main(void)
{
	assert(VR_ValidAddress("192.168.1.2"));
	assert(VR_ValidAddress("127.0.0.1:1"));
	assert(VR_ValidAddress("255.255.255.255:65535"));
	const char *invalid[] = {"", ".0.0.0", "10.3", "1.2.3.4.", "010.0.0.1",
		"10.0.0.256", "1.2.3.4:", "1.2.3.4:65536", "1.2.3.4:0", "1.2.3.4:9:9",
		"1.2.3.4;quit", "1.2.3.4:27910\nquit"};
	for (int i = 0; i < ARRLEN(invalid); i++) assert(!VR_ValidAddress(invalid[i]));
	strcpy(saved, "1.2.3.4;quit");
	VR_JoinOpen(NULL);
	assert(!*vr_address && !vr_join.cursor);
	vr_join.key(K_UPARROW);
	vr_join.key(K_LEFTARROW);
	assert(vr_join.cursor == VR_JOIN);
	vr_join.key(K_ENTER);
	assert(open_menu && vr_address_error && !*command);
	vr_join.draw();
	vr_join.key(K_DOWNARROW);
	vr_join.key(K_RIGHTARROW);
	vr_join.key(K_ENTER);
	assert(!strcmp(vr_address, "1"));
	vr_join.key(K_UPARROW);
	vr_join.key(K_ENTER);
	assert(!*vr_address);
	strcpy(vr_address, "192.168.123.123:27910");
	vr_join.draw();
	vr_join.key(K_LEFTARROW);
	vr_join.key(K_ENTER);
	assert(!open_menu && !strcmp(command, "connect 192.168.123.123:27910\n"));
	VR_JoinOpen(NULL);
	assert(vr_join.cursor == VR_JOIN && !strcmp(vr_address, saved));
	vr_join.key(K_LEFTARROW);
	vr_join.key(K_ENTER);
	vr_join.key(K_ESCAPE);
	assert(!open_menu && !*vr_address && *saved);
	puts("Touch keypad navigation, address validation and reconnect passed");
}
