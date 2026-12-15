/* Client transfer regressions with real temp files and a simulated cURL multi. */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <unistd.h>

static int short_write, close_failed;
static size_t test_write(const void *data, size_t size, size_t n, FILE *f)
{
	return fwrite(data, size, short_write && n ? n - 1 : n, f);
}
static int test_close(FILE *f)
{
	int result = fclose(f);
	return close_failed ? EOF : result;
}

#define fwrite test_write
#define fclose test_close
#include "../../src/client/cl_download.c"
#include "../../src/client/curl/download.c"
#include "../../src/client/cl_parse.c"
#undef fwrite
#undef fclose

client_static_t cls;
client_state_t cl;
sizebuf_t net_message;
static cvar_t zero = {.string = ""}, one = {.value = 1}, four = {.value = 4};
cvar_t *allow_download = &one, *allow_download_models = &zero, *allow_download_maps = &zero;
cvar_t *allow_download_players = &zero, *allow_download_sounds = &zero;
cvar_t *cl_nodownload_list = &zero, *cl_noskins, *cl_vwep;
int precache_check, precache_spawncount, precache_tex, precache_model_skin, numtexinfo;
int num_cl_weaponmodels;
char cl_weaponmodels[MAX_CLIENTWEAPONMODELS][MAX_QPATH];
mapsurface_t map_surfaces[1];
byte *precache_model;
static int resumed, restarted, nextdl, mounted;
static int field, percent;
static char text[2048];
static jmp_buf dropped;
static const char *root = ".";

void Com_Printf(const char *fmt, ...) {}
void Com_DPrintf(const char *fmt, ...) {}
void Com_Error(int code, const char *fmt, ...)
{
	assert(code == ERR_DROP && strstr(fmt, "oversize configstring"));
	longjmp(dropped, 1);
}
void Sys_Remove(const char *path) { assert(remove(path) == 0); }
int Sys_Rename(const char *from, const char *to) { return rename(from, to); }
const char *FS_ServerDownloadDir(void) { return root; }
void FS_CreatePath(const char *path) {}
int FS_LoadFile(const char *path, void **buffer) { return -1; }
void FS_FreeFile(void *buffer) { free(buffer); }
qboolean FS_FileInGamedir(const char *path) { return false; }
qboolean FS_AddServerDownloadPAK(const char *path) { mounted++; return true; }
const char *Cvar_VariableString(const char *name) { return "test"; }
float Cvar_VariableValue(const char *name) { return 0; }
int MSG_ReadShort(sizebuf_t *msg) { return field; }
int MSG_ReadByte(sizebuf_t *msg) { return percent; }
char *MSG_ReadString(sizebuf_t *msg) { return text; }
void MSG_WriteByte(sizebuf_t *msg, int c) {}
void MSG_WriteString(sizebuf_t *msg, const char *s) {}
void SZ_Print(sizebuf_t *msg, const char *s) { assert(!strcmp(s, "nextdl")); nextdl++; }
void CL_ResetPrecacheCheck(void) { restarted++; precache_check = CS_MODELS; }
void CL_PrepRefresh(void) { resumed++; }
void CL_LoadSkyRegion(void) {}
const char *CL_SkyRegionName(void) { return ""; }
cmodel_t *CM_LoadMap(char *path, qboolean client, unsigned *sum) { *sum = 0; return NULL; }
cmodel_t *CM_InlineModel(const char *name) { return NULL; }
void CL_SetLightstyle(int i) {}
void OGG_PlayTrack(const char *name, qboolean cd, qboolean immediate) {}
struct sfx_s *S_RegisterSound(const char *name) { return NULL; }
void S_BeginRegistration(void) {}
void S_EndRegistration(void) {}
void CL_RegisterTEntSounds(void) {}
void CL_Feedback_RegisterSounds(void) {}
void IN_Update(void) {}
struct image_s *Draw_FindPic(const char *path) { return NULL; }
struct image_s *R_RegisterSkin(const char *path) { return NULL; }
struct model_s *R_RegisterModel(const char *path) { return NULL; }
void CL_SetClientWeaponColor(clientinfo_t *ci, const char *name) {}
struct image_s *CL_PlayerBodySkin(const char *name, const clientinfo_t *ci) { return NULL; }

static CURLMsg message;
static int active, fail_start, done;
static long response;
static CURL *easy_init(void) { return malloc(1); }
static CURLM *multi_init(void) { return &active; }
static CURLMcode cleanup(CURLM *m) { assert(!active); return CURLM_OK; }
static CURLcode setopt(CURL *c, CURLoption opt, ...) { return CURLE_OK; }
static CURLcode getinfo(CURL *c, CURLINFO info, ...)
{
	va_list args;
	va_start(args, info);
	assert(info == CURLINFO_RESPONSE_CODE);
	*va_arg(args, long *) = response;
	va_end(args);
	return CURLE_OK;
}
static CURLMcode add_handle(CURLM *m, CURL *c)
{
	if (fail_start) return CURLM_OUT_OF_MEMORY;
	active++;
	return CURLM_OK;
}
static CURLMcode remove_handle(CURLM *m, CURL *c)
{
	assert(active > 0);
	active--;
	return CURLM_OK;
}
static CURLMcode perform(CURLM *m, int *running)
{
	*running = active - done;
	return CURLM_OK;
}
static CURLMsg *read_info(CURLM *m, int *remaining)
{
	*remaining = 0;
	if (!done) return NULL;
	done = 0;
	return &message;
}
static const char *multi_error(CURLMcode e) { return "multi"; }
static const char *easy_error(CURLcode e) { return "easy"; }
qboolean qcurlInitialized = true;
void qcurlShutdown(void) {}
void (*qcurl_easy_cleanup)(CURL *) = free;
CURL *(*qcurl_easy_init)(void) = easy_init;
CURLcode (*qcurl_easy_getinfo)(CURL *, CURLINFO, ...) = getinfo;
CURLcode (*qcurl_easy_setopt)(CURL *, CURLoption, ...) = setopt;
const char *(*qcurl_easy_strerror)(CURLcode) = easy_error;
CURLMcode (*qcurl_multi_add_handle)(CURLM *, CURL *) = add_handle;
CURLMcode (*qcurl_multi_cleanup)(CURLM *) = cleanup;
CURLMsg *(*qcurl_multi_info_read)(CURLM *, int *) = read_info;
CURLM *(*qcurl_multi_init)(void) = multi_init;
CURLMcode (*qcurl_multi_perform)(CURLM *, int *) = perform;
CURLMcode (*qcurl_multi_remove_handle)(CURLM *, CURL *) = remove_handle;
const char *(*qcurl_multi_strerror)(CURLMcode) = multi_error;

static void finish(CURLcode result, long status)
{
	message.msg = CURLMSG_DONE;
	message.easy_handle = cls.HTTPHandles[0].curl;
	message.data.result = result;
	done = 1;
	response = status;
	CL_RunHTTPDownloads();
}

static void test_http(void)
{
	cl_http_verifypeer = cl_http_downloads = &one;
	cl_http_max_connections = &four;
	cl_http_filelists = cl_http_proxy = cl_http_show_dw_progress = &zero;
	cl_http_bw_limit_rate = cl_http_bw_limit_tmout = &zero;
	CL_SetHTTPServer("https://one.example/");
	assert(CL_QueueHTTPDownload("first.pk3", false));
	assert(CL_QueueHTTPDownload("other.txt", false));
	CL_RunHTTPDownloads();
	CL_RunHTTPDownloads();
	assert(active == 1 && !access("first.pk3.tmp", F_OK));

	/* Disconnect while a package is in flight, then join a UDP-only server. */
	strcpy(cls.downloadServerRetry, cls.downloadServer);
	precacherIteration = 2;
	forceudp = gamedirForFilelist = dont_restart_texture_stage = second_try = true;
	httpSecondChance = false;
	CL_ResetDownloadState();
	CL_SetHTTPServer(NULL);
	assert(!precacherIteration && !forceudp && !gamedirForFilelist);
	assert(httpSecondChance && !dont_restart_texture_stage && !second_try);
	assert(!active && !CL_PendingHTTPDownloads() && access("first.pk3.tmp", F_OK));
	assert(!cls.downloadServerRetry[0] && !CL_QueueHTTPDownload("second.zip", false));
	CL_SetHTTPServer("https://two.example");
	assert(CL_QueueHTTPDownload("second.zip", false));
	assert(CL_QueueHTTPDownload("other.txt", false));
	CL_RunHTTPDownloads();
	assert(active == 1);
	finish(CURLE_WRITE_ERROR, 0);
	assert(!mounted && access("second.zip.tmp", F_OK));
	assert(active == 1 && !access("other.txt.tmp", F_OK));
	finish(CURLE_OK, 200);
	assert(!active && !CL_PendingHTTPDownloads() && !access("other.txt", F_OK));

	/* All failed starts must free their slot and advance the precacher. */
	CL_SetHTTPServer("https://two.example");
	cls.state = ca_connected;
	CL_ResetPrecacheCheck();
	fail_start = 1;
	for (int i = 0; i < MAX_HTTP_HANDLES + 1; ++i)
	{
		int before = resumed;
		assert(CL_QueueHTTPDownload("failed.pak", false));
		CL_RunHTTPDownloads();
		assert(!active && !CL_PendingHTTPDownloads() && resumed == before + 1);
		assert(!cls.HTTPHandles[0].queueEntry && !cls.HTTPHandles[0].file);
		assert(access("failed.pak.tmp", F_OK));
	}
	dlquirks.error = false;
	assert(CL_QueueHTTPDownload("/.filelist", false));
	CL_RunHTTPDownloads();
	assert(!dlquirks.error && !CL_PendingHTTPDownloads());
	fail_start = 0;
	/* The precacher consumes dlquirks.error immediately on a connected client. */
	int before = restarted;
	root = "";
	assert(CL_QueueHTTPDownload("noroot.pk3", false));
	CL_RunHTTPDownloads();
	assert(restarted == before + 1 && !CL_PendingHTTPDownloads());
	root = ".";
	assert(CL_QueueHTTPDownload("nosuch/path.txt", false));
	CL_RunHTTPDownloads();
	assert(restarted == before + 2 && !CL_PendingHTTPDownloads());

	assert(CL_QueueHTTPDownload("ok.pk3", false));
	CL_RunHTTPDownloads();
	finish(CURLE_OK, 200);
	assert(!CL_PendingHTTPDownloads() && mounted == 1 && !access("ok.pk3", F_OK));
	CL_HTTP_Cleanup(false);
}

static void test_udp(void)
{
	byte payload[] = "abc";
	cls.state = ca_connected;
	for (int i = 0; i < 3; i++)
	{
		int before = resumed;
		CL_ResetPrecacheCheck();
		cls.downloadpercent = 10;
		strcpy(cls.downloadname, "map.bsp");
		strcpy(cls.downloadtempname, "map.tmp");
		percent = i == 1 ? 100 : 50;
		field = 3;
		net_message.data = payload;
		net_message.cursize = field;
		net_message.readcount = 0;
		short_write = i == 0;
		close_failed = i == 1;
		CL_ParseDownload();
		assert(net_message.readcount == field);
		if (i == 2)
		{
			assert(cls.download && nextdl == 1 && resumed == before);
			net_message.readcount = 0;
			percent = 100;
			CL_ParseDownload();
			FILE *file = fopen("map.bsp", "rb");
			char contents[7] = {0};
			assert(file && fread(contents, 1, 6, file) == 6);
			assert(!strcmp(contents, "abcabc"));
			fclose(file);
		}
		else
		{
			assert(!nextdl && access("map.bsp", F_OK));
		}
		assert(!cls.download && !cls.downloadpercent && !cls.downloadname[0]);
		assert(!cls.downloadtempname[0] && access("map.tmp", F_OK));
		assert(resumed == before + 1);
	}
}

static void test_configstring(int index, size_t capacity)
{
	field = index;
	memset(text, 'A', capacity);
	text[capacity - 1] = 0;
	CL_ParseConfigString();
	char *stored = (char *)&cl.configstrings + index * MAX_QPATH;
	assert(!strcmp(stored, text));
	memset(text, 'B', capacity);
	text[capacity] = 0;
	if (!setjmp(dropped))
	{
		CL_ParseConfigString();
		assert(!"expected ERR_DROP");
	}
	assert(stored[0] == 'A' && strlen(stored) == capacity - 1);
}

int main(void)
{
	test_http();
	test_udp();
	test_configstring(CS_STATUSBAR, (CS_AIRACCEL - CS_STATUSBAR) * MAX_QPATH);
	test_configstring(CS_AIRACCEL - 1, MAX_QPATH);
	test_configstring(CS_AIRACCEL, MAX_QPATH);
	puts("Download cleanup, retry, write failures and configstring boundaries passed");
	return 0;
}
