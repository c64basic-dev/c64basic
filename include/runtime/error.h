#ifndef RUNTIME_ERROR_H
#define RUNTIME_ERROR_H

#include "util.h"


// Terminate!
NORETURN void die(void);
NORETURN void panic(const char* format, ...);


#endif // RUNTIME_ERROR_H
