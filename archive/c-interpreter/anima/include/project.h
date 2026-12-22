#ifndef PROJECT_H
#define PROJECT_H

#include <stdbool.h>
#include <stddef.h>
#include "lisp.h"

#define PROJECT_PATH_MAX 1024
#define PROJECT_FILES_MAX 64

typedef struct ProjectManifest {
    char id[128];
    char title[256];
    char entry[512];
    char files[PROJECT_FILES_MAX][512];
    int file_count;
    int save_schema;
} ProjectManifest;

/* If spec names a directory or a manifest file, resolve it to a manifest path. */
bool project_spec_to_manifest(const char *spec, char *out, size_t out_size);
bool project_read_manifest(const char *manifest_path, ProjectManifest *out);
bool project_manifest_root(const char *manifest_path, char *out, size_t out_size);
bool project_join_path(const char *root, const char *path, char *out, size_t out_size);
bool project_relative_path_ok(const char *path);

/* REAL bindings: project-file, project-id, engine-world-project-entries,
 * engine-world-project-entries-in, engine-run-project-test. */
void project_bindings_register(lisp_env *env);

#endif
