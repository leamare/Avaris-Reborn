/* What the build of PocketSphinx (https://github.com/cmusphinx/pocketsphinx) finds out about a system. */

#pragma once

#include <pocketsphinx/sphinx_config.h>

#define HAVE_LONG_LONG
#define HAVE_SNPRINTF
#define HAVE_STDINT_H
#define HAVE_SYS_STAT_H
#define HAVE_SYS_TYPES_H
#ifndef _WIN32
#define HAVE_UNISTD_H
#endif
#define PACKAGE_VERSION "5.1.1"
