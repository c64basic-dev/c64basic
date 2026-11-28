#ifndef PARSER_ERROR_H
#define PARSER_ERROR_H


void parse_error(const char* format, ...);
void parse_error_syntax(void);
void parse_error_lineno(void);


#endif // PARSER_ERROR_H
