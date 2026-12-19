/* Runtime bridge from C loaders/evaluator to the REAL-native v2 reader.
 *
 * Parsing, source spans and syntax construction stay in REAL
 * (compiler/v2/reader.real). This bridge only invokes the REAL reader when it
 * is loaded in the environment and converts its syntax nodes into runtime
 * lisp_value data with source line/column metadata attached. The original C
 * lexer remains the bootstrap fallback until the reader itself is loaded. */
#include "lisp.h"
#include "reload.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static lisp_value *rb_nth(lisp_value *list, int index) {
    lisp_value *cur = list;
    for (int i = 0; i < index; i++) {
        if (!cur || cur->type != LISP_CONS) return NULL;
        cur = cur->data.cons.cdr;
    }
    if (!cur || cur->type != LISP_CONS) return NULL;
    return cur->data.cons.car;
}

static const char *rb_string(lisp_value *value) {
    if (!value || value->type != LISP_STRING) return NULL;
    return value->data.string;
}

static int rb_int_field(lisp_value *value, int fallback) {
    if (!value || value->type != LISP_NUMBER) return fallback;
    return (int)value->data.number;
}

static void rb_set_location(lisp_value *value, int line, int column) {
    if (value && value->type != LISP_NIL) {
        value->line = line;
        value->column = column;
    }
}

static lisp_value *rb_convert_node(lisp_value *node);

static lisp_value *rb_convert_list_node(lisp_value *data, int line, int column) {
    if (!data || data->type != LISP_CONS) {
        lisp_transaction_error("v2 reader: malformed list node data");
        return lisp_nil();
    }
    lisp_value *items = data->data.cons.car;
    lisp_value *tail = data->data.cons.cdr;
    lisp_value *head = lisp_nil();
    lisp_value *last = NULL;
    for (lisp_value *cur = items; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *item_value = rb_convert_node(cur->data.cons.car);
        if (lisp_error_occurred()) {
            lisp_release(&head);
            return lisp_nil();
        }
        lisp_value *cell = lisp_cons(item_value, lisp_nil());
        lisp_release(&item_value);
        if (!last) {
            head = cell;
        } else {
            lisp_release(&last->data.cons.cdr);
            last->data.cons.cdr = cell;
        }
        last = cell;
    }
    if (items && items->type != LISP_NIL && (!items || items->type != LISP_CONS)) {
        lisp_release(&head);
        lisp_transaction_error("v2 reader: malformed list items");
        return lisp_nil();
    }
    if (tail && tail->type != LISP_NIL) {
        lisp_value *tail_value = rb_convert_node(tail);
        if (lisp_error_occurred()) {
            lisp_release(&head);
            return lisp_nil();
        }
        if (last) {
            lisp_release(&last->data.cons.cdr);
            last->data.cons.cdr = tail_value;
        } else {
            head = tail_value;
        }
    }
    rb_set_location(head, line, column);
    return head;
}

static lisp_value *rb_convert_quote_node(const char *name, lisp_value *child_node,
                                         int line, int column) {
    lisp_value *child = rb_convert_node(child_node);
    if (lisp_error_occurred()) return lisp_nil();
    lisp_value *quote_sym = lisp_symbol(name);
    lisp_value *tail = lisp_cons(child, lisp_nil());
    lisp_release(&child);
    lisp_value *result = lisp_cons(quote_sym, tail);
    lisp_release(&quote_sym);
    lisp_release(&tail);
    rb_set_location(result, line, column);
    return result;
}

static lisp_value *rb_convert_node(lisp_value *node) {
    if (!node || node->type != LISP_CONS) {
        lisp_transaction_error("v2 reader: malformed syntax node");
        return lisp_nil();
    }
    lisp_value *kind = rb_nth(node, 1);
    lisp_value *data = rb_nth(node, 2);
    lisp_value *line_v = rb_nth(node, 5);
    lisp_value *column_v = rb_nth(node, 6);
    int line = rb_int_field(line_v, 0);
    int column = rb_int_field(column_v, 0);
    if (!kind || kind->type != LISP_SYMBOL) {
        lisp_transaction_error("v2 reader: syntax node kind must be a symbol");
        return lisp_nil();
    }
    const char *kind_name = kind->data.symbol;
    if (strcmp(kind_name, "atom") == 0) {
        if (!data || data->type == LISP_NIL) return lisp_nil();
        lisp_value *out = NULL;
        switch (data->type) {
            case LISP_BOOL: out = lisp_bool(data->data.boolean); break;
            case LISP_NUMBER: out = lisp_number(data->data.number); break;
            case LISP_STRING: out = lisp_string(data->data.string); break;
            case LISP_SYMBOL: out = lisp_symbol(data->data.symbol); break;
            case LISP_NIL: return lisp_nil();
            default:
                lisp_transaction_error("v2 reader: unsupported atom datum");
                return lisp_nil();
        }
        rb_set_location(out, line, column);
        return out;
    }
    if (strcmp(kind_name, "list") == 0)
        return rb_convert_list_node(data, line, column);
    if (strcmp(kind_name, "quote") == 0)
        return rb_convert_quote_node("quote", data, line, column);
    if (strcmp(kind_name, "quasiquote") == 0)
        return rb_convert_quote_node("quasiquote", data, line, column);
    if (strcmp(kind_name, "unquote") == 0)
        return rb_convert_quote_node("unquote", data, line, column);
    if (strcmp(kind_name, "unquote-splicing") == 0)
        return rb_convert_quote_node("unquote-splicing", data, line, column);
    lisp_transaction_error("v2 reader: unknown syntax node kind");
    return lisp_nil();
}

static char *rb_copy_string_field(lisp_value *value) {
    const char *text = rb_string(value);
    if (!text) return NULL;
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (!copy) return NULL;
    memcpy(copy, text, length + 1);
    return copy;
}

static void rb_raise_reader_error(lisp_value *result) {
    lisp_value *message = rb_nth(result, 1);
    lisp_value *kind = rb_nth(result, 2);
    lisp_value *file = rb_nth(result, 3);
    int line = rb_int_field(rb_nth(result, 4), 0);
    int column = rb_int_field(rb_nth(result, 5), 0);
    lisp_transaction_error_at(
        rb_string(kind) ? rb_string(kind) : "syntax",
        rb_string(message) ? rb_string(message) : "Invalid REAL syntax",
        rb_string(file) ? rb_string(file) : "",
        line, column);
    (void)file;
}

static bool rb_result_ok(lisp_value *result) {
    return result && result->type == LISP_CONS &&
           result->data.cons.car->type == LISP_BOOL &&
           result->data.cons.car->data.boolean;
}

static bool rb_call_real_reader(lisp_env *env, const char *fn_name,
                                const char *text, const char *file,
                                lisp_value **result_out) {
    *result_out = NULL;
    if (!env || !fn_name) return false;
    if (!lisp_env_contains(env, fn_name, false)) return false;
    if (lisp_error_occurred()) return false;
    lisp_value *fn = lisp_env_lookup(env, fn_name);
    if (!lisp_is_callable(fn)) return false;
    lisp_value *text_v = lisp_string(text ? text : "");
    lisp_value *file_v = lisp_string(file ? file : "");
    lisp_value *args = lisp_cons(text_v, lisp_cons(file_v, lisp_nil()));
    lisp_release(&text_v);
    lisp_release(&file_v);
    lisp_gc_pause();
    lisp_retain(fn);
    lisp_value *result = lisp_apply(env, fn, args);
    lisp_release(&fn);
    lisp_release(&args);
    lisp_gc_resume();
    if (lisp_error_occurred()) {
        lisp_release(&result);
        return false;
    }
    *result_out = result;
    return true;
}

bool lisp_real_reader_available(lisp_env *env) {
    if (!env) return false;
    if (!lisp_env_contains(env, "v2r-read-all-result-named", false))
        return false;
    if (lisp_error_occurred()) return false;
    lisp_value *fn = lisp_env_lookup(env, "v2r-read-all-result-named");
    return lisp_is_callable(fn);
}

lisp_value *lisp_parse_all_source(lisp_env *env, const char *text,
                                  const char *file, lisp_value **spans_out) {
    if (spans_out) *spans_out = lisp_nil();
    if (!text) return lisp_nil();
    if (!lisp_real_reader_available(env)) {
        lisp_value *forms = lisp_read_all(text);
        if (!forms) return NULL;
        if (spans_out) {
            lisp_value *spans = lisp_source_forms(text);
            if (!spans) {
                lisp_release(&forms);
                return NULL;
            }
            *spans_out = spans;
        }
        return forms;
    }
    lisp_value *result = NULL;
    if (!rb_call_real_reader(env, "v2r-read-all-result-named",
                             text, file ? file : "", &result))
        return NULL;
    if (!rb_result_ok(result)) {
        rb_raise_reader_error(result);
        lisp_release(&result);
        return NULL;
    }
    lisp_value *nodes = rb_nth(result, 1);
    lisp_value *forms = lisp_nil();
    lisp_value *forms_tail = NULL;
    lisp_value *span_list = lisp_nil();
    lisp_value *span_tail = NULL;
    lisp_gc_pause();
    for (lisp_value *cur = nodes; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *node = cur->data.cons.car;
        lisp_value *value = rb_convert_node(node);
        if (lisp_error_occurred()) break;
        lisp_value *cell = lisp_cons(value, lisp_nil());
        lisp_release(&value);
        if (forms_tail) {
            lisp_release(&forms_tail->data.cons.cdr);
            forms_tail->data.cons.cdr = cell;
        } else {
            forms = cell;
        }
        forms_tail = cell;
        if (spans_out) {
            lisp_value *start_v = lisp_number(
                rb_int_field(rb_nth(node, 3), 0));
            lisp_value *end_v = lisp_number(
                rb_int_field(rb_nth(node, 4), 0));
            lisp_value *pair = lisp_cons(start_v, lisp_cons(end_v, lisp_nil()));
            lisp_release(&start_v);
            lisp_release(&end_v);
            lisp_value *span_cell = lisp_cons(pair, lisp_nil());
            lisp_release(&pair);
            if (span_tail) {
                lisp_release(&span_tail->data.cons.cdr);
                span_tail->data.cons.cdr = span_cell;
            } else {
                span_list = span_cell;
            }
            span_tail = span_cell;
        }
    }
    lisp_gc_resume();
    lisp_release(&result);
    if (lisp_error_occurred()) {
        lisp_release(&forms);
        lisp_release(&span_list);
        return NULL;
    }
    if (spans_out) *spans_out = span_list;
    return forms;
}

lisp_value *lisp_parse_one_source(lisp_env *env, const char *text,
                                  const char *file) {
    if (!text) return lisp_nil();
    if (!lisp_real_reader_available(env))
        return lisp_read(text);
    lisp_value *result = NULL;
    if (!rb_call_real_reader(env, "v2r-read-one-result-named",
                             text, file ? file : "", &result))
        return lisp_nil();
    if (!rb_result_ok(result)) {
        rb_raise_reader_error(result);
        lisp_release(&result);
        return lisp_nil();
    }
    lisp_value *node = rb_nth(result, 1);
    lisp_gc_pause();
    lisp_value *value = rb_convert_node(node);
    lisp_gc_resume();
    lisp_release(&result);
    return value;
}
