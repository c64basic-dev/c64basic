#ifndef FEATURES_H
#define FEATURES_H

// Feature test macros, which select what the system headers declare. They
// only work if defined before the first system header, so a source that
// needs one includes this header before anything else, and the build gives
// it to amalgamate as the first file


// clock_gettime() and nanosleep() are POSIX, not C99
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
    #define _POSIX_C_SOURCE 200112L
#endif


#endif // FEATURES_H
