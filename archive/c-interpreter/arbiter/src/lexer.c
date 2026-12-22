#include "lisp.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>

lisp_lexer *lisp_lexer_create(const char *text) {
    if (!text) return NULL;
    lisp_lexer *lexer = malloc(sizeof(lisp_lexer));
    if (!lexer) return NULL;
    lexer->text = malloc(strlen(text) + 1);
    if (!lexer->text) {
        free(lexer);
        return NULL;
    }
    strcpy(lexer->text, text);
    lexer->pos = 0;
    lexer->len = strlen(text);
    lexer->error = false;
    return lexer;
}

void lisp_lexer_release(lisp_lexer **lexer) {
    if (!lexer || !*lexer) return;
    free((*lexer)->text);
    free(*lexer);
    *lexer = NULL;
}

void lisp_lexer_location(lisp_lexer *lexer, int *line, int *column) {
    int l = 1, c = 1;
    if (lexer && lexer->text) {
        size_t limit = lexer->pos < lexer->len ? lexer->pos : lexer->len;
        for (size_t i = 0; i < limit; i++) {
            if (lexer->text[i] == '\n') {
                l++;
                c = 1;
            } else {
                c++;
            }
        }
    }
    if (line) *line = l;
    if (column) *column = c;
}

static void lexer_syntax_error(lisp_lexer *lexer, const char *message) {
    int line = 1, column = 1;
    lisp_lexer_location(lexer, &line, &column);
    lisp_transaction_error_at("syntax", message, NULL, line, column);
}

static void skip_whitespace_and_comments(lisp_lexer *lexer) {
    while (lexer->pos < lexer->len) {
        if (isspace((unsigned char)lexer->text[lexer->pos])) {
            lexer->pos++;
        } else if (lexer->text[lexer->pos] == ';') {
            while (lexer->pos < lexer->len && lexer->text[lexer->pos] != '\n') {
                lexer->pos++;
            }
        } else if (lexer->pos + 1 < lexer->len &&
                   lexer->text[lexer->pos] == '#' &&
                   lexer->text[lexer->pos + 1] == '|') {
            lexer->pos += 2;
            int depth = 1;
            while (lexer->pos < lexer->len && depth > 0) {
                if (lexer->pos + 1 < lexer->len &&
                    lexer->text[lexer->pos] == '#' &&
                    lexer->text[lexer->pos + 1] == '|') {
                    depth++;
                    lexer->pos += 2;
                } else if (lexer->pos + 1 < lexer->len &&
                           lexer->text[lexer->pos] == '|' &&
                           lexer->text[lexer->pos + 1] == '#') {
                    depth--;
                    lexer->pos += 2;
                } else {
                    lexer->pos++;
                }
            }
            if (depth > 0) {
                lexer->error = true;
                return;
            }
        } else {
            break;
        }
    }
}

static lisp_value *read_number(lisp_lexer *lexer) {
    char buffer[256] = {0};
    size_t i = 0;
    
    if (lexer->text[lexer->pos] == '-' || lexer->text[lexer->pos] == '+') {
        buffer[i++] = lexer->text[lexer->pos++];
    }
    
    while (lexer->pos < lexer->len && (isdigit((unsigned char)lexer->text[lexer->pos]) || lexer->text[lexer->pos] == '.')) {
        if (i == sizeof(buffer) - 1) {
            lexer->error = true;
            return NULL;
        }
        buffer[i++] = lexer->text[lexer->pos++];
    }
    buffer[i] = '\0';
    
    char *end;
    errno = 0;
    double value = strtod(buffer, &end);
    if (*end || errno == ERANGE || !isfinite(value) ||
        (lexer->pos < lexer->len &&
         !isspace((unsigned char)lexer->text[lexer->pos]) &&
         lexer->text[lexer->pos] != ')' && lexer->text[lexer->pos] != ';')) {
        lexer->error = true;
        return NULL;
    }
    return lisp_number(value);
}

static lisp_value *read_string(lisp_lexer *lexer) {
    lexer->pos++;
    char buffer[4096] = {0};
    size_t i = 0;
    
    while (lexer->pos < lexer->len && lexer->text[lexer->pos] != '"') {
        if (i == sizeof(buffer) - 1) {
            lexer->error = true;
            return NULL;
        }
        if (lexer->text[lexer->pos] == '\\' && lexer->pos + 1 < lexer->len) {
            lexer->pos++;
            switch (lexer->text[lexer->pos]) {
                case 'n': buffer[i++] = '\n'; break;
                case 't': buffer[i++] = '\t'; break;
                case 'r': buffer[i++] = '\r'; break;
                case '"': buffer[i++] = '"'; break;
                case '\\': buffer[i++] = '\\'; break;
                default: buffer[i++] = lexer->text[lexer->pos];
            }
            lexer->pos++;
        } else {
            buffer[i++] = lexer->text[lexer->pos++];
        }
    }
    
    if (lexer->pos >= lexer->len) {
        lexer->error = true;
        return NULL;
    }
    lexer->pos++;
    buffer[i] = '\0';
    
    return lisp_string(buffer);
}

static lisp_value *read_symbol(lisp_lexer *lexer) {
    char buffer[256] = {0};
    size_t i = 0;
    
    while (lexer->pos < lexer->len && !isspace((unsigned char)lexer->text[lexer->pos]) &&
           lexer->text[lexer->pos] != '(' && lexer->text[lexer->pos] != ')' &&
           lexer->text[lexer->pos] != '\'' && lexer->text[lexer->pos] != '`' &&
           lexer->text[lexer->pos] != ',' && lexer->text[lexer->pos] != '@') {
        if (i == sizeof(buffer) - 1) {
            lexer->error = true;
            return NULL;
        }
        buffer[i++] = lexer->text[lexer->pos++];
    }
    buffer[i] = '\0';
    if (!i) {
        lexer->error = true;
        return NULL;
    }
    
    if (strcmp(buffer, "nil") == 0) {
        return lisp_nil();
    } else if (strcmp(buffer, "#t") == 0 || strcmp(buffer, "#true") == 0) {
        return lisp_bool(true);
    } else if (strcmp(buffer, "#f") == 0 || strcmp(buffer, "#false") == 0) {
        return lisp_bool(false);
    }
    
    return lisp_symbol(buffer);
}

lisp_value *lisp_lexer_next_token(lisp_lexer *lexer) {
    skip_whitespace_and_comments(lexer);
    
    if (lexer->pos >= lexer->len) {
        return NULL;
    }
    
    char ch = lexer->text[lexer->pos];
    
    if (ch == '(') {
        lexer->pos++;
        return lisp_symbol("(");
    } else if (ch == ')') {
        lexer->pos++;
        return lisp_symbol(")");
    } else if (ch == '\'') {
        lexer->pos++;
        return lisp_symbol("quote");
    } else if (ch == '`') {
        lexer->pos++;
        return lisp_symbol("quasiquote");
    } else if (ch == ',') {
        lexer->pos++;
        if (lexer->pos < lexer->len && lexer->text[lexer->pos] == '@') {
            lexer->pos++;
            return lisp_symbol("unquote-splicing");
        }
        return lisp_symbol("unquote");
    } else if (ch == '"') {
        return read_string(lexer);
    } else if (isdigit((unsigned char)ch) || (ch == '-' && lexer->pos + 1 < lexer->len && isdigit((unsigned char)lexer->text[lexer->pos + 1]))) {
        return read_number(lexer);
    } else {
        return read_symbol(lexer);
    }
}

static lisp_value *read_list(lisp_lexer *lexer);
static lisp_value *read_one(lisp_lexer *lexer);

static lisp_value *read_one_value(lisp_lexer *lexer) {
    skip_whitespace_and_comments(lexer);
    
    if (lexer->pos >= lexer->len) {
        return NULL;
    }
    
    char ch = lexer->text[lexer->pos];
    
    if (ch == '(') {
        return read_list(lexer);
    } else if (ch == ')') {
        lexer->pos++;
        lexer->error = true;
        return NULL;
    } else if (ch == '\'' || ch == '`' || ch == ',') {
        const char *quote_name = NULL;
        if (ch == '\'') {
            quote_name = "quote";
            lexer->pos++;
        } else if (ch == '`') {
            quote_name = "quasiquote";
            lexer->pos++;
        } else if (ch == ',') {
            lexer->pos++;
            if (lexer->pos < lexer->len && lexer->text[lexer->pos] == '@') {
                quote_name = "unquote-splicing";
                lexer->pos++;
            } else {
                quote_name = "unquote";
            }
        }
        
        lisp_value *quoted = read_one(lexer);
        if (!quoted) {
            lexer->error = true;
            return NULL;
        }
        
        lisp_value *quote_sym = lisp_symbol(quote_name);
        lisp_value *tail = lisp_cons(quoted, lisp_nil());
        lisp_value *result = lisp_cons(quote_sym, tail);
        lisp_release(&quote_sym);
        lisp_release(&quoted);
        lisp_release(&tail);
        
        return result;
    } else {
        return lisp_lexer_next_token(lexer);
    }
}

static lisp_value *read_one(lisp_lexer *lexer) {
    skip_whitespace_and_comments(lexer);
    if (lexer->pos >= lexer->len) return NULL;
    int line = 1, column = 1;
    lisp_lexer_location(lexer, &line, &column);
    lisp_value *value = read_one_value(lexer);
    if (value && value->type != LISP_NIL) lisp_set_location(value, line, column);
    return value;
}

static lisp_value *read_list(lisp_lexer *lexer) {
    lexer->pos++;
    
    lisp_value *list = NULL;
    lisp_value *tail = NULL;
    
    bool closed = false;
    while (lexer->pos < lexer->len) {
        skip_whitespace_and_comments(lexer);
        
        if (lexer->pos >= lexer->len) break;
        
        if (lexer->text[lexer->pos] == ')') {
            lexer->pos++;
            closed = true;
            break;
        }
        
        lisp_value *item = read_one(lexer);
        if (!item) {
            lexer->error = true;
            break;
        }
        if (item->type == LISP_SYMBOL && strcmp(item->data.symbol, ".") == 0) {
            lisp_release(&item);
            if (!tail) {
                lexer->error = true;
                break;
            }
            skip_whitespace_and_comments(lexer);
            if (lexer->pos >= lexer->len || lexer->text[lexer->pos] == ')') {
                lexer->error = true;
                break;
            }
            lisp_value *dotted = read_one(lexer);
            if (!dotted) {
                lexer->error = true;
                break;
            }
            lisp_release(&tail->data.cons.cdr);
            tail->data.cons.cdr = dotted;
            skip_whitespace_and_comments(lexer);
            if (lexer->pos < lexer->len && lexer->text[lexer->pos] == ')') {
                lexer->pos++;
                closed = true;
            } else {
                lexer->error = true;
            }
            break;
        }
        
        lisp_value *cell = lisp_cons(item, lisp_nil());
        lisp_release(&item);
        if (!list) {
            list = cell;
            tail = cell;
        } else {
            lisp_release(&tail->data.cons.cdr);
            tail->data.cons.cdr = cell;
            tail = cell;
        }
    }
    if (!closed || lexer->error) {
        lexer->error = true;
        lisp_release(&list);
        return NULL;
    }
    
    return list ? list : lisp_nil();
}

lisp_value *lisp_read_next(lisp_lexer *lexer) {
    if (!lexer || lexer->error) return NULL;
    return read_one(lexer);
}

lisp_value *lisp_source_forms(const char *text) {
    lisp_lexer *lexer = lisp_lexer_create(text);
    if (!lexer) {
        lisp_transaction_error("Could not create REAL reader");
        return NULL;
    }
    lisp_value *list = lisp_nil(), *tail = NULL;
    while (!lexer->error) {
        skip_whitespace_and_comments(lexer);
        if (lexer->pos >= lexer->len) break;
        size_t start = lexer->pos;
        lisp_value *form = read_one(lexer);
        if (!form || lexer->error) {
            lisp_release(&form);
            break;
        }
        size_t end = lexer->pos;
        lisp_release(&form);

        lisp_value *span = lisp_cons(lisp_number((double)start),
                                     lisp_cons(lisp_number((double)end), lisp_nil()));
        lisp_value *cell = lisp_cons(span, lisp_nil());
        if (!tail) {
            list = cell;
        } else {
            tail->data.cons.cdr = cell;
        }
        tail = cell;
    }
    if (lexer->error) {
        lisp_release(&list);
        lexer_syntax_error(lexer, "Malformed source while scanning forms");
        lisp_lexer_release(&lexer);
        return NULL;
    }
    lisp_lexer_release(&lexer);
    return list;
}

typedef struct {
    size_t start;
    size_t end;
    int depth;
} source_span;

static int compare_span(const void *a, const void *b) {
    const source_span *sa = a, *sb = b;
    if (sa->start < sb->start) return -1;
    if (sa->start > sb->start) return 1;
    return 0;
}

static bool src_whitespace(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

lisp_value *lisp_source_spans(const char *text) {
    size_t len = strlen(text), i = 0;
    int depth = 0;
    source_span *spans = NULL;
    size_t span_count = 0, span_cap = 0;
    size_t *stack = NULL;
    size_t stack_top = 0, stack_cap = 0;
    bool ok = true;

#define PUSH_SPAN(s, e, d) do { \
        if (span_count == span_cap) { \
            size_t nc = span_cap ? span_cap * 2 : 16; \
            source_span *ns = realloc(spans, nc * sizeof(*ns)); \
            if (!ns) { ok = false; goto done; } \
            spans = ns; span_cap = nc; \
        } \
        spans[span_count].start = (s); spans[span_count].end = (e); \
        spans[span_count].depth = (d); span_count++; \
    } while (0)

#define PUSH_LIST(pos) do { \
        if (stack_top == stack_cap) { \
            size_t nc = stack_cap ? stack_cap * 2 : 16; \
            size_t *ns = realloc(stack, nc * sizeof(*ns)); \
            if (!ns) { ok = false; goto done; } \
            stack = ns; stack_cap = nc; \
        } \
        stack[stack_top++] = (pos); \
    } while (0)

    while (i < len) {
        if (src_whitespace((unsigned char)text[i])) { i++; continue; }
        if (text[i] == ';') {
            while (i < len && text[i] != '\n') i++;
            continue;
        }
        if (i + 1 < len && text[i] == '#' && text[i + 1] == '|') {
            i += 2;
            int comment_depth = 1;
            while (i < len && comment_depth > 0) {
                if (i + 1 < len && text[i] == '#' && text[i + 1] == '|') {
                    comment_depth++;
                    i += 2;
                } else if (i + 1 < len && text[i] == '|' && text[i + 1] == '#') {
                    comment_depth--;
                    i += 2;
                } else {
                    i++;
                }
            }
            if (comment_depth > 0) { ok = false; break; }
            continue;
        }
        if (text[i] == '(') {
            PUSH_LIST(i);
            depth++;
            i++;
            continue;
        }
        if (text[i] == ')') {
            if (depth == 0) { ok = false; break; }
            depth--;
            size_t start = stack[--stack_top];
            PUSH_SPAN(start, i + 1, depth);
            i++;
            continue;
        }
        if (text[i] == '"') {
            size_t start = i;
            i++;
            while (i < len && text[i] != '"') {
                if (text[i] == '\\' && i + 1 < len) i++;
                i++;
            }
            if (i >= len) { ok = false; break; }
            i++;
            PUSH_SPAN(start, i, depth);
            continue;
        }
        if (text[i] == '\'' || text[i] == '`' || text[i] == ',') {
            size_t start = i;
            if (text[i] == ',' && i + 1 < len && text[i + 1] == '@') i += 2;
            else i++;
            PUSH_SPAN(start, i, depth);
            continue;
        }
        size_t start = i;
        while (i < len && !src_whitespace((unsigned char)text[i]) &&
               text[i] != '(' && text[i] != ')' && text[i] != ';' &&
               text[i] != '"' && text[i] != '\'' && text[i] != '`' &&
               text[i] != ',') {
            if (i + 1 < len && text[i] == '#' && text[i + 1] == '|') break;
            i++;
        }
        if (i == start) { i++; continue; }
        PUSH_SPAN(start, i, depth);
    }
    if (ok && stack_top != 0) ok = false;

done:
    free(stack);
    if (!ok) {
        free(spans);
        lisp_transaction_error_at("syntax", "Malformed source while scanning spans",
                                  NULL, 0, 0);
        return NULL;
    }

    qsort(spans, span_count, sizeof(*spans), compare_span);

    lisp_value *list = lisp_nil(), *tail = NULL;
    for (size_t k = 0; k < span_count; k++) {
        lisp_value *span = lisp_cons(lisp_number((double)spans[k].start),
                                     lisp_cons(lisp_number((double)spans[k].end),
                                               lisp_cons(lisp_number((double)spans[k].depth),
                                                         lisp_nil())));
        lisp_value *cell = lisp_cons(span, lisp_nil());
        if (!tail) list = cell;
        else tail->data.cons.cdr = cell;
        tail = cell;
    }
    free(spans);
    return list;

#undef PUSH_SPAN
#undef PUSH_LIST
}

lisp_value *lisp_read_all(const char *text) {
    lisp_lexer *lexer = lisp_lexer_create(text);
    if (!lexer) {
        lisp_transaction_error("Could not create REAL reader");
        return NULL;
    }
    lisp_value *list = lisp_nil();
    lisp_value *tail = NULL;
    while (!lexer->error) {
        skip_whitespace_and_comments(lexer);
        if (lexer->pos >= lexer->len) break;
        lisp_value *form = read_one(lexer);
        if (!form || lexer->error) {
            lisp_release(&form);
            break;
        }
        lisp_value *cell = lisp_cons(form, lisp_nil());
        lisp_release(&form);
        if (tail) {
            lisp_release(&tail->data.cons.cdr);
            tail->data.cons.cdr = cell;
        } else {
            list = cell;
        }
        tail = cell;
    }
    if (lexer->error) {
        lisp_release(&list);
        lexer_syntax_error(lexer, "Invalid REAL syntax");
        lisp_lexer_release(&lexer);
        return NULL;
    }
    lisp_lexer_release(&lexer);
    return list;
}

lisp_value *lisp_read(const char *text) {
    lisp_lexer *lexer = lisp_lexer_create(text);
    if (!lexer) {
        lisp_transaction_error("Could not create REAL reader");
        return NULL;
    }
    lisp_value *result = read_one(lexer);
    if (result && !lexer->error) {
        skip_whitespace_and_comments(lexer);
        if (lexer->pos != lexer->len) lexer->error = true;
    }
    if (!result || lexer->error) {
        lisp_release(&result);
        result = NULL;
        lexer_syntax_error(lexer, "Expected exactly one valid REAL expression");
    }
    lisp_lexer_release(&lexer);
    return result;
}
