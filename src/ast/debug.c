#include <ast/debug.h>
#include <ast/types.h>


// Internal name of a statement tag
const char* s_name(statement_tag tag)
{
    switch (tag) {
        case s_undefined: return "(undefined)";
        case s_fatal    : return "fatal";
        case s_CLR      : return "CLR";
        case s_CONT     : return "CONT";
        case s_END      : return "END";
        case s_LET      : return "LET";
        case s_LIST     : return "LIST";
        case s_RESTORE  : return "RESTORE";
        case s_RETURN   : return "RETURN";
        case s_RUN      : return "RUN";
        case s_STOP     : return "STOP";
        default         : return "(bad)";
    }
}


// Internal name of a expression tag
const char* e_name(expr_tag tag)
{
    switch (tag) {
        case e_undefined: return "(undefined)";
        case e_lineno   : return "lineno";
        case e_varref   : return "varref";
        case e_number   : return "number";
        case e_string   : return "string";
        default         : return "(bad)";
    }
}


// Internal name of a result type
const char* r_name(result_type type)
{
    switch (type) {
        case r_undefined: return "(undefined)";
        case r_lineno   : return "lineno";
        case r_string   : return "string";
        case r_number   : return "number";
        default         : return "(bad)";
    }
}


// Internal name of a variable reference type
const char* v_name(varref_type type)
{
    switch (type) {
        case v_undefined    : return "(undefined)";
        case v_float        : return "float";
        case v_integer      : return "integer";
        case v_string       : return "string";
        case v_float_array  : return "float_array";
        case v_integer_array: return "integer_array";
        case v_string_array : return "string_array";
        default             : return "(bad)";
    }
}
