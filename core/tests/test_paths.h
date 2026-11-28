/* test_paths.h - synthetic RtPaths for tests and simcli (T2). Built into an arena; no files. */
#ifndef TEST_PATHS_H
#define TEST_PATHS_H

#include "../rt_path.h"

/* Names: level, climb10, crest, curves, steps, mixed. Returns 1 if built. */
int rt_test_path(const char *name, RtArena *a, RtPath *out);
/* space separated list of the names, for help texts */
const char *rt_test_path_names(void);

#endif
