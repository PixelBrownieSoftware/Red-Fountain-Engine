#include "inverse_parser.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

ip_menu *ip_menu_create(void) {
    ip_menu *menu = malloc(sizeof(ip_menu));
    menu->options = malloc(sizeof(ip_option) * 10);
    menu->option_count = 0;
    menu->capacity = 10;
    return menu;
}

void ip_menu_add_option(ip_menu *menu, const char *action,
                        ip_condition *conditions, int condition_count) {
    if (menu->option_count >= menu->capacity) {
        menu->capacity *= 2;
        menu->options = realloc(menu->options, sizeof(ip_option) * menu->capacity);
    }
    
    ip_option *opt = &menu->options[menu->option_count];
    opt->action = malloc(strlen(action) + 1);
    strcpy((char *)opt->action, action);
    
    opt->conditions = conditions;
    opt->condition_count = condition_count;
    opt->enabled = 0;
    
    menu->option_count++;
}

void ip_menu_filter(ip_menu *menu, lisp_env *env) {
    for (int i = 0; i < menu->option_count; i++) {
        ip_option *opt = &menu->options[i];
        int enabled = 1;  /* Assume enabled unless a condition fails */
        
        /* Check all conditions */
        for (int j = 0; j < opt->condition_count; j++) {
            ip_condition *cond = &opt->conditions[j];
            
            if (cond->check_fn) {
                lisp_value *result = cond->check_fn(env);
                
                /* Check if result is truthy */
                int is_true = result->type != LISP_NIL &&
                             !(result->type == LISP_BOOL && !result->data.boolean);
                
                lisp_release(&result);
                
                if (!is_true) {
                    enabled = 0;
                    break;
                }
            }
        }
        
        opt->enabled = enabled;
    }
}

void ip_menu_print(ip_menu *menu) {
    printf("\n=== Available Actions ===\n");
    int idx = 1;
    
    for (int i = 0; i < menu->option_count; i++) {
        if (menu->options[i].enabled) {
            printf("[%d] %s\n", idx++, menu->options[i].action);
        }
    }
    printf("\n> ");
    fflush(stdout);
}

void ip_menu_release(ip_menu **menu) {
    if (!*menu) return;
    
    for (int i = 0; i < (*menu)->option_count; i++) {
        free((void *)(*menu)->options[i].action);
        if ((*menu)->options[i].conditions) {
            free((*menu)->options[i].conditions);
        }
    }
    
    free((*menu)->options);
    free(*menu);
    *menu = NULL;
}

lisp_value *ip_menu_get_enabled_actions(ip_menu *menu) {
    lisp_value *result = lisp_nil();
    
    for (int i = menu->option_count - 1; i >= 0; i--) {
        if (menu->options[i].enabled) {
            lisp_value *action_sym = lisp_symbol(menu->options[i].action);
            result = lisp_cons(action_sym, result);
            lisp_release(&action_sym);
        }
    }
    
    return result;
}

lisp_value *ip_menu_from_lisp(lisp_env *env, lisp_value *menu_expr) {
    /* This will be called from Lisp to create a menu
     * Format: (menu 
     *   (action "attack" ((has-weapon? ()) (target-alive? ())))
     *   (action "defend" ((has-shield? ())))
     *   (action "flee" ()))
     */
    (void)env;
    (void)menu_expr;
    
    /* TODO: Parse Lisp structure and build menu */
    return lisp_nil();
}
