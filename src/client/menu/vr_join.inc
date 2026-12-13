/* SPDX-License-Identifier: GPL-2.0-or-later
 * Touch-only direct join for networks where LAN broadcasts do not arrive.
 * Included by menu.c. The normal connect path still owns the connection. */

static menuframework_s vr_join;
static char vr_address[sizeof("255.255.255.255:65535")];
static bool vr_address_error;
static const char *const vr_keys[] = {
	"1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", ":", "DEL", "CLEAR", "JOIN"
};
enum { VR_DELETE = 12, VR_CLEAR, VR_JOIN, VR_KEY_COUNT };

/* Only admit decimal IPv4 literals with an optional port, including when
 * reusing a saved cvar. Never pass arbitrary config text to the command buffer. */
static bool
VR_ValidAddress(const char *p)
{
	for (int i = 0; i < 4; ++i)
	{
		size_t digits = strspn(p, "0123456789");
		if (!digits || digits > 3 || (digits > 1 && *p == '0') || atoi(p) > 255)
			return false;
		p += digits;
		if (i < 3)
		{
			if (*p != '.') return false;
			p++;
		}
	}
	if (!*p) return true;
	if (*p++ != ':') return false;
	size_t digits = strspn(p, "0123456789");
	if (!digits || digits > 5 || p[digits]) return false;
	int port = atoi(p);
	return port > 0 && port <= 65535;
}

static void
VR_JoinDraw(void)
{
	int scale = Q_max(1, Q_min(viddef.width / 280, viddef.height / 232));
	int x = viddef.width / 2 - 108 * scale;
	int y = viddef.height / 2 - 98 * scale;

	Draw_Fill(x, y, 24 * scale, 2 * scale, PP_UI_BRASS);
	DrawStringScaled(x, y + 8 * scale, "JOIN BY IP", 2 * scale);
	Draw_Fill(x, y + 30 * scale, 214 * scale, 20 * scale, PP_UI_SURFACE);
	DrawStringScaled(x + 8 * scale, y + 36 * scale,
		*vr_address ? vr_address : "Enter server IP", scale);
	for (int i = 0; i < ARRLEN(vr_keys); ++i)
	{
		int left = x + (i % 3) * 72 * scale;
		int top = y + (56 + i / 3 * 23) * scale;
		bool selected = i == vr_join.cursor;
		Draw_Fill(left, top, 70 * scale, 21 * scale, selected ? PP_UI_FOCUS : PP_UI_ROW);
		if (selected) Draw_Fill(left, top, 3 * scale, 21 * scale, PP_UI_BRASS);
		DrawStringScaled(left + (35 - 4 * (int)strlen(vr_keys[i])) * scale,
			top + 7 * scale, vr_keys[i], scale);
	}
	DrawAltStringScaled(x, y + 178 * scale, vr_address_error ?
		"Check IP and port" : "Port 27910 by default", scale);
	DrawStringScaled(x, y + 191 * scale, "A  Select    B  Back", scale);
}

static const char *
VR_JoinKey(int key)
{
	int i = vr_join.cursor;
	size_t length = strlen(vr_address);
	switch (Key_GetMenuKey(key))
	{
	case K_ESCAPE:
		M_PopMenu();
		return NULL;
	case K_UPARROW:    vr_join.cursor = (i + VR_KEY_COUNT - 3) % VR_KEY_COUNT; break;
	case K_DOWNARROW:  vr_join.cursor = (i + 3) % VR_KEY_COUNT; break;
	case K_LEFTARROW:  vr_join.cursor = i / 3 * 3 + (i + 2) % 3; break;
	case K_RIGHTARROW: vr_join.cursor = i / 3 * 3 + (i + 1) % 3; break;
	case K_ENTER:
		vr_address_error = false;
		if (i == VR_JOIN)
		{
			if (!VR_ValidAddress(vr_address))
			{
				vr_address_error = true;
				return menu_out_sound;
			}
			Cvar_Set("vr_last_server", vr_address);
			Cbuf_AddText(va("connect %s\n", vr_address));
			M_ForceMenuOff();
		}
		else if (i == VR_CLEAR) vr_address[0] = 0;
		else if (i == VR_DELETE)
		{
			if (length) vr_address[length - 1] = 0;
		}
		else if (length + 1 < sizeof(vr_address))
		{
			vr_address[length] = vr_keys[i][0];
			vr_address[length + 1] = 0;
		}
		else vr_address_error = true;
		break;
	default: return NULL;
	}
	return menu_move_sound;
}

static void
VR_JoinOpen(void *unused)
{
	const char *last = Cvar_Get("vr_last_server", "", CVAR_ARCHIVE)->string;
	Q_strlcpy(vr_address, VR_ValidAddress(last) ? last : "", sizeof(vr_address));
	vr_address_error = false;
	vr_join.cursor = *vr_address ? VR_JOIN : 0;
	vr_join.draw = VR_JoinDraw;
	vr_join.key = VR_JoinKey;
	M_PushMenu(&vr_join);
}
