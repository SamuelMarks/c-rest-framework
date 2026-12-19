/* clang-format off */
#define C_REST_NO_REDIRECT_STD_ALLOC
#define C_REST_MEM_INTERNAL 1
#include "c_rest_testing_mocks.h"
#include "c_rest_error.h"
#include "c_rest_mem.h"
#ifdef C_REST_TESTING_MALLOC_HOOK
C_REST_EXPORT void *(*g_crf_malloc_hook)(size_t) = NULL;
C_REST_EXPORT void *(*g_crf_calloc_hook)(size_t, size_t) = NULL;
C_REST_EXPORT void *(*g_crf_realloc_hook)(void *, size_t) = NULL;
C_REST_EXPORT void (*g_crf_free_hook)(void *) = NULL;
C_REST_EXPORT char *(*g_crf_strdup_hook)(const char *) = NULL;

C_REST_EXPORT void *test_c_rest_internal_malloc(size_t size) {
  if (g_crf_malloc_hook) return g_crf_malloc_hook(size);
  return malloc(size);
}

C_REST_EXPORT void *test_c_rest_internal_calloc(size_t count, size_t size) {
  if (g_crf_calloc_hook) return g_crf_calloc_hook(count, size);
  return calloc(count, size);
}

C_REST_EXPORT void *test_c_rest_internal_realloc(void *ptr, size_t size) {
  if (g_crf_realloc_hook) return g_crf_realloc_hook(ptr, size);
  return realloc(ptr, size);
}

C_REST_EXPORT void test_c_rest_internal_free(void *ptr) {
  if (g_crf_free_hook) {
    g_crf_free_hook(ptr);
    return;
  }
  free(ptr);
}

C_REST_EXPORT void test_c_rest_default_free(void *ptr) {
  free(ptr);
}

C_REST_EXPORT void *test_c_rest_default_malloc(size_t size) {
  return malloc(size);
}

C_REST_EXPORT void *test_c_rest_default_calloc(size_t count, size_t size) {
  return calloc(count, size);
}

C_REST_EXPORT void *test_c_rest_default_realloc(void *ptr, size_t size) {
  return realloc(ptr, size);
}
#endif

#include "c_rest_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "c_rest_log.h"
/* clang-format on */

#ifdef C_REST_TESTING_MALLOC_HOOK
#ifndef c_rest_mutex_lock
#define c_rest_mutex_lock crf_seam_mem_lock
#endif
#ifndef c_rest_mutex_unlock
#define c_rest_mutex_unlock crf_seam_mem_unlock
#endif
#ifndef c_rest_mutex_destroy
#define c_rest_mutex_destroy crf_seam_mem_destroy
#endif
#endif

c_rest_error_t c_rest_internal_strdup(const char *s, char **out_str) {
  size_t len;
  char *dup;
  if (!s || !out_str)
    return C_REST_ERROR_GENERIC;
  *out_str = NULL;
  len = strlen(s) + 1;
  dup = (char *)CRF_MALLOC(len);
  if (!dup)
    return C_REST_ERROR_OOM;
#if defined(_MSC_VER)
  strcpy_s(dup, len, s);
#else
  memcpy(dup, s, len);
#endif
  *out_str = dup;
  return C_REST_OK;
}

typedef struct c_rest_mem_node {
  void *ptr;
  size_t size;
  const char *file;
  int line;
  struct c_rest_mem_node *next;
} c_rest_mem_node;

static c_rest_mem_node *mem_list = NULL;
static c_rest_mutex_t mem_mutex = (c_rest_mutex_t)-1;
C_REST_EXPORT c_rest_mutex_t *g_crf_mem_mutex_ptr = &mem_mutex;
C_REST_EXPORT int mem_initialized = 0;

c_rest_error_t c_rest_mem_tracker_init(void) {
  c_rest_error_t rc;
  if (mem_initialized)
    return C_REST_OK;
  rc = c_rest_mutex_create(&mem_mutex);
  if (rc != C_REST_OK) {
    return rc;
  }
  mem_initialized = 1;
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t add_node(void *ptr, size_t size,
                                          const char *file, int line) {
  c_rest_mem_node *node;
  c_rest_error_t rc;
  if (!mem_initialized)
    return C_REST_ERROR_GENERIC;

  node = (c_rest_mem_node *)CRF_MALLOC(sizeof(c_rest_mem_node));
  if (!node) {
    return C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
  }

  node->ptr = ptr;
  node->size = size;
  node->file = file;
  node->line = line;

  rc = c_rest_mutex_lock(mem_mutex);
  if (rc != C_REST_OK) {
    CRF_FREE(node);
    return rc;
  }
  node->next = mem_list;
  mem_list = node;
  rc = c_rest_mutex_unlock(mem_mutex);
  if (rc != C_REST_OK) {
    mem_list = node->next;
    CRF_FREE(node);
    return rc;
  }
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t remove_node(void *ptr, int *out_can_free) {
  c_rest_mem_node *curr;
  c_rest_mem_node *prev = NULL;

  c_rest_error_t rc;

  *out_can_free = 0;
  if (!mem_initialized)
    return C_REST_ERROR_GENERIC;

  rc = c_rest_mutex_lock(mem_mutex);
  if (rc != C_REST_OK)
    return rc;

  *out_can_free = 1;
  curr = mem_list;
  while (curr) {
    if (curr->ptr == ptr) {
      if (prev) {
        prev->next = curr->next;
      } else {
        mem_list = curr->next;
      }
      CRF_FREE(curr);
      break;
    }
    prev = curr;
    curr = curr->next;
  }
  rc = c_rest_mutex_unlock(mem_mutex);
  if (rc != C_REST_OK)
    return rc;
  return C_REST_OK;
}

c_rest_error_t c_rest_mem_malloc(size_t size, const char *file, int line,
                                 void *out_ptr) {
  void **real_out = (void **)out_ptr;
  void *ptr;
  c_rest_error_t rc;
  if (!real_out)
    return C_REST_ERROR_GENERIC;
  ptr = CRF_MALLOC(size);
  if (!ptr) {
    return C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
  }
  rc = add_node(ptr, size, file, line);
  if (rc != C_REST_OK) {
    CRF_FREE(ptr);
    return rc;
  }
  *real_out = ptr;
  return C_REST_OK;
}

c_rest_error_t c_rest_mem_calloc(size_t count, size_t size, const char *file,
                                 int line, void *out_ptr) {
  void **real_out = (void **)out_ptr;
  void *ptr;
  c_rest_error_t rc;
  if (!real_out)
    return C_REST_ERROR_GENERIC;
  if (size != 0 && count > ((size_t)-1) / size)
    return C_REST_ERROR_OOM;
  ptr = CRF_CALLOC(count, size);
  if (!ptr) {
    return C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_CALLOC failed");
  }
  rc = add_node(ptr, count * size, file, line);
  if (rc != C_REST_OK) {
    CRF_FREE(ptr);
    return rc;
  }
  *real_out = ptr;
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t c_rest_mem_free_internal(void *ptr,
                                                          void **out_zero);

c_rest_error_t c_rest_mem_realloc(void *ptr, size_t size, const char *file,
                                  int line, void *out_ptr) {
  void **real_out = (void **)out_ptr;
  c_rest_mem_node *curr;
  void *new_ptr;
  c_rest_error_t rc;

  if (!real_out)
    return C_REST_ERROR_GENERIC;

  if (!mem_initialized) {
    new_ptr = CRF_REALLOC(ptr, size);
    if (!new_ptr) {
      return C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_REALLOC failed");
    }
    *real_out = new_ptr;
    return C_REST_OK;
  }

  if (!ptr) {
    rc = c_rest_mem_malloc(size, file, line, out_ptr);
    if (rc != C_REST_OK)
      return rc;
    return C_REST_OK;
  }
  if (size == 0) {
    return c_rest_mem_free_internal(ptr, real_out);
  }

  rc = c_rest_mutex_lock(mem_mutex);
  if (rc != C_REST_OK)
    return rc;
  curr = mem_list;
  while (curr) {
    if (curr->ptr == ptr) {
      break;
    }
    curr = curr->next;
  }

  new_ptr = CRF_REALLOC(ptr, size);
  if (!new_ptr) {
    rc = c_rest_mutex_unlock(mem_mutex);
    if (rc != C_REST_OK)
      return rc;
    return C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_REALLOC failed");
  }
  if (curr) {
    curr->ptr = new_ptr;
    curr->size = size;
    curr->file = file;
    curr->line = line;
  }
  *real_out = new_ptr;
  rc = c_rest_mutex_unlock(mem_mutex);
  if (rc != C_REST_OK)
    return rc;
  return C_REST_OK;
}
c_rest_error_t c_rest_mem_strdup(const char *str, const char *file, int line,
                                 char **out_str) {
  size_t len;
  char *ptr = NULL;
  c_rest_error_t rc;

  if (!str || !out_str)
    return C_REST_ERROR_GENERIC;

  len = strlen(str) + 1;
#ifdef C_REST_TESTING_MALLOC_HOOK
  if (g_crf_strdup_hook) {
    ptr = g_crf_strdup_hook(str);
    if (!ptr)
      return C_REST_ERROR_OOM;
  } else
#endif
  {
    rc = c_rest_internal_strdup(str, &ptr);
    if (rc != C_REST_OK)
      return rc;
  }

  rc = add_node(ptr, len, file, line);
  if (rc != C_REST_OK) {
    CRF_FREE(ptr);
    return rc;
  }
  *out_str = ptr;
  return C_REST_OK;
}

/**
 * @brief Internal tracked memory deallocation helper clearing caller pointer on
 * actual deallocation.
 * @param ptr Pointer to memory block to free.
 * @param out_zero Receives NULL when the underlying memory block was freed (or
 * NULL no-op).
 * @return C_REST_OK on success, or error code if mutex/tracking failed.
 */
static NO_DISCARD c_rest_error_t c_rest_mem_free_internal(void *ptr,
                                                          void **out_zero) {
#ifdef C_REST_TESTING_MALLOC_HOOK
  goto do_free;
#else
  if (!ptr) {
    *out_zero = NULL;
    return C_REST_OK;
  }
  goto do_free;
#endif
do_free: {
  c_rest_error_t rc;
  int can_free = 0;
  rc = remove_node(ptr, &can_free);
  if (rc != C_REST_OK) {
    if (can_free) {
      CRF_FREE(ptr);
      *out_zero = NULL;
    }
    return rc;
  }
  CRF_FREE(ptr);
  *out_zero = NULL;
  return C_REST_OK;
}
}

c_rest_error_t c_rest_mem_free(void *ptr) {
  void *dummy_out = ptr;
  return c_rest_mem_free_internal(ptr, &dummy_out);
}

c_rest_error_t c_rest_mem_tracker_print_leaks(void) {
  c_rest_mem_node *curr;
  int count = 0;
  size_t total_leaked = 0;

  c_rest_error_t rc;

  if (!mem_initialized)
    return C_REST_OK;

  rc = c_rest_mutex_lock(mem_mutex);
  if (rc != C_REST_OK)
    return rc;
  curr = mem_list;
  while (curr) {
    fprintf(stderr,
            "Leak: " C_REST_FMT_SIZE_T " bytes at %p, allocated in %s:%d\n",
            CAST_SIZE_T(curr->size), curr->ptr, curr->file, curr->line);
    total_leaked += curr->size;
    count++;
    curr = curr->next;
  }
  rc = c_rest_mutex_unlock(mem_mutex);
  if (rc != C_REST_OK)
    return rc;

#ifdef C_REST_TESTING_MALLOC_HOOK
  goto print_leaks;
#else
  if (count > 0)
    goto print_leaks;
  goto skip_leaks;
#endif
print_leaks: {
  fprintf(stderr, "Total Leaks: %d (" C_REST_FMT_SIZE_T " bytes)\n", count,
          CAST_SIZE_T(total_leaked));
}
#ifndef C_REST_TESTING_MALLOC_HOOK
skip_leaks: { /* No memory leaks detected. */
}
#endif

  if (count > 0)
    return C_REST_ERROR_GENERIC;
  return C_REST_OK;
}

c_rest_error_t c_rest_mem_tracker_cleanup(void) {
  c_rest_mem_node *curr;
  c_rest_mem_node *next;
  c_rest_error_t err_rc = C_REST_OK;
  c_rest_error_t rc;

  if (!mem_initialized)
    return C_REST_OK;

  rc = c_rest_mutex_lock(mem_mutex);
  if (rc != C_REST_OK)
    return rc;

  curr = mem_list;
  while (curr) {
    next = curr->next;
    CRF_FREE(curr);
    curr = next;
  }
  mem_list = NULL;

  rc = c_rest_mutex_unlock(mem_mutex);
  if (rc != C_REST_OK) {
    err_rc = rc;
    goto mem_cleanup_destroy;
  }

mem_cleanup_destroy:
  rc = c_rest_mutex_destroy(mem_mutex);
  if (rc != C_REST_OK) {
    if (err_rc == C_REST_OK) {
      err_rc = rc;
    }
    goto mem_cleanup_done;
  }

mem_cleanup_done:
  mem_mutex = (c_rest_mutex_t)-1;
  mem_initialized = 0;
  if (err_rc != C_REST_OK)
    return err_rc;
  return rc;
}
