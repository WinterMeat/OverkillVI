/* Public header must remain consumable by a C caller with the original table prefix. */
#include "include/overkill_gore_api.h"
#include <stddef.h>
typedef char handle_size_is_16[sizeof(OverkillHandle)==16 ? 1 : -1];
typedef char vector_size_is_12[sizeof(OverkillVec3)==12 ? 1 : -1];
typedef char table_size_is_16[sizeof(OverkillGoreV1)==16 ? 1 : -1];
typedef char bite_offset_is_8[offsetof(OverkillGoreV1,bite)==8 ? 1 : -1];
int detects_aftermath(const OverkillGoreV1* api)
{
    return api && api->size>=sizeof(OverkillGoreV1) &&
        api->version>=OVERKILL_GORE_REVISION_SURVIVOR_AFTERMATH && api->bite;
}
