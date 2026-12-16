/* SPDX-License-Identifier: GPL-2.0-or-later
 * Shared by the gamepad and VR menu controls. Included by menu.c. */

static menuframework_s address_keyboard;
static menufield_s address_draft;
static bool address_caps;
static char *address_target;

/* Keep digits and the IP separators together as a keypad on the right. */
enum { ADDRESS_COLS = 12, ADDRESS_KEYPAD = 9 };
static const char address_keys[][ADDRESS_COLS + 1] = {
	"abcdefghi123",
	"jklmnopqr456",
	"stuvwxyz-789",
	"_[]%+@/#?.0:"
};
enum { ADDRESS_ACTION_ROW = ARRLEN(address_keys) };
enum { ADDRESS_CASE, ADDRESS_LEFT, ADDRESS_RIGHT, ADDRESS_DELETE, ADDRESS_CLEAR, ADDRESS_SAVE };
static const char *const address_actions[] = {"CAPS", "<", ">", "DEL", "CLR", "SAVE"};

/* Each action spans two columns. Preserve the column on vertical moves. */
static int
AddressKeyboard_Span(int row)
{
	return row == ADDRESS_ACTION_ROW ? ADDRESS_COLS / ARRLEN(address_actions) : 1;
}

static int
AddressKeyboard_Character(int row, int col)
{
	int ch = address_keys[row][col];
	return address_caps ? toupper(ch) : ch;
}

static void
AddressKeyboard_Draw(void)
{
	int scale = Q_max(1, Q_min(viddef.width / 240, viddef.height / 212));
	int x = viddef.width / 2 - 108 * scale;
	int y = viddef.height / 2 - 98 * scale;
	int length = strlen(address_draft.buffer);
	int offset = Q_max(0, address_draft.cursor - 24);
	char text[26];

	Draw_Fill(x - 10 * scale, y - 6 * scale, 236 * scale, 208 * scale, PP_UI_SURFACE);
	Draw_Fill(x, y, 3 * scale, 16 * scale, PP_UI_BRASS);
	DrawStringScaled(x + 8 * scale, y, address_keyboard.title, address_target ? scale : 2 * scale);
	/* The game's font uses the same glyphs for both cases. */
	if (address_caps)
	{
		DrawAltStringScaled(x + 138 * scale, y + 5 * scale, "CAPS", scale);
	}
	Com_sprintf(text, sizeof(text), "%d/%d", length, address_draft.length - 1);
	DrawAltStringScaled(x + (214 - 8 * (int)strlen(text)) * scale, y + 5 * scale, text, scale);

	Draw_Fill(x, y + 24 * scale, 214 * scale, 22 * scale, PP_UI_ROW);
	Q_strlcpy(text, address_draft.buffer + offset, sizeof(text));
	if (length)
	{
		for (int i = 0; text[i]; ++i)
		{
			int ch = (unsigned char)text[i];
			Draw_CharScaled(x + (7 + 8 * i) * scale, y + 31 * scale,
				isupper(ch) ? ch + 128 : ch, scale);
		}
	}
	else
	{
		DrawAltStringScaled(x + 7 * scale, y + 31 * scale,
			address_target ? "Letters, digits, _ or -" : "Hostname or IP:port", scale);
	}
	Draw_Fill(x + (7 + 8 * (address_draft.cursor - offset)) * scale, y + 40 * scale,
		7 * scale, 2 * scale, PP_UI_BRASS);

	for (int row = 0; row <= ADDRESS_ACTION_ROW; row++)
	{
		int span = AddressKeyboard_Span(row);
		int width = span * 18 - 2;
		int top = y + (54 + row * 24 + (row == ADDRESS_ACTION_ROW ? 4 : 0)) * scale;
		for (int col = 0; col < ADDRESS_COLS; col += span)
		{
			int left = x + col * 18 * scale;
			int index = row * ADDRESS_COLS + col;
			M_PointerRow(&address_keyboard, index, left, top, width * scale, 22 * scale);
			bool selected = address_keyboard.cursor >= index && address_keyboard.cursor < index + span;
			const char *label;
			if (row == ADDRESS_ACTION_ROW)
			{
				label = address_actions[col / span];
			}
			else
			{
				text[0] = AddressKeyboard_Character(row, col);
				text[1] = '\0';
				label = text;
			}

			if (selected)
			{
				Draw_Fill(left, top, width * scale, 22 * scale, PP_UI_BRASS);
				Draw_Fill(left + scale, top + scale, (width - 2) * scale, 20 * scale, PP_UI_FOCUS);
			}
			else
			{
				Draw_Fill(left, top, width * scale, 22 * scale, PP_UI_ROW);
			}
			int center = left + (width / 2 - 4 * (int)strlen(label)) * scale;
			if (row != ADDRESS_ACTION_ROW && (col >= ADDRESS_KEYPAD || isupper(label[0])))
			{
				DrawAltStringScaled(center, top + 7 * scale, label, scale);
			}
			else
			{
				DrawStringScaled(center, top + 7 * scale, label, scale);
			}
		}
	}

	DrawAltStringScaled(x, y + 186 * scale,
		japanese_confirm ? "B  Select       A  Cancel" : "A  Select       B  Cancel", scale);
}

static const char *
AddressKeyboard_Key(int key)
{
	int row = address_keyboard.cursor / ADDRESS_COLS;
	int col = address_keyboard.cursor % ADDRESS_COLS;
	int step = AddressKeyboard_Span(row);

	switch (Key_GetMenuKey(key))
	{
	case K_ESCAPE:
		M_PopMenu();
		return NULL;
	case K_UPARROW:    row = row ? row - 1 : ADDRESS_ACTION_ROW; break;
	case K_DOWNARROW:  row = row == ADDRESS_ACTION_ROW ? 0 : row + 1; break;
	case K_LEFTARROW:  col = (col + ADDRESS_COLS - step) % ADDRESS_COLS; break;
	case K_RIGHTARROW: col = (col + step) % ADDRESS_COLS; break;
	case K_ENTER:
		if (row != ADDRESS_ACTION_ROW)
		{
			if ((int)strlen(address_draft.buffer) >= address_draft.length - 1 ||
				(address_target && !isalnum(AddressKeyboard_Character(row, col)) &&
				 !strchr("_-", AddressKeyboard_Character(row, col))))
			{
				return menu_out_sound;
			}
			Field_Key(&address_draft, AddressKeyboard_Character(row, col));
			break;
		}

		switch (col / step)
		{
		case ADDRESS_CASE:   address_caps = !address_caps; break;
		case ADDRESS_LEFT:   Field_Key(&address_draft, K_LEFTARROW); break;
		case ADDRESS_RIGHT:  Field_Key(&address_draft, K_RIGHTARROW); break;
		case ADDRESS_DELETE: Field_Key(&address_draft, K_BACKSPACE); break;
		case ADDRESS_CLEAR:
			address_draft.buffer[0] = '\0';
			address_draft.cursor = 0;
			break;
		case ADDRESS_SAVE:
			if (address_target)
			{
				if (!PP_RulesName(address_draft.buffer))
				{
					return menu_out_sound;
				}
				Q_strlcpy(address_target, address_draft.buffer, address_draft.length);
			}
			else
			{
				s_addressbook_fields[address_draft.generic.localdata[0]] = address_draft;
				AddressBook_SaveField(&address_draft);
			}
			M_PopMenu();
			return NULL;
		}
		break;
	case K_BACKSPACE:
		Field_Key(&address_draft, K_BACKSPACE);
		break;
	default:
		if (address_target && key >= ' ' && key <= '~' && !isalnum(key) && key != '_' && key != '-')
		{
			return menu_out_sound;
		}
		Field_Key(&address_draft, key);
		return NULL;
	}
	address_keyboard.cursor = row * ADDRESS_COLS + col;
	return menu_move_sound;
}

static void
AddressKeyboard_Open(void *item)
{
	address_draft = *(menufield_s *)item;
	address_target = NULL;
	address_keyboard.title = s_addressbook_labels[address_draft.generic.localdata[0]];
	address_caps = false;
	address_keyboard.cursor = ADDRESS_KEYPAD;
	address_keyboard.draw = AddressKeyboard_Draw;
	address_keyboard.key = AddressKeyboard_Key;
	M_PushMenu(&address_keyboard);
}

/* Reuse the same editing, case and cursor controls for profile identifiers. */
static void
AddressKeyboard_Name(const char *label, char *target)
{
	menufield_s field = {.length = 32, .cursor = (int)strlen(target)};
	Q_strlcpy(field.buffer, target, field.length);
	AddressKeyboard_Open(&field);
	address_keyboard.title = label;
	address_target = target;
}
