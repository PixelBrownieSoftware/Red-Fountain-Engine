#ifndef INVERSE_PARSER_H
#define INVERSE_PARSER_H

#include "lisp.h"

/* Inverse Parser for Lisp - Grammar-based option filtering
 *
 * Purpose: Filter valid options based on context
 * - Game state checked against grammar rules
 * - Only valid actions presented to user
 * - Builds commands step-by-step without invalid syntax
 *
 * Based on: https://www.erasmatazz.com/library/the-journal-of-computer/jcgd-volume-6/how-to-build-an-inverse.html
 */

typedef struct {
    const char *name;
    lisp_value *(*check_fn)(lisp_env *env);  /* Returns truthy/falsy */
} ip_condition;

typedef struct {
    const char *action;
    ip_condition *conditions;
    int condition_count;
    int enabled;
} ip_option;

typedef struct {
    ip_option *options;
    int option_count;
    int capacity;
} ip_menu;

/* Create/destroy menus */
ip_menu *ip_menu_create(void);
void ip_menu_add_option(ip_menu *menu, const char *action, 
                        ip_condition *conditions, int condition_count);
void ip_menu_filter(ip_menu *menu, lisp_env *env);
void ip_menu_print(ip_menu *menu);
void ip_menu_release(ip_menu **menu);

/* Lisp integration - Create menu from Lisp code */
lisp_value *ip_menu_from_lisp(lisp_env *env, lisp_value *menu_expr);

/* Get enabled options as Lisp list */
lisp_value *ip_menu_get_enabled_actions(ip_menu *menu);

#endif
