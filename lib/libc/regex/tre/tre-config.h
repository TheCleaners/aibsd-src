/* TRE as libc's regex engine: multibyte and wide characters, no
   approximate matching, TRE's own regex_t (the glue in regtre.c
   translates). */
#define HAVE_WCHAR_H 1
#define HAVE_SYS_TYPES_H 1
#define TRE_MULTIBYTE 1
#define TRE_WCHAR 1
#define TRE_VERSION "0.9.0"
#define TRE_VERSION_1 0
#define TRE_VERSION_2 9
#define TRE_VERSION_3 0
