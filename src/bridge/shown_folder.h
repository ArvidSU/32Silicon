#ifndef S32_SHOWN_FOLDER_H
#define S32_SHOWN_FOLDER_H

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* An exported app's folder goes by the link that launch.c made for it. */
static inline void s32_show_folder(char *path, size_t size)
{
    const char *folder = getenv("S32_GUEST_FOLDER"), *shown = getenv("S32_SHOWN_FOLDER");
    size_t length = folder && shown ? strlen(folder) : 0;
    if (!length || strncmp(path, folder, length) || (path[length] && path[length] != '/')) return;
    char result[PATH_MAX];
    if ((size_t)snprintf(result, sizeof(result), "%s%s", shown, path + length) < sizeof(result)) strlcpy(path, result, size);
}

#endif
