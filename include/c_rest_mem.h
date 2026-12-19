/**
 * @file c_rest_mem.h
 * @brief Memory management and tracking for the C REST framework.
 */
#ifndef C_REST_MEM_H
#define C_REST_MEM_H
/* clang-format off */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "c_rest_error.h"
#include "c_rest_export.h"
#include "c_rest_no_discard.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Internal wrapper for malloc to allow mocking. */
#ifndef CRF_INTERNAL_MALLOC
#ifdef C_REST_TESTING_MALLOC_HOOK
/** @brief Optional malloc override hook for OOM testing. */
C_REST_EXPORT extern void *(*g_crf_malloc_hook)(size_t);
/**
 * @brief Internal malloc entry point honoring g_crf_malloc_hook.
 * @param size Number of bytes to allocate.
 * @return Allocated memory pointer or NULL on failure.
 */
C_REST_EXPORT void *test_c_rest_internal_malloc(size_t size);
#define CRF_INTERNAL_MALLOC test_c_rest_internal_malloc
#else
#define CRF_INTERNAL_MALLOC malloc
#endif
#endif

/** @brief Internal wrapper for calloc to allow mocking. */
#ifndef CRF_INTERNAL_CALLOC
#ifdef C_REST_TESTING_MALLOC_HOOK
/** @brief Optional calloc override hook for OOM testing. */
C_REST_EXPORT extern void *(*g_crf_calloc_hook)(size_t, size_t);
/**
 * @brief Internal calloc entry point honoring g_crf_calloc_hook.
 * @param count Element count.
 * @param size Element byte size.
 * @return Zero-initialized memory pointer or NULL on failure.
 */
C_REST_EXPORT void *test_c_rest_internal_calloc(size_t count, size_t size);
#define CRF_INTERNAL_CALLOC test_c_rest_internal_calloc
#else
#define CRF_INTERNAL_CALLOC calloc
#endif
#endif

/** @brief Internal wrapper for realloc to allow mocking. */
#ifndef CRF_INTERNAL_REALLOC
#ifdef C_REST_TESTING_MALLOC_HOOK
/** @brief Optional realloc override hook for OOM testing. */
C_REST_EXPORT extern void *(*g_crf_realloc_hook)(void *, size_t);
/**
 * @brief Internal realloc entry point honoring g_crf_realloc_hook.
 * @param ptr Existing allocation pointer (or NULL).
 * @param size Requested new byte capacity.
 * @return Resized memory pointer or NULL on failure.
 */
C_REST_EXPORT void *test_c_rest_internal_realloc(void *ptr, size_t size);
#define CRF_INTERNAL_REALLOC test_c_rest_internal_realloc
#else
#define CRF_INTERNAL_REALLOC realloc
#endif
#endif

/** @brief Internal wrapper for free. */
#ifndef CRF_INTERNAL_FREE
#ifdef C_REST_TESTING_MALLOC_HOOK
/** @brief Optional free override hook for tracked OOM testing. */
C_REST_EXPORT extern void (*g_crf_free_hook)(void *);
/**
 * @brief Internal free entry point honoring g_crf_free_hook.
 * @param ptr Pointer to free.
 */
C_REST_EXPORT void test_c_rest_internal_free(void *ptr);
/**
 * @brief Unhooked CRT free wrapper for cross-DLL heap safety.
 * @param ptr Pointer to free.
 */
C_REST_EXPORT void test_c_rest_default_free(void *ptr);
/**
 * @brief Unhooked CRT malloc wrapper for cross-DLL heap safety.
 * @param size Number of bytes to allocate.
 * @return Allocated memory pointer or NULL.
 */
C_REST_EXPORT void *test_c_rest_default_malloc(size_t size);
/**
 * @brief Unhooked CRT calloc wrapper for cross-DLL heap safety.
 * @param count Element count.
 * @param size Element byte size.
 * @return Zero-initialized memory pointer or NULL.
 */
C_REST_EXPORT void *test_c_rest_default_calloc(size_t count, size_t size);
/**
 * @brief Unhooked CRT realloc wrapper for cross-DLL heap safety.
 * @param ptr Existing pointer (or NULL).
 * @param size Requested new byte capacity.
 * @return Resized memory pointer or NULL.
 */
C_REST_EXPORT void *test_c_rest_default_realloc(void *ptr, size_t size);
#define CRF_INTERNAL_FREE test_c_rest_internal_free
#else
#define CRF_INTERNAL_FREE free
#endif
#endif

#ifdef C_REST_MEM_INTERNAL
#ifndef CRF_MALLOC
/** @brief Allocator-internal CRT malloc hook. */
#define CRF_MALLOC CRF_INTERNAL_MALLOC
#endif
#ifndef CRF_CALLOC
/** @brief Allocator-internal CRT calloc hook. */
#define CRF_CALLOC CRF_INTERNAL_CALLOC
#endif
#ifndef CRF_REALLOC
/** @brief Allocator-internal CRT realloc hook. */
#define CRF_REALLOC CRF_INTERNAL_REALLOC
#endif
#ifndef CRF_FREE
/** @brief Allocator-internal CRT free hook. */
#define CRF_FREE CRF_INTERNAL_FREE
#endif
#endif

#if !defined(c_rest_framework_EXPORTS) &&                                      \
    defined(C_REST_TESTING_MALLOC_HOOK) &&                                     \
    !defined(C_REST_NO_REDIRECT_STD_ALLOC)
#define malloc test_c_rest_default_malloc
#define calloc test_c_rest_default_calloc
#define realloc test_c_rest_default_realloc
#define free test_c_rest_default_free
#endif

#ifdef C_REST_TESTING_MALLOC_HOOK
/** @brief Optional strdup override hook for OOM testing. */
C_REST_EXPORT extern char *(*g_crf_strdup_hook)(const char *);
#endif

/**
 * @brief Internal strdup implementation.
 * @param s String to duplicate.
 * @param out_str Pointer to store duplicated string.
 * @return C_REST_OK on success, error enum on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_internal_strdup(const char *s, char **out_str);

/**
 * @brief Initialize the memory tracker.
 * @return C_REST_OK on success, or an error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t c_rest_mem_tracker_init(void);

/**
 * @brief Allocate memory, optionally tracking the allocation.
 * @param size The number of bytes to allocate.
 * @param file The source file name where the allocation occurred.
 * @param line The line number where the allocation occurred.
 * @param out_ptr Pointer to where the allocated memory pointer will be stored.
 * @return C_REST_OK on success, or an error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_mem_malloc(size_t size, const char *file, int line, void *out_ptr);

/**
 * @brief Allocate memory for an array, optionally tracking the allocation.
 * @param count The number of elements to allocate.
 * @param size The size of each element.
 * @param file The source file name where the allocation occurred.
 * @param line The line number where the allocation occurred.
 * @param out_ptr Pointer to where the allocated memory pointer will be stored.
 * @return C_REST_OK on success, or an error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_mem_calloc(size_t count, size_t size, const char *file, int line,
                  void *out_ptr);

/**
 * @brief Reallocate memory, optionally tracking the allocation.
 * @param ptr A pointer to the previously allocated memory.
 * @param size The new size of the memory block.
 * @param file The source file name where the reallocation occurred.
 * @param line The line number where the reallocation occurred.
 * @param out_ptr Pointer to where the newly allocated memory pointer will be
 * stored.
 * @return C_REST_OK on success, or an error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_mem_realloc(void *ptr, size_t size, const char *file, int line,
                   void *out_ptr);

/**
 * @brief Duplicate a string, optionally tracking the allocation.
 * @param str The string to duplicate.
 * @param file The source file name where the allocation occurred.
 * @param line The line number where the allocation occurred.
 * @param out_str Pointer to where the newly allocated string pointer will be
 * stored.
 * @return C_REST_OK on success, or an error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_mem_strdup(const char *str, const char *file, int line, char **out_str);

/**
 * @brief Free allocated memory.
 * @param ptr A pointer to the memory to free.
 * @return C_REST_OK on success, or an error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t c_rest_mem_free(void *ptr);

/**
 * @brief Print a report of memory leaks detected by the tracker.
 * @return C_REST_OK on success, or an error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_mem_tracker_print_leaks(void);

/**
 * @brief Clean up the memory tracker and release its resources.
 * @return C_REST_OK on success, or an error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t c_rest_mem_tracker_cleanup(void);

#ifdef C_REST_MEM_TRACK
/** @brief Macro to allocate memory with tracking. */
#define C_REST_MALLOC(size, out_ptr)                                           \
  c_rest_mem_malloc(size, __FILE__, __LINE__, out_ptr)
/** @brief Macro to allocate zero-initialized memory with tracking. */
#define C_REST_CALLOC(count, size, out_ptr)                                    \
  c_rest_mem_calloc(count, size, __FILE__, __LINE__, out_ptr)
/** @brief Macro to reallocate memory with tracking. */
#define C_REST_REALLOC(ptr, size, out_ptr)                                     \
  c_rest_mem_realloc(ptr, size, __FILE__, __LINE__, out_ptr)
/** @brief Macro to free memory with tracking. */
#define C_REST_FREE(ptr) c_rest_mem_free(ptr)
#else
/** @brief Macro to allocate memory without tracking. */
#define C_REST_MALLOC(size, out_ptr)                                           \
  (((*((void **)(out_ptr))) = CRF_INTERNAL_MALLOC(size)) == NULL               \
       ? C_REST_ERROR_OOM                                                      \
       : C_REST_OK)
/** @brief Macro to allocate zero-initialized memory without tracking. */
#define C_REST_CALLOC(count, size, out_ptr)                                    \
  (((*((void **)(out_ptr))) = CRF_INTERNAL_CALLOC(count, size)) == NULL        \
       ? C_REST_ERROR_OOM                                                      \
       : C_REST_OK)
/** @brief Macro to reallocate memory without tracking. */
#define C_REST_REALLOC(ptr, size, out_ptr)                                     \
  (((*((void **)(out_ptr))) = CRF_INTERNAL_REALLOC(ptr, size)) == NULL         \
       ? C_REST_ERROR_OOM                                                      \
       : C_REST_OK)
/** @brief Macro to free memory without tracking. */
#define C_REST_FREE(ptr) CRF_INTERNAL_FREE(ptr)
#endif

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* C_REST_MEM_H */
