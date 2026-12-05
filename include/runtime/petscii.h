#ifndef RUNTIME_PETSCII_H
#define RUNTIME_PETSCII_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "types.h"
#include "util.h"


// The characters of the Commodore 64 as Unicode. The conversion of whole
// programs saved on a Commodore 64 is in the common module


// The two character sets of the C64
typedef enum {
    petscii_upper_graphics,     // Upper case and graphics, as at power-on
    petscii_lower_upper,        // Lower and upper case
} petscii_charset;


// Unicode for the PETSCII code 'code' in the character set 'set'. Control
// codes map to the control character with the same number
RT_EXTERN codepoint petscii_unicode(petscii_charset set, unsigned char code);


#endif // RUNTIME_PETSCII_H
