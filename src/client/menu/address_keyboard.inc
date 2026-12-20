/* SPDX-License-Identifier: GPL-2.0-or-later
 * Controller keyboard shared by menu fields, the rules editor and command
 * prompts. Edits stay in a private draft until Save. Included by menu.c. */

typedef enum { KB_TEXT, KB_ADDRESS, KB_IDENTIFIER, KB_NUMBER, KB_COMMAND, KB_CONSOLE } keyboard_kind_t;

static menuframework_s keyboard;
static menufield_s keyboard_draft;
static keyboard_kind_t keyboard_kind;
static bool keyboard_caps, keyboard_mask, keyboard_replace;
static bool keyboard_output;
static void (*keyboard_accept)(const char *value);
static menufield_s *keyboard_field;
static char *keyboard_name;

/* Keep the address book's IP keypad on the right. Text fields offer a
 * space key and additional punctuation in the same area as IP symbols. */
enum { KB_COLS = 12, KB_KEYPAD = 9 };
static const char keyboard_keys[][KB_COLS + 1] = {
	"abcdefghi123",
	"jklmnopqr456",
	"stuvwxyz-789",
	"_[]%+@/#?.0:"
};
enum { KB_ACTION_ROW = ARRLEN(keyboard_keys) };
enum { KB_CAPS, KB_LEFT, KB_RIGHT, KB_DELETE, KB_CLEAR, KB_SAVE };
static const char *const keyboard_actions[] = {"CAPS", "<", ">", "DEL", "CLR", "SAVE"};
static const char keyboard_digits[] = "123456789<0>";

/* Each action spans two columns. The number pad uses three equal columns. */
static int
Keyboard_Span(int row)
{
	if (keyboard_kind == KB_NUMBER)
		return KB_COLS / 3;
	return row == KB_ACTION_ROW ? KB_COLS / ARRLEN(keyboard_actions) : 1;
}

static int
Keyboard_Action(int row, int col)
{
	if (row == KB_ACTION_ROW)
		return col / Keyboard_Span(row) + (keyboard_kind == KB_NUMBER ? KB_DELETE : 0);
	if (keyboard_kind == KB_NUMBER && row == 3 && col != 4)
		return col == 0 ? KB_LEFT : KB_RIGHT;
	return -1;
}

static int
Keyboard_Character(int row, int col)
{
	if (keyboard_kind == KB_NUMBER)
		return keyboard_digits[row * 3 + col / 4];
	if (row == 3 && keyboard_kind != KB_ADDRESS && keyboard_kind != KB_IDENTIFIER)
		return (keyboard_caps ? "_ []&*()/,0:" : "_ !+=@/#?.0:")[col];
	int ch = keyboard_keys[row][col];
	return keyboard_caps ? toupper(ch) : ch;
}

/* Match the server menu's command template restrictions, including paste. */
static bool
Keyboard_CommandChar(int ch)
{
	return ch >= ' ' && ch <= '~' && !strchr("\";\\$%", ch);
}

static bool
Keyboard_Allowed(int ch)
{
	switch (keyboard_kind)
	{
	case KB_NUMBER: return isdigit(ch);
	case KB_IDENTIFIER: return isalnum(ch) || ch == '_' || ch == '-';
	case KB_COMMAND: return Keyboard_CommandChar(ch);
	default: return true;
	}
}

static void
Keyboard_Draw(void)
{
	int scale = Q_max(1, Q_min(viddef.width / 240, viddef.height / 212));
	int x = viddef.width / 2 - 108 * scale;
	int y = viddef.height / 2 - 98 * scale;
	int length = strlen(keyboard_draft.buffer);
	int offset = Q_max(0, keyboard_draft.cursor - 24);
	char text[26];

	if (keyboard_output)
	{
		Con_DrawConsole(1);
		Draw_Fill(x, viddef.height - 16 * scale, 214 * scale, 16 * scale, PP_UI_SURFACE);
		DrawStringScaled(x + 8 * scale, viddef.height - 12 * scale,
			japanese_confirm ? "B  Type         A  Back" : "A  Type         B  Back", scale);
		return;
	}
	Draw_Fill(x - 10 * scale, y - 6 * scale, 236 * scale, 208 * scale, PP_UI_SURFACE);
	Draw_Fill(x, y, 3 * scale, 19 * scale, PP_UI_BRASS);
	Q_strlcpy(text, keyboard.title, sizeof(text));
	DrawStringScaled(x + 8 * scale, y, text, scale);
	/* The game's font uses the same glyphs for both cases. */
	if (keyboard_caps)
		DrawAltStringScaled(x + 8 * scale, y + 11 * scale, "CAPS", scale);
	else if (keyboard_replace)
		DrawAltStringScaled(x + 8 * scale, y + 11 * scale, "Type to replace", scale);
	Com_sprintf(text, sizeof(text), "%d/%d", length, keyboard_draft.length - 1);
	DrawAltStringScaled(x + (214 - 8 * (int)strlen(text)) * scale, y + 11 * scale, text, scale);

	Draw_Fill(x, y + 24 * scale, 214 * scale, 22 * scale, keyboard_replace ? PP_UI_FOCUS : PP_UI_ROW);
	Q_strlcpy(text, keyboard_draft.buffer + offset, sizeof(text));
	for (int i = 0; text[i]; ++i)
	{
		int ch = keyboard_mask ? '*' : (unsigned char)text[i];
		Draw_CharScaled(x + (7 + 8 * i) * scale, y + 31 * scale,
			isupper(ch) ? ch + 128 : ch, scale);
	}
	if (!length && (keyboard_kind == KB_ADDRESS || keyboard_kind == KB_IDENTIFIER))
		DrawAltStringScaled(x + 7 * scale, y + 31 * scale,
			keyboard_kind == KB_IDENTIFIER ? "Letters, digits, _ or -" : "Hostname or IP:port", scale);
	Draw_Fill(x + (7 + 8 * (keyboard_draft.cursor - offset)) * scale, y + 40 * scale,
		7 * scale, 2 * scale, PP_UI_BRASS);

	for (int row = 0; row <= KB_ACTION_ROW; row++)
	{
		int span = Keyboard_Span(row);
		int width = span * 18 - 2;
		int top = y + (54 + row * 24 + (row == KB_ACTION_ROW ? 4 : 0)) * scale;
		for (int col = 0; col < KB_COLS; col += span)
		{
			int left = x + col * 18 * scale;
			int index = row * KB_COLS + col;
			M_PointerRow(&keyboard, index, left, top, width * scale, 22 * scale);
			bool selected = keyboard.cursor >= index && keyboard.cursor < index + span;
			int action = Keyboard_Action(row, col);
			const char *label;
			if (action == KB_SAVE && keyboard_kind == KB_CONSOLE)
				label = "RUN";
			else if (action == KB_SAVE && keyboard_kind == KB_COMMAND)
				label = "SEND";
			else if (action >= 0)
				label = keyboard_actions[action];
			else
			{
				text[0] = Keyboard_Character(row, col);
				text[1] = '\0';
				label = text[0] == ' ' ? "SP" : text;
			}

			if (selected)
			{
				Draw_Fill(left, top, width * scale, 22 * scale, PP_UI_BRASS);
				Draw_Fill(left + scale, top + scale, (width - 2) * scale, 20 * scale, PP_UI_FOCUS);
			}
			else
				Draw_Fill(left, top, width * scale, 22 * scale, PP_UI_ROW);

			int center = left + (width / 2 - 4 * (int)strlen(label)) * scale;
			if (action < 0 && (col >= KB_KEYPAD || isupper(label[0])))
				DrawAltStringScaled(center, top + 7 * scale, label, scale);
			else
				DrawStringScaled(center, top + 7 * scale, label, scale);
		}
	}

	DrawAltStringScaled(x, y + 186 * scale,
		japanese_confirm ? "B  Select       A  Cancel" : "A  Select       B  Cancel", scale);
}

static const char *
Keyboard_Edit(int key)
{
	if (key >= ' ' && key <= '~' && !keydown[K_CTRL])
	{
		if (!Keyboard_Allowed(key))
			return menu_out_sound;
		if (keyboard_replace)
		{
			keyboard_draft.buffer[0] = '\0';
			keyboard_draft.cursor = 0;
		}
		if ((int)strlen(keyboard_draft.buffer) >= keyboard_draft.length - 1)
			return menu_out_sound;
	}
	keyboard_replace = false;
	/* Never put the contents of a password prompt on the clipboard. */
	if (!keyboard_mask || !keydown[K_CTRL])
		Field_Key(&keyboard_draft, key);
	return menu_move_sound;
}

static const char *
Keyboard_Key(int key)
{
	int row = keyboard.cursor / KB_COLS;
	int col = keyboard.cursor % KB_COLS;
	int step = Keyboard_Span(row);
	int k = Key_GetMenuKey(key);

	if (keyboard_output && k != K_ESCAPE)
	{
		if (k == K_ENTER)
			keyboard_output = false;
		return NULL;
	}
	switch (k)
	{
	case K_ESCAPE:
		memset(&keyboard_draft, 0, sizeof(keyboard_draft));
		M_PopMenu();
		if (keyboard_kind == KB_CONSOLE && cls.state == ca_disconnected && cls.key_dest == key_game)
			M_Menu_Main_f();
		return NULL;
	case K_UPARROW:    row = row ? row - 1 : KB_ACTION_ROW; break;
	case K_DOWNARROW:  row = row == KB_ACTION_ROW ? 0 : row + 1; break;
	case K_LEFTARROW:  col = (col + KB_COLS - step) % KB_COLS; break;
	case K_RIGHTARROW: col = (col + step) % KB_COLS; break;
	case K_ENTER:
		switch (Keyboard_Action(row, col))
		{
		case KB_CAPS: keyboard_caps = !keyboard_caps; break;
		case KB_LEFT: return Keyboard_Edit(K_LEFTARROW);
		case KB_RIGHT: return Keyboard_Edit(K_RIGHTARROW);
		case KB_DELETE: return Keyboard_Edit(K_BACKSPACE);
		case KB_CLEAR:
			keyboard_draft.buffer[0] = '\0';
			keyboard_draft.cursor = 0;
			keyboard_replace = false;
			break;
		case KB_SAVE:
			if (keyboard_kind == KB_IDENTIFIER && !PP_RulesName(keyboard_draft.buffer))
				return menu_out_sound;
			if (keyboard_kind == KB_COMMAND)
				for (const unsigned char *c = (const unsigned char *)keyboard_draft.buffer; *c; ++c)
					if (!Keyboard_CommandChar(*c)) return menu_out_sound;
			if (keyboard_kind == KB_CONSOLE)
			{
				keyboard_accept(keyboard_draft.buffer);
				keyboard_draft.buffer[0] = '\0';
				keyboard_draft.cursor = 0;
				keyboard_output = true;
				return NULL;
			}
			M_PopMenu();
			keyboard_accept(keyboard_draft.buffer);
			memset(&keyboard_draft, 0, sizeof(keyboard_draft));
			return NULL;
		default:
			return Keyboard_Edit(Keyboard_Character(row, col));
		}
		break;
	case K_BACKSPACE: return Keyboard_Edit(K_BACKSPACE);
	default: return Keyboard_Edit(key);
	}
	keyboard.cursor = row * KB_COLS + col;
	return menu_move_sound;
}

static void
Keyboard_Open(const char *title, const char *initial, int length, keyboard_kind_t kind,
	bool mask, void (*accept)(const char *value))
{
	keyboard_kind = kind;
	keyboard_accept = accept;
	keyboard_caps = false;
	keyboard_mask = mask;
	keyboard_output = false;
	keyboard_replace = kind == KB_NUMBER && *initial;
	keyboard_draft = (menufield_s){.length = Q_min(length, (int)sizeof(keyboard_draft.buffer))};
	keyboard_draft.generic.flags = kind == KB_NUMBER ? QMF_NUMBERSONLY : 0;
	Q_strlcpy(keyboard_draft.buffer, initial, sizeof(keyboard_draft.buffer));
	keyboard_draft.cursor = strlen(keyboard_draft.buffer);
	keyboard.title = title ? title : "Text";
	keyboard.cursor = kind == KB_NUMBER ? 0 : KB_KEYPAD;
	keyboard.draw = Keyboard_Draw;
	keyboard.key = Keyboard_Key;
	M_PushMenu(&keyboard);
}

static void
Keyboard_SaveField(const char *value)
{
	Q_strlcpy(keyboard_field->buffer, value, sizeof(keyboard_field->buffer));
	keyboard_field->cursor = keyboard_draft.cursor;
	if (keyboard_kind == KB_ADDRESS)
		AddressBook_SaveField(keyboard_field);
}

static void
Keyboard_Field(void *item)
{
	menufield_s *field = item;
	bool address = field->generic.parent == &s_addressbook_menu;
	const char *label = address ? s_addressbook_labels[field->generic.localdata[0]] : field->generic.name;
	keyboard_field = field;
	Keyboard_Open(label, field->buffer, field->length, address ? KB_ADDRESS :
		(field->generic.flags & QMF_NUMBERSONLY) ? KB_NUMBER : KB_TEXT, false, Keyboard_SaveField);
}

static void
Keyboard_SaveName(const char *value)
{
	Q_strlcpy(keyboard_name, value, keyboard_draft.length);
}

static void
Keyboard_Name(const char *label, char *target)
{
	keyboard_name = target;
	Keyboard_Open(label, target, 32, KB_IDENTIFIER, false, Keyboard_SaveName);
}

/* Feed the existing chat and console paths so history, team routing and
 * command parsing work exactly as with a physical keyboard. */
static void
Keyboard_SubmitLine(const char *value)
{
	keydest_t previous = cls.key_dest;
	cls.key_dest = keyboard_kind == KB_CONSOLE ? key_console : key_message;
	for (; *value; value++)
		Char_Event((unsigned char)*value);
	Char_Event(K_ENTER);
	cls.key_dest = previous;
}

void
M_CommandKeyboard(qboolean gamepad)
{
	if (!gamepad && !Keyboard_Wanted(0))
		return;
	if (cls.key_dest == key_message)
	{
		chat_buffer[0] = '\0';
		chat_bufferlen = chat_cursorpos = 0;
		Keyboard_Open(chat_team ? "Team chat" : "Chat", "", sizeof(keyboard_draft.buffer),
			KB_COMMAND, false, Keyboard_SubmitLine);
	}
	else if (cls.key_dest == key_console)
		Keyboard_Open("Console", "", sizeof(keyboard_draft.buffer),
			KB_CONSOLE, false, Keyboard_SubmitLine);
}
