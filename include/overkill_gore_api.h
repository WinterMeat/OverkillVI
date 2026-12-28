#ifndef OVERKILL_GORE_API_V1
#define OVERKILL_GORE_API_V1

#include <stdint.h>

#if defined(_WIN32)
#define OVERKILL_GORE_CALL __cdecl
#else
#define OVERKILL_GORE_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OverkillHandle { uint64_t lo, hi; } OverkillHandle;
typedef struct OverkillVec3 { float x, y, z; } OverkillVec3;
enum { OVERKILL_BITE_KILL = 1u << 0 };
enum {
    OVERKILL_GORE_REVISION_SURVIVOR_AFTERMATH = 2,
    OVERKILL_GORE_REVISION_CURRENT = 2
};

/* Discover overkill_gore_get_v1 with GetProcAddress on loaded modules. Only the running copy
 * returns a table. Refresh discovery after reloads; never keep pointers into an unloaded DLL.
 * The V1 name describes the unchanged C ABI layout. version is its compatible feature revision.
 * There is no change to struct size, offsets, calling convention or limb-mask results in revision 2.
 */
typedef struct OverkillGoreV1 {
    uint32_t size;
    uint32_t version;
    /* Game/script thread only. Remove parts within radius of at; a torso/root contact bursts the body.
     * Return >0: accepted limb mask; 0: no new cut, disabled or protected; <0: unavailable/faulted.
     * A positive revision-2 result includes normal aftermath by default, even with flags=0:
     * SurviveHandFoot / SurviveLimb, FatalCuts, DyingState, delayed fatal cuts and blood pools.
     * Callers must not replace accepted aftermath with ragdoll, recovery or flee tasks.
     * Protected player/companion/story characters are refused. attacker may be NULL.
     */
    int64_t(OVERKILL_GORE_CALL* bite)(const OverkillHandle* ped, const OverkillHandle* attacker,
                                   const OverkillVec3* at, float radius, uint32_t flags);
} OverkillGoreV1;
typedef const OverkillGoreV1*(OVERKILL_GORE_CALL* OverkillGoreGetV1)(void);

#ifdef __cplusplus
}
#endif
#endif
