/* Only for local, server/operator-controlled files. Never search downloaded content. */
#ifndef PP_LOCALFILE_H
#define PP_LOCALFILE_H
#include <errno.h>
#include <stdio.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static inline int
PP_MakeDir(const char *path)
{
#ifdef _WIN32
	return !_mkdir(path) || errno == EEXIST;
#else
	return !mkdir(path, 0700) || errno == EEXIST;
#endif
}

/* Write beside the old file, then replace it without exposing incomplete data. */
static inline int
PP_CommitFile(FILE *file, const char *tmp, const char *path)
{
	int success = !ferror(file);
	if (fclose(file))
		success = 0;
#ifdef _WIN32
	if (success && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING))
#else
	if (success && !rename(tmp, path))
#endif
		return 1;
	remove(tmp);
	return 0;
}
#endif
