// Single translation unit that instantiates TinySoundFont's implementation
// with third-party warnings suppressed so the rest of the project can build
// cleanly under /W4 and -Wall -Wextra -Wpedantic.

#if defined(_MSC_VER)
#	ifndef _CRT_SECURE_NO_WARNINGS
#		define _CRT_SECURE_NO_WARNINGS
#	endif
#	pragma warning(push, 0)
#elif defined(__GNUC__) || defined(__clang__)
#	pragma GCC diagnostic push
#	pragma GCC diagnostic ignored "-Wunused-function"
#	pragma GCC diagnostic ignored "-Wsign-compare"
#	pragma GCC diagnostic ignored "-Wconversion"
#	pragma GCC diagnostic ignored "-Wdouble-promotion"
#	pragma GCC diagnostic ignored "-Wpedantic"
#endif

#define TSF_IMPLEMENTATION
#include "tsf.h"

#if defined(_MSC_VER)
#	pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
#	pragma GCC diagnostic pop
#endif
