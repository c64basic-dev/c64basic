#ifndef PARSER_LEX_H
#define PARSER_LEX_H


const char* skip_to_eol(const char* pos);


// Lexing of one line at a time; the current token is in 'parser.lex'
void lex_start(const char* line);
void lex_next(void);


#endif // PARSER_LEX_H
