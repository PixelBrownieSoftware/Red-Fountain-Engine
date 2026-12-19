#include "lisp.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <limits.h>
#include <errno.h>

static lisp_value *builtin_add(lisp_env *env, lisp_value *args);
static lisp_value *builtin_sub(lisp_env *env, lisp_value *args);
static lisp_value *builtin_mul(lisp_env *env, lisp_value *args);
static lisp_value *builtin_div(lisp_env *env, lisp_value *args);
static lisp_value *builtin_eq(lisp_env *env, lisp_value *args);
static lisp_value *builtin_lt(lisp_env *env, lisp_value *args);
static lisp_value *builtin_gt(lisp_env *env, lisp_value *args);
static lisp_value *builtin_lte(lisp_env *env, lisp_value *args);
static lisp_value *builtin_gte(lisp_env *env, lisp_value *args);
static lisp_value *builtin_if(lisp_env *env, lisp_value *args);
static lisp_value *builtin_define(lisp_env *env, lisp_value *args);
static lisp_value *builtin_define_persistent(lisp_env *env, lisp_value *args);
static lisp_value *builtin_define_macro(lisp_env *env, lisp_value *args);
static lisp_value *builtin_define_syntax(lisp_env *env, lisp_value *args);
static lisp_value *builtin_define_module(lisp_env *env, lisp_value *args);
static lisp_value *builtin_lambda(lisp_env *env, lisp_value *args);
static lisp_value *builtin_quote(lisp_env *env, lisp_value *args);
static lisp_value *builtin_quasiquote(lisp_env *env, lisp_value *args);
static lisp_value *builtin_macroexpand(lisp_env *env, lisp_value *args);
static lisp_value *builtin_gensym(lisp_env *env, lisp_value *args);
static lisp_value *builtin_eval(lisp_env *env, lisp_value *args);
static lisp_value *builtin_eval_global(lisp_env *env, lisp_value *args);
static lisp_value *builtin_try_eval_global(lisp_env *env, lisp_value *args);
static lisp_value *builtin_read_data(lisp_env *env, lisp_value *args);
static lisp_value *builtin_apply(lisp_env *env, lisp_value *args);
static lisp_value *builtin_set(lisp_env *env, lisp_value *args);
static lisp_value *builtin_try_eval(lisp_env *env, lisp_value *args);
static lisp_value *builtin_load_string(lisp_env *env, lisp_value *args);
static lisp_value *builtin_load_string_global(lisp_env *env, lisp_value *args);
static lisp_value *builtin_read_all(lisp_env *env, lisp_value *args);
static lisp_value *builtin_bindings(lisp_env *env, lisp_value *args);
static lisp_value *builtin_macro_p(lisp_env *env, lisp_value *args);
static lisp_value *lisp_apply_impl(lisp_env *env, lisp_value *fn, lisp_value *args);
static lisp_value *builtin_special_form_p(lisp_env *env, lisp_value *args);
static lisp_value *builtin_special_forms(lisp_env *env, lisp_value *args);
static lisp_value *builtin_special_form_info(lisp_env *env, lisp_value *args);
static lisp_value *builtin_value_location(lisp_env *env, lisp_value *args);
static lisp_value *builtin_catch(lisp_env *env, lisp_value *args);
static lisp_value *builtin_catch_result(lisp_env *env, lisp_value *args);
static lisp_value *builtin_throw(lisp_env *env, lisp_value *args);
static lisp_value *builtin_syntax_alias(lisp_env *env, lisp_value *args);
static lisp_value *builtin_current_environment(lisp_env *env, lisp_value *args);
static lisp_value *builtin_values(lisp_env *env, lisp_value *args);
static lisp_value *builtin_call_with_values(lisp_env *env, lisp_value *args);
static lisp_value *builtin_list(lisp_env *env, lisp_value *args);
static lisp_value *builtin_car(lisp_env *env, lisp_value *args);
static lisp_value *builtin_cdr(lisp_env *env, lisp_value *args);
static lisp_value *builtin_cons(lisp_env *env, lisp_value *args);
static lisp_value *builtin_print(lisp_env *env, lisp_value *args);
static lisp_value *builtin_entity_create(lisp_env *env, lisp_value *args);
static lisp_value *builtin_entity_set(lisp_env *env, lisp_value *args);
static lisp_value *builtin_entity_get(lisp_env *env, lisp_value *args);

/* Phase 2a: Standard Library Functions */
static lisp_value *builtin_begin(lisp_env *env, lisp_value *args);
static lisp_value *builtin_cond(lisp_env *env, lisp_value *args);
static lisp_value *builtin_let(lisp_env *env, lisp_value *args);
static lisp_value *builtin_let_star(lisp_env *env, lisp_value *args);
static lisp_value *builtin_letrec(lisp_env *env, lisp_value *args);
static lisp_value *builtin_map(lisp_env *env, lisp_value *args);
static lisp_value *builtin_filter(lisp_env *env, lisp_value *args);
static lisp_value *builtin_length(lisp_env *env, lisp_value *args);
static lisp_value *builtin_reverse(lisp_env *env, lisp_value *args);
static lisp_value *builtin_append(lisp_env *env, lisp_value *args);
static lisp_value *builtin_and(lisp_env *env, lisp_value *args);
static lisp_value *builtin_or(lisp_env *env, lisp_value *args);
static lisp_value *builtin_not(lisp_env *env, lisp_value *args);
static lisp_value *builtin_null(lisp_env *env, lisp_value *args);
static lisp_value *builtin_pair(lisp_env *env, lisp_value *args);
static lisp_value *builtin_number_p(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_p(lisp_env *env, lisp_value *args);
static lisp_value *builtin_symbol_p(lisp_env *env, lisp_value *args);
static lisp_value *builtin_integer_p(lisp_env *env, lisp_value *args);
static lisp_value *builtin_callable_p(lisp_env *env, lisp_value *args);
static lisp_value *builtin_eq_p(lisp_env *env, lisp_value *args);
static lisp_value *builtin_equal_p(lisp_env *env, lisp_value *args);
static lisp_value *builtin_nth(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_append(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_split_lines(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_byte_length(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_byte_take(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_byte_drop(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_byte_code(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_byte_slice(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_to_number(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_to_symbol(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_utf8_pop(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_utf8_first_char(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_utf8_rest(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_utf8_codepoints(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_utf8_length(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_utf8_take(lisp_env *env, lisp_value *args);
static lisp_value *builtin_string_utf8_drop(lisp_env *env, lisp_value *args);
static lisp_value *builtin_write_data(lisp_env *env, lisp_value *args);
static lisp_value *builtin_source_forms(lisp_env *env, lisp_value *args);
static lisp_value *builtin_source_spans(lisp_env *env, lisp_value *args);
static lisp_value *builtin_error(lisp_env *env, lisp_value *args);

static int eval_depth;
#define LISP_MAX_EVAL_DEPTH 8192

static int list_length(lisp_value *list) {
    int count = 0;
    while (list && list->type == LISP_CONS) {
        if (count == INT_MAX) return -1;
        count++;
        list = list->data.cons.cdr;
    }
    return list && list->type == LISP_NIL ? count : -1;
}

typedef struct {
    const char *name;
    int min_args;
    int max_args;
} special_form_def;

static const special_form_def special_forms[] = {
    {"quote", 1, 1},
    {"quasiquote", 1, 1},
    {"set!", 2, 2},
    {"if", 2, 3},
    {"begin", 0, -1},
    {"define", 2, -1},
    {"define-persistent", 2, 2},
    {"define-macro", 2, -1},
    {"defmacro", 2, -1},
    {"define-syntax", 2, 2},
    {"define-module", 3, -1},
    {"lambda", 2, -1},
    {"let", 2, -1},
    {"let*", 2, -1},
    {"letrec", 2, -1},
    {"letrec*", 2, -1},
    {"cond", 0, -1},
    {"and", 0, -1},
    {"or", 0, -1},
    {NULL, 0, 0}
};

static const special_form_def *special_form_lookup(const char *name) {
    for (int i = 0; special_forms[i].name; i++) {
        if (strcmp(name, special_forms[i].name) == 0) return &special_forms[i];
    }
    return NULL;
}

static bool special_form_name(const char *name) {
    return special_form_lookup(name) != NULL;
}

static bool valid_param_name_add(const char *name, const char **names, int *count) {
    if (!name || strcmp(name, "&rest") == 0 || strcmp(name, "&optional") == 0)
        return false;
    for (int i = 0; i < *count; i++) {
        if (strcmp(names[i], name) == 0) return false;
    }
    if (*count >= 128) return false;
    names[(*count)++] = name;
    return true;
}

static bool valid_param_pattern(lisp_value *pattern, const char **names, int *count) {
    if (pattern->type == LISP_SYMBOL)
        return valid_param_name_add(pattern->data.symbol, names, count);
    if (pattern->type != LISP_CONS || list_length(pattern) <= 0) return false;
    for (lisp_value *p = pattern; p->type == LISP_CONS; p = p->data.cons.cdr) {
        if (!valid_param_pattern(p->data.cons.car, names, count)) return false;
    }
    return true;
}

static bool valid_params(lisp_value *params) {
    if (list_length(params) < 0) return false;
    const char *names[128];
    int count = 0;
    int section = 0;
    for (lisp_value *p = params; p->type == LISP_CONS; p = p->data.cons.cdr) {
        lisp_value *param = p->data.cons.car;
        if (param->type == LISP_SYMBOL &&
            strcmp(param->data.symbol, "&optional") == 0) {
            if (section != 0) return false;
            section = 1;
            continue;
        }
        if (param->type == LISP_SYMBOL &&
            strcmp(param->data.symbol, "&rest") == 0) {
            if (section == 2) return false;
            lisp_value *rest_tail = p->data.cons.cdr;
            if (rest_tail->type != LISP_CONS ||
                rest_tail->data.cons.cdr->type != LISP_NIL) return false;
            lisp_value *rest_name = rest_tail->data.cons.car;
            if (rest_name->type != LISP_SYMBOL) return false;
            return valid_param_name_add(rest_name->data.symbol, names, &count);
        }
        if (section == 0) {
            if (!valid_param_pattern(param, names, &count)) return false;
        } else if (section == 1) {
            if (param->type == LISP_SYMBOL) {
                if (!valid_param_name_add(param->data.symbol, names, &count))
                    return false;
            } else if (param->type == LISP_CONS && list_length(param) == 2 &&
                       param->data.cons.car->type == LISP_SYMBOL) {
                if (!valid_param_name_add(param->data.cons.car->data.symbol,
                                          names, &count)) return false;
            } else {
                return false;
            }
        }
    }
    return true;
}

static bool truthy(lisp_value *value) {
    return value->type != LISP_NIL &&
           !(value->type == LISP_BOOL && !value->data.boolean);
}

static bool parse_macro_form(lisp_value *args, lisp_value **name_out,
                             lisp_value **params_out, lisp_value **body_out) {
    if (args->type != LISP_CONS) return false;
    lisp_value *first = args->data.cons.car;
    if (first->type == LISP_CONS &&
        first->data.cons.car->type == LISP_SYMBOL &&
        valid_params(first->data.cons.cdr)) {
        lisp_value *body = args->data.cons.cdr;
        if (body->type != LISP_CONS) return false;
        if (name_out) *name_out = first->data.cons.car;
        if (params_out) *params_out = first->data.cons.cdr;
        if (body_out) *body_out = body;
        return true;
    }
    if (first->type == LISP_SYMBOL) {
        lisp_value *tail = args->data.cons.cdr;
        if (tail->type != LISP_CONS || !valid_params(tail->data.cons.car)) return false;
        lisp_value *body = tail->data.cons.cdr;
        if (body->type != LISP_CONS) return false;
        if (name_out) *name_out = first;
        if (params_out) *params_out = tail->data.cons.car;
        if (body_out) *body_out = body;
        return true;
    }
    return false;
}

static bool validate_special(const char *name, lisp_value *args) {
    int n = list_length(args);
    bool ok = n >= 0;
    if (strcmp(name, "quote") == 0) ok = n == 1;
    else if (strcmp(name, "quasiquote") == 0) ok = n == 1;
    else if (strcmp(name, "set!") == 0)
        ok = n == 2 && args->data.cons.car->type == LISP_SYMBOL;
    else if (strcmp(name, "if") == 0) ok = n == 2 || n == 3;
    else if (strcmp(name, "lambda") == 0)
        ok = n >= 2 && valid_params(args->data.cons.car);
    else if (strcmp(name, "define") == 0) {
        ok = n >= 2;
        if (ok) {
            lisp_value *target = args->data.cons.car;
            ok = (target->type == LISP_SYMBOL && n == 2) ||
                 (target->type == LISP_CONS && target->data.cons.car->type == LISP_SYMBOL &&
                  valid_params(target->data.cons.cdr));
        }
    } else if (strcmp(name, "define-persistent") == 0)
        ok = n == 2 && args->data.cons.car->type == LISP_SYMBOL;
    else if (strcmp(name, "define-macro") == 0 || strcmp(name, "defmacro") == 0)
        ok = parse_macro_form(args, NULL, NULL, NULL);
    else if (strcmp(name, "define-syntax") == 0)
        ok = n == 2 && args->data.cons.car->type == LISP_SYMBOL;
    else if (strcmp(name, "define-module") == 0) {
        ok = n >= 3 && args->data.cons.car->type == LISP_SYMBOL;
        if (ok) {
            lisp_value *exports = args->data.cons.cdr->data.cons.car;
            ok = exports->type == LISP_CONS &&
                 exports->data.cons.car->type == LISP_SYMBOL &&
                 strcmp(exports->data.cons.car->data.symbol, "export") == 0;
            for (lisp_value *p = exports->data.cons.cdr; ok && p->type == LISP_CONS;
                 p = p->data.cons.cdr) {
                lisp_value *entry = p->data.cons.car;
                if (entry->type == LISP_SYMBOL) continue;
                if (entry->type == LISP_CONS && list_length(entry) == 2 &&
                    entry->data.cons.car->type == LISP_SYMBOL &&
                    entry->data.cons.cdr->data.cons.car->type == LISP_SYMBOL) continue;
                ok = false;
            }
        }
    }
    else if (strcmp(name, "let") == 0 || strcmp(name, "let*") == 0 ||
             strcmp(name, "letrec") == 0 || strcmp(name, "letrec*") == 0) {
        ok = n >= 2 && list_length(args->data.cons.car) >= 0;
        if (ok) for (lisp_value *p = args->data.cons.car; p->type == LISP_CONS;
                     p = p->data.cons.cdr) {
            lisp_value *binding = p->data.cons.car;
            if (list_length(binding) != 2 || binding->data.cons.car->type != LISP_SYMBOL) {
                ok = false;
                break;
            }
        }
    } else if (strcmp(name, "cond") == 0) {
        if (ok) for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr) {
            lisp_value *clause = p->data.cons.car;
            int clause_len = list_length(clause);
            if (clause_len < 2 ||
                (clause->data.cons.car->type == LISP_SYMBOL &&
                 !strcmp(clause->data.cons.car->data.symbol, "else") &&
                 p->data.cons.cdr->type != LISP_NIL)) {
                ok = false;
                break;
            }
        }
    }
    if (!ok) {
        char message[160];
        snprintf(message, sizeof(message), "Invalid %s form", name);
        lisp_transaction_error(message);
    }
    return ok;
}

static bool validate_builtin(lisp_value *fn, lisp_value *args) {
    const char *name = fn->data.builtin.name;
#define IS(function) (fn->data.builtin.fn == (function))
    int n = list_length(args);
    bool ok = n >= 0;
    if (!ok) goto invalid;
    if (IS(builtin_car) || IS(builtin_cdr) || IS(builtin_length) ||
        IS(builtin_reverse) || IS(builtin_not) || IS(builtin_null) ||
        IS(builtin_pair) || IS(builtin_number_p) || IS(builtin_string_p) ||
        IS(builtin_symbol_p) || IS(builtin_integer_p) || IS(builtin_callable_p) ||
        IS(builtin_entity_create) || IS(builtin_error) ||
        IS(builtin_string_byte_length) || IS(builtin_string_utf8_pop) ||
        IS(builtin_string_utf8_first_char) || IS(builtin_string_utf8_rest) ||
        IS(builtin_string_utf8_codepoints) || IS(builtin_string_utf8_length) ||
        IS(builtin_string_split_lines) || IS(builtin_string_to_number) ||
        IS(builtin_string_to_symbol))
        ok = n == 1;
    else if (IS(builtin_cons) || IS(builtin_map) || IS(builtin_filter) ||
             IS(builtin_eq_p) || IS(builtin_equal_p) || IS(builtin_nth) ||
             IS(builtin_entity_get) || IS(builtin_string_byte_take) ||
             IS(builtin_string_byte_drop) || IS(builtin_string_utf8_take) ||
             IS(builtin_string_utf8_drop) || IS(builtin_string_byte_code))
        ok = n == 2;
    else if (IS(builtin_entity_set) || IS(builtin_string_byte_slice)) ok = n == 3;
    else if (IS(builtin_sub) || IS(builtin_div)) ok = n >= 1;
    else if (IS(builtin_lt) || IS(builtin_gt) || IS(builtin_lte) ||
             IS(builtin_gte) || IS(builtin_eq)) ok = n >= 2;
    else if (IS(builtin_macroexpand) || IS(builtin_eval) ||
             IS(builtin_eval_global) || IS(builtin_read_data) ||
             IS(builtin_try_eval) || IS(builtin_try_eval_global) ||
             IS(builtin_load_string) || IS(builtin_load_string_global) ||
             IS(builtin_read_all) || IS(builtin_macro_p) ||
             IS(builtin_special_form_p) || IS(builtin_special_form_info) ||
             IS(builtin_value_location)) ok = n == 1;
    else if (IS(builtin_syntax_alias)) ok = n == 2;
    else if (IS(builtin_current_environment)) ok = n == 0;
    else if (IS(builtin_gensym) || IS(builtin_bindings)) ok = n == 0 || n == 1;
    else if (IS(builtin_apply) || IS(builtin_call_with_values) ||
             IS(builtin_catch) || IS(builtin_catch_result) ||
             IS(builtin_throw)) ok = n == 2;
    else if (IS(builtin_special_forms)) ok = n == 0;
    else if (IS(builtin_values)) ok = n >= 0;
    if (!ok) goto invalid;
    lisp_value *first = n ? args->data.cons.car : NULL;
    lisp_value *second = n > 1 ? args->data.cons.cdr->data.cons.car : NULL;
    lisp_value *third = n > 2 ? args->data.cons.cdr->data.cons.cdr->data.cons.car : NULL;
    if (IS(builtin_add) || IS(builtin_sub) || IS(builtin_mul) ||
        IS(builtin_div) || IS(builtin_lt) || IS(builtin_gt) ||
        IS(builtin_lte) || IS(builtin_gte))
        for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr)
            if (p->data.cons.car->type != LISP_NUMBER) ok = false;
    if (IS(builtin_car) || IS(builtin_cdr))
        ok = first->type == LISP_CONS || first->type == LISP_NIL;
    if (IS(builtin_length) || IS(builtin_reverse)) ok = list_length(first) >= 0;
    if (IS(builtin_append))
        for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr)
            if (list_length(p->data.cons.car) < 0) ok = false;
    if (IS(builtin_string_append))
        for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr)
            if (p->data.cons.car->type != LISP_STRING) ok = false;
    if (IS(builtin_map) || IS(builtin_filter))
        ok = lisp_is_callable(first) && list_length(second) >= 0;
    if (IS(builtin_nth))
        ok = first->type == LISP_NUMBER && isfinite(first->data.number) &&
             first->data.number >= 0 && first->data.number <= INT_MAX &&
             floor(first->data.number) == first->data.number && list_length(second) >= 0;
    if (IS(builtin_string_byte_take) || IS(builtin_string_byte_drop) ||
        IS(builtin_string_byte_code))
        ok = first->type == LISP_STRING && second->type == LISP_NUMBER &&
             isfinite(second->data.number);
    if (IS(builtin_string_utf8_take) || IS(builtin_string_utf8_drop))
        ok = first->type == LISP_STRING && second->type == LISP_NUMBER &&
             isfinite(second->data.number) && second->data.number >= 0 &&
             floor(second->data.number) == second->data.number;
    if (IS(builtin_entity_create) || IS(builtin_error) ||
        IS(builtin_string_byte_length) || IS(builtin_string_utf8_pop) ||
        IS(builtin_string_utf8_first_char) || IS(builtin_string_utf8_rest) ||
        IS(builtin_string_utf8_codepoints) || IS(builtin_string_utf8_length) ||
        IS(builtin_string_split_lines) || IS(builtin_string_to_number) ||
        IS(builtin_string_to_symbol))
        ok = first->type == LISP_STRING;
    if (IS(builtin_entity_get) || IS(builtin_entity_set))
        ok = first->type == LISP_ENTITY && second->type == LISP_STRING;
    if (IS(builtin_string_byte_slice))
        ok = first->type == LISP_STRING && second->type == LISP_NUMBER &&
             third->type == LISP_NUMBER && isfinite(second->data.number) &&
             isfinite(third->data.number);
    if (IS(builtin_read_data) || IS(builtin_load_string) ||
        IS(builtin_load_string_global) || IS(builtin_read_all))
        ok = first->type == LISP_STRING;
    if (IS(builtin_special_form_info)) ok = first->type == LISP_SYMBOL;
    if (IS(builtin_gensym) && n == 1)
        ok = first->type == LISP_STRING || first->type == LISP_NIL;
    if (IS(builtin_apply))
        ok = lisp_is_callable(first) && list_length(second) >= 0;
    if (IS(builtin_call_with_values))
        ok = lisp_is_callable(first) && lisp_is_callable(second);
    if (IS(builtin_catch) || IS(builtin_catch_result))
        ok = lisp_is_callable(second);
    if (IS(builtin_syntax_alias))
        ok = first->type == LISP_ENTITY && second->type == LISP_SYMBOL;
invalid:
    if (!ok) {
        char message[160];
        snprintf(message, sizeof(message), "Invalid arguments to %s", name ? name : "builtin");
        lisp_transaction_error(message);
    }
    return ok;
#undef IS
}

/* Phase 2c: UI/Menu Functions (stubs for now) */
/* builtin_ui_show_menu and builtin_ui_get_input to be implemented */
/* static lisp_value *builtin_ui_show_menu(lisp_env *env, lisp_value *args); */
/* static lisp_value *builtin_ui_get_input(lisp_env *env, lisp_value *args); */

static lisp_value **list_to_array(lisp_value *list, int *out_len) {
    int len = 0;
    lisp_value *curr = list;
    while (curr->type == LISP_CONS) {
        len++;
        curr = curr->data.cons.cdr;
    }
    
    lisp_value **arr = malloc(sizeof(*arr) * (size_t)(len ? len : 1));
    if (!arr) {
        lisp_transaction_error("Out of memory evaluating arguments");
        return NULL;
    }
    curr = list;
    for (int i = 0; i < len; i++) {
        arr[i] = curr->data.cons.car;
        curr = curr->data.cons.cdr;
    }
    
    *out_len = len;
    return arr;
}

static lisp_value *builtin_add(lisp_env *env, lisp_value *args) {
    (void)env;
    double result = 0;
    
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    for (int i = 0; i < len; i++) {
        if (arr[i]->type == LISP_NUMBER) {
            result += arr[i]->data.number;
        }
    }
    
    free(arr);
    return lisp_number(result);
}

static lisp_value *builtin_sub(lisp_env *env, lisp_value *args) {
    (void)env;
    
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    if (len == 0) {
        free(arr);
        return lisp_number(0);
    }
    
    double result = arr[0]->type == LISP_NUMBER ? arr[0]->data.number : 0;
    if (len == 1) result = -result;
    for (int i = 1; i < len; i++) {
        if (arr[i]->type == LISP_NUMBER) {
            result -= arr[i]->data.number;
        }
    }
    
    free(arr);
    return lisp_number(result);
}

static lisp_value *builtin_mul(lisp_env *env, lisp_value *args) {
    (void)env;
    double result = 1;
    
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    for (int i = 0; i < len; i++) {
        if (arr[i]->type == LISP_NUMBER) {
            result *= arr[i]->data.number;
        }
    }
    
    free(arr);
    return lisp_number(result);
}

static lisp_value *builtin_div(lisp_env *env, lisp_value *args) {
    (void)env;
    
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    if (len == 0) {
        free(arr);
        return lisp_number(0);
    }
    
    double result = arr[0]->type == LISP_NUMBER ? arr[0]->data.number : 0;
    if (len == 1) {
        if (result == 0) {
            free(arr);
            lisp_transaction_error("Division by zero");
            return lisp_nil();
        }
        result = 1 / result;
    }
    for (int i = 1; i < len; i++) {
        if (arr[i]->type == LISP_NUMBER && arr[i]->data.number == 0) {
            free(arr);
            lisp_transaction_error("Division by zero");
            return lisp_nil();
        }
        if (arr[i]->type == LISP_NUMBER && arr[i]->data.number != 0) {
            result /= arr[i]->data.number;
        }
    }
    
    free(arr);
    return lisp_number(result);
}

static lisp_value *builtin_eq(lisp_env *env, lisp_value *args) {
    (void)env;
    
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    bool result = true;
    if (len > 0) {
        lisp_value *first = arr[0];
        for (int i = 1; i < len; i++) {
            lisp_value *curr = arr[i];
            if (first->type != curr->type) {
                result = false;
                break;
            }
            
            switch (first->type) {
                case LISP_NUMBER:
                    if (first->data.number != curr->data.number) result = false;
                    break;
                case LISP_BOOL:
                    if (first->data.boolean != curr->data.boolean) result = false;
                    break;
                case LISP_STRING:
                    if (strcmp(first->data.string, curr->data.string) != 0) result = false;
                    break;
                case LISP_SYMBOL:
                    if (strcmp(first->data.symbol, curr->data.symbol) != 0) result = false;
                    break;
                default:
                    result = false;
            }
            
            if (!result) break;
        }
    }
    
    free(arr);
    return lisp_bool(result);
}

static lisp_value *builtin_lt(lisp_env *env, lisp_value *args) {
    (void)env;
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    bool result = true;
    for (int i = 1; i < len; i++) {
        double a = arr[i-1]->type == LISP_NUMBER ? arr[i-1]->data.number : 0;
        double b = arr[i]->type == LISP_NUMBER ? arr[i]->data.number : 0;
        if (!(a < b)) {
            result = false;
            break;
        }
    }
    
    free(arr);
    return lisp_bool(result);
}

static lisp_value *builtin_gt(lisp_env *env, lisp_value *args) {
    (void)env;
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    bool result = true;
    for (int i = 1; i < len; i++) {
        double a = arr[i-1]->type == LISP_NUMBER ? arr[i-1]->data.number : 0;
        double b = arr[i]->type == LISP_NUMBER ? arr[i]->data.number : 0;
        if (!(a > b)) {
            result = false;
            break;
        }
    }
    
    free(arr);
    return lisp_bool(result);
}

static lisp_value *builtin_lte(lisp_env *env, lisp_value *args) {
    (void)env;
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    bool result = true;
    for (int i = 1; i < len; i++) {
        double a = arr[i-1]->type == LISP_NUMBER ? arr[i-1]->data.number : 0;
        double b = arr[i]->type == LISP_NUMBER ? arr[i]->data.number : 0;
        if (!(a <= b)) {
            result = false;
            break;
        }
    }
    
    free(arr);
    return lisp_bool(result);
}

static lisp_value *builtin_gte(lisp_env *env, lisp_value *args) {
    (void)env;
    int len;
    lisp_value **arr = list_to_array(args, &len);
    if (!arr) return lisp_nil();
    
    bool result = true;
    for (int i = 1; i < len; i++) {
        double a = arr[i-1]->type == LISP_NUMBER ? arr[i-1]->data.number : 0;
        double b = arr[i]->type == LISP_NUMBER ? arr[i]->data.number : 0;
        if (!(a >= b)) {
            result = false;
            break;
        }
    }
    
    free(arr);
    return lisp_bool(result);
}

static lisp_value *builtin_quote(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type == LISP_CONS) {
        return lisp_retain(args->data.cons.car);
    }
    return lisp_nil();
}

static lisp_value *qq_eval(lisp_env *env, lisp_value *value, int depth);

static lisp_value *qq_wrap(lisp_value *head, lisp_value *argument) {
    lisp_value *tail = lisp_cons(argument, lisp_nil());
    lisp_value *result = lisp_cons(head, tail);
    lisp_release(&tail);
    return result;
}

static lisp_value *qq_append_copy(lisp_value *left, lisp_value *right) {
    if (left->type == LISP_NIL) return lisp_retain(right);
    if (left->type != LISP_CONS) {
        lisp_transaction_error("unquote-splicing expects a proper list");
        return lisp_nil();
    }
    lisp_value *tail = qq_append_copy(left->data.cons.cdr, right);
    if (lisp_error_occurred()) {
        lisp_release(&tail);
        return lisp_nil();
    }
    lisp_value *result = lisp_cons(left->data.cons.car, tail);
    lisp_release(&tail);
    return result;
}

static lisp_value *qq_eval_list(lisp_env *env, lisp_value *list, int depth) {
    if (list->type != LISP_CONS) return qq_eval(env, list, depth);
    lisp_value *element = list->data.cons.car;
    if (depth == 1 && element->type == LISP_CONS &&
        element->data.cons.car->type == LISP_SYMBOL &&
        strcmp(element->data.cons.car->data.symbol, "unquote-splicing") == 0) {
        lisp_value *argument = element->data.cons.cdr;
        if (list_length(argument) != 1) {
            lisp_transaction_error("unquote-splicing expects one expression");
            return lisp_nil();
        }
        lisp_value *spliced = lisp_eval(env, argument->data.cons.car);
        if (lisp_error_occurred()) {
            lisp_release(&spliced);
            return lisp_nil();
        }
        if (list_length(spliced) < 0) {
            lisp_release(&spliced);
            lisp_transaction_error("unquote-splicing expects a proper list");
            return lisp_nil();
        }
        lisp_value *tail = qq_eval_list(env, list->data.cons.cdr, depth);
        if (lisp_error_occurred()) {
            lisp_release(&spliced);
            lisp_release(&tail);
            return lisp_nil();
        }
        lisp_value *result = qq_append_copy(spliced, tail);
        lisp_release(&spliced);
        lisp_release(&tail);
        return result;
    }
    lisp_value *head = qq_eval(env, element, depth);
    if (lisp_error_occurred()) {
        lisp_release(&head);
        return lisp_nil();
    }
    lisp_value *tail = qq_eval_list(env, list->data.cons.cdr, depth);
    if (lisp_error_occurred()) {
        lisp_release(&head);
        lisp_release(&tail);
        return lisp_nil();
    }
    lisp_value *result = lisp_cons(head, tail);
    lisp_release(&head);
    lisp_release(&tail);
    return result;
}

static lisp_value *qq_eval(lisp_env *env, lisp_value *value, int depth) {
    if (value->type != LISP_CONS) return lisp_retain(value);
    lisp_value *head = value->data.cons.car;
    if (head->type == LISP_SYMBOL) {
        const char *name = head->data.symbol;
        if (strcmp(name, "unquote") == 0 || strcmp(name, "unquote-splicing") == 0) {
            lisp_value *argument = value->data.cons.cdr;
            if (list_length(argument) != 1) {
                lisp_transaction_error("unquote expects one expression");
                return lisp_nil();
            }
            if (depth == 1) {
                if (strcmp(name, "unquote-splicing") == 0) {
                    lisp_transaction_error("unquote-splicing expects a list context");
                    return lisp_nil();
                }
                return lisp_eval(env, argument->data.cons.car);
            }
            lisp_value *inner = qq_eval(env, argument->data.cons.car, depth - 1);
            if (lisp_error_occurred()) {
                lisp_release(&inner);
                return lisp_nil();
            }
            lisp_value *result = qq_wrap(head, inner);
            lisp_release(&inner);
            return result;
        }
        if (strcmp(name, "quasiquote") == 0) {
            lisp_value *argument = value->data.cons.cdr;
            if (list_length(argument) != 1) {
                lisp_transaction_error("quasiquote expects one expression");
                return lisp_nil();
            }
            lisp_value *inner = qq_eval(env, argument->data.cons.car, depth + 1);
            if (lisp_error_occurred()) {
                lisp_release(&inner);
                return lisp_nil();
            }
            lisp_value *result = qq_wrap(head, inner);
            lisp_release(&inner);
            return result;
        }
    }
    return qq_eval_list(env, value, depth);
}

static lisp_value *builtin_quasiquote(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("quasiquote expects one expression");
        return lisp_nil();
    }
    return qq_eval(env, args->data.cons.car, 1);
}

static lisp_value *builtin_list(lisp_env *env, lisp_value *args) {
    (void)env;
    return lisp_retain(args);
}

static lisp_value *builtin_car(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type == LISP_CONS && args->data.cons.car->type == LISP_CONS) {
        return lisp_retain(args->data.cons.car->data.cons.car);
    }
    return lisp_nil();
}

static lisp_value *builtin_cdr(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type == LISP_CONS && args->data.cons.car->type == LISP_CONS) {
        return lisp_retain(args->data.cons.car->data.cons.cdr);
    }
    return lisp_nil();
}

static lisp_value *builtin_cons(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        return lisp_nil();
    }
    
    lisp_value *car = args->data.cons.car;
    lisp_value *cdr = args->data.cons.cdr->data.cons.car;
    
    return lisp_cons(car, cdr);
}

static lisp_value *builtin_print(lisp_env *env, lisp_value *args) {
    (void)env;
    
    lisp_value *curr = args;
    while (curr->type == LISP_CONS) {
        const char *text = lisp_write(curr->data.cons.car);
        if (lisp_error_occurred()) return lisp_nil();
        printf("%s", text);
        curr = curr->data.cons.cdr;
        if (curr->type == LISP_CONS) {
            printf(" ");
        }
    }
    printf("\n");
    
    return lisp_nil();
}

static lisp_value *builtin_entity_create(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING) {
        return lisp_nil();
    }
    
    lisp_entity *entity = lisp_entity_create(args->data.cons.car->data.string);
    lisp_value *value = lisp_entity_value(entity);
    lisp_entity_release(&entity);
    return value;
}

static lisp_value *builtin_entity_set(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS) {
        lisp_transaction_error("entity-set requires an entity, key and value");
        return lisp_nil();
    }
    lisp_value *entity_val = args->data.cons.car;
    if (entity_val->type != LISP_ENTITY) {
        lisp_transaction_error("entity-set requires an entity");
        return lisp_nil();
    }
    
    if (args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("entity-set requires a key");
        return lisp_nil();
    }
    lisp_value *key_val = args->data.cons.cdr->data.cons.car;
    if (key_val->type != LISP_STRING) {
        lisp_transaction_error("entity-set key must be a string");
        return lisp_nil();
    }
    
    if (args->data.cons.cdr->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("entity-set requires a value");
        return lisp_nil();
    }
    lisp_value *value_val = args->data.cons.cdr->data.cons.cdr->data.cons.car;
    
    lisp_entity_set(entity_val->data.entity, key_val->data.string, value_val);
    
    return lisp_retain(entity_val);
}

static lisp_value *builtin_entity_get(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_ENTITY) {
        return lisp_nil();
    }
    
    lisp_entity *entity = args->data.cons.car->data.entity;
    
    if (args->data.cons.cdr->type != LISP_CONS || args->data.cons.cdr->data.cons.car->type != LISP_STRING) {
        return lisp_nil();
    }
    
    const char *key = args->data.cons.cdr->data.cons.car->data.string;
    
    return lisp_retain(lisp_entity_get(entity, key));
}

/* ===== Phase 2a: Standard Library Functions ===== */

static lisp_value *eval_sequence(lisp_env *env, lisp_value *forms) {
    lisp_value *result = lisp_nil();
    lisp_value *curr = forms;
    while (curr->type == LISP_CONS) {
        if (result->type != LISP_NIL) lisp_release(&result);
        result = lisp_eval(env, curr->data.cons.car);
        curr = curr->data.cons.cdr;
        if (lisp_error_occurred()) break;
    }
    return result;
}

static lisp_value *builtin_begin(lisp_env *env, lisp_value *args) {
    return eval_sequence(env, args);
}

static lisp_value *builtin_cond(lisp_env *env, lisp_value *args) {
    lisp_value *curr = args;
    
    while (curr->type == LISP_CONS) {
        lisp_value *clause = curr->data.cons.car;
        
        if (clause->type != LISP_CONS) {
            curr = curr->data.cons.cdr;
            continue;
        }
        
        lisp_value *test = clause->data.cons.car;
        lisp_value *condition = test->type == LISP_SYMBOL && !strcmp(test->data.symbol, "else")
                                    ? lisp_bool(true) : lisp_eval(env, test);
        bool is_true = condition->type != LISP_NIL && 
                      !(condition->type == LISP_BOOL && !condition->data.boolean);
        lisp_release(&condition);
        
        if (is_true) {
            return eval_sequence(env, clause->data.cons.cdr);
        }
        
        curr = curr->data.cons.cdr;
    }
    
    return lisp_nil();
}

static lisp_env *create_let_env(lisp_env *env, lisp_value *bindings, bool sequential) {
    lisp_env *let_env = lisp_env_create(env);
    if (!let_env) return NULL;
    for (lisp_value *p = bindings; p->type == LISP_CONS; p = p->data.cons.cdr) {
        lisp_value *binding = p->data.cons.car;
        if (binding->type == LISP_CONS && binding->data.cons.car->type == LISP_SYMBOL &&
            binding->data.cons.cdr->type == LISP_CONS) {
            lisp_value *value = lisp_eval(sequential ? let_env : env,
                                         binding->data.cons.cdr->data.cons.car);
            if (!lisp_error_occurred())
                lisp_env_define(let_env, binding->data.cons.car->data.symbol, value);
            lisp_release(&value);
            if (lisp_error_occurred()) break;
        }
    }
    if (lisp_error_occurred()) {
        lisp_env_release(&let_env);
        return NULL;
    }
    return let_env;
}

static lisp_env *create_letrec_env(lisp_env *env, lisp_value *bindings) {
    lisp_env *let_env = lisp_env_create(env);
    if (!let_env) return NULL;
    for (lisp_value *p = bindings; p->type == LISP_CONS; p = p->data.cons.cdr) {
        lisp_value *binding = p->data.cons.car;
        if (binding->type == LISP_CONS && binding->data.cons.car->type == LISP_SYMBOL)
            lisp_env_define(let_env, binding->data.cons.car->data.symbol, lisp_nil());
    }
    for (lisp_value *p = bindings; p->type == LISP_CONS; p = p->data.cons.cdr) {
        lisp_value *binding = p->data.cons.car;
        if (binding->type == LISP_CONS && binding->data.cons.car->type == LISP_SYMBOL &&
            binding->data.cons.cdr->type == LISP_CONS) {
            lisp_value *value = lisp_eval(let_env, binding->data.cons.cdr->data.cons.car);
            if (!lisp_error_occurred())
                lisp_env_define(let_env, binding->data.cons.car->data.symbol, value);
            lisp_release(&value);
            if (lisp_error_occurred()) break;
        }
    }
    if (lisp_error_occurred()) {
        lisp_env_release(&let_env);
        return NULL;
    }
    return let_env;
}

static lisp_value *builtin_let_impl(lisp_env *env, lisp_value *args, bool sequential) {
    if (args->type != LISP_CONS) return lisp_nil();
    lisp_value *bindings = args->data.cons.car;
    if (bindings->type != LISP_CONS && bindings->type != LISP_NIL) return lisp_nil();
    lisp_env *let_env = create_let_env(env, bindings, sequential);
    if (!let_env) return lisp_nil();
    lisp_value *body = eval_sequence(let_env, args->data.cons.cdr);
    lisp_env_release(&let_env);
    return body;
}

static lisp_value *builtin_let(lisp_env *env, lisp_value *args) {
    return builtin_let_impl(env, args, false);
}

static lisp_value *builtin_let_star(lisp_env *env, lisp_value *args) {
    return builtin_let_impl(env, args, true);
}

static lisp_value *builtin_letrec(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS) return lisp_nil();
    lisp_value *bindings = args->data.cons.car;
    if (bindings->type != LISP_CONS && bindings->type != LISP_NIL) return lisp_nil();
    lisp_env *let_env = create_letrec_env(env, bindings);
    if (!let_env) return lisp_nil();
    lisp_value *body = eval_sequence(let_env, args->data.cons.cdr);
    lisp_env_release(&let_env);
    return body;
}

static lisp_value *builtin_map(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS) return lisp_nil();
    
    lisp_value *fn_val = args->data.cons.car;
    if (args->data.cons.cdr->type != LISP_CONS) return lisp_nil();
    
    lisp_value *list = args->data.cons.cdr->data.cons.car;
    
    if (list->type == LISP_NIL) return lisp_nil();
    if (list->type != LISP_CONS) return lisp_nil();
    
    lisp_value *result_tail = NULL;
    lisp_value *result_head = NULL;
    
    lisp_value *curr = list;
    while (curr->type == LISP_CONS) {
        lisp_value *fn_args = lisp_cons(curr->data.cons.car, lisp_nil());
        lisp_value *mapped = lisp_apply(env, fn_val, fn_args);
        if (lisp_error_occurred()) {
            lisp_release(&fn_args);
            lisp_release(&mapped);
            lisp_release(&result_head);
            return lisp_nil();
        }
        
        if (result_head == NULL) {
            result_head = lisp_cons(mapped, lisp_nil());
            result_tail = result_head;
        } else {
            lisp_value *new_tail = lisp_cons(mapped, lisp_nil());
            result_tail->data.cons.cdr = new_tail;
            result_tail = new_tail;
        }
        
        lisp_release(&fn_args);
        lisp_release(&mapped);
        
        curr = curr->data.cons.cdr;
    }
    
    return result_head ? result_head : lisp_nil();
}

static lisp_value *builtin_filter(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS) return lisp_nil();
    
    lisp_value *predicate = args->data.cons.car;
    if (args->data.cons.cdr->type != LISP_CONS) return lisp_nil();
    
    lisp_value *list = args->data.cons.cdr->data.cons.car;
    
    if (list->type == LISP_NIL) return lisp_nil();
    if (list->type != LISP_CONS) return lisp_nil();
    
    lisp_value *result_tail = NULL;
    lisp_value *result_head = NULL;
    
    lisp_value *curr = list;
    while (curr->type == LISP_CONS) {
        lisp_value *pred_args = lisp_cons(curr->data.cons.car, lisp_nil());
        lisp_value *pred_result = lisp_apply(env, predicate, pred_args);
        if (lisp_error_occurred()) {
            lisp_release(&pred_args);
            lisp_release(&pred_result);
            lisp_release(&result_head);
            return lisp_nil();
        }
        
        bool keep = pred_result->type != LISP_NIL && 
                   !(pred_result->type == LISP_BOOL && !pred_result->data.boolean);
        
        if (keep) {
            if (result_head == NULL) {
                result_head = lisp_cons(curr->data.cons.car, lisp_nil());
                result_tail = result_head;
            } else {
                lisp_value *new_tail = lisp_cons(curr->data.cons.car, lisp_nil());
                result_tail->data.cons.cdr = new_tail;
                result_tail = new_tail;
            }
        }
        
        lisp_release(&pred_args);
        lisp_release(&pred_result);
        
        curr = curr->data.cons.cdr;
    }
    
    return result_head ? result_head : lisp_nil();
}

static lisp_value *builtin_length(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS) return lisp_number(0);
    
    lisp_value *list = args->data.cons.car;
    int len = 0;
    
    lisp_value *curr = list;
    while (curr->type == LISP_CONS) {
        len++;
        curr = curr->data.cons.cdr;
    }
    
    return lisp_number(len);
}

static lisp_value *builtin_reverse(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS) return lisp_nil();
    
    lisp_value *list = args->data.cons.car;
    if (list->type == LISP_NIL) return lisp_nil();
    if (list->type != LISP_CONS) return lisp_retain(list);
    
    int len = 0;
    lisp_value *curr = list;
    while (curr->type == LISP_CONS) {
        len++;
        curr = curr->data.cons.cdr;
    }
    
    if (len == 0) return lisp_nil();
    
    lisp_value **items = (lisp_value **)malloc(sizeof(lisp_value *) * len);
    if (!items) {
        lisp_transaction_error("Out of memory reversing a list");
        return lisp_nil();
    }
    curr = list;
    for (int i = 0; i < len; i++) {
        items[i] = curr->data.cons.car;
        curr = curr->data.cons.cdr;
    }
    
    /* Build reversed list by cons-ing items from FIRST to LAST */
    lisp_value *result = lisp_nil();
    for (int i = 0; i < len; i++) {
        lisp_value *next = lisp_cons(items[i], result);
        lisp_release(&result);
        result = next;
    }
    
    free(items);
    return result;
}

static lisp_value *builtin_append(lisp_env *env, lisp_value *args) {
    (void)env;
    int arg_count = list_length(args);
    if (arg_count <= 0) return lisp_nil();
    if (arg_count == 1) return lisp_retain(args->data.cons.car);

    /* Standard append copies every list except the last argument. Build the
       copied prefix in one pass instead of rebuilding the growing result per
       argument (which made accumulator patterns quadratic). */
    int total = 0;
    lisp_value *cursor = args;
    for (int i = 0; i < arg_count - 1; i++) {
        int len = list_length(cursor->data.cons.car);
        if (len < 0) len = 0;
        if (total > INT_MAX - len) {
            lisp_transaction_error("Too many elements in append");
            return lisp_nil();
        }
        total += len;
        cursor = cursor->data.cons.cdr;
    }
    lisp_value *last = cursor->data.cons.car;
    if (total == 0) return lisp_retain(last);

    lisp_value **items = (lisp_value **)malloc(sizeof(lisp_value *) * (size_t)total);
    if (!items) {
        lisp_transaction_error("Out of memory appending lists");
        return lisp_nil();
    }
    int at = 0;
    cursor = args;
    for (int i = 0; i < arg_count - 1; i++) {
        lisp_value *list = cursor->data.cons.car;
        while (list->type == LISP_CONS) {
            items[at++] = list->data.cons.car;
            list = list->data.cons.cdr;
        }
        cursor = cursor->data.cons.cdr;
    }

    lisp_value *result = lisp_retain(last);
    for (int i = total - 1; i >= 0; i--) {
        lisp_value *next = lisp_cons(items[i], result);
        lisp_release(&result);
        result = next;
    }
    free(items);
    return result;
}

static lisp_value *builtin_and(lisp_env *env, lisp_value *args) {
    (void)env;
    lisp_value *curr = args;
    lisp_value *last_val = lisp_bool(true);
    while (curr->type == LISP_CONS) {
        lisp_release(&last_val);
        last_val = lisp_retain(curr->data.cons.car);
        if (!truthy(last_val)) return last_val;
        curr = curr->data.cons.cdr;
    }
    return last_val;
}

static lisp_value *builtin_or(lisp_env *env, lisp_value *args) {
    (void)env;
    lisp_value *curr = args;
    while (curr->type == LISP_CONS) {
        if (truthy(curr->data.cons.car)) return lisp_retain(curr->data.cons.car);
        curr = curr->data.cons.cdr;
    }
    return lisp_bool(false);
}

static lisp_value *builtin_not(lisp_env *env, lisp_value *args) {
    (void)env;
    return lisp_bool(!truthy(args->data.cons.car));
}

static lisp_value *builtin_null(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS) return lisp_bool(true);
    
    lisp_value *val = args->data.cons.car;
    return lisp_bool(val->type == LISP_NIL);
}

static lisp_value *builtin_pair(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS) return lisp_bool(false);
    
    lisp_value *val = args->data.cons.car;
    return lisp_bool(val->type == LISP_CONS);
}

static lisp_value *builtin_number_p(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS) return lisp_bool(false);
    
    lisp_value *val = args->data.cons.car;
    return lisp_bool(val->type == LISP_NUMBER);
}

static lisp_value *builtin_string_p(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS) return lisp_bool(false);
    
    lisp_value *val = args->data.cons.car;
    return lisp_bool(val->type == LISP_STRING);
}

static lisp_value *builtin_symbol_p(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS) return lisp_bool(false);
    
    lisp_value *val = args->data.cons.car;
    return lisp_bool(val->type == LISP_SYMBOL);
}

static lisp_value *builtin_integer_p(lisp_env *env, lisp_value *args) {
    (void)env;
    lisp_value *value = args->data.cons.car;
    return lisp_bool(value->type == LISP_NUMBER && isfinite(value->data.number) &&
                     floor(value->data.number) == value->data.number);
}

static lisp_value *builtin_callable_p(lisp_env *env, lisp_value *args) {
    (void)env;
    return lisp_bool(lisp_is_callable(args->data.cons.car));
}

static lisp_value *builtin_eq_p(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        return lisp_bool(false);
    }
    
    lisp_value *a = args->data.cons.car;
    lisp_value *b = args->data.cons.cdr->data.cons.car;
    
    return lisp_bool(a == b);
}

static lisp_value *builtin_equal_p(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        return lisp_bool(false);
    }
    
    lisp_value *a = args->data.cons.car;
    lisp_value *b = args->data.cons.cdr->data.cons.car;
    
    if (a->type != b->type) return lisp_bool(false);
    
    switch (a->type) {
        case LISP_NIL:
            return lisp_bool(true);
        case LISP_BOOL:
            return lisp_bool(a->data.boolean == b->data.boolean);
        case LISP_NUMBER:
            return lisp_bool(a->data.number == b->data.number);
        case LISP_STRING:
            return lisp_bool(strcmp(a->data.string, b->data.string) == 0);
        case LISP_SYMBOL:
            return lisp_bool(strcmp(a->data.symbol, b->data.symbol) == 0);
        case LISP_CONS: {
            /* Recursively compare list elements */
            lisp_value *curr_a = a;
            lisp_value *curr_b = b;
            
            while (curr_a->type == LISP_CONS && curr_b->type == LISP_CONS) {
                /* Recursively check car elements */
                lisp_value *tail = lisp_cons(curr_b->data.cons.car, lisp_nil());
                lisp_value *car_args = lisp_cons(curr_a->data.cons.car, tail);
                lisp_release(&tail);
                lisp_value *car_equal = builtin_equal_p(env, car_args);
                bool cars_equal = car_equal->type == LISP_BOOL && car_equal->data.boolean;
                lisp_release(&car_args);
                lisp_release(&car_equal);
                
                if (!cars_equal) return lisp_bool(false);
                
                curr_a = curr_a->data.cons.cdr;
                curr_b = curr_b->data.cons.cdr;
            }
            
            /* Check if both ended at nil */
            return lisp_bool(curr_a->type == LISP_NIL && curr_b->type == LISP_NIL);
        }
        default:
            return lisp_bool(false);
    }
}

static lisp_value *builtin_nth(lisp_env *env, lisp_value *args) {
    (void)env;
    
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER) {
        return lisp_nil();
    }
    
    int index = (int)args->data.cons.car->data.number;
    
    if (args->data.cons.cdr->type != LISP_CONS) return lisp_nil();
    
    lisp_value *list = args->data.cons.cdr->data.cons.car;
    if (list->type != LISP_CONS) return lisp_nil();
    
    lisp_value *curr = list;
    for (int i = 0; i < index && curr->type == LISP_CONS; i++) {
        curr = curr->data.cons.cdr;
    }
    
    if (curr->type == LISP_CONS) {
        return lisp_retain(curr->data.cons.car);
    }
    
    return lisp_nil();
}

static lisp_value *builtin_if(lisp_env *env, lisp_value *args);

static lisp_value *special_boolean(lisp_env *env, lisp_value *args, bool is_and) {
    lisp_value *result = lisp_bool(is_and);
    for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr) {
        lisp_release(&result);
        result = lisp_eval(env, p->data.cons.car);
        if (lisp_error_occurred() || truthy(result) != is_and) break;
    }
    return result;
}

static lisp_value *lisp_eval_impl(lisp_env *env, lisp_value *expr) {
    if (lisp_error_occurred() || lisp_transaction_failed()) return lisp_nil();
    if (!expr) {
        lisp_transaction_error("Cannot evaluate a null expression");
        return lisp_nil();
    }
    if (expr->line > 0) lisp_error_set_position(expr->line, expr->column);
    
    switch (expr->type) {
        case LISP_NIL:
        case LISP_BOOL:
        case LISP_NUMBER:
        case LISP_STRING:
            return lisp_retain(expr);
            
        case LISP_SYMBOL: {
            if (!lisp_env_contains(env, expr->data.symbol, false)) {
                if (lisp_error_occurred()) return lisp_nil();
                char message[320];
                snprintf(message, sizeof(message), "Undefined symbol: %s", expr->data.symbol);
                lisp_transaction_error(message);
            }
            lisp_value *val = lisp_env_lookup(env, expr->data.symbol);
            return lisp_retain(val);
        }
        
        case LISP_CONS: {
            lisp_value *fn_expr = expr->data.cons.car;
            lisp_value *args_expr = expr->data.cons.cdr;
            
            if (fn_expr->type == LISP_SYMBOL) {
                const char *name = fn_expr->data.symbol;
                bool special = special_form_name(name);
                if (special && !validate_special(name, args_expr)) return lisp_nil();
                if (!strcmp(name, "and")) return special_boolean(env, args_expr, true);
                if (!strcmp(name, "or")) return special_boolean(env, args_expr, false);
                if (strcmp(name, "define") == 0) {
                    return builtin_define(env, args_expr);
                } else if (strcmp(name, "define-persistent") == 0) {
                    return builtin_define_persistent(env, args_expr);
                } else if (strcmp(name, "define-macro") == 0 ||
                           strcmp(name, "defmacro") == 0) {
                    return builtin_define_macro(env, args_expr);
                } else if (strcmp(name, "define-syntax") == 0) {
                    return builtin_define_syntax(env, args_expr);
                } else if (strcmp(name, "define-module") == 0) {
                    return builtin_define_module(env, args_expr);
                } else if (strcmp(name, "set!") == 0) {
                    return builtin_set(env, args_expr);
                } else if (strcmp(name, "if") == 0) {
                    return builtin_if(env, args_expr);
                } else if (strcmp(name, "lambda") == 0) {
                    return builtin_lambda(env, args_expr);
                } else if (strcmp(name, "quote") == 0) {
                    return builtin_quote(env, args_expr);
                } else if (strcmp(name, "quasiquote") == 0) {
                    return builtin_quasiquote(env, args_expr);
                } else if (strcmp(name, "let") == 0) {
                    return builtin_let(env, args_expr);
                } else if (strcmp(name, "let*") == 0) {
                    return builtin_let_star(env, args_expr);
                } else if (strcmp(name, "letrec") == 0 ||
                           strcmp(name, "letrec*") == 0) {
                    return builtin_letrec(env, args_expr);
                } else if (strcmp(name, "cond") == 0) {
                    return builtin_cond(env, args_expr);
                } else if (strcmp(name, "begin") == 0) {
                    return builtin_begin(env, args_expr);
                }
                if (!special) {
                    lisp_value *macro = lisp_env_lookup(env, name);
                    if (!lisp_error_occurred() && lisp_is_macro(macro)) {
                        lisp_value *expanded = lisp_apply(env, macro, args_expr);
                        if (lisp_error_occurred()) {
                            lisp_release(&expanded);
                            return lisp_nil();
                        }
                        lisp_value *result = lisp_eval(env, expanded);
                        lisp_release(&expanded);
                        return result;
                    }
                }
            }
            if (list_length(args_expr) < 0) {
                lisp_transaction_error("Function arguments must be a proper list");
                return lisp_nil();
            }
            lisp_value *fn = lisp_eval(env, fn_expr);
            if (lisp_error_occurred()) {
                lisp_release(&fn);
                return lisp_nil();
            }
            if (!lisp_is_callable(fn)) {
                lisp_release(&fn);
                lisp_transaction_error("Attempted to call a non-function");
                return lisp_nil();
            }
            lisp_value *args = lisp_nil();
            
            lisp_value *curr = args_expr;
            lisp_value *arg_tail = NULL;
            
            while (curr->type == LISP_CONS) {
                lisp_value *arg_val = lisp_eval(env, curr->data.cons.car);
                lisp_value *arg_cell = lisp_cons(arg_val, lisp_nil());
                
                if (args->type == LISP_NIL) {
                    args = arg_cell;
                    arg_tail = arg_cell;
                } else {
                    lisp_release(&arg_tail->data.cons.cdr);
                    arg_tail->data.cons.cdr = arg_cell;
                    arg_tail = arg_cell;
                }
                
                lisp_release(&arg_val);
                curr = curr->data.cons.cdr;
                if (lisp_error_occurred()) break;
            }
            
            if (expr->line > 0) lisp_error_set_position(expr->line, expr->column);
            lisp_value *result = lisp_apply(env, fn, args);
            lisp_release(&fn);
            lisp_release(&args);
            
            return result;
        }
        
        default:
            return lisp_retain(expr);
    }
}

lisp_value *lisp_eval(lisp_env *env, lisp_value *expr) {
    if (eval_depth >= LISP_MAX_EVAL_DEPTH) {
        lisp_transaction_error("Recursion limit exceeded");
        return lisp_nil();
    }
    lisp_gc_pause();
    if (eval_depth == 0 && !lisp_transaction_failed()) lisp_clear_error();
    eval_depth++;
    lisp_value *result = lisp_eval_impl(env, expr);
    eval_depth--;
    if (eval_depth == 0 && lisp_condition_active()) {
        lisp_transaction_error_at("condition", "Uncaught thrown condition",
                                  NULL, 0, 0);
    }
    if (lisp_error_occurred()) {
        lisp_release(&result);
        lisp_gc_resume();
        return lisp_nil();
    }
    lisp_gc_resume();
    return result;
}

static lisp_value *builtin_define(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("Invalid define form");
        return lisp_nil();
    }
    
    lisp_value *name_expr = args->data.cons.car;
    if (name_expr->type == LISP_CONS && name_expr->data.cons.car->type == LISP_SYMBOL) {
        lisp_value *body = args->data.cons.cdr;
        lisp_value *expression;
        if (body->data.cons.cdr->type == LISP_NIL) {
            expression = lisp_retain(body->data.cons.car);
        } else {
            lisp_value *begin = lisp_symbol("begin");
            expression = lisp_cons(begin, body);
            lisp_release(&begin);
        }
        lisp_value *fn = lisp_function(name_expr->data.cons.cdr, expression, env);
        lisp_env_define(env, name_expr->data.cons.car->data.symbol, fn);
        lisp_release(&fn);
        lisp_release(&expression);
        return lisp_retain(name_expr->data.cons.car);
    }
    if (name_expr->type != LISP_SYMBOL ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("Invalid define form");
        return lisp_nil();
    }
    lisp_value *value_expr = args->data.cons.cdr->data.cons.car;
    
    lisp_value *value = lisp_eval(env, value_expr);
    if (!lisp_error_occurred())
        lisp_env_define(env, name_expr->data.symbol, value);
    lisp_release(&value);
    
    return lisp_retain(name_expr);
}

static lisp_value *builtin_define_persistent(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_SYMBOL ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("Invalid define-persistent form");
        return lisp_nil();
    }
    lisp_value *name = args->data.cons.car;
    if (!lisp_env_contains(env, name->data.symbol, true)) {
        lisp_value *value = lisp_eval(env, args->data.cons.cdr->data.cons.car);
        if (!lisp_error_occurred())
            lisp_env_define(env, name->data.symbol, value);
        lisp_release(&value);
    }
    return lisp_retain(name);
}

static lisp_value *builtin_lambda(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("Invalid lambda form");
        return lisp_nil();
    }
    
    lisp_value *params = args->data.cons.car;
    
    lisp_value *body = args->data.cons.cdr;
    lisp_value *expression;
    if (body->data.cons.cdr->type == LISP_NIL) {
        expression = lisp_retain(body->data.cons.car);
    } else {
        lisp_value *begin = lisp_symbol("begin");
        expression = lisp_cons(begin, body);
        lisp_release(&begin);
    }
    lisp_value *function = lisp_function(params, expression, env);
    lisp_release(&expression);
    return function;
}

static lisp_value *builtin_define_macro(lisp_env *env, lisp_value *args) {
    lisp_value *name = NULL;
    lisp_value *params = NULL;
    lisp_value *body = NULL;
    if (!parse_macro_form(args, &name, &params, &body)) {
        lisp_transaction_error("Invalid macro definition");
        return lisp_nil();
    }
    lisp_value *begin = lisp_symbol("begin");
    lisp_value *expression = lisp_cons(begin, body);
    lisp_release(&begin);
    lisp_value *macro = lisp_macro(params, expression, env);
    lisp_release(&expression);
    lisp_env_define(env, name->data.symbol, macro);
    lisp_release(&macro);
    return lisp_retain(name);
}

static lisp_value *builtin_define_module(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_SYMBOL ||
        args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("Invalid define-module form");
        return lisp_nil();
    }
    lisp_value *name = args->data.cons.car;
    lisp_value *exports = args->data.cons.cdr->data.cons.car;
    lisp_value *body = args->data.cons.cdr->data.cons.cdr;
    if (exports->type != LISP_CONS || exports->data.cons.car->type != LISP_SYMBOL ||
        strcmp(exports->data.cons.car->data.symbol, "export") != 0) {
        lisp_transaction_error("define-module expects an (export ...) list");
        return lisp_nil();
    }
    lisp_env *module_env = lisp_env_create(env);
    if (!module_env) return lisp_nil();
    lisp_value *last = lisp_nil();
    for (lisp_value *p = body; p->type == LISP_CONS; p = p->data.cons.cdr) {
        lisp_release(&last);
        last = lisp_eval(module_env, p->data.cons.car);
        if (lisp_error_occurred()) break;
    }
    lisp_release(&last);
    if (!lisp_error_occurred()) {
        for (lisp_value *p = exports->data.cons.cdr; p->type == LISP_CONS;
             p = p->data.cons.cdr) {
            lisp_value *entry = p->data.cons.car;
            const char *original = entry->type == LISP_SYMBOL
                ? entry->data.symbol
                : entry->data.cons.car->data.symbol;
            const char *alias = entry->type == LISP_SYMBOL
                ? entry->data.symbol
                : entry->data.cons.cdr->data.cons.car->data.symbol;
            lisp_value *value = lisp_env_lookup(module_env, original);
            if (value->type == LISP_NIL &&
                !lisp_env_contains(module_env, original, false)) {
                char message[320];
                snprintf(message, sizeof(message),
                         "define-module export is unbound: %s.%s",
                         name->data.symbol, original);
                lisp_transaction_error(message);
                break;
            }
            size_t length = strlen(name->data.symbol) + 1 + strlen(alias) + 1;
            char *qualified = malloc(length);
            if (!qualified) {
                lisp_transaction_error("Out of memory naming a module export");
                break;
            }
            snprintf(qualified, length, "%s.%s", name->data.symbol, alias);
            lisp_env_define(env, qualified, value);
            free(qualified);
        }
    }
    lisp_env_release(&module_env);
    if (lisp_error_occurred()) return lisp_nil();
    return lisp_retain(name);
}

static lisp_value *builtin_define_syntax(lisp_env *env, lisp_value *args) {
    static unsigned long syntax_counter = 0;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_SYMBOL ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("Invalid define-syntax form");
        return lisp_nil();
    }
    lisp_value *name = args->data.cons.car;
    lisp_value *transformer_expr = args->data.cons.cdr->data.cons.car;
    lisp_value *transformer = lisp_eval(env, transformer_expr);
    if (lisp_error_occurred()) {
        lisp_release(&transformer);
        return lisp_nil();
    }
    if (!lisp_is_callable(transformer)) {
        lisp_release(&transformer);
        lisp_transaction_error("define-syntax expects a transformer function");
        return lisp_nil();
    }
    lisp_env *hidden_env = lisp_env_create(env);
    if (!hidden_env) {
        lisp_release(&transformer);
        return lisp_nil();
    }
    syntax_counter++;
    char hidden_name[64];
    snprintf(hidden_name, sizeof(hidden_name), "__syntax_transformer_%lu", syntax_counter);
    lisp_env_define(hidden_env, hidden_name, transformer);
    lisp_release(&transformer);
    lisp_value *hidden_sym = lisp_symbol(hidden_name);
    lisp_value *arg_sym = lisp_symbol("__syntax_args");
    lisp_value *rest_sym = lisp_symbol("&rest");
    lisp_value *quote_sym = lisp_symbol("quote");
    lisp_value *cons_sym = lisp_symbol("cons");
    lisp_value *name_quote_tail = lisp_cons(name, lisp_nil());
    lisp_value *name_quote = lisp_cons(quote_sym, name_quote_tail);
    lisp_value *args_singleton = lisp_cons(arg_sym, lisp_nil());
    lisp_value *cons_args = lisp_cons(name_quote, args_singleton);
    lisp_value *cons_form = lisp_cons(cons_sym, cons_args);
    lisp_value *call_tail = lisp_cons(cons_form, lisp_nil());
    lisp_value *body = lisp_cons(hidden_sym, call_tail);
    lisp_value *params_tail = lisp_cons(arg_sym, lisp_nil());
    lisp_value *params = lisp_cons(rest_sym, params_tail);
    lisp_value *macro = lisp_macro(params, body, hidden_env);
    lisp_env_define(env, name->data.symbol, macro);
    lisp_release(&macro);
    lisp_release(&params);
    lisp_release(&params_tail);
    lisp_release(&body);
    lisp_release(&call_tail);
    lisp_release(&cons_form);
    lisp_release(&cons_args);
    lisp_release(&args_singleton);
    lisp_release(&name_quote);
    lisp_release(&name_quote_tail);
    lisp_release(&cons_sym);
    lisp_release(&quote_sym);
    lisp_release(&rest_sym);
    lisp_release(&arg_sym);
    lisp_release(&hidden_sym);
    lisp_env_release(&hidden_env);
    return lisp_retain(name);
}

static lisp_value *macroexpand_once(lisp_env *env, lisp_value *form) {
    if (form->type != LISP_CONS) return lisp_retain(form);
    lisp_value *head = form->data.cons.car;
    if (head->type != LISP_SYMBOL) return lisp_retain(form);
    lisp_value *macro = lisp_env_lookup(env, head->data.symbol);
    if (lisp_error_occurred()) return lisp_nil();
    if (lisp_is_macro(macro))
        return lisp_apply(env, macro, form->data.cons.cdr);
    return lisp_retain(form);
}

static lisp_value *builtin_macroexpand(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("macroexpand expects one form");
        return lisp_nil();
    }
    lisp_value *current = lisp_retain(args->data.cons.car);
    for (int i = 0; i < 1000; i++) {
        lisp_value *expanded = macroexpand_once(env, current);
        if (lisp_error_occurred()) {
            lisp_release(&current);
            lisp_release(&expanded);
            return lisp_nil();
        }
        if (expanded == current) {
            lisp_release(&expanded);
            return current;
        }
        lisp_release(&current);
        current = expanded;
    }
    lisp_release(&current);
    lisp_transaction_error("macroexpand exceeded the expansion limit");
    return lisp_nil();
}

static lisp_value *builtin_gensym(lisp_env *env, lisp_value *args) {
    (void)env;
    static unsigned long gensym_counter = 0;
    const char *prefix = "g";
    if (args->type == LISP_CONS && args->data.cons.car->type == LISP_STRING)
        prefix = args->data.cons.car->data.string;
    gensym_counter++;
    size_t size = strlen(prefix) + 32;
    char *name = malloc(size);
    if (!name) {
        lisp_transaction_error("Out of memory creating a gensym");
        return lisp_nil();
    }
    snprintf(name, size, "%s%lu", prefix, gensym_counter);
    lisp_value *symbol = lisp_symbol(name);
    free(name);
    return symbol;
}

static lisp_value *builtin_eval(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("eval expects one expression");
        return lisp_nil();
    }
    return lisp_eval(env, args->data.cons.car);
}

static lisp_value *builtin_eval_global(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("eval-global expects one expression");
        return lisp_nil();
    }
    return lisp_eval(lisp_global_env(), args->data.cons.car);
}

static lisp_value *builtin_read_data(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("read-data expects one string");
        return lisp_nil();
    }
    lisp_value *value = lisp_parse_one_source(env,
                                              args->data.cons.car->data.string,
                                              "");
    if (!value) return lisp_nil();
    return value;
}

static lisp_value *builtin_apply(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("apply expects a function and an argument list");
        return lisp_nil();
    }
    lisp_value *fn = args->data.cons.car;
    lisp_value *arg_list = args->data.cons.cdr->data.cons.car;
    return lisp_apply(env, fn, arg_list);
}

static lisp_value *builtin_set(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_SYMBOL ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("Invalid set! form");
        return lisp_nil();
    }
    lisp_value *name = args->data.cons.car;
    lisp_value *value = lisp_eval(env, args->data.cons.cdr->data.cons.car);
    if (lisp_error_occurred()) {
        lisp_release(&value);
        return lisp_nil();
    }
    if (!lisp_env_set(env, name->data.symbol, value)) {
        lisp_release(&value);
        return lisp_nil();
    }
    return value;
}

static lisp_value *try_eval_result(lisp_env *env, lisp_value *expr) {
    lisp_error_info info;
    memset(&info, 0, sizeof(info));
    lisp_value *value = NULL;
    bool ok = lisp_eval_safe(env, expr, &value, &info);
    lisp_value *flag = lisp_bool(ok);
    lisp_value *payload = ok ? value : lisp_string(info.message);
    lisp_value *kind = lisp_string(info.kind);
    lisp_value *file = lisp_string(info.file);
    lisp_value *line = lisp_number((double)info.line);
    lisp_value *column = lisp_number((double)info.column);
    lisp_value *column_tail = lisp_cons(column, lisp_nil());
    lisp_value *line_tail = lisp_cons(line, column_tail);
    lisp_value *file_tail = lisp_cons(file, line_tail);
    lisp_value *kind_tail = lisp_cons(kind, file_tail);
    lisp_value *payload_tail = lisp_cons(payload, kind_tail);
    lisp_value *result = lisp_cons(flag, payload_tail);
    lisp_release(&payload_tail);
    lisp_release(&kind_tail);
    lisp_release(&file_tail);
    lisp_release(&line_tail);
    lisp_release(&column_tail);
    lisp_release(&flag);
    lisp_release(&payload);
    lisp_release(&kind);
    lisp_release(&file);
    lisp_release(&line);
    lisp_release(&column);
    return result;
}

static lisp_value *builtin_try_eval(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("try-eval expects one expression");
        return lisp_nil();
    }
    return try_eval_result(env, args->data.cons.car);
}

static lisp_value *builtin_try_eval_global(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("try-eval-global expects one expression");
        return lisp_nil();
    }
    return try_eval_result(lisp_global_env(), args->data.cons.car);
}

static lisp_value *load_string_in_env(lisp_env *env, const char *text) {
    lisp_value *spans = NULL;
    lisp_value *forms = lisp_parse_all_source(env, text, "", &spans);
    if (!forms) return lisp_nil();
    if (!spans) spans = lisp_nil();
    lisp_value *result = lisp_nil();
    lisp_value *forms_cursor = forms;
    lisp_value *spans_cursor = spans;
    while (forms_cursor->type == LISP_CONS) {
        lisp_release(&result);
        size_t offset = 0;
        if (spans_cursor->type == LISP_CONS &&
            spans_cursor->data.cons.car->type == LISP_CONS &&
            spans_cursor->data.cons.car->data.cons.car->type == LISP_NUMBER)
            offset = (size_t)spans_cursor->data.cons.car->data.cons.car->data.number;
        int line = 1, column = 1;
        lisp_source_line_column(text, offset, &line, &column);
        lisp_error_set_context("eval", "<string>", line, column);
        result = lisp_eval(env, forms_cursor->data.cons.car);
        if (lisp_error_occurred()) break;
        forms_cursor = forms_cursor->data.cons.cdr;
        if (spans_cursor->type == LISP_CONS)
            spans_cursor = spans_cursor->data.cons.cdr;
    }
    lisp_error_clear_context();
    lisp_release(&forms);
    lisp_release(&spans);
    return result;
}

static lisp_value *builtin_load_string(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("load-string expects one string");
        return lisp_nil();
    }
    return load_string_in_env(env, args->data.cons.car->data.string);
}

static lisp_value *builtin_load_string_global(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("load-string-global expects one string");
        return lisp_nil();
    }
    return load_string_in_env(lisp_global_env(), args->data.cons.car->data.string);
}

static lisp_value *builtin_read_all(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("read-all expects one string");
        return lisp_nil();
    }
    lisp_value *forms = lisp_parse_all_source(env,
                                              args->data.cons.car->data.string,
                                              "", NULL);
    return forms ? forms : lisp_nil();
}

static lisp_value *builtin_bindings(lisp_env *env, lisp_value *args) {
    bool local_only = false;
    if (args->type == LISP_CONS) {
        if (args->data.cons.cdr->type != LISP_NIL) {
            lisp_transaction_error("bindings expects zero or one argument");
            return lisp_nil();
        }
        local_only = truthy(args->data.cons.car);
    }
    return lisp_env_names(env, local_only);
}

static lisp_value *builtin_macro_p(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("macro? expects one value");
        return lisp_nil();
    }
    return lisp_bool(lisp_is_macro(args->data.cons.car));
}

static lisp_value *builtin_special_form_p(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("special-form? expects one symbol");
        return lisp_nil();
    }
    lisp_value *value = args->data.cons.car;
    return lisp_bool(value->type == LISP_SYMBOL &&
                     special_form_name(value->data.symbol));
}

static lisp_value *builtin_special_forms(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("special-forms expects no arguments");
        return lisp_nil();
    }
    lisp_value *result = lisp_nil();
    lisp_value *tail = NULL;
    for (int i = 0; special_forms[i].name; i++) {
        lisp_value *symbol = lisp_symbol(special_forms[i].name);
        lisp_value *cell = lisp_cons(symbol, lisp_nil());
        lisp_release(&symbol);
        if (tail) {
            lisp_release(&tail->data.cons.cdr);
            tail->data.cons.cdr = cell;
        } else {
            result = cell;
        }
        tail = cell;
    }
    return result;
}

static lisp_value *builtin_special_form_info(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_SYMBOL ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("special-form-info expects one symbol");
        return lisp_nil();
    }
    const special_form_def *def = special_form_lookup(args->data.cons.car->data.symbol);
    if (!def) return lisp_nil();
    lisp_value *max_args = lisp_number((double)def->max_args);
    lisp_value *max_tail = lisp_cons(max_args, lisp_nil());
    lisp_value *min_args = lisp_number((double)def->min_args);
    lisp_value *result = lisp_cons(min_args, max_tail);
    lisp_release(&max_tail);
    lisp_release(&max_args);
    lisp_release(&min_args);
    return result;
}

static lisp_value *builtin_value_location(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("value-location expects one value");
        return lisp_nil();
    }
    lisp_value *value = args->data.cons.car;
    if (!value || value->line <= 0) return lisp_nil();
    lisp_value *column = lisp_number((double)value->column);
    lisp_value *column_tail = lisp_cons(column, lisp_nil());
    lisp_value *line = lisp_number((double)value->line);
    lisp_value *result = lisp_cons(line, column_tail);
    lisp_release(&column_tail);
    lisp_release(&column);
    lisp_release(&line);
    return result;
}

static lisp_value *builtin_current_environment(lisp_env *env, lisp_value *args) {
    (void)args;
    lisp_entity *entity = lisp_entity_from_env(env);
    if (!entity) return lisp_nil();
    lisp_value *value = lisp_entity_value(entity);
    lisp_entity_release(&entity);
    return value;
}

static lisp_value *builtin_values(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type == LISP_CONS && args->data.cons.cdr->type == LISP_NIL)
        return lisp_retain(args->data.cons.car);
    lisp_entity *entity = lisp_entity_create("__multiple-values");
    lisp_entity_set(entity, "values", args);
    lisp_value *value = lisp_entity_value(entity);
    lisp_entity_release(&entity);
    return value;
}

static bool multiple_values_p(lisp_value *value) {
    return value && value->type == LISP_ENTITY &&
           strcmp(value->data.entity->name, "__multiple-values") == 0;
}

static bool condition_values_equal(lisp_value *left, lisp_value *right) {
    if (left == right) return true;
    if (!left || !right || left->type != right->type) return false;
    switch (left->type) {
        case LISP_NIL: return true;
        case LISP_BOOL: return left->data.boolean == right->data.boolean;
        case LISP_NUMBER: return left->data.number == right->data.number;
        case LISP_STRING: return strcmp(left->data.string, right->data.string) == 0;
        case LISP_SYMBOL: return strcmp(left->data.symbol, right->data.symbol) == 0;
        case LISP_CONS:
            return condition_values_equal(left->data.cons.car, right->data.cons.car) &&
                   condition_values_equal(left->data.cons.cdr, right->data.cons.cdr);
        default:
            return false;
    }
}

static lisp_value *condition_pair(bool caught, lisp_value *value) {
    lisp_value *flag = lisp_bool(caught);
    lisp_value *tail = lisp_cons(value, lisp_nil());
    lisp_value *result = lisp_cons(flag, tail);
    lisp_release(&tail);
    lisp_release(&flag);
    return result;
}

static lisp_value *catch_apply(lisp_env *env, lisp_value *args, bool status_mode) {
    lisp_value *tag = args->data.cons.car;
    lisp_value *thunk = args->data.cons.cdr->data.cons.car;
    lisp_value *result = lisp_apply(env, thunk, lisp_nil());
    if (!lisp_condition_active()) {
        if (lisp_error_occurred()) {
            lisp_release(&result);
            return lisp_nil();
        }
        if (!status_mode) return result;
        lisp_value *pair = condition_pair(true, result);
        lisp_release(&result);
        return pair;
    }
    if (!condition_values_equal(tag, lisp_condition_tag())) {
        lisp_release(&result);
        return lisp_nil();
    }
    lisp_value *thrown = lisp_retain(lisp_condition_value());
    lisp_condition_clear();
    lisp_release(&result);
    if (!status_mode) return thrown;
    lisp_value *pair = condition_pair(false, thrown);
    lisp_release(&thrown);
    return pair;
}

static lisp_value *builtin_catch(lisp_env *env, lisp_value *args) {
    return catch_apply(env, args, false);
}

static lisp_value *builtin_catch_result(lisp_env *env, lisp_value *args) {
    return catch_apply(env, args, true);
}

static lisp_value *builtin_throw(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("throw expects a tag and a value");
        return lisp_nil();
    }
    lisp_condition_raise(args->data.cons.car, args->data.cons.cdr->data.cons.car);
    return lisp_nil();
}

static lisp_value *builtin_syntax_alias(lisp_env *env, lisp_value *args) {
    (void)env;
    static unsigned long alias_counter = 0;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_ENTITY ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.car->type != LISP_SYMBOL ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("syntax-alias expects an environment and a symbol");
        return lisp_nil();
    }
    lisp_entity *environment = args->data.cons.car->data.entity;
    const char *symbol = args->data.cons.cdr->data.cons.car->data.symbol;
    if (!lisp_env_contains(environment->bindings, symbol, false))
        return lisp_nil();
    lisp_value *value = lisp_env_lookup(environment->bindings, symbol);
    alias_counter++;
    char alias_name[64];
    snprintf(alias_name, sizeof(alias_name), "__hyg_%lu", alias_counter);
    lisp_env_define(lisp_global_env(), alias_name, value);
    return lisp_symbol(alias_name);
}

static lisp_value *builtin_call_with_values(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("call-with-values expects producer and consumer");
        return lisp_nil();
    }
    lisp_value *producer = args->data.cons.car;
    lisp_value *consumer = args->data.cons.cdr->data.cons.car;
    lisp_value *produced = lisp_apply(env, producer, lisp_nil());
    if (lisp_error_occurred()) {
        lisp_release(&produced);
        return lisp_nil();
    }
    lisp_value *consumer_args = multiple_values_p(produced)
        ? lisp_retain(lisp_entity_get(produced->data.entity, "values"))
        : lisp_cons(produced, lisp_nil());
    lisp_value *result = lisp_apply(env, consumer, consumer_args);
    lisp_release(&consumer_args);
    lisp_release(&produced);
    return result;
}

static lisp_value *builtin_if(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("Invalid if form");
        return lisp_nil();
    }
    
    lisp_value *cond = lisp_eval(env, args->data.cons.car);
    bool is_true = (cond->type != LISP_NIL) && !(cond->type == LISP_BOOL && !cond->data.boolean);
    lisp_release(&cond);
    
    if (is_true) {
        return lisp_eval(env, args->data.cons.cdr->data.cons.car);
    } else {
        if (args->data.cons.cdr->data.cons.cdr->type == LISP_CONS) {
            return lisp_eval(env, args->data.cons.cdr->data.cons.cdr->data.cons.car);
        }
    }
    
    return lisp_nil();
}

static bool function_accepts_args(lisp_value *params, lisp_value *args) {
    if (!valid_params(params) || list_length(args) < 0) return false;
    int required = 0, optional = 0, section = 0;
    bool has_rest = false;
    for (lisp_value *p = params; p->type == LISP_CONS; p = p->data.cons.cdr) {
        lisp_value *param = p->data.cons.car;
        if (param->type == LISP_SYMBOL &&
            strcmp(param->data.symbol, "&optional") == 0) {
            section = 1;
            continue;
        }
        if (param->type == LISP_SYMBOL &&
            strcmp(param->data.symbol, "&rest") == 0) {
            has_rest = true;
            break;
        }
        if (section == 0) required++;
        else optional++;
    }
    int provided = list_length(args);
    if (provided < required) return false;
    return has_rest || provided <= required + optional;
}

static bool bind_param_pattern(lisp_env *env, lisp_value *pattern, lisp_value *value) {
    if (pattern->type == LISP_SYMBOL) {
        lisp_env_define(env, pattern->data.symbol, value);
        return true;
    }
    if (pattern->type != LISP_CONS) {
        lisp_transaction_error("Invalid parameter pattern");
        return false;
    }
    lisp_value *current = value;
    for (lisp_value *p = pattern; p->type == LISP_CONS; p = p->data.cons.cdr) {
        if (current->type != LISP_CONS) {
            lisp_transaction_error("Destructured argument has too few elements");
            return false;
        }
        if (!bind_param_pattern(env, p->data.cons.car, current->data.cons.car))
            return false;
        current = current->data.cons.cdr;
    }
    return true;
}

static lisp_env *bind_function_env(lisp_value *fn, lisp_value *args) {
    if (!function_accepts_args(fn->data.function.params, args)) {
        lisp_transaction_error("Function called with incorrect arguments");
        return NULL;
    }
    lisp_env *closure = lisp_function_closure(fn);
    if (!closure) {
        lisp_transaction_error("Function's captured environment has expired");
        return NULL;
    }
    lisp_env *fn_env = lisp_env_create(closure);
    if (!fn_env) return NULL;
    lisp_value *params = fn->data.function.params;
    lisp_value *curr_arg = args;
    int section = 0;
    bool binding_ok = true;
    while (params->type == LISP_CONS && binding_ok) {
        lisp_value *param = params->data.cons.car;
        if (param->type == LISP_SYMBOL &&
            strcmp(param->data.symbol, "&optional") == 0) {
            section = 1;
            params = params->data.cons.cdr;
            continue;
        }
        if (param->type == LISP_SYMBOL &&
            strcmp(param->data.symbol, "&rest") == 0) {
            lisp_value *rest_name = params->data.cons.cdr->data.cons.car;
            lisp_env_define(fn_env, rest_name->data.symbol, curr_arg);
            break;
        }
        if (section == 0) {
            if (!bind_param_pattern(fn_env, param, curr_arg->data.cons.car)) {
                binding_ok = false;
                break;
            }
            curr_arg = curr_arg->data.cons.cdr;
        } else if (param->type == LISP_SYMBOL) {
            if (curr_arg->type == LISP_CONS) {
                lisp_env_define(fn_env, param->data.symbol, curr_arg->data.cons.car);
                curr_arg = curr_arg->data.cons.cdr;
            } else {
                lisp_env_define(fn_env, param->data.symbol, lisp_nil());
            }
        } else {
            lisp_value *name = param->data.cons.car;
            lisp_value *default_expr = param->data.cons.cdr->data.cons.car;
            if (curr_arg->type == LISP_CONS) {
                lisp_env_define(fn_env, name->data.symbol, curr_arg->data.cons.car);
                curr_arg = curr_arg->data.cons.cdr;
            } else {
                lisp_value *default_value = lisp_eval(fn_env, default_expr);
                if (lisp_error_occurred()) {
                    lisp_release(&default_value);
                    binding_ok = false;
                    break;
                }
                lisp_env_define(fn_env, name->data.symbol, default_value);
                lisp_release(&default_value);
            }
        }
        params = params->data.cons.cdr;
    }
    if (!binding_ok) {
        lisp_env_release(&fn_env);
        return NULL;
    }
    return fn_env;
}

static lisp_value *lisp_eval_tail(lisp_env *env, lisp_value *expr) {
    lisp_env *owned_env = NULL;
    lisp_value *owned_expr = NULL;
    lisp_value *result = lisp_nil();
    for (;;) {
        if (lisp_error_occurred() || lisp_transaction_failed()) {
            result = lisp_nil();
            break;
        }
        if (!expr) {
            lisp_transaction_error("Cannot evaluate a null expression");
            result = lisp_nil();
            break;
        }
        if (expr->line > 0) lisp_error_set_position(expr->line, expr->column);
        if (expr->type != LISP_CONS) {
            result = lisp_eval(env, expr);
            break;
        }
        lisp_value *fn_expr = expr->data.cons.car;
        lisp_value *args_expr = expr->data.cons.cdr;
        if (fn_expr->type == LISP_SYMBOL) {
            const char *name = fn_expr->data.symbol;
            bool special = special_form_name(name);
            if (special) {
                if (!validate_special(name, args_expr)) {
                    result = lisp_nil();
                    break;
                }
                if (strcmp(name, "if") == 0) {
                    lisp_value *condition = lisp_eval(env, args_expr->data.cons.car);
                    bool is_true = truthy(condition);
                    lisp_release(&condition);
                    if (lisp_error_occurred()) { result = lisp_nil(); break; }
                    if (is_true) {
                        expr = args_expr->data.cons.cdr->data.cons.car;
                    } else if (args_expr->data.cons.cdr->data.cons.cdr->type == LISP_CONS) {
                        expr = args_expr->data.cons.cdr->data.cons.cdr->data.cons.car;
                    } else {
                        result = lisp_nil();
                        break;
                    }
                    continue;
                }
                if (strcmp(name, "begin") == 0) {
                    if (args_expr->type != LISP_CONS) { result = lisp_nil(); break; }
                    lisp_value *forms = args_expr;
                    lisp_value *discard = lisp_nil();
                    while (forms->type == LISP_CONS && forms->data.cons.cdr->type == LISP_CONS) {
                        lisp_release(&discard);
                        discard = lisp_eval(env, forms->data.cons.car);
                        if (lisp_error_occurred()) break;
                        forms = forms->data.cons.cdr;
                    }
                    lisp_release(&discard);
                    if (lisp_error_occurred()) { result = lisp_nil(); break; }
                    expr = forms->data.cons.car;
                    continue;
                }
                if (strcmp(name, "cond") == 0) {
                    lisp_value *curr = args_expr;
                    bool matched = false;
                    while (curr->type == LISP_CONS) {
                        lisp_value *clause = curr->data.cons.car;
                        lisp_value *test = clause->data.cons.car;
                        lisp_value *condition = test->type == LISP_SYMBOL &&
                                strcmp(test->data.symbol, "else") == 0
                            ? lisp_bool(true) : lisp_eval(env, test);
                        bool is_true = truthy(condition);
                        lisp_release(&condition);
                        if (lisp_error_occurred()) { result = lisp_nil(); break; }
                        if (is_true) {
                            lisp_value *forms = clause->data.cons.cdr;
                            if (forms->type != LISP_CONS) { result = lisp_nil(); matched = true; break; }
                            lisp_value *discard = lisp_nil();
                            while (forms->type == LISP_CONS && forms->data.cons.cdr->type == LISP_CONS) {
                                lisp_release(&discard);
                                discard = lisp_eval(env, forms->data.cons.car);
                                if (lisp_error_occurred()) break;
                                forms = forms->data.cons.cdr;
                            }
                            lisp_release(&discard);
                            if (lisp_error_occurred()) { result = lisp_nil(); matched = true; break; }
                            expr = forms->data.cons.car;
                            matched = true;
                            break;
                        }
                        curr = curr->data.cons.cdr;
                    }
                    if (lisp_error_occurred()) { result = lisp_nil(); break; }
                    if (!matched) { result = lisp_nil(); break; }
                    continue;
                }
                if (strcmp(name, "let") == 0 || strcmp(name, "let*") == 0 ||
                    strcmp(name, "letrec") == 0 || strcmp(name, "letrec*") == 0) {
                    lisp_value *bindings = args_expr->data.cons.car;
                    lisp_env *new_env = NULL;
                    if (strcmp(name, "letrec") == 0 || strcmp(name, "letrec*") == 0)
                        new_env = create_letrec_env(env, bindings);
                    else
                        new_env = create_let_env(env, bindings, strcmp(name, "let*") == 0);
                    if (!new_env) { result = lisp_nil(); break; }
                    if (owned_env) lisp_env_release(&owned_env);
                    owned_env = new_env;
                    env = new_env;
                    lisp_value *body = args_expr->data.cons.cdr;
                    if (body->type != LISP_CONS) { result = lisp_nil(); break; }
                    lisp_value *discard = lisp_nil();
                    while (body->type == LISP_CONS && body->data.cons.cdr->type == LISP_CONS) {
                        lisp_release(&discard);
                        discard = lisp_eval(env, body->data.cons.car);
                        if (lisp_error_occurred()) break;
                        body = body->data.cons.cdr;
                    }
                    lisp_release(&discard);
                    if (lisp_error_occurred()) { result = lisp_nil(); break; }
                    expr = body->data.cons.car;
                    continue;
                }
                if (strcmp(name, "and") == 0 || strcmp(name, "or") == 0) {
                    bool is_and = strcmp(name, "and") == 0;
                    lisp_value *curr = args_expr;
                    lisp_value *last = lisp_nil();
                    bool short_circuit = false;
                    while (curr->type == LISP_CONS &&
                           curr->data.cons.cdr->type == LISP_CONS) {
                        lisp_release(&last);
                        last = lisp_eval(env, curr->data.cons.car);
                        if (lisp_error_occurred()) break;
                        if (truthy(last) != is_and) {
                            result = last;
                            last = lisp_nil();
                            short_circuit = true;
                            break;
                        }
                        curr = curr->data.cons.cdr;
                    }
                    lisp_release(&last);
                    if (lisp_error_occurred()) { result = lisp_nil(); break; }
                    if (short_circuit) break;
                    if (curr->type == LISP_CONS) {
                        expr = curr->data.cons.car;
                        continue;
                    }
                    result = lisp_bool(is_and);
                    break;
                }
                result = lisp_eval(env, expr);
                break;
            }
            lisp_value *macro = lisp_env_lookup(env, name);
            if (!lisp_error_occurred() && lisp_is_macro(macro)) {
                lisp_value *expanded = lisp_apply(env, macro, args_expr);
                if (lisp_error_occurred()) {
                    lisp_release(&expanded);
                    result = lisp_nil();
                    break;
                }
                if (owned_expr) lisp_release(&owned_expr);
                owned_expr = expanded;
                expr = expanded;
                continue;
            }
        }
        if (list_length(args_expr) < 0) {
            lisp_transaction_error("Function arguments must be a proper list");
            result = lisp_nil();
            break;
        }
        lisp_value *fn = lisp_eval(env, fn_expr);
        if (lisp_error_occurred()) {
            lisp_release(&fn);
            result = lisp_nil();
            break;
        }
        if (!lisp_is_callable(fn)) {
            lisp_release(&fn);
            lisp_transaction_error("Attempted to call a non-function");
            result = lisp_nil();
            break;
        }
        lisp_value *args = lisp_nil();
        lisp_value *curr = args_expr;
        lisp_value *arg_tail = NULL;
        while (curr->type == LISP_CONS) {
            lisp_value *arg_val = lisp_eval(env, curr->data.cons.car);
            lisp_value *arg_cell = lisp_cons(arg_val, lisp_nil());
            if (args->type == LISP_NIL) {
                args = arg_cell;
                arg_tail = arg_cell;
            } else {
                lisp_release(&arg_tail->data.cons.cdr);
                arg_tail->data.cons.cdr = arg_cell;
                arg_tail = arg_cell;
            }
            lisp_release(&arg_val);
            curr = curr->data.cons.cdr;
            if (lisp_error_occurred()) break;
        }
        if (lisp_error_occurred()) {
            lisp_release(&args);
            lisp_release(&fn);
            result = lisp_nil();
            break;
        }
        if (fn->type == LISP_FUNCTION) {
            lisp_env *fn_env = bind_function_env(fn, args);
            lisp_value *body = fn_env ? lisp_retain(fn->data.function.body) : NULL;
            lisp_release(&args);
            lisp_release(&fn);
            if (!fn_env) { result = lisp_nil(); break; }
            if (owned_env) lisp_env_release(&owned_env);
            if (owned_expr) lisp_release(&owned_expr);
            owned_env = fn_env;
            owned_expr = body;
            env = fn_env;
            expr = body;
            continue;
        }
        if (expr->line > 0) lisp_error_set_position(expr->line, expr->column);
        result = lisp_apply_impl(env, fn, args);
        lisp_release(&fn);
        lisp_release(&args);
        break;
    }
    if (owned_env) lisp_env_release(&owned_env);
    if (owned_expr) lisp_release(&owned_expr);
    return result;
}

static lisp_value *lisp_apply_impl(lisp_env *env, lisp_value *fn, lisp_value *args) {
    if (lisp_error_occurred() || lisp_transaction_failed()) return lisp_nil();
    if (!fn) {
        lisp_transaction_error("Attempted to call a null function");
        return lisp_nil();
    }
    if (fn->type == LISP_BUILTIN) {
        if (!validate_builtin(fn, args)) return lisp_nil();
        lisp_value *result = fn->data.builtin.fn(env, args);
        if (result && result->type == LISP_NUMBER && !isfinite(result->data.number)) {
            lisp_release(&result);
            lisp_transaction_error("Numeric result is not finite");
            return lisp_nil();
        }
        return result;
    }
    if (fn->type == LISP_FUNCTION) {
        lisp_env *fn_env = bind_function_env(fn, args);
        if (!fn_env) return lisp_nil();
        lisp_value *result = lisp_eval_tail(fn_env, fn->data.function.body);
        lisp_env_release(&fn_env);
        return result;
    }
    lisp_transaction_error("Attempted to call a non-function");
    return lisp_nil();
}

lisp_value *lisp_apply(lisp_env *env, lisp_value *fn, lisp_value *args) {
    if (eval_depth >= LISP_MAX_EVAL_DEPTH) {
        lisp_transaction_error("Recursion limit exceeded");
        return lisp_nil();
    }
    lisp_gc_pause();
    if (eval_depth == 0 && !lisp_transaction_failed()) lisp_clear_error();
    eval_depth++;
    lisp_value *result = lisp_apply_impl(env, fn, args);
    eval_depth--;
    if (lisp_error_occurred()) {
        lisp_release(&result);
        lisp_gc_resume();
        return lisp_nil();
    }
    lisp_gc_resume();
    return result;
}

static lisp_value *builtin_string_split_lines(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("string-split-lines expects one string");
        return lisp_nil();
    }
    const char *text = args->data.cons.car->data.string;
    size_t length = strlen(text);
    lisp_value *result = lisp_nil(), *tail = NULL;
    size_t start = 0;
    for (size_t i = 0; i <= length; i++) {
        if (i == length || text[i] == '\n') {
            size_t segment = i - start;
            char *part = malloc(segment + 1);
            if (!part) {
                lisp_release(&result);
                lisp_transaction_error("Out of memory splitting lines");
                return lisp_nil();
            }
            memcpy(part, text + start, segment);
            part[segment] = '\0';
            lisp_value *line = lisp_string(part);
            free(part);
            lisp_value *cell = lisp_cons(line, lisp_nil());
            lisp_release(&line);
            if (tail) {
                lisp_release(&tail->data.cons.cdr);
                tail->data.cons.cdr = cell;
            } else {
                result = cell;
            }
            tail = cell;
            start = i + 1;
        }
    }
    return result;
}

static lisp_value *builtin_string_append(lisp_env *env, lisp_value *args) {
    (void)env;
    size_t size = 1;
    for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr) {
        size_t length = strlen(p->data.cons.car->data.string);
        if (length > SIZE_MAX - size) {
            lisp_transaction_error("String is too large");
            return lisp_nil();
        }
        size += length;
    }
    char *text = malloc(size);
    if (!text) {
        lisp_transaction_error("Out of memory concatenating strings");
        return lisp_nil();
    }
    char *out = text;
    for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr) {
        const char *part = p->data.cons.car->data.string;
        size_t length = strlen(part);
        memcpy(out, part, length);
        out += length;
    }
    *out = '\0';
    lisp_value *result = lisp_string(text);
    free(text);
    return result;
}

static lisp_value *builtin_string_byte_length(lisp_env *env, lisp_value *args) {
    (void)env;
    return lisp_number((double)args->data.cons.car->string_length);
}

static lisp_value *builtin_string_byte_take(lisp_env *env, lisp_value *args) {
    (void)env;
    const char *text = args->data.cons.car->data.string;
    double n = args->data.cons.cdr->data.cons.car->data.number;
    size_t length = args->data.cons.car->string_length;
    if (n < 0 || n > (double)length) n = (double)length;
    size_t count = (size_t)n;
    char *out = malloc(count + 1);
    if (!out) {
        lisp_transaction_error("Out of memory slicing a string");
        return lisp_nil();
    }
    memcpy(out, text, count);
    out[count] = '\0';
    lisp_value *result = lisp_string(out);
    free(out);
    return result;
}

static lisp_value *builtin_string_byte_drop(lisp_env *env, lisp_value *args) {
    (void)env;
    const char *text = args->data.cons.car->data.string;
    double n = args->data.cons.cdr->data.cons.car->data.number;
    size_t length = args->data.cons.car->string_length;
    if (n < 0) n = 0;
    if (n > (double)length) n = (double)length;
    size_t count = (size_t)n;
    char *out = malloc(length - count + 1);
    if (!out) {
        lisp_transaction_error("Out of memory slicing a string");
        return lisp_nil();
    }
    memcpy(out, text + count, length - count);
    out[length - count] = '\0';
    lisp_value *result = lisp_string(out);
    free(out);
    return result;
}

static lisp_value *builtin_string_byte_code(lisp_env *env, lisp_value *args) {
    (void)env;
    const char *text = args->data.cons.car->data.string;
    double index = args->data.cons.cdr->data.cons.car->data.number;
    if (index < 0 || floor(index) != index) return lisp_nil();
    size_t length = args->data.cons.car->string_length;
    if (index >= (double)length) return lisp_nil();
    return lisp_number((double)(unsigned char)text[(size_t)index]);
}

static lisp_value *builtin_string_byte_slice(lisp_env *env, lisp_value *args) {
    (void)env;
    const char *text = args->data.cons.car->data.string;
    double start_d = args->data.cons.cdr->data.cons.car->data.number;
    double end_d = args->data.cons.cdr->data.cons.cdr->data.cons.car->data.number;
    size_t length = args->data.cons.car->string_length;
    if (start_d < 0 || end_d < start_d || floor(start_d) != start_d ||
        floor(end_d) != end_d) {
        lisp_transaction_error("string-byte-slice expects a valid byte range");
        return lisp_nil();
    }
    size_t start = (size_t)start_d;
    size_t end = (size_t)end_d;
    if (start > length) start = length;
    if (end > length) end = length;
    if (end < start) end = start;
    size_t count = end - start;
    char *out = malloc(count + 1);
    if (!out) {
        lisp_transaction_error("Out of memory slicing a string");
        return lisp_nil();
    }
    memcpy(out, text + start, count);
    out[count] = '\0';
    lisp_value *result = lisp_string(out);
    free(out);
    return result;
}

static lisp_value *builtin_string_to_number(lisp_env *env, lisp_value *args) {
    (void)env;
    const char *text = args->data.cons.car->data.string;
    char *end = NULL;
    errno = 0;
    double value = strtod(text, &end);
    if (end == text || *end != '\0' || errno == ERANGE || !isfinite(value))
        return lisp_nil();
    return lisp_number(value);
}

static lisp_value *builtin_string_to_symbol(lisp_env *env, lisp_value *args) {
    (void)env;
    return lisp_symbol(args->data.cons.car->data.string);
}

static lisp_value *builtin_string_utf8_pop(lisp_env *env, lisp_value *args) {
    (void)env;
    const unsigned char *text = (const unsigned char *)args->data.cons.car->data.string;
    size_t length = strlen((const char *)text), pos = 0, last = 0;
    while (pos < length) {
        last = pos;
        unsigned char first = text[pos++];
        size_t extra;
        if (first < 0x80) extra = 0;
        else if (first >= 0xc2 && first <= 0xdf) extra = 1;
        else if (first >= 0xe0 && first <= 0xef) extra = 2;
        else if (first >= 0xf0 && first <= 0xf4) extra = 3;
        else goto invalid;
        if (extra > length - pos) goto invalid;
        for (size_t i = 0; i < extra; i++)
            if ((text[pos + i] & 0xc0) != 0x80) goto invalid;
        if (extra && ((first == 0xe0 && text[pos] < 0xa0) ||
                      (first == 0xed && text[pos] >= 0xa0) ||
                      (first == 0xf0 && text[pos] < 0x90) ||
                      (first == 0xf4 && text[pos] >= 0x90))) goto invalid;
        pos += extra;
    }
    char *prefix = malloc(last + 1);
    if (!prefix) {
        lisp_transaction_error("Out of memory editing a string");
        return lisp_nil();
    }
    memcpy(prefix, text, last);
    prefix[last] = '\0';
    lisp_value *result = lisp_string(prefix);
    free(prefix);
    return result;
invalid:
    lisp_transaction_error("string-utf8-pop expects valid UTF-8");
    return lisp_nil();
}

/* Width in bytes of the first code point, or 0 when text is empty/invalid. */
static size_t utf8_first_width(const unsigned char *text, size_t length) {
    if (!length) return 0;
    unsigned char first = text[0];
    size_t extra;
    if (first < 0x80) extra = 0;
    else if (first >= 0xc2 && first <= 0xdf) extra = 1;
    else if (first >= 0xe0 && first <= 0xef) extra = 2;
    else if (first >= 0xf0 && first <= 0xf4) extra = 3;
    else return 0;
    if (extra > length - 1) return 0;
    for (size_t i = 0; i < extra; i++)
        if ((text[1 + i] & 0xc0) != 0x80) return 0;
    if (extra && ((first == 0xe0 && text[1] < 0xa0) ||
                  (first == 0xed && text[1] >= 0xa0) ||
                  (first == 0xf0 && text[1] < 0x90) ||
                  (first == 0xf4 && text[1] >= 0x90))) return 0;
    return extra + 1;
}

static uint32_t utf8_scalar(const unsigned char *text, size_t width) {
    if (width == 1) return text[0];
    if (width == 2) return ((uint32_t)(text[0] & 0x1f) << 6) |
                           (uint32_t)(text[1] & 0x3f);
    if (width == 3) return ((uint32_t)(text[0] & 0x0f) << 12) |
                           ((uint32_t)(text[1] & 0x3f) << 6) |
                           (uint32_t)(text[2] & 0x3f);
    return ((uint32_t)(text[0] & 0x07) << 18) |
           ((uint32_t)(text[1] & 0x3f) << 12) |
           ((uint32_t)(text[2] & 0x3f) << 6) |
           (uint32_t)(text[3] & 0x3f);
}

static bool utf8_length_and_offset(const unsigned char *text, double count,
                                   size_t *characters, size_t *offset) {
    size_t length = strlen((const char *)text), pos = 0, chars = 0, cut = 0;
    while (pos < length) {
        size_t width = utf8_first_width(text + pos, length - pos);
        if (!width) {
            lisp_transaction_error("String operation expects valid UTF-8");
            return false;
        }
        pos += width;
        chars++;
        if ((double)chars <= count) cut = pos;
    }
    *characters = chars;
    *offset = cut;
    return true;
}

static lisp_value *builtin_string_utf8_length(lisp_env *env, lisp_value *args) {
    (void)env;
    size_t characters, offset;
    const unsigned char *text = (const unsigned char *)args->data.cons.car->data.string;
    if (!utf8_length_and_offset(text, 0, &characters, &offset)) return lisp_nil();
    return lisp_number((double)characters);
}

static lisp_value *utf8_slice(lisp_value *args, bool take) {
    const unsigned char *text = (const unsigned char *)args->data.cons.car->data.string;
    double count = args->data.cons.cdr->data.cons.car->data.number;
    size_t characters, offset;
    if (!utf8_length_and_offset(text, count, &characters, &offset)) return lisp_nil();
    if (!take) return lisp_string((const char *)text + offset);
    char *prefix = malloc(offset + 1);
    if (!prefix) {
        lisp_transaction_error("Out of memory slicing a UTF-8 string");
        return lisp_nil();
    }
    memcpy(prefix, text, offset);
    prefix[offset] = '\0';
    lisp_value *result = lisp_string(prefix);
    free(prefix);
    return result;
}

static lisp_value *builtin_string_utf8_take(lisp_env *env, lisp_value *args) {
    (void)env;
    return utf8_slice(args, true);
}

static lisp_value *builtin_string_utf8_drop(lisp_env *env, lisp_value *args) {
    (void)env;
    return utf8_slice(args, false);
}

static lisp_value *builtin_string_utf8_codepoints(lisp_env *env, lisp_value *args) {
    (void)env;
    const unsigned char *text = (const unsigned char *)args->data.cons.car->data.string;
    size_t length = strlen((const char *)text), pos = 0;
    lisp_value *list = lisp_nil(), *tail = NULL;
    while (pos < length) {
        size_t width = utf8_first_width(text + pos, length - pos);
        if (!width) {
            lisp_release(&list);
            lisp_transaction_error("string-utf8-codepoints expects valid UTF-8");
            return lisp_nil();
        }
        lisp_value *scalar = lisp_number((double)utf8_scalar(text + pos, width));
        lisp_value *cell = lisp_cons(scalar, lisp_nil());
        lisp_release(&scalar);
        if (!tail) list = cell;
        else tail->data.cons.cdr = cell;
        tail = cell;
        pos += width;
    }
    return list;
}

static lisp_value *builtin_string_utf8_first_char(lisp_env *env, lisp_value *args) {
    (void)env;
    const unsigned char *text = (const unsigned char *)args->data.cons.car->data.string;
    size_t length = strlen((const char *)text), width = utf8_first_width(text, length);
    if (length == 0) return lisp_string("");
    if (!width) {
        lisp_transaction_error("string-utf8-first-char expects valid UTF-8");
        return lisp_nil();
    }
    char *first = malloc(width + 1);
    if (!first) {
        lisp_transaction_error("Out of memory reading a string");
        return lisp_nil();
    }
    memcpy(first, text, width);
    first[width] = '\0';
    lisp_value *result = lisp_string(first);
    free(first);
    return result;
}

static lisp_value *builtin_string_utf8_rest(lisp_env *env, lisp_value *args) {
    (void)env;
    const unsigned char *text = (const unsigned char *)args->data.cons.car->data.string;
    size_t length = strlen((const char *)text), width = utf8_first_width(text, length);
    if (!width) {
        lisp_transaction_error("string-utf8-rest expects nonempty valid UTF-8");
        return lisp_nil();
    }
    char *rest = malloc(length - width + 1);
    if (!rest) {
        lisp_transaction_error("Out of memory reading a string");
        return lisp_nil();
    }
    memcpy(rest, text + width, length - width);
    rest[length - width] = '\0';
    lisp_value *result = lisp_string(rest);
    free(rest);
    return result;
}

static lisp_value *builtin_write_data(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("write-data expects exactly one value");
        return lisp_nil();
    }
    char *text = lisp_write_data(args->data.cons.car);
    if (!text) return lisp_nil();
    lisp_value *result = lisp_string(text);
    free(text);
    return result;
}

static lisp_value *builtin_source_forms(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("source-forms expects exactly one string");
        return lisp_nil();
    }
    lisp_value *forms = lisp_source_forms(args->data.cons.car->data.string);
    if (!forms) return lisp_nil();
    return forms;
}

static lisp_value *builtin_source_spans(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("source-spans expects exactly one string");
        return lisp_nil();
    }
    lisp_value *spans = lisp_source_spans(args->data.cons.car->data.string);
    if (!spans) return lisp_nil();
    return spans;
}

static lisp_value *builtin_error(lisp_env *env, lisp_value *args) {
    (void)env;
    lisp_transaction_error(args->data.cons.car->data.string);
    return lisp_nil();
}

lisp_env *lisp_global_env(void) {
    static lisp_env *global = NULL;
    
    if (!global) {
        global = lisp_env_create(NULL);
        if (!global) return NULL;
        
        lisp_env_define(global, "+", lisp_builtin(builtin_add, "+"));
        lisp_env_define(global, "-", lisp_builtin(builtin_sub, "-"));
        lisp_env_define(global, "*", lisp_builtin(builtin_mul, "*"));
        lisp_env_define(global, "/", lisp_builtin(builtin_div, "/"));
        lisp_env_define(global, "=", lisp_builtin(builtin_eq, "="));
        lisp_env_define(global, "<", lisp_builtin(builtin_lt, "<"));
        lisp_env_define(global, ">", lisp_builtin(builtin_gt, ">"));
        lisp_env_define(global, "<=", lisp_builtin(builtin_lte, "<="));
        lisp_env_define(global, ">=", lisp_builtin(builtin_gte, ">="));
        lisp_env_define(global, "list", lisp_builtin(builtin_list, "list"));
        lisp_env_define(global, "car", lisp_builtin(builtin_car, "car"));
        lisp_env_define(global, "cdr", lisp_builtin(builtin_cdr, "cdr"));
        lisp_env_define(global, "cons", lisp_builtin(builtin_cons, "cons"));
        lisp_env_define(global, "print", lisp_builtin(builtin_print, "print"));
        lisp_env_define(global, "entity-create", lisp_builtin(builtin_entity_create, "entity-create"));
        lisp_env_define(global, "entity-set", lisp_builtin(builtin_entity_set, "entity-set"));
        lisp_env_define(global, "entity-get", lisp_builtin(builtin_entity_get, "entity-get"));
        
        /* Phase 2a: Standard Library */
        lisp_env_define(global, "begin", lisp_builtin(builtin_begin, "begin"));
        lisp_env_define(global, "cond", lisp_builtin(builtin_cond, "cond"));
        lisp_env_define(global, "let", lisp_builtin(builtin_let, "let"));
        lisp_env_define(global, "let*", lisp_builtin(builtin_let_star, "let*"));
        lisp_env_define(global, "letrec", lisp_builtin(builtin_letrec, "letrec"));
        lisp_env_define(global, "letrec*", lisp_builtin(builtin_letrec, "letrec*"));
        lisp_env_define(global, "set!", lisp_builtin(builtin_set, "set!"));
        lisp_env_define(global, "quasiquote",
                        lisp_builtin(builtin_quasiquote, "quasiquote"));
        lisp_env_define(global, "define-macro",
                        lisp_builtin(builtin_define_macro, "define-macro"));
        lisp_env_define(global, "defmacro",
                        lisp_builtin(builtin_define_macro, "defmacro"));
        lisp_env_define(global, "define-syntax",
                        lisp_builtin(builtin_define_syntax, "define-syntax"));
        lisp_env_define(global, "define-module",
                        lisp_builtin(builtin_define_module, "define-module"));
        lisp_env_define(global, "macroexpand",
                        lisp_builtin(builtin_macroexpand, "macroexpand"));
        lisp_env_define(global, "gensym", lisp_builtin(builtin_gensym, "gensym"));
        lisp_env_define(global, "eval", lisp_builtin(builtin_eval, "eval"));
        lisp_env_define(global, "eval-global",
                        lisp_builtin(builtin_eval_global, "eval-global"));
        lisp_env_define(global, "try-eval", lisp_builtin(builtin_try_eval, "try-eval"));
        lisp_env_define(global, "try-eval-global",
                        lisp_builtin(builtin_try_eval_global, "try-eval-global"));
        lisp_env_define(global, "load-string",
                        lisp_builtin(builtin_load_string, "load-string"));
        lisp_env_define(global, "load-string-global",
                        lisp_builtin(builtin_load_string_global, "load-string-global"));
        lisp_env_define(global, "read-data", lisp_builtin(builtin_read_data, "read-data"));
        lisp_env_define(global, "read-all", lisp_builtin(builtin_read_all, "read-all"));
        lisp_env_define(global, "bindings", lisp_builtin(builtin_bindings, "bindings"));
        lisp_env_define(global, "macro?", lisp_builtin(builtin_macro_p, "macro?"));
        lisp_env_define(global, "special-form?",
                        lisp_builtin(builtin_special_form_p, "special-form?"));
        lisp_env_define(global, "special-forms",
                        lisp_builtin(builtin_special_forms, "special-forms"));
        lisp_env_define(global, "special-form-info",
                        lisp_builtin(builtin_special_form_info, "special-form-info"));
        lisp_env_define(global, "value-location",
                        lisp_builtin(builtin_value_location, "value-location"));
        lisp_env_define(global, "values", lisp_builtin(builtin_values, "values"));
        lisp_env_define(global, "call-with-values",
                        lisp_builtin(builtin_call_with_values, "call-with-values"));
        lisp_env_define(global, "catch", lisp_builtin(builtin_catch, "catch"));
        lisp_env_define(global, "catch-result",
                        lisp_builtin(builtin_catch_result, "catch-result"));
        lisp_env_define(global, "throw", lisp_builtin(builtin_throw, "throw"));
        lisp_env_define(global, "syntax-alias",
                        lisp_builtin(builtin_syntax_alias, "syntax-alias"));
        lisp_env_define(global, "current-environment",
                        lisp_builtin(builtin_current_environment, "current-environment"));
        lisp_env_define(global, "apply", lisp_builtin(builtin_apply, "apply"));
        lisp_env_define(global, "map", lisp_builtin(builtin_map, "map"));
        lisp_env_define(global, "filter", lisp_builtin(builtin_filter, "filter"));
        lisp_env_define(global, "length", lisp_builtin(builtin_length, "length"));
        lisp_env_define(global, "reverse", lisp_builtin(builtin_reverse, "reverse"));
        lisp_env_define(global, "append", lisp_builtin(builtin_append, "append"));
        lisp_env_define(global, "and", lisp_builtin(builtin_and, "and"));
        lisp_env_define(global, "or", lisp_builtin(builtin_or, "or"));
        lisp_env_define(global, "not", lisp_builtin(builtin_not, "not"));
        lisp_env_define(global, "null?", lisp_builtin(builtin_null, "null?"));
        lisp_env_define(global, "pair?", lisp_builtin(builtin_pair, "pair?"));
        lisp_env_define(global, "number?", lisp_builtin(builtin_number_p, "number?"));
        lisp_env_define(global, "string?", lisp_builtin(builtin_string_p, "string?"));
        lisp_env_define(global, "symbol?", lisp_builtin(builtin_symbol_p, "symbol?"));
        lisp_env_define(global, "integer?", lisp_builtin(builtin_integer_p, "integer?"));
        lisp_env_define(global, "callable?", lisp_builtin(builtin_callable_p, "callable?"));
        lisp_env_define(global, "eq?", lisp_builtin(builtin_eq_p, "eq?"));
        lisp_env_define(global, "equal?", lisp_builtin(builtin_equal_p, "equal?"));
        lisp_env_define(global, "nth", lisp_builtin(builtin_nth, "nth"));
        lisp_env_define(global, "string-append", lisp_builtin(builtin_string_append, "string-append"));
        lisp_env_define(global, "string-split-lines",
                        lisp_builtin(builtin_string_split_lines, "string-split-lines"));
        lisp_env_define(global, "string-byte-length", lisp_builtin(builtin_string_byte_length, "string-byte-length"));
        lisp_env_define(global, "string-byte-take", lisp_builtin(builtin_string_byte_take, "string-byte-take"));
        lisp_env_define(global, "string-byte-drop", lisp_builtin(builtin_string_byte_drop, "string-byte-drop"));
        lisp_env_define(global, "string-utf8-pop", lisp_builtin(builtin_string_utf8_pop, "string-utf8-pop"));
        lisp_env_define(global, "string-utf8-first-char",
                        lisp_builtin(builtin_string_utf8_first_char, "string-utf8-first-char"));
        lisp_env_define(global, "string-utf8-rest",
                        lisp_builtin(builtin_string_utf8_rest, "string-utf8-rest"));
        lisp_env_define(global, "string-utf8-codepoints",
                        lisp_builtin(builtin_string_utf8_codepoints, "string-utf8-codepoints"));
        lisp_env_define(global, "string-utf8-length",
                        lisp_builtin(builtin_string_utf8_length, "string-utf8-length"));
        lisp_env_define(global, "string-utf8-take",
                        lisp_builtin(builtin_string_utf8_take, "string-utf8-take"));
        lisp_env_define(global, "string-utf8-drop",
                        lisp_builtin(builtin_string_utf8_drop, "string-utf8-drop"));
        lisp_env_define(global, "string-byte-code",
                        lisp_builtin(builtin_string_byte_code, "string-byte-code"));
        lisp_env_define(global, "string-byte-slice",
                        lisp_builtin(builtin_string_byte_slice, "string-byte-slice"));
        lisp_env_define(global, "string->number",
                        lisp_builtin(builtin_string_to_number, "string->number"));
        lisp_env_define(global, "string->symbol",
                        lisp_builtin(builtin_string_to_symbol, "string->symbol"));
        lisp_env_define(global, "write-data",
                        lisp_builtin(builtin_write_data, "write-data"));
        lisp_env_define(global, "source-forms",
                        lisp_builtin(builtin_source_forms, "source-forms"));
        lisp_env_define(global, "source-spans",
                        lisp_builtin(builtin_source_spans, "source-spans"));
        lisp_env_define(global, "error", lisp_builtin(builtin_error, "error"));
    }
    
    return global;
}
