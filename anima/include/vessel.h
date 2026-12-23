#ifndef VESSEL_H
#define VESSEL_H

#include <stdbool.h>
#include <stddef.h>
#include "platform_driver.h"

/*
 * Red Energy Soul Vessel saves: encrypted, authenticated .resvsl containers.
 * The application key is embedded (portable/casual keylock, not DRM).
 */
struct lisp_env;
void vessel_bindings_register(struct lisp_env *env);

/* Standalone vessel store surface shared by the C bindings and native host. */
typedef struct {
    Platform *platform;
    const char *project_id;
    int save_schema;
} VesselStore;

bool vessel_store_save(const VesselStore *store, const char *slot,
                       const char *data, size_t length);
int vessel_store_load(const VesselStore *store, const char *slot,
                      char **plain_out, size_t *length_out, bool *missing_out);
bool vessel_store_path(const VesselStore *store, const char *slot,
                       char *out, size_t out_size);
bool vessel_store_directory(const VesselStore *store, char *out, size_t out_size);

#endif
