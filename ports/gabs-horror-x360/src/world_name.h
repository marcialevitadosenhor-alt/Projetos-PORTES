#ifndef GABS_WORLD_NAME_H
#define GABS_WORLD_NAME_H

#include <string.h>

/* SCN1 assets are basenames, never caller-supplied paths. */
static inline int safe_world_filename(const char *s)
{
	if (!s) return 0;
	const size_t len = strlen(s);
	if (len < 5 || len > 15 || strcmp(s + len - 4, ".scn")) return 0;
	for (size_t i = 0; i < len - 4; ++i)
		if (!( (s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') ||
		       (s[i] >= '0' && s[i] <= '9') || s[i] == '-' || s[i] == '_' )) return 0;
	return 1;
}

#endif
