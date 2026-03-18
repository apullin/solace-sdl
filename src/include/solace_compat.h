/* solace_compat.h -- Cross-platform compatibility layer for Solace 3.2 */
#ifndef _SOLACE_COMPAT_H_
#define _SOLACE_COMPAT_H_

#include <stdint.h>
#include <limits.h>
#include <string.h>
#include <stdlib.h>

/* MAX_PATH */
#ifndef MAX_PATH
  #ifdef PATH_MAX
    #define MAX_PATH PATH_MAX
  #else
    #define MAX_PATH 4096
  #endif
#endif

/* min/max macros */
#ifndef min
  #define min(a,b) (((a)<(b))?(a):(b))
#endif
#ifndef max
  #define max(a,b) (((a)>(b))?(a):(b))
#endif

/* O_BINARY (no-op on POSIX) */
#include <fcntl.h>
#ifndef O_BINARY
  #define O_BINARY 0
#endif

/* alloca portability */
#ifdef _WIN32
  #include <malloc.h>
#elif defined(__APPLE__)
  #include <stdlib.h>
#else
  #include <alloca.h>
#endif

/* Sleep portability */
#ifdef _WIN32
  /* Sleep() available from windows.h */
#else
  #include <unistd.h>
  static inline void Sleep(unsigned int ms) { usleep(ms * 1000); }
#endif

/* POSIX I/O functions - on Windows these are _open/_close etc, on POSIX they're standard */
#ifndef _WIN32
  #include <unistd.h>
  #include <sys/types.h>
  #include <sys/stat.h>
#endif

/* MSVC string functions → POSIX equivalents */
#ifndef _WIN32
  #include <strings.h>
  #define _stricmp strcasecmp
  #define _strnicmp strncasecmp
  #define _vsnprintf vsnprintf
#endif

/* BOOL type for C code */
#ifndef BOOL
  #define BOOL int
#endif
#ifndef TRUE
  #define TRUE 1
#endif
#ifndef FALSE
  #define FALSE 0
#endif

/* CALLBACK macro (used in some function pointer typedefs) */
#ifndef CALLBACK
  #define CALLBACK
#endif

#endif /* _SOLACE_COMPAT_H_ */
