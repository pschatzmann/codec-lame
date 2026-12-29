#pragma once
#include "config.h"

#if USE_STACK_HACK

#ifdef __cplusplus
extern "C"  {
#endif

/// allocates the memory, if it is not allocated yet; calls are counted
void stackhack_setup(int size);
/// releases the memory when called as often as stackhack_setup
void stackhack_end();
/// provides zeroed memory: must be released in reverse order
void* stackhack_alloc(int size);
void stackhack_free(void* ptr);

#ifdef __cplusplus
}
#endif

/* Replaces a big local array "type name dims" by memory from the stack hack:
 *   STACKHACK_ARRAY(FLOAT, x, [576]);
 *   #define x (*x_ptr)
 * The arrays must be released in reverse order with STACKHACK_FREE(x).
 */
#define STACKHACK_ARRAY(type, name, dims) \
    type (*name##_ptr) dims = stackhack_alloc(sizeof(*name##_ptr))
#define STACKHACK_FREE(name) stackhack_free(name##_ptr)

#else

#define STACKHACK_ARRAY(type, name, dims) \
    type name##_storage dims; \
    type (*name##_ptr) dims = &name##_storage
#define STACKHACK_FREE(name)
#define stackhack_setup(size)
#define stackhack_end()

#endif
