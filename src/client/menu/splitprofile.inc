/* The options screen owns one lobby seat. Its profiles are independent of
 * campaign saves and contain only validated settings, never console commands. */
enum
{
	SPLIT_PROFILE_NAME,
	SPLIT_PROFILE_INVERT,
	SPLIT_PROFILE_SPEED,
	SPLIT_PROFILE_MAPPINGS,
	SPLIT_PROFILE_PRESET,
	SPLIT_PROFILE_SAVE,
	SPLIT_PROFILE_LOAD,
	SPLIT_PROFILE_BACK,
	SPLIT_PROFILE_ROWS
};

enum
{
	SPLIT_MAPPINGS_RESET = SS_PAD_ACTIONS - SS_PAD_FIRE,
	SPLIT_MAPPINGS_BACK,
	SPLIT_MAPPINGS_ROWS
};

enum { SPLIT_OPTIONS_PAGE, SPLIT_MAPPINGS_PAGE, SPLIT_NAME_PAGE };

typedef struct
{
	ss_player_profile_t settings;
	char skin[MAX_QPATH];
} split_profile_save_t;

static struct
{
	int page, row, mapping, preset, device, character;
	qboolean capture, overwrite;
	char name[sizeof(((ss_player_profile_t *)0)->name)];
	char presets[SS_MAX_LOCAL_PLAYERS][sizeof(((ss_player_profile_t *)0)->name)];
} s_split_options;

static const char *split_option_labels[] = {
	"Name", "Invert Y", "Look speed", "Button mappings",
	"Profile slot", "Save profile", "Load profile", "Back"
};
static const char *split_pitch_names[] = {"Default", "Off", "On"};
static const char *split_speed_names[] = {"Default", "Slow", "Fast", "Very fast"};
static const char split_profile_header[] = "PP_SPLIT_PROFILE 1";
static const char split_profile_hex[] = "0123456789abcdef";
static const char split_name_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_.";
#define SPLIT_NAME_COLUMNS 8
#define SPLIT_NAME_ROWS ((int)(sizeof(split_name_chars) - 1) / SPLIT_NAME_COLUMNS)

static void
SplitProfile_Path(char *path, size_t size, int preset, const char *suffix)
{
	Com_sprintf(path, size, "%s/splitprofiles/profile%d.txt%s", FS_Gamedir(), preset + 1, suffix);
}

static qboolean
SplitProfile_ReadLine(FILE *file, char *line, int size)
{
	if (!fgets(line, size, file))
	{
		return false;
	}
	size_t end = strcspn(line, "\r\n");
	if (!line[end])
	{
		return false;
	}
	line[end] = '\0';
	return true;
}

static qboolean
SplitProfile_ReadFile(const char *path, split_profile_save_t *saved)
{
	FILE *file = Q_fopen(path, "r");
	char line[MAX_QPATH + 2];
	char settings[8];
	char buttons[SS_PAD_BUTTON_COUNT + 3];
	split_profile_save_t loaded = {0};

	if (!file)
	{
		return false;
	}
	qboolean valid = SplitProfile_ReadLine(file, line, sizeof(line)) &&
		!strcmp(line, split_profile_header) &&
		SplitProfile_ReadLine(file, line, sizeof(line)) &&
		strlen(line) < sizeof(loaded.settings.name) && line[strspn(line, " ")];
	if (valid)
	{
		for (const char *c = line; *c; ++c)
		{
			valid &= SplitScreenLobby_NameChar((unsigned char)*c);
		}
		Q_strlcpy(loaded.settings.name, line, sizeof(loaded.settings.name));
	}
	valid = valid && SplitProfile_ReadLine(file, line, sizeof(line)) &&
		strlen(line) < sizeof(loaded.skin) &&
		SplitProfile_ReadLine(file, settings, sizeof(settings)) && strlen(settings) == 3 &&
		settings[0] >= '0' && settings[0] < '0' + ARRLEN(split_pitch_names) &&
		settings[1] == ' ' && settings[2] >= '0' && settings[2] < '0' + ARRLEN(split_speed_names) &&
		SplitProfile_ReadLine(file, buttons, sizeof(buttons)) &&
		strlen(buttons) == SS_PAD_BUTTON_COUNT;
	fclose(file);
	if (!valid)
	{
		return false;
	}
	Q_strlcpy(loaded.skin, line, sizeof(loaded.skin));
	loaded.settings.invert_y = settings[0] - '0';
	loaded.settings.look_speed = settings[2] - '0';
	for (int i = 0; i < SS_PAD_BUTTON_COUNT; ++i)
	{
		const char *digit = strchr(split_profile_hex, buttons[i]);
		if (!digit || digit - split_profile_hex >= SS_PAD_ACTIONS ||
			(*digit != '0' && !SS_ValidPadBindingKey(K_JOY_FIRST_BTN + i)))
		{
			return false;
		}
		loaded.settings.buttons[i] = digit - split_profile_hex;
	}
	*saved = loaded;
	return true;
}

static qboolean
SplitProfile_Load(int preset, split_profile_save_t *saved)
{
	char path[MAX_OSPATH];
	SplitProfile_Path(path, sizeof(path), preset, "");
	if (SplitProfile_ReadFile(path, saved))
	{
		return true;
	}
	SplitProfile_Path(path, sizeof(path), preset, ".previous");
	return SplitProfile_ReadFile(path, saved);
}

static qboolean
SplitProfile_Save(int preset, const ss_local_player_t *slot)
{
	char path[MAX_OSPATH], previous[MAX_OSPATH], pending[MAX_OSPATH];
	char buttons[SS_PAD_BUTTON_COUNT + 1];
	unsigned int nonce;
	if (!Sys_RandomBytes(&nonce, sizeof(nonce)))
	{
		return false;
	}
	SplitProfile_Path(path, sizeof(path), preset, "");
	SplitProfile_Path(previous, sizeof(previous), preset, ".previous");
	SplitProfile_Path(pending, sizeof(pending), preset, va(".%08x.new", nonce));
	FS_CreatePath(pending);
	FILE *file = Q_fopen(pending, "w");
	if (!file)
	{
		return false;
	}
	for (int i = 0; i < SS_PAD_BUTTON_COUNT; ++i)
	{
		buttons[i] = split_profile_hex[slot->profile.buttons[i]];
	}
	buttons[SS_PAD_BUTTON_COUNT] = '\0';
	int written = fprintf(file, "%s\n%s\n%s\n%d %d\n%s\n", split_profile_header,
		slot->profile.name, slot->skin, slot->profile.invert_y, slot->profile.look_speed, buttons);
	int closed = fclose(file);
	if (written >= 0 && !closed)
	{
		if (!Sys_Rename(pending, path))
		{
			Sys_Remove(previous);
			return true;
		}
		/* The Windows rename cannot replace an existing file. Publish the
		 * replacement after moving the current profile to a recovery path. */
		#ifdef _WIN32
		Sys_Remove(previous);
		if (!Sys_Rename(path, previous))
		{
			if (!Sys_Rename(pending, path))
			{
				Sys_Remove(previous);
				return true;
			}
			Sys_Rename(previous, path);
		}
		#endif
	}
	Sys_Remove(pending);
	return false;
}

static void
SplitProfile_Open(int slot_index, int device)
{
	s_splitscreen_options_slot = slot_index;
	memset(&s_split_options, 0, sizeof(s_split_options));
	s_split_options.device = device;
	s_split_options.preset = slot_index;
	s_splitscreen_notice_until = 0;
	for (int i = 0; i < SS_MAX_LOCAL_PLAYERS; ++i)
	{
		split_profile_save_t saved;
		if (SplitProfile_Load(i, &saved))
		{
			Q_strlcpy(s_split_options.presets[i], saved.settings.name,
				sizeof(s_split_options.presets[i]));
		}
	}
}

static void
SplitProfile_Draw(void)
{
	const ss_local_player_t *slot = SS_GetSlot(s_splitscreen_options_slot);
	float scale = Q_min(viddef.width / 320.0f, viddef.height / 224.0f);
	float vertical = Q_max(scale, Q_min(1.0f, viddef.height / 224.0f));
	float text = Q_max(1.0f, scale);
	int x = (viddef.width - (int)(304 * scale)) / 2;
	int y = (viddef.height - (int)(224 * vertical)) / 2;
	int w = viddef.width - 2 * x;
	int row = s_split_options.page == SPLIT_MAPPINGS_PAGE ? s_split_options.mapping : s_split_options.row;
	const char *heading = s_split_options.page == SPLIT_NAME_PAGE ? "PLAYER NAME" :
		s_split_options.page == SPLIT_MAPPINGS_PAGE ? "BUTTON MAPPINGS" : "PLAYER OPTIONS";

	Draw_Fill(0, 0, viddef.width, viddef.height, PP_UI_SURFACE);
	SplitScreenLobby_DrawText(x, y + (int)(8 * vertical), w, heading, text, true);
	SplitScreenLobby_DrawText(x, y + (int)(23 * vertical), w,
		s_split_options.page == SPLIT_NAME_PAGE ? va("[%s]", s_split_options.name) : slot->profile.name,
		text, false);

	if (s_split_options.page == SPLIT_NAME_PAGE)
	{
		int cell = w / SPLIT_NAME_COLUMNS;
		for (int i = 0; i < SPLIT_NAME_ROWS * SPLIT_NAME_COLUMNS; ++i)
		{
			char character[] = {split_name_chars[i], '\0'};
			const char *label = character[0] == ' ' ? "SP" : character;
			int left = x + i % SPLIT_NAME_COLUMNS * cell;
			int top = y + (int)((45 + i / SPLIT_NAME_COLUMNS * 25) * vertical);
			qboolean selected = i == s_split_options.character;
			Draw_Fill(left, top, cell - 2, (int)(21 * vertical), selected ? PP_UI_FOCUS : PP_UI_ROW);
			SplitScreenLobby_DrawText(left + (cell - (int)(strlen(label) * 8 * text)) / 2,
				top + (int)(5 * vertical), cell, label, text, selected);
		}
	}
	else
	{
		qboolean mappings = s_split_options.page == SPLIT_MAPPINGS_PAGE;
		int value_x = x + (int)(157 * scale);
		float row_height = (mappings ? 13 : 18) * vertical;
		for (int i = 0; i < (mappings ? SPLIT_MAPPINGS_ROWS : SPLIT_PROFILE_ROWS); ++i)
		{
			int top = y + (int)(40 * vertical + i * row_height);
			const char *label, *value = NULL;
			char button[32] = "";
			if (mappings)
			{
				label = i == SPLIT_MAPPINGS_BACK ? "Back" :
					i == SPLIT_MAPPINGS_RESET ? "Reset mappings" : SS_PadActionName(SS_PAD_FIRE + i);
				if (i < SPLIT_MAPPINGS_RESET)
				{
					int key = SS_PadActionKey(slot, SS_PAD_FIRE + i);
					if (key >= 0)
					{
						M_CompactAppendBindingName(button, sizeof(button), key, true);
					}
					value = button[0] ? button : "--";
				}
			}
			else
			{
				label = split_option_labels[i];
				switch (i)
				{
					case SPLIT_PROFILE_NAME: value = slot->profile.name; break;
					case SPLIT_PROFILE_INVERT: value = split_pitch_names[slot->profile.invert_y]; break;
					case SPLIT_PROFILE_SPEED: value = split_speed_names[slot->profile.look_speed]; break;
					case SPLIT_PROFILE_PRESET:
						value = va("%d  %s", s_split_options.preset + 1,
							s_split_options.presets[s_split_options.preset][0] ?
							s_split_options.presets[s_split_options.preset] : "Empty");
						break;
				}
			}
			Draw_Fill(x, top, w, (int)row_height - 1, row == i ? PP_UI_FOCUS : PP_UI_ROW);
			SplitScreenLobby_DrawText(x + 4, top + 2, value ? value_x - x - 6 : w - 8,
				label, text, row == i);
			if (value)
			{
				SplitScreenLobby_DrawText(value_x, top + 2, x + w - value_x - 4, value, text, false);
			}
		}
	}

	const char *hint = NULL;
	if (cls.realtime < s_splitscreen_notice_until)
	{
		hint = s_splitscreen_notice;
	}
	else if (s_split_options.capture)
	{
		hint = "Press button / Start cancels";
	}
	else if (s_split_options.page == SPLIT_NAME_PAGE)
	{
		if (slot->device_index == 1)
		{
			hint = "Enter done / Esc cancels";
		}
		else if (viddef.width < 256)
		{
			hint = "Start done / Y delete";
		}
		else
		{
			hint = japanese_confirm ? "Start done / Y delete / A back" :
				"Start done / Y delete / B back";
		}
	}
	if (hint)
	{
		SplitScreenLobby_DrawText(x, y + (int)(204 * vertical), w, hint, text, true);
	}
}

static const char *
SplitProfile_EditName(ss_local_player_t *slot, int device, int key, int menu_key)
{
	size_t length = strlen(s_split_options.name);
	int character = 0;
	switch (menu_key)
	{
		case K_ESCAPE:
			s_split_options.page = SPLIT_OPTIONS_PAGE;
			s_splitscreen_notice_until = 0;
			return menu_out_sound;
		case K_UPARROW: s_split_options.character -= SPLIT_NAME_COLUMNS; break;
		case K_DOWNARROW: s_split_options.character += SPLIT_NAME_COLUMNS; break;
		case K_LEFTARROW: s_split_options.character--; break;
		case K_RIGHTARROW: s_split_options.character++; break;
		case K_BACKSPACE:
			if (length)
			{
				s_split_options.name[length - 1] = '\0';
			}
			return menu_move_sound;
		case K_ENTER:
			if (device != 1 && key != K_BTN_START)
			{
				character = split_name_chars[s_split_options.character];
				break;
			}
			/* Enter on the keyboard and Start on a pad commit the draft. */
			/* fall through */
		case K_BTN_START:
			if (strspn(s_split_options.name, " ") == length)
			{
				SplitScreenLobby_Notice("Enter a name");
				return menu_move_sound;
			}
			Q_strlcpy(slot->profile.name, s_split_options.name, sizeof(slot->profile.name));
			s_split_options.page = SPLIT_OPTIONS_PAGE;
			s_splitscreen_notice_until = 0;
			return menu_in_sound;
		default:
			if (device == 1 && SplitScreenLobby_NameChar(key))
			{
				character = key;
			}
			break;
	}
	int cells = SPLIT_NAME_ROWS * SPLIT_NAME_COLUMNS;
	s_split_options.character = (s_split_options.character + cells) % cells;
	if (character && length < sizeof(s_split_options.name) - 1)
	{
		s_split_options.name[length] = character;
		s_split_options.name[length + 1] = '\0';
	}
	return menu_move_sound;
}

static const char *
SplitProfile_Key(int device, int key, int menu_key)
{
	ss_local_player_t *slot = SS_GetSlot(s_splitscreen_options_slot);
	if (device != slot->device_index && device != s_split_options.device &&
		!(device == 1 && (s_split_options.page == SPLIT_NAME_PAGE || key == K_ESCAPE)))
	{
		return NULL;
	}
	if (s_split_options.page == SPLIT_NAME_PAGE)
	{
		return SplitProfile_EditName(slot, device, key, menu_key);
	}
	if (s_split_options.capture)
	{
		if (key == K_BTN_START || key == K_BTN_BACK || key == K_ESCAPE)
		{
			s_split_options.capture = false;
			return menu_out_sound;
		}
		if (device == slot->device_index && SS_ValidPadBindingKey(key))
		{
			SS_BindPadAction(slot, SS_PAD_FIRE + s_split_options.mapping, key);
			s_split_options.capture = false;
			return menu_in_sound;
		}
		return NULL;
	}

	qboolean confirm = menu_key == K_ENTER;
	int direction = menu_key == K_LEFTARROW ? -1 : 1;
	if (s_split_options.page == SPLIT_MAPPINGS_PAGE)
	{
		if (menu_key == K_ESCAPE || key == K_BTN_BACK ||
			(confirm && s_split_options.mapping == SPLIT_MAPPINGS_BACK))
		{
			s_split_options.page = SPLIT_OPTIONS_PAGE;
			return menu_out_sound;
		}
		if (menu_key == K_UPARROW || menu_key == K_DOWNARROW)
		{
			s_split_options.mapping = (s_split_options.mapping + SPLIT_MAPPINGS_ROWS +
				(menu_key == K_UPARROW ? -1 : 1)) % SPLIT_MAPPINGS_ROWS;
		}
		else if (confirm && s_split_options.mapping == SPLIT_MAPPINGS_RESET)
		{
			memset(slot->profile.buttons, 0, sizeof(slot->profile.buttons));
		}
		else if (confirm)
		{
			s_split_options.capture = true;
			s_splitscreen_notice_until = 0;
		}
		return menu_move_sound;
	}

	if (menu_key == K_ESCAPE || key == K_BTN_BACK ||
		(confirm && s_split_options.row == SPLIT_PROFILE_BACK))
	{
		s_splitscreen_options_slot = -1;
		return menu_out_sound;
	}
	if (menu_key == K_UPARROW || menu_key == K_DOWNARROW)
	{
		s_split_options.row = (s_split_options.row + SPLIT_PROFILE_ROWS +
			(menu_key == K_UPARROW ? -1 : 1)) % SPLIT_PROFILE_ROWS;
		s_split_options.overwrite = false;
		return menu_move_sound;
	}
	if (!confirm && menu_key != K_LEFTARROW && menu_key != K_RIGHTARROW)
	{
		return NULL;
	}
	int preset = s_split_options.preset;
	switch (s_split_options.row)
	{
		case SPLIT_PROFILE_NAME:
			if (confirm)
			{
				s_split_options.page = SPLIT_NAME_PAGE;
				s_split_options.character = 0;
				s_splitscreen_notice_until = 0;
				Q_strlcpy(s_split_options.name, slot->profile.name, sizeof(s_split_options.name));
			}
			break;
		case SPLIT_PROFILE_INVERT:
			slot->profile.invert_y = (slot->profile.invert_y + direction + 3) % 3;
			break;
		case SPLIT_PROFILE_SPEED:
			slot->profile.look_speed = (slot->profile.look_speed + direction + 4) % 4;
			break;
		case SPLIT_PROFILE_MAPPINGS:
			if (confirm && slot->device_index >= 2)
			{
				s_split_options.page = SPLIT_MAPPINGS_PAGE;
				s_split_options.mapping = 0;
			}
			else if (confirm)
			{
				SplitScreenLobby_Notice("Assign a gamepad first");
			}
			break;
		case SPLIT_PROFILE_PRESET:
			s_split_options.preset = (preset + direction + SS_MAX_LOCAL_PLAYERS) % SS_MAX_LOCAL_PLAYERS;
			break;
		case SPLIT_PROFILE_SAVE:
			if (!confirm)
			{
				break;
			}
			if (s_split_options.presets[preset][0] && !s_split_options.overwrite)
			{
				s_split_options.overwrite = true;
				SplitScreenLobby_Notice("Confirm again to replace");
			}
			else if (SplitProfile_Save(preset, slot))
			{
				s_split_options.overwrite = false;
				Q_strlcpy(s_split_options.presets[preset], slot->profile.name,
					sizeof(s_split_options.presets[preset]));
				SplitScreenLobby_Notice("Profile saved");
			}
			else
			{
				SplitScreenLobby_Notice("Could not save profile");
			}
			break;
		case SPLIT_PROFILE_LOAD:
			if (confirm)
			{
				split_profile_save_t saved;
				if (SplitProfile_Load(preset, &saved))
				{
					slot->profile = saved.settings;
					int skin_index = SplitScreenLobby_FindSoldierSkin(saved.skin);
					if (skin_index >= 0)
					{
						slot->skin_index = skin_index;
						SplitScreenLobby_SyncSlotModelSkin(s_splitscreen_options_slot);
					}
					SplitScreenLobby_Notice("Profile loaded");
				}
				else
				{
					SplitScreenLobby_Notice("No saved profile");
				}
			}
			break;
	}
	return menu_move_sound;
}
