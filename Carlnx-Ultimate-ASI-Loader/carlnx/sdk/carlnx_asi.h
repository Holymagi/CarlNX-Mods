/*
 * The plugin interface of the CarlNX ASI loader.
 *
 * An .asi for CarlNX is an ARM64 shared library exporting InitializeASI(), as on PC. Call and hook the game's own
 * functions by including its headers: the loader connects them by name. See example/ and sdk/asi.mk.
 */
#ifndef CARLNX_ASI_H
#define CARLNX_ASI_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Yours to define: runs once, before the game's main(). Its files, memory and threads work; the game isn't set up yet. */
__attribute__((visibility("default"))) void InitializeASI(void);

/* Sends every call of `target` to `detour`. `*original` is then what to call for the old behaviour.
 * Several plugins may hook one function: the last one runs first. 0 on failure (said in the log). */
int asi_hook(void *target, void *detour, void **original);

/* A function or variable of the game by its linker name (_ZN5CGame4InitEv), or NULL: for what a header doesn't
 * declare, or what may not exist in every CarlNX version. */
void *asi_sym(const char *name);

/* A line in user/asi_loader.log. */
void asi_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

/* The game's folder, with no slash at the end. */
const char *asi_game_root(void);

/* Answers every file the game opens. `path` is lower case, with '/', from the game's folder ("data/handling.cfg").
 * To replace it, write the full path of another file to `out` and return 1; else return 0. The highest priority is
 * asked first. The update/ folder has 1000. */
typedef int (*asi_file_override)(const char *path, char *out, size_t size);
int asi_override_files(int priority, asi_file_override callback);

/* Text at the bottom left of the game's menu, as CLEO has on PC: "My mod v1.0\n2 things loaded". The first line is the
 * larger. `writer` is asked in each frame of the menu. */
typedef void (*asi_menu_writer)(char *text, size_t size);
int asi_menu_text(asi_menu_writer writer);

#ifdef __cplusplus
}
#endif
#endif
