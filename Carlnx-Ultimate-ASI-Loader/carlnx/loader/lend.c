/* The game has only the C library functions it uses itself. The loader stays in memory, so plugins get its own for the
 * others: only those that keep nothing between calls (no files, memory or time: there the game's must be the one) */
#define _GNU_SOURCE
#include "loader.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* sdk/check-asi.py reads the names from here */
#define LENT(X) \
    X(memmem) X(memrchr) X(mempcpy) X(strcasestr) X(strchrnul) X(strcspn) X(strpbrk) X(strsep) X(strspn) X(strtok_r) \
    X(stpncpy) X(strlcat) X(strlcpy) X(strnlen) X(strncasecmp) X(strcasecmp) X(atol) X(atoll) X(bsearch) X(qsort) \
    X(isalnum) X(isalpha) X(isblank) X(iscntrl) X(isdigit) X(isgraph) X(islower) X(isprint) X(ispunct) X(isspace) \
    X(isupper) X(isxdigit) X(tolower) X(toupper) \
    X(tan) X(asin) X(acos) X(sinh) X(cosh) X(tanh) X(exp2) X(log2) X(log10) X(fmod) X(ceil) X(floor) X(round) X(trunc) \
    X(cbrt) X(lround) X(rint) X(copysign) X(sincos) X(remainder) X(hypot) \
    X(sinhf) X(coshf) X(tanhf) X(exp2f) X(log2f) X(log10f) X(fmodf) X(ceilf) X(floorf) X(roundf) X(truncf) X(cbrtf) \
    X(lroundf) X(rintf) X(copysignf) X(sincosf) X(remainderf) X(hypotf)

/* plugins stay until the game's end: there is nothing to take down */
static int no_atexit(void (*function)(void *), void *object, void *library)
{
    (void)function, (void)object, (void)library;
    return 0;
}

uint64_t lent_function(const char *name)
{
    static const struct { const char *name; void *function; } lent[] = {
#define X(name) {#name, (void *)name},
        LENT(X)
#undef X
        {"__cxa_atexit", (void *)no_atexit},
    };
    for (size_t i = 0; i < sizeof(lent) / sizeof(*lent); i++)
        if (!strcmp(name, lent[i].name))
            return (uint64_t)lent[i].function;
    return 0;
}
