#ifndef FEATURES_H
#define FEATURES_H

// The runtime of C64 BASIC. Copyright (C) 2026 Martin M. Pedersen.
// Free software under the GNU General Public License, version 3 or later,
// with the runtime exception of C64 BASIC as an additional permission
// under section 7: a program made by its compiler, c64basicc, which holds
// this runtime, may be distributed under terms of your choice. See
// doc/license.txt of C64 BASIC. This comment comes first in the runtime as
// one file, and so in every C program that c64basicc writes

// Feature test macros, which select what the system headers declare. They
// only work if defined before the first system header, so a source that
// needs one includes this header before anything else, and the build gives
// it to amalgamate as the first file


// clock_gettime() and nanosleep() are POSIX, not C99
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
    #define _POSIX_C_SOURCE 200112L
#endif


#endif // FEATURES_H
