/* Copyright 2026 Matthew Stan. PolyForm Noncommercial 1.0.0. */
#ifndef RECOMP_MOD_H
#define RECOMP_MOD_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct rmod_context rmod_context;
/* Calls on one context must be serialized. Different contexts are independent.
 * Engine and plugin callbacks must not throw across the C interface.
 * All strings are UTF-8. Error text remains valid until the next mutation. */
/* SHA-256 identity for original loaded bytes or a resolved-plan description. */
int rmod_sha256_bytes(const void* data,size_t size,uint8_t out[32]);
rmod_context* rmod_create(void);
void rmod_destroy(rmod_context*);
int rmod_initialize(rmod_context*, const char* catalog_root, const char* game_id,
                    const char* original_image_sha256);
/* Import an engine-resolved plan when the engine owns richer manifest
 * extensions. Caller must already validate catalog selection, target hash and
 * resource contents. The core binds that identity and still validates every
 * operation, expected byte, overlap and rollback during rmod_apply. */
int rmod_bind_plan(rmod_context*,const char* game_id,const char* original_sha256,
                   const char* resolved_plan_sha256);
int rmod_install(rmod_context*, const char* archive_path);
int rmod_enable(rmod_context*, const char* package, const char* feature, int enabled);
int rmod_option_set(rmod_context*, const char* package, const char* feature,
                     const char* option, const char* value);
int rmod_resource_set(rmod_context*, const char* package, const char* feature,
                       const char* resource, const char* original_image_path);
/* Reads and hashes the original image; never opens it for writing. */
int rmod_commit(rmod_context*, const char* original_image_path);
/* For container readers: hash the complete original loaded image before
 * applying any mods. Borrows the bytes for the duration of this call. */
int rmod_commit_bytes(rmod_context*, const void* data, size_t size);
/* Reuse one check of an original which the engine keeps immutable. Read the
 * complete image sequentially, starting at byte zero. Return 1 and set
 * *bytes_read (zero only at EOF, at most capacity), or return 0 on error.
 * Short reads are allowed. The core retains neither the reader nor user. */
typedef struct rmod_verified_image rmod_verified_image;
typedef int (*rmod_image_reader)(void* user, void* buffer, size_t capacity, size_t* bytes_read);
/* Returns 1 and a new image on an exact match, 0 on size or digest mismatch,
 * -1 on invalid arguments, read failure or allocation failure. Size must be
 * nonzero. On failure *out is NULL. The digest is 32 binary bytes. */
int rmod_verify_image(rmod_verified_image** out, uint64_t size, const uint8_t expected_sha256[32],
                      rmod_image_reader read, void* user);
/* Optional local cache for large data images. Zero-initialize the record
 * on first use. Under the same write exclusion as verify_image, compute a
 * fresh fingerprint over stable file identity, change metadata and the
 * complete program on every open. If any of these are unavailable, use
 * verify_image instead. Persist the record in trusted local settings only.
 * This is a performance hint, not authentication: silent changes to other
 * data without a metadata change are outside this check. Do not use it to
 * authorize content or in place of a required full integrity check.
 * Returns 2 on reuse without calling read. Otherwise runs verify_image with
 * its normal return values, updating the record only on a full match. */
typedef struct rmod_image_cache { uint8_t bytes[32]; } rmod_image_cache;
int rmod_verify_image_cached(rmod_verified_image** out, uint64_t size, const uint8_t expected_sha256[32],
                             rmod_image_reader read, void* user, const uint8_t fingerprint[32],
                             rmod_image_cache* cache);
/* Keep the same original protected against mutation from before verification
 * through use. Check it still matches the selection before each commit.
 * Only the original read is reused. The current catalog target, choices and
 * resources are checked on each commit. Destroy before releasing protection. */
int rmod_commit_verified(rmod_context*, const rmod_verified_image*);
void rmod_verified_image_destroy(rmod_verified_image*);
void rmod_identity(const rmod_context*, uint8_t out[32]);
const char* rmod_error(const rmod_context*);
typedef void (*rmod_plugin_callback)(void);
/* Only statically trusted callbacks can be selected by packages. */
int rmod_register_plugin(rmod_context*, const char* id, const char* exclusive_resource,
                          rmod_plugin_callback);
int rmod_activate(rmod_context*);
int rmod_option_get(rmod_context*, const char* id, char* out, unsigned capacity);
int rmod_asset_get(rmod_context*, const char* relative, char* out, unsigned capacity);
int rmod_resource_get(rmod_context*, const char* id, char* out, unsigned capacity);
typedef struct rmod_feature_info {
    const char* package_id;
    const char* feature_id;
    const char* name;
    const char* description;
    int enabled;
} rmod_feature_info;
/* Borrowed strings remain valid until a catalog mutation. */
size_t rmod_feature_count(rmod_context*);
int rmod_feature_at(rmod_context*, size_t index, rmod_feature_info*);

/* Additive launcher queries. No existing ABI structure changes. All returned
 * strings are borrowed until the next catalog/selection mutation on this
 * context. Queries do not persist or change selections or activate plugins. */
#define RMOD_CATALOG_QUERY_API 1
typedef struct rmod_feature_details {
    const char* package_name;
    const char* package_version;
    const char* author;
    const char* group;
    const char* channel;
    size_t option_count;
    size_t resource_count;
} rmod_feature_details;
typedef enum rmod_option_type {
    RMOD_OPTION_BOOLEAN = 0, RMOD_OPTION_CHOICE = 1, RMOD_OPTION_INTEGER = 2
} rmod_option_type;
typedef struct rmod_option_info {
    const char* id;
    const char* label;
    const char* description;
    const char* group;
    rmod_option_type type;
    const char* value;
    const char* default_value;
    int64_t min_value, max_value, step;
    size_t choice_count;
} rmod_option_info;
typedef struct rmod_choice_info {
    const char* value;
    const char* label;
} rmod_choice_info;
typedef struct rmod_resource_info {
    const char* id;
    const char* label;
    const char* description;
    const char* format;
    const char* sha256;
    const char* file_patterns;
    const char* file_description;
    const char* selected_path;
    uint64_t size;
    int required;
} rmod_resource_info;
int rmod_feature_details_get(rmod_context*, const char* package, const char* feature,
                              rmod_feature_details*);
int rmod_option_at(rmod_context*, const char* package, const char* feature,
                    size_t index, rmod_option_info*);
int rmod_choice_at(rmod_context*, const char* package, const char* feature,
                    const char* option, size_t index, rmod_choice_info*);
int rmod_resource_at(rmod_context*, const char* package, const char* feature,
                      size_t index, rmod_resource_info*);
typedef struct rmod_diagnostic_info {
    const char* package_id;
    const char* feature_id;
    const char* related_package_id;
    const char* related_feature_id;
    const char* resource;
    const char* message;
} rmod_diagnostic_info;
size_t rmod_diagnostic_count(rmod_context*);
int rmod_diagnostic_at(rmod_context*, size_t index, rmod_diagnostic_info*);

/* Opt-in, called before rmod_initialize. Without it one package that cannot be
 * read fails the whole catalog. With it the others are there, and that one is
 * left out and listed here with the reason. Nothing of it is ever used:
 * rmod_commit fails while a feature of it is enabled in the saved choices,
 * with a diagnostic for its package id, an empty feature id and the resource
 * "package:<version>". The choice survives a commit while it is disabled. */
#define RMOD_LEFT_OUT_API 1
int rmod_leave_out_unreadable(rmod_context*, int on);
typedef struct rmod_left_out_info {
    const char* package;  /* the names of its folders below packages/ */
    const char* version;  /* empty: the whole package folder is unusable */
    const char* message;
    int enabled;
} rmod_left_out_info;
/* Borrowed strings remain valid until a catalog mutation. */
size_t rmod_left_out_count(const rmod_context*);
int rmod_left_out_at(const rmod_context*, size_t index, rmod_left_out_info*);
/* Disables every feature of it. As with rmod_enable, rmod_commit saves that. */
int rmod_left_out_disable(rmod_context*, const char* package, const char* version);
/* Deletes its folder, at once, and reads the packages again. Choices that are
 * not saved yet stay. A link is deleted, never what it leads to. */
int rmod_left_out_remove(rmod_context*, const char* package, const char* version);

/* Space is a consumer-defined stable id (e.g. "ram", "cartridge"). Both are
 * valid writable destinations. Disk files are never a patch destination.
 * expected/replacement arrays must both contain size bytes. */
typedef struct rmod_patch {
    const char* space;
    uint64_t address;
    const uint8_t* expected;
    const uint8_t* replacement;
    size_t size;
} rmod_patch;
typedef struct rmod_hook {
    const char* id;
} rmod_hook;
typedef struct rmod_engine {
    void* user;
    /* Identity of the engine's loaded input, retained across in-memory mods. */
    const char* game_id;
    const char* original_image_sha256;
    /* begin holds engine mutation/execution exclusively through finish.
     * begin failure must leave the engine unchanged. */
    int (*begin)(void*);
    int (*read)(void*, const char*, uint64_t, uint8_t*, size_t);
    int (*write)(void*, const char*, uint64_t, const uint8_t*, size_t);
    int (*hook)(void*, const char*);
    /* finish(false) must roll back hook/private changes. Core restores bytes
     * before finish(false). finish(true) must be atomic and non-failing. */
    void (*finish)(void*, int committed);
} rmod_engine;
/* Validates all expected bytes and overlapping claims before mutation. On a
 * write/hook failure restores bytes and requests engine rollback. Returns -1
 * if restoration fails: caller must stop guest execution. Plan identity binds
 * the committed catalog plus exact operations, independent of host paths. */
int rmod_apply(rmod_context*, const rmod_patch*, size_t patch_count,
                 const rmod_hook*, size_t hook_count, const rmod_engine*,
                 uint8_t plan_identity[32]);
#ifdef __cplusplus
}
#endif
#endif
