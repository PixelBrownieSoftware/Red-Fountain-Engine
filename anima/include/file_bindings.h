#pragma once
#ifndef FILE_BINDINGS_H
#define FILE_BINDINGS_H

/*
 * FILE_BINDINGS.H
 *
 * Thin platform file-I/O primitives exposed to REAL as builtins.
 *
 * Philosophy: C owns the OS calls (fopen, stat, opendir, etc.). REAL owns
 * all policy (caching, path resolution, what to load, when to reload).
 * These are the smallest possible primitives; everything above them is
 * written in REAL.
 */

#include "lisp.h"

/* (file-read path) -> string | nil */
lisp_value *file_bind_file_read(lisp_env *env, lisp_value *args);

/* (file-read-lines path) -> list-of-strings */
lisp_value *file_bind_file_read_lines(lisp_env *env, lisp_value *args);

/* (file-write path data) -> bool */
lisp_value *file_bind_file_write(lisp_env *env, lisp_value *args);

/* (file-write-bytes path bytes-list) -> bool */
lisp_value *file_bind_file_write_bytes(lisp_env *env, lisp_value *args);

/* (file-delete path) -> bool */
lisp_value *file_bind_file_delete(lisp_env *env, lisp_value *args);

/* (file-exists? path) -> bool */
lisp_value *file_bind_file_exists(lisp_env *env, lisp_value *args);

/* (file-directory? path) -> bool */
lisp_value *file_bind_file_is_directory(lisp_env *env, lisp_value *args);

/* (dir-list path) -> list-of-strings | nil */
lisp_value *file_bind_dir_list(lisp_env *env, lisp_value *args);

/* (getenv name) -> string | nil */
lisp_value *file_bind_getenv(lisp_env *env, lisp_value *args);

#endif // FILE_BINDINGS_H
