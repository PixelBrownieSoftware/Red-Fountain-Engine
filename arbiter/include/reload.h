#ifndef LISP_RELOAD_H
#define LISP_RELOAD_H

#include "lisp.h"

/*
 * RELOAD.H
 * 
 * Hot-reload system for REAL Lisp code.
 * Allows editing .real files and re-evaluating them in a running environment.
 * 
 * Key behavior:
 *  - Reads file from disk
 *  - Parses all S-expressions
 *  - Evaluates each in the given environment
 *  - Preserves game state (entities, variables)
 *  - Only updates function/variable definitions
 *  - Syntax and detected evaluation errors roll back binding changes
 */

/*
 * Reload a file into the given Lisp environment.
 * - Reads file from disk
 * - Parses and evaluates all expressions
 * - Preserves existing bindings (can be overwritten by file content)
 * - Parses the entire file before evaluation
 * - Rolls back environment/entity bindings on detected evaluation errors
 * - External side effects such as printing cannot be rolled back
 * 
 * Returns the last evaluated expression, or NULL on error.
 */
lisp_value *lisp_reload_file(lisp_env *env, const char *path);

/* Validator runs inside the transaction; returning false rejects the reload. */
lisp_value *lisp_reload_file_validated(lisp_env *env, const char *path,
                                       bool (*validate)(lisp_env *, void *),
                                       void *context);
/* Reload several files atomically in one transaction. */
lisp_value *lisp_reload_files(lisp_env *env, const char *const *paths, size_t count,
                              bool (*validate)(lisp_env *, void *), void *context);

/*
 * Load file content from disk into a string.
 * Caller must free the returned string with free().
 * Returns NULL if file doesn't exist or can't be read.
 */
char *lisp_read_file(const char *path);
/* Parse exactly one passive data expression without evaluating it. */
lisp_value *lisp_read_data_file(const char *path);

#endif
