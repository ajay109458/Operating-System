#include "proc/pid.h"
#include "core/panic.h"

/* Simple bitmap PID allocator. One bit per PID; 0=free, 1=used. */

#define BITMAP_WORDS  ((PID_MAX + 1 + 63) / 64)

static uint64_t pid_bitmap[BITMAP_WORDS];
static uint32_t pid_hint = PID_MIN;   /* start search from hint for O(1) amortized */

void pid_init(void) {
    /* Mark PID 0 as permanently used (reserved) */
    pid_bitmap[0] |= 1ULL;
}

uint32_t pid_alloc(void) {
    for (uint32_t attempt = 0; attempt <= (uint32_t)(PID_MAX - PID_MIN); attempt++) {
        uint32_t candidate = PID_MIN + ((pid_hint - PID_MIN + attempt) % (PID_MAX - PID_MIN + 1));
        uint32_t word = candidate / 64;
        uint32_t bit  = candidate % 64;
        if (!(pid_bitmap[word] & (UINT64_C(1) << bit))) {
            pid_bitmap[word] |= (UINT64_C(1) << bit);
            pid_hint = (candidate >= (uint32_t)PID_MAX) ? PID_MIN : candidate + 1;
            return candidate;
        }
    }
    kernel_panic("pid_alloc: PID space exhausted (max %d processes)", PID_MAX);
}

void pid_free(uint32_t pid) {
    ASSERT(pid >= (uint32_t)PID_MIN && pid <= (uint32_t)PID_MAX);
    uint32_t word = pid / 64;
    uint32_t bit  = pid % 64;
    ASSERT(pid_bitmap[word] & (UINT64_C(1) << bit));
    pid_bitmap[word] &= ~(UINT64_C(1) << bit);
    /* Update hint to improve next allocation locality */
    if (pid < pid_hint) pid_hint = pid;
}

bool pid_in_use(uint32_t pid) {
    if (pid > (uint32_t)PID_MAX) return false;
    return !!(pid_bitmap[pid / 64] & (UINT64_C(1) << (pid % 64)));
}
