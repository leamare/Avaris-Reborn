/* What the build of PocketSphinx (https://github.com/cmusphinx/pocketsphinx) finds out about a system. */

#pragma once

#define DEFAULT_RADIX 12
#ifndef HAVE_STDINT_H
#define HAVE_STDINT_H
#endif
#ifndef HAVE_LONG_LONG
#define HAVE_LONG_LONG
#endif
#define SIZEOF_LONG __SIZEOF_LONG__
#define SIZEOF_LONG_LONG 8
