/**
 * @file crf_oom_test.h
 * @brief greatest.h tracked OOM allocator bridge for c-rest-framework tests.
 */
#ifndef CRF_OOM_TEST_H
#define CRF_OOM_TEST_H

/* clang-format off */
#include <stddef.h>
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_testing_mocks.h"
#include "greatest.h"
#ifndef CDD_DOS
#include "parson.h"
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#ifdef C_REST_TESTING_MALLOC_HOOK
/**
 * @brief Bridge malloc hook forwarding to greatest.h TRACK_ALLOC.
 * @param sz Number of bytes requested.
 * @return Tracked pointer or NULL on injected/OS OOM.
 */
static void *crf_greatest_oom_malloc(size_t sz) {
  void *p = NULL;
  greatest_err_t rc = TRACK_ALLOC(sz, &p);
  return rc == GREATEST_ERR_SUCCESS ? p : NULL;
}

/**
 * @brief Bridge calloc hook forwarding to greatest.h TRACK_CALLOC.
 * @param nmemb Element count.
 * @param sz Element byte size.
 * @return Tracked zeroed pointer or NULL on injected/OS OOM.
 */
static void *crf_greatest_oom_calloc(size_t nmemb, size_t sz) {
  void *p = NULL;
  greatest_err_t rc = TRACK_CALLOC(nmemb, sz, &p);
  return rc == GREATEST_ERR_SUCCESS ? p : NULL;
}

/**
 * @brief Bridge realloc hook forwarding to greatest.h TRACK_REALLOC.
 * @param ptr Existing tracked pointer (or NULL).
 * @param sz New byte capacity requested.
 * @return Tracked resized pointer or NULL on injected/OS OOM.
 */
static void *crf_greatest_oom_realloc(void *ptr, size_t sz) {
  void *p = NULL;
  greatest_err_t rc = TRACK_REALLOC(ptr, sz, &p);
  return rc == GREATEST_ERR_SUCCESS ? p : NULL;
}

/**
 * @brief Bridge free hook forwarding to greatest.h TRACK_FREE.
 * @param ptr Tracked pointer to release (NULL is a no-op).
 */
static void crf_greatest_oom_free(void *ptr) {
  greatest_err_t rc = TRACK_FREE(ptr);
  if (rc != GREATEST_ERR_SUCCESS) {
    return;
  }
}

/**
 * @brief Bind c-rest-framework and parson allocators to greatest.h OOM tracker.
 * @return GREATEST_ERR_SUCCESS.
 */
NO_DISCARD static greatest_err_t crf_oom_bridge_attach(void) {
  g_crf_malloc_hook = crf_greatest_oom_malloc;
  g_crf_calloc_hook = crf_greatest_oom_calloc;
  g_crf_realloc_hook = crf_greatest_oom_realloc;
  g_crf_free_hook = crf_greatest_oom_free;
  g_crf_strdup_hook = NULL;
#ifndef CDD_DOS
  if (crf_seam_bind_json_allocators() != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  json_set_allocation_functions(crf_greatest_oom_malloc, crf_greatest_oom_free);
#endif
  return GREATEST_ERR_SUCCESS;
}

/**
 * @brief Restore default unhooked allocators for c-rest-framework and parson.
 * @param udata Optional unused DEFER closure pointer.
 */
DEFER_CB(crf_oom_bridge_detach, udata) {
  if (udata != NULL) {
    g_crf_malloc_hook = NULL;
  }
  g_crf_malloc_hook = NULL;
  g_crf_calloc_hook = NULL;
  g_crf_realloc_hook = NULL;
  g_crf_free_hook = NULL;
  g_crf_strdup_hook = NULL;
#ifndef CDD_DOS
  json_set_allocation_functions(test_c_rest_default_malloc,
                                test_c_rest_default_free);
#endif
}
#endif /* C_REST_TESTING_MALLOC_HOOK */

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* CRF_OOM_TEST_H */
