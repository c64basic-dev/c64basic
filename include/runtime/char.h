#ifndef RUNTIME_CHAR_H
#define RUNTIME_CHAR_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>


// Like islower() but safer
static inline bool is_lower(char ch)
{
    return ch >= 'a' && ch <= 'z';
}


// Like isupper() but safer
static inline bool is_upper(char ch)
{
    return ch >= 'A' && ch <= 'Z';
}


// Like isalpha() but safer
static inline bool is_alpha(char ch)
{
    return is_lower(ch) || is_upper(ch);
}


// Like isdigit() but safer
static inline bool is_digit(char ch)
{
    return ch >= '0' && ch <= '9';
}


// Like isalnum() but safer
static inline bool is_alnum(char ch)
{
    return is_alpha(ch) || is_digit(ch);
}


static const char case_diff = 'a' - 'A';


// Like tolower() but safer
static inline char to_lower(char ch)
{
    return is_upper(ch) ? ch + case_diff : ch;
}


// Like toupper() but safer
static inline char to_upper(char ch)
{
    return is_lower(ch) ? ch - case_diff : ch;
}


// Is it +' or '-'?
static inline bool is_sign(char ch)
{
    return ch == '+' || ch == '-';
}


#endif // RUNTIME_CHAR_H
