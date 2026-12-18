/* Desktop debug builds only. The launcher owns the agent and its session.
 * Neither console commands nor network messages can submit a playtest note. */
#include "header/client.h"
#include "cl_splitscreen.h"
#include "../common/header/pp_localfile.h"

enum { MAX_BATCH = 4, PREVIEW = 160, MAX_COLUMNS = 60 };

static struct
{
	char directory[MAX_OSPATH];
	const char *agent;
	int batch, queued, next_reply, poll_time;
	char reply[513], notice[64];
	int scroll, notice_end;
	qboolean consumed[K_LAST];
} chat;

static struct
{
	qboolean pending, capturing, paused;
	int width, height, comp;
	byte *pixels;
	byte preview[PREVIEW * PREVIEW * 4];
	vrect_t thumbnail, area;
	int mouse_x, mouse_y, anchor_x, anchor_y;
	qboolean dragging;
	char state[1024], note[385];
	int cursor;
	const char *error;
} draft;

void
Playtest_Init(void)
{
	/* Read once before configs run. The engine has a setenv command. */
	const char *dir = getenv("PP_PLAYTEST_DIR");
	const char *agent = getenv("PP_PLAYTEST_AGENT");
	if (!dir || !*dir || strlen(dir) + 32 >= sizeof(chat.directory) || !agent)
	{
		return;
	}
	if (!strcmp(agent, "codex")) chat.agent = "Codex";
	else if (!strcmp(agent, "claude")) chat.agent = "Claude";
	else return;

	Q_strlcpy(chat.directory, dir, sizeof(chat.directory));
	chat.batch = chat.next_reply = 1;
	Com_Printf("Playtest chat enabled. F7 captures a frame for %s.\n", chat.agent);
}

qboolean
Playtest_IsOpen(void)
{
	return draft.pixels != NULL;
}

qboolean
Playtest_Active(void)
{
	return draft.pending || Playtest_IsOpen();
}

static void
Notice(const char *message)
{
	Q_strlcpy(chat.notice, message, sizeof(chat.notice));
	chat.notice_end = cls.realtime + 4000;
}

static void
CloseDraft(void)
{
	if (draft.paused) Cvar_Set("paused", "0");
	free(draft.pixels);
	memset(&draft, 0, sizeof(draft));
}

/* The renderer invokes VID_WriteScreenshot synchronously. Only divert the
 * readback we requested, leaving F12 and the user's screenshot_dir alone. */
qboolean
Playtest_Capture(int width, int height, int comp, const byte *data)
{
	if (!draft.capturing) return false;
	if (!data || width <= 0 || height <= 0 || (comp != 3 && comp != 4)) return true;
	size_t bytes = (size_t)width * height * comp;
	draft.pixels = malloc(bytes);
	if (!draft.pixels) return true;
	memcpy(draft.pixels, data, bytes);
	draft.width = width;
	draft.height = height;
	draft.comp = comp;

	/* Keep a small, opaque copy for the preview. The full frame only goes to
	 * disk if the developer explicitly queues or sends the note. */
	for (int y = 0; y < PREVIEW; ++y)
	{
		for (int x = 0; x < PREVIEW; ++x)
		{
			byte *pixel = draft.preview + (y * PREVIEW + x) * 4;
			memcpy(pixel, data + ((y * height / PREVIEW) * width + x * width / PREVIEW) * comp, 3);
			pixel[3] = 255;
		}
	}

	char map[MAX_QPATH], renderer[32];
	Q_strlcpy_ascii(map, cl.configstrings[CS_MODELS + 1], sizeof(map));
	Q_strlcpy_ascii(renderer, Cvar_VariableString("vid_renderer"), sizeof(renderer));
	const float *eye = cl.refdef.vieworg, *angles = cl.refdef.viewangles;
	const char *screen = cls.key_dest == key_menu ? "menu" : cls.key_dest == key_console ?
		"console" : cls.key_dest == key_message ? "chat" : "game";
	Com_sprintf(draft.state, sizeof(draft.state),
		"Map: %s\nScreen: %s, %dx%d, %s, split screen %s\n"
		"Server frame: %d, time %d ms\nCamera: %.2f %.2f %.2f, angles %.2f %.2f %.2f, FOV %.1f\n",
		map[0] ? map : "(none)", screen, width, height, renderer, SS_IsSessionActive() ? "yes" : "no",
		cl.frame.serverframe, cl.frame.servertime, eye[0], eye[1], eye[2],
		angles[0], angles[1], angles[2], cl.refdef.fov_x);
	return true;
}

static qboolean
SaveNote(void)
{
	char path[MAX_OSPATH];
	Com_sprintf(path, sizeof(path), "%s/%d-%d.png", chat.directory, chat.batch, chat.queued + 1);
	FILE *file = Q_fopen(path, "wb");
	if (!file) return false;
	qboolean ok = VID_WritePlaytestPNG(file, draft.width, draft.height, draft.comp, draft.pixels);
	ok = ok && !ferror(file);
	if (fclose(file) || !ok) return false;

	Com_sprintf(path, sizeof(path), "%s/%d-%d.txt", chat.directory, chat.batch, chat.queued + 1);
	file = Q_fopen(path, "wb");
	if (!file) return false;
	fputs(draft.state, file);
	if (draft.area.width)
	{
		/* Convert the selected preview pixels to the original PNG's coordinates. */
		vrect_t r = draft.area, t = draft.thumbnail;
		fprintf(file, "Focus: %d %d %d %d\n",
			r.x * draft.width / t.width, r.y * draft.height / t.height,
			(r.x + r.width) * draft.width / t.width - 1,
			(r.y + r.height) * draft.height / t.height - 1);
	}
	ok = fprintf(file, "Note: %s\n", draft.note) > 0 && !ferror(file);
	return !fclose(file) && ok;
}

/* Publish the count last, atomically. A partially written batch, a queued
 * note or an abandoned draft must never start an agent turn. */
static qboolean
SendBatch(int count)
{
	char tmp[MAX_OSPATH], path[MAX_OSPATH];
	Com_sprintf(tmp, sizeof(tmp), "%s/%d.pending", chat.directory, chat.batch);
	Com_sprintf(path, sizeof(path), "%s/%d.send", chat.directory, chat.batch);
	FILE *file = Q_fopen(tmp, "wb");
	if (!file) return false;
	fprintf(file, "%d\n", count);
	return PP_CommitFile(file, tmp, path);
}

static void
Submit(qboolean send)
{
	qboolean has_note = draft.note[strspn(draft.note, " ")] != '\0';
	if (!has_note && (!send || !chat.queued))
	{
		draft.error = "Type a note first";
		return;
	}
	if (!send && chat.queued == MAX_BATCH - 1)
	{
		draft.error = "Full - Enter sends all";
		return;
	}
	if ((has_note && !SaveNote()) || (send && !SendBatch(chat.queued + has_note)))
	{
		draft.error = "Cannot save playtest note";
		return;
	}

	if (send)
	{
		chat.batch++;
		chat.queued = 0;
		Notice(va("Sent to %s", chat.agent));
	}
	else
	{
		chat.queued++;
		Notice(va("%d queued - F7 to add/send", chat.queued));
	}
	CloseDraft();
}

void
Playtest_Char(int key)
{
	size_t len = strlen(draft.note);
	if (key < ' ' || key > '~') return;
	if (len == sizeof(draft.note) - 1)
	{
		draft.error = "Note full";
		return;
	}
	memmove(draft.note + draft.cursor + 1, draft.note + draft.cursor, len - draft.cursor + 1);
	draft.note[draft.cursor++] = key;
	draft.error = NULL;
}

void
Playtest_ClearKeys(void)
{
	memset(chat.consumed, 0, sizeof(chat.consumed));
	draft.dragging = false;
}

void
Playtest_Pointer(int x, int y)
{
	vrect_t t = draft.thumbnail;
	draft.mouse_x = x - t.x;
	draft.mouse_y = y - t.y;
	if (draft.dragging)
	{
		int dx = Q_clamp(draft.mouse_x, 0, t.width - 1) - draft.anchor_x;
		int dy = Q_clamp(draft.mouse_y, 0, t.height - 1) - draft.anchor_y;
		draft.area = (vrect_t){draft.anchor_x + Q_min(dx, 0), draft.anchor_y + Q_min(dy, 0),
			abs(dx) + 1, abs(dy) + 1};
	}
}

qboolean
Playtest_Key(int key, qboolean down, qboolean gamepad)
{
	if (!chat.agent) return false;
	if (gamepad) return down && Playtest_Active();
	/* Pass releases of previously held actions through to the game. Keep
	 * shortcuts, their repeats and key-ups out of gameplay, menus and chat. */
	if (!down)
	{
		qboolean consumed = chat.consumed[key];
		chat.consumed[key] = false;
		if (key == K_MOUSE1) draft.dragging = false;
		return consumed;
	}
	if (chat.consumed[key] && key != K_BACKSPACE && key != K_DEL &&
		key != K_LEFTARROW && key != K_RIGHTARROW) return true;
	if (!Playtest_Active() && key != K_F7) return false;
	if (keydown[key]) return true;
	chat.consumed[key] = true;

	if (!Playtest_Active())
	{
		if (!cls.disable_screen) draft.pending = true;
		return true;
	}
	int len = strlen(draft.note);
	switch (key)
	{
		case K_MOUSE1:
			if (draft.mouse_x >= 0 && draft.mouse_x < draft.thumbnail.width &&
				draft.mouse_y >= 0 && draft.mouse_y < draft.thumbnail.height)
			{
				draft.anchor_x = draft.mouse_x;
				draft.anchor_y = draft.mouse_y;
				draft.dragging = true;
				draft.area = (vrect_t){draft.anchor_x, draft.anchor_y, 1, 1};
			}
			break;
		case K_MOUSE2:
			draft.dragging = false;
			draft.area = (vrect_t){0};
			break;
		case K_ESCAPE:
			CloseDraft();
			break;
		case K_ENTER:
		case K_KP_ENTER:
		case K_TAB:
			if (draft.pixels) Submit(key != K_TAB);
			break;
		case K_HOME: draft.cursor = 0; break;
		case K_END: draft.cursor = len; break;
		case K_LEFTARROW: if (draft.cursor) draft.cursor--; break;
		case K_RIGHTARROW: if (draft.cursor < len) draft.cursor++; break;
		case K_UPARROW: if (chat.scroll) chat.scroll--; break;
		case K_DOWNARROW: chat.scroll++; break;
		case K_BACKSPACE:
			if (!draft.cursor) break;
			draft.cursor--;
			/* fall through */
		case K_DEL:
			memmove(draft.note + draft.cursor, draft.note + draft.cursor + 1, len - draft.cursor);
			draft.error = NULL;
			break;
		case 'v':
			if (chat.consumed[K_CTRL] || keydown[K_CTRL])
			{
				char text[sizeof(draft.note)];
				IN_GetClipboardText(text, sizeof(text));
				for (char *p = text; *p; ++p) Playtest_Char(*p);
			}
			break;
	}
	return true;
}

static void
PollReply(void)
{
	if (chat.next_reply == chat.batch || cls.realtime < chat.poll_time) return;
	chat.poll_time = cls.realtime + 250;
	char path[MAX_OSPATH];
	Com_sprintf(path, sizeof(path), "%s/%d.reply", chat.directory, chat.next_reply);
	FILE *file = Q_fopen(path, "rb");
	if (!file) return;
	chat.reply[fread(chat.reply, 1, sizeof(chat.reply) - 1, file)] = '\0';
	fclose(file);
	chat.next_reply++;
	chat.scroll = 0;
	Notice(va("%s %s - F7 to read", chat.agent, !strncmp(chat.reply, "Error:", 6) ? "error" : "replied"));
}

static void
DrawReply(int x, int y, int columns, int glyph, int row)
{
	const char *line[64], *p = chat.reply;
	int count = 0;
	while (*p && count < ARRLEN(line))
	{
		line[count++] = p;
		int n = strlen(p);
		if (n > columns)
		{
			n = columns;
			while (n && p[n] != ' ') n--;
			if (!n) n = columns;
		}
		p += n;
		while (*p == ' ') ++p;
	}
	chat.scroll = Q_min(chat.scroll, Q_max(0, count - 4));
	for (int i = chat.scroll; i < count && i < chat.scroll + 4; ++i)
	{
		int n = i + 1 < count ? line[i + 1] - line[i] : strlen(line[i]);
		DrawStringScaled(x, y, va("%.*s", Q_min(n, columns), line[i]), glyph / 8.f);
		y += row;
	}
}

static void
DrawPanel(int columns, int g)
{
	int row = g * 3 / 2, width = g * (columns + 2);
	int height = 8 * row + 2 * g + (chat.reply[0] ? 5 * row : 0);
	int left = (viddef.width - width) / 2, top = viddef.height - height - g;
	int x = left + g, y = top + g;
	float scale = g / 8.f;
	Draw_Fill(left, top, width, height, PP_UI_SURFACE);
	Draw_Fill(left, top, width, Q_max(1, g / 4), PP_UI_BRASS);
	qboolean compact = columns < 36;
	DrawAltStringScaled(x, y, compact ? chat.agent : va("PLAYTEST / %s", chat.agent), scale);
	const char *status = chat.queued ? va("%d queued", chat.queued) :
		chat.next_reply < chat.batch ? "Working..." : draft.paused ? "Paused" : "Frame attached";
	DrawStringScaled(x + (columns - strlen(status)) * g, y, status, scale);
	y += row;
	if (chat.reply[0])
	{
		Draw_Fill(x, y, columns * g, row * 4 + g / 2, PP_UI_ROW);
		DrawReply(x + g, y + g / 4, columns - 2, g, row);
		y += 5 * row;
	}

	int preview = columns / 4;
	float fit = fminf((float)(preview * g) / draft.width, (float)(5 * row) / draft.height);
	int w = Q_max(1, (int)(draft.width * fit)), h = Q_max(1, (int)(draft.height * fit));
	vrect_t thumb = {x + (preview * g - w) / 2, y + (5 * row - h) / 2, w, h};
	if (thumb.width != draft.thumbnail.width || thumb.height != draft.thumbnail.height)
	{
		draft.dragging = false;
		draft.area = (vrect_t){0};
	}
	draft.thumbnail = thumb;
	Draw_Fill(x, y, preview * g, 5 * row, 0);
	Draw_StretchRaw(thumb.x, thumb.y, w, h, PREVIEW, PREVIEW, draft.preview, 32);
	if (draft.area.width)
	{
		vrect_t r = draft.area;
		r.x += thumb.x;
		r.y += thumb.y;
		Draw_Fill(r.x, r.y, r.width, 1, PP_UI_BRASS);
		Draw_Fill(r.x, r.y + r.height - 1, r.width, 1, PP_UI_BRASS);
		Draw_Fill(r.x, r.y, 1, r.height, PP_UI_BRASS);
		Draw_Fill(r.x + r.width - 1, r.y, 1, r.height, PP_UI_BRASS);
	}

	int field = x + (preview + 1) * g, chars = columns - preview - 3;
	Draw_Fill(field, y, (chars + 2) * g, 5 * row, PP_UI_ROW);
	Draw_Fill(field, y, Q_max(1, g / 4), 5 * row, PP_UI_BRASS);
	field += g;
	int start = Q_max(0, draft.cursor / chars - 3) * chars;
	if (!draft.note[0])
	{
		DrawAltStringScaled(field, y + row / 2, compact ? "Type a note..." : "Describe the issue...", scale);
	}
	for (int i = start; draft.note[i] && i < start + chars * 4; ++i)
	{
		Draw_CharScaled(field + (i - start) % chars * g,
			y + row / 2 + (i - start) / chars * row, draft.note[i], scale);
	}
	if ((cls.realtime / 500) % 2 == 0)
	{
		Draw_Fill(field + (draft.cursor - start) % chars * g - 1,
			y + row / 2 + (draft.cursor - start) / chars * row, Q_max(1, g / 6), g, PP_UI_BRASS);
	}
	y += 5 * row + g / 2;
	const char *hint = draft.area.width ? "Right click clears" : "Drag preview to mark";
	if (!compact)
	{
		hint = va("%dx%d PNG   %s%s", draft.width, draft.height, hint,
			chat.reply[0] && columns >= 54 ? "   Up/Down scroll" : "");
	}
	DrawAltStringScaled(x, y, draft.error ? draft.error : hint, scale);
	DrawStringScaled(x, y + row, compact ? "Enter Send  Tab Queue  Esc" :
		"Enter Send   Tab Queue   Esc Cancel", scale);
}

void
Playtest_Draw(void)
{
	if (!chat.agent) return;
	PollReply();
	if (draft.pending)
	{
		draft.pending = false;
		if (Cmd_Exists("screenshot"))
		{
			draft.capturing = true;
			Cmd_ExecuteString("screenshot");
			draft.capturing = false;
		}
		if (!draft.pixels)
		{
			CloseDraft();
			Notice("Frame capture failed");
		}
		else if (cls.state == ca_active && Com_ServerState() &&
			Cvar_VariableValue("maxclients") == 1 && !cl_paused->value)
		{
			Cvar_Set("paused", "1");
			draft.paused = true;
		}
	}

	int g = Q_max(8, Q_min(viddef.width / 80, viddef.height / 42));
	g = Q_min(g, Q_min(viddef.width / 30, viddef.height / 24));
	if (g < 1) return;
	int columns = Q_min(MAX_COLUMNS, viddef.width / g - 4);
	if (draft.pixels)
	{
		DrawPanel(columns, g);
	}
	else if (cls.realtime < chat.notice_end)
	{
		int width = (strlen(chat.notice) + 2) * g;
		int x = (viddef.width - width) / 2, y = viddef.height - 4 * g;
		Draw_Fill(x, y, width, 3 * g, PP_UI_SURFACE);
		Draw_Fill(x, y, Q_max(1, g / 4), 3 * g, PP_UI_BRASS);
		DrawStringScaled(x + g, y + g, chat.notice, g / 8.f);
	}
}
