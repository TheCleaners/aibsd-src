#pragma once
#include <sys/types.h>
#include <sys/cdefs.h>
#ifndef offsetof
#define offsetof(t,m) __builtin_offsetof(t,m)
#endif
