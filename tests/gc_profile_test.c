#include "lisp.h"
#include <stdint.h>
#include <stdio.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "GC profile check failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static uint64_t fake_step = 100;
static uint64_t fake_clock(void) {
    static uint64_t now = 1000;
    now += fake_step;
    return now;
}

static int check_indexed_environments(void) {
    size_t before = lisp_gc_live_objects();
    lisp_env *parent = lisp_env_create(NULL);
    lisp_env *child = lisp_env_create(parent);
    char name[32];
    for (int i = 0; i < 100; i++) {
        snprintf(name, sizeof(name), "binding-%d", i);
        lisp_value *value = lisp_number(i);
        lisp_env_define(parent, name, value);
        lisp_release(&value);
    }
    for (int i = 0; i < 100; i++) {
        snprintf(name, sizeof(name), "binding-%d", i);
        CHECK(lisp_env_contains(child, name, false));
        CHECK(!lisp_env_contains(child, name, true));
        CHECK(lisp_env_lookup(child, name)->data.number == i);
    }
    lisp_env_define(child, "binding-0", lisp_nil());
    CHECK(lisp_env_contains(child, "binding-0", true));
    CHECK(lisp_env_lookup(child, "binding-0")->type == LISP_NIL);
    CHECK(lisp_transaction_begin());
    lisp_value *replacement = lisp_number(123);
    lisp_env_define(parent, "binding-10", replacement);
    lisp_env_define(parent, "temporary", replacement);
    lisp_release(&replacement);
    lisp_transaction_finish(false);
    CHECK(lisp_env_lookup(parent, "binding-10")->data.number == 10);
    CHECK(!lisp_env_contains(parent, "temporary", true));
    for (int i = 0; i < 100; i++) {
        snprintf(name, sizeof(name), "binding-%d", i);
        CHECK(lisp_env_lookup(parent, name)->data.number == i);
    }
    CHECK(lisp_transaction_begin());
    replacement = lisp_number(456);
    lisp_env_define(parent, "temporary", replacement);
    lisp_release(&replacement);
    lisp_transaction_finish(true);
    CHECK(lisp_env_lookup(parent, "temporary")->data.number == 456);
    lisp_env_release(&child);
    lisp_env_release(&parent);
    CHECK(lisp_gc_live_objects() == before);

    parent = lisp_env_create(NULL);
    for (int i = 0; i < 15; i++) {
        snprintf(name, sizeof(name), "binding-%d", i);
        lisp_env_define(parent, name, lisp_nil());
    }
    CHECK(lisp_transaction_begin());
    lisp_env_define(parent, "temporary", lisp_nil());
    lisp_transaction_finish(false);
    CHECK(!lisp_env_contains(parent, "temporary", true));
    CHECK(lisp_env_contains(parent, "binding-0", true));
    lisp_env_define(parent, "temporary", lisp_nil());
    CHECK(lisp_env_contains(parent, "temporary", true));
    lisp_env_release(&parent);
    CHECK(lisp_gc_live_objects() == before);

    lisp_gc_pause();
    parent = lisp_env_create(NULL);
    for (int i = 0; i < 16; i++) {
        snprintf(name, sizeof(name), "binding-%d", i);
        lisp_env_define(parent, name, lisp_nil());
    }
    lisp_value *function = lisp_function(lisp_nil(), lisp_nil(), parent);
    lisp_env_define(parent, "cycle", function);
    lisp_release(&function);
    lisp_env_release(&parent);
    lisp_gc_resume();
    lisp_gc_collect_now();
    CHECK(lisp_gc_live_objects() == before);
    return 0;
}

int main(void) {
    CHECK(check_indexed_environments() == 0);
    size_t before = lisp_gc_live_objects();
    lisp_gc_profile_enable(fake_clock);

    lisp_gc_pause();
    lisp_value *cycle = lisp_cons(lisp_nil(), lisp_nil());
    cycle->data.cons.cdr = lisp_retain(cycle);
    lisp_release(&cycle);
    lisp_gc_resume();
    CHECK(lisp_gc_profile_current().collections == 0);
    lisp_gc_collect_now();
    CHECK(lisp_gc_profile_elapsed_ns() == 100);
    lisp_gc_profile collected = lisp_gc_profile_take();
    CHECK(collected.collections == 1 && collected.failed == 0);
    CHECK(collected.scanned == 1 && collected.reclaimed == 1);
    CHECK(collected.empty == 0 && collected.allocated == 1 && collected.freed == 1);
    CHECK(collected.elapsed_ns == 100 && collected.max_ns == 100);
    CHECK(collected.under_1ms == 1 && collected.under_5ms == 0);
    CHECK(lisp_gc_profile_elapsed_ns() == 0);
    CHECK(lisp_gc_live_objects() == before);

    lisp_value *root = lisp_cons(lisp_nil(), lisp_nil());
    lisp_value *number = lisp_number(12);
    lisp_gc_census census = lisp_gc_census_snapshot();
    CHECK(census.total == before + 2 && census.values[LISP_CONS] == 1);
    CHECK(census.values[LISP_NUMBER] == 1 && census.other_values == 0);
    lisp_value *reference = lisp_retain(root);
    lisp_release(&reference);
    CHECK(lisp_gc_profile_current().collections == 0);
    lisp_gc_collect_now();
    CHECK(lisp_gc_profile_current().collections == 1);
    lisp_gc_profile retained = lisp_gc_profile_take();
    CHECK(retained.collections == 1 && retained.scanned == 2 && retained.reclaimed == 0);
    CHECK(retained.empty == 1 && retained.allocated == 2 && retained.freed == 0);
    CHECK(lisp_gc_profile_take().collections == 0);
    lisp_release(&number);
    lisp_release(&root);
    CHECK(lisp_gc_profile_take().freed == 2);
    lisp_gc_profile_enable(NULL);
    CHECK(lisp_gc_live_objects() == before);

    root = lisp_cons(lisp_nil(), lisp_nil());
    lisp_gc_profile_enable(fake_clock);
    reference = lisp_retain(root);
    lisp_release(&reference);
    lisp_gc_collect_now();
    retained = lisp_gc_profile_take();
    CHECK(retained.scanned == 1 && retained.allocated == 0);
    lisp_release(&root);
    CHECK(lisp_gc_profile_take().freed == 1);
    lisp_gc_profile_enable(NULL);

    root = lisp_cons(lisp_nil(), lisp_nil());
    lisp_gc_profile_enable(fake_clock);
    uint64_t durations[] = {999999, 1000000, 4999999, 5000000, 19999999, 20000000};
    for (size_t i = 0; i < sizeof(durations) / sizeof(durations[0]); i++) {
        fake_step = durations[i];
        reference = lisp_retain(root);
        lisp_release(&reference);
        lisp_gc_collect_now();
    }
    retained = lisp_gc_profile_take();
    CHECK(retained.collections == 6 && retained.empty == 6);
    CHECK(retained.under_1ms == 1 && retained.under_5ms == 2);
    CHECK(retained.under_20ms == 2 && retained.at_least_20ms == 1);
    lisp_release(&root);
    lisp_gc_profile_enable(NULL);
    CHECK(lisp_gc_live_objects() == before);
    return 0;
}
