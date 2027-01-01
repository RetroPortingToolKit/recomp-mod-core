#include "recomp_mod.h"

/* One byte at a time. Failures at EOF must not issue a result even if the
 * preceding bytes already have the expected digest. */
struct source { size_t pos; int eof; };
static int next(void* user, void* buffer, size_t capacity, size_t* count) {
    struct source* s = user;
    if (s->pos < 3 && capacity) {
        *(char*)buffer = "abc"[s->pos++];
        *count = 1;
        return 1;
    }
    *count = s->eof == 2 ? capacity + 1 : 0;
    return s->eof != 1;
}

int main(void) {
    rmod_context* context = rmod_create();
    if (!context) return 1;
    if (rmod_initialize(context, "unused", "fixture", "invalid-hash")) return 2;
    if (!rmod_error(context) || !rmod_error(context)[0]) return 3;
    uint8_t digest[32];
    struct source s = {0, 0};
    rmod_verified_image* image = NULL;
    if (!rmod_sha256_bytes("abc", 3, digest)) return 4;
    if (rmod_verify_image(&image, 3, digest, next, &s) != 1 || !image) return 5;
    if (rmod_commit_verified(context, image)) return 6;
    rmod_verified_image_destroy(image);
    image = NULL;
    s.pos = 0;
    if (rmod_verify_image(&image, 2, digest, next, &s) != 0 || image) return 7;
    s.pos = 0;
    if (rmod_verify_image(&image, 4, digest, next, &s) != 0 || image) return 8;
    for (s.eof = 1; s.eof <= 2; ++s.eof) {
        s.pos = 0;
        if (rmod_verify_image(&image, 3, digest, next, &s) != -1 || image) return 9;
    }
    s.pos = 0;
    s.eof = 0;
    digest[0] ^= 1;
    if (rmod_verify_image(&image, 3, digest, next, &s) != 0 || image) return 10;
    if (rmod_verify_image(&image, 0, digest, next, &s) != -1 || image) return 11;
    if (rmod_verify_image(&image, 3, digest, NULL, &s) != -1 || image) return 12;
    digest[0] ^= 1;
    rmod_image_cache cache = {{0}};
    uint8_t stamp[32] = {1};
    s.pos = 0;
    if (rmod_verify_image_cached(&image, 3, digest, next, &s, stamp, &cache) != 1 || s.pos != 3) return 13;
    rmod_verified_image_destroy(image);
    s.pos = 0;
    if (rmod_verify_image_cached(&image, 3, digest, next, &s, stamp, &cache) != 2 || !image || s.pos) return 14;
    rmod_verified_image_destroy(image);
    stamp[0]++;
    s.eof = 1;
    if (rmod_verify_image_cached(&image, 3, digest, next, &s, stamp, &cache) != -1 || image) return 15;
    s.eof = 0;
    s.pos = 0;
    if (rmod_verify_image_cached(&image, 3, digest, next, &s, stamp, &cache) != 1 || s.pos != 3) return 16;
    rmod_verified_image_destroy(image);
    s.pos = 0;
    if (rmod_verify_image_cached(&image, 4, digest, next, &s, stamp, &cache) || image) return 17;
    s.pos = 0;
    digest[0] ^= 1;
    if (rmod_verify_image_cached(&image, 3, digest, next, &s, stamp, &cache) || image) return 18;
    digest[0] ^= 1;
    s.pos = 0;
    cache.bytes[0] ^= 1;
    if (rmod_verify_image_cached(&image, 3, digest, next, &s, stamp, &cache) != 1 || s.pos != 3) return 19;
    rmod_verified_image_destroy(image);
    rmod_verified_image_destroy(NULL);
    rmod_destroy(context);
    rmod_destroy(0);
    return 0;
}
