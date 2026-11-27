#ifndef PARSER_ERROR_H
#define PARSER_ERROR_H


void parse_error(const char* format, ...);
void error_syntax(void);
void error_lineno(void);


#endif // PARSER_ERROR_H
