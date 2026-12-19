/* clang-format off */
#define C_REST_NO_REDIRECT_STD_ALLOC
#define C_REST_MEM_INTERNAL 1
#include "c_rest_error.h"
#include "greatest.h"
#include <string.h>

#undef C_REST_EXPORT
#define C_REST_EXPORT

#include "c_rest_mem.h"
#include "c_rest_ts_queue.h"
#include "c_rest_platform.h"

static int g_mock_mutex_unlock_countdown = -1;
static int g_mock_mutex_lock_countdown = -1;
static int g_mock_mutex_unlock_fail = 0;
static int g_mock_mutex_lock_fail = 0;
static int g_mock_mutex_destroy_fail = 0;
static int g_mock_cond_create_fail = 0;
static int g_mock_cond_wait_fail = 0;
static int g_mock_cond_signal_fail = 0;

static void *fail_malloc(size_t size) {
  (void)size;
  return NULL;
}

static void *fail_realloc_mock(void *ptr, size_t size) {
  (void)ptr;
  (void)size;
  return NULL;
}

static char *dummy_fail_strdup(const char *str) {
  (void)str;
  return NULL;
}

static int g_custom_free_calls = 0;

static void custom_free_spy(void *ptr) {
  g_custom_free_calls++;
  free(ptr);
}

static char *dummy_success_strdup(const char *str) {
  size_t len = strlen(str) + 1;
  char *d = (char *)malloc(len);
#if defined(_MSC_VER)
  strcpy_s(d, len, str);
#else
  memcpy(d, str, len);
#endif
  return d;
}

static c_rest_error_t mock_c_rest_cond_signal(c_rest_cond_t cond) {
  if (g_mock_cond_signal_fail) {
    g_mock_cond_signal_fail = 0;
    return C_REST_ERROR_GENERIC;
  }
  return c_rest_cond_signal(cond);
}

static c_rest_error_t mock_c_rest_mutex_unlock(c_rest_mutex_t mutex) {
    if (g_mock_mutex_unlock_fail) {
        g_mock_mutex_unlock_fail = 0;
        return (c_rest_error_t)((int)C_REST_ERROR_GENERIC |
                                (int)c_rest_mutex_unlock(mutex));
    }
    if (g_mock_mutex_unlock_countdown >= 0) {
        if (g_mock_mutex_unlock_countdown == 0) {
            g_mock_mutex_unlock_countdown = -1;
            return (c_rest_error_t)((int)C_REST_ERROR_GENERIC |
                                    (int)c_rest_mutex_unlock(mutex));
        }
        g_mock_mutex_unlock_countdown--;
    }
    return c_rest_mutex_unlock(mutex);
}

static c_rest_error_t mock_c_rest_mutex_lock(c_rest_mutex_t mutex) {
    if (g_mock_mutex_lock_fail) {
        g_mock_mutex_lock_fail = 0;
        return C_REST_ERROR_GENERIC;
    }
    if (g_mock_mutex_lock_countdown >= 0) {
        if (g_mock_mutex_lock_countdown == 0) {
            g_mock_mutex_lock_countdown = -1;
            return C_REST_ERROR_GENERIC;
        }
        g_mock_mutex_lock_countdown--;
    }
    return c_rest_mutex_lock(mutex);
}

static c_rest_error_t mock_c_rest_mutex_destroy(c_rest_mutex_t mutex) {
    if (g_mock_mutex_destroy_fail) {
        g_mock_mutex_destroy_fail = 0;
        return (c_rest_error_t)((int)C_REST_ERROR_GENERIC |
                                (int)c_rest_mutex_destroy(mutex));
    }
    return c_rest_mutex_destroy(mutex);
}

static c_rest_error_t mock_c_rest_cond_create(c_rest_cond_t *cond) {
    if (g_mock_cond_create_fail) {
        g_mock_cond_create_fail = 0;
        return C_REST_ERROR_GENERIC;
    }
    return c_rest_cond_create(cond);
}

static c_rest_error_t mock_c_rest_cond_wait(c_rest_cond_t cond, c_rest_mutex_t mutex) {
    if (g_mock_cond_wait_fail) {
        g_mock_cond_wait_fail = 0;
        return C_REST_ERROR_GENERIC;
    }
    return c_rest_cond_wait(cond, mutex);
}

#define c_rest_mutex_unlock mock_c_rest_mutex_unlock
#define c_rest_mutex_lock mock_c_rest_mutex_lock
#define c_rest_mutex_destroy mock_c_rest_mutex_destroy
#define c_rest_cond_create mock_c_rest_cond_create
#define c_rest_cond_wait mock_c_rest_cond_wait
#define c_rest_cond_signal mock_c_rest_cond_signal

/* Include the source files directly */
#include "../src/c_rest_mem.c"
#include "../src/c_rest_ts_queue.c"

#undef c_rest_mutex_unlock
#undef c_rest_mutex_lock
#undef c_rest_mutex_destroy
#undef c_rest_cond_create
#undef c_rest_cond_wait
#undef c_rest_cond_signal

/* clang-format on */

SETUP_CB(reset_mocks) {
  g_mock_mutex_unlock_fail = 0;
  g_mock_mutex_lock_fail = 0;
  g_mock_mutex_destroy_fail = 0;
  g_mock_cond_create_fail = 0;
  g_mock_cond_wait_fail = 0;
  g_mock_mutex_unlock_countdown = -1;
  g_mock_mutex_lock_countdown = -1;
}

TEST test_mem_error_branches(void) {
  void *ptr = NULL;

  ASSERT_EQ(C_REST_OK, c_rest_mem_tracker_init());

  /* test c_rest_mutex_unlock failure in malloc */
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_malloc(10, "file", 1, &ptr));

  /* test c_rest_mutex_lock failure in free */
  ASSERT_EQ(C_REST_OK, c_rest_mem_malloc(10, "file", 1, &ptr));
  g_mock_mutex_lock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_free(ptr));
  ASSERT_EQ(C_REST_OK, c_rest_mem_free(ptr)); /* actually free it */

  /* test c_rest_mutex_unlock failure in free */
  ASSERT_EQ(C_REST_OK, c_rest_mem_malloc(10, "file", 1, &ptr));
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_free(ptr));

  /* test lock and unlock failure in print_leaks */
  g_mock_mutex_lock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_tracker_print_leaks());
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_tracker_print_leaks());

  /* test c_rest_mutex_unlock failure in cleanup */
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_tracker_cleanup());

  /* test c_rest_mutex_destroy failure in cleanup */
  ASSERT_EQ(C_REST_OK, c_rest_mem_tracker_init());
  g_mock_mutex_destroy_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_tracker_cleanup());
  ASSERT_EQ(C_REST_OK, c_rest_mem_tracker_cleanup());

  /* test c_rest_mutex_lock failure in cleanup + unlock & destroy double fail */
  ASSERT_EQ(C_REST_OK, c_rest_mem_tracker_init());
  g_mock_mutex_lock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_tracker_cleanup());
  ASSERT_EQ(1, mem_initialized);
  g_mock_mutex_unlock_fail = 1;
  g_mock_mutex_destroy_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_tracker_cleanup());
  ASSERT_EQ(0, mem_initialized);

  /* test c_rest_internal_strdup with NULL, valid string, and malloc failure */
  {
    char *dup_str = NULL;
    ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_internal_strdup(NULL, &dup_str));
    ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_internal_strdup("test", NULL));
    ASSERT_EQ(C_REST_OK, c_rest_internal_strdup("test", &dup_str));
    ASSERT(dup_str != NULL);
    free(dup_str);

    dup_str = NULL;
    g_crf_malloc_hook = fail_malloc;
    ASSERT_EQ(C_REST_ERROR_OOM, c_rest_internal_strdup("test", &dup_str));
    ASSERT_EQ(NULL, dup_str);
    g_crf_malloc_hook = NULL;

    dup_str = NULL;
    g_crf_strdup_hook = dummy_fail_strdup;
    ASSERT_EQ(C_REST_ERROR_OOM,
              c_rest_mem_strdup("test", __FILE__, __LINE__, &dup_str));
    ASSERT_EQ(NULL, dup_str);
    g_crf_strdup_hook = NULL;

    dup_str = NULL;
    ASSERT_EQ(C_REST_OK, c_rest_mem_tracker_init());
    g_crf_strdup_hook = dummy_success_strdup;
    ASSERT_EQ(C_REST_OK,
              c_rest_mem_strdup("test", __FILE__, __LINE__, &dup_str));
    ASSERT(dup_str != NULL);
    ASSERT_EQ(C_REST_OK, c_rest_mem_free(dup_str));
    g_crf_strdup_hook = NULL;
    {
      void *def_p = test_c_rest_default_malloc(8);
      void *def_c = test_c_rest_default_calloc(1, 8);
      void *hook_p = test_c_rest_default_malloc(8);
      def_p = test_c_rest_default_realloc(def_p, 16);
      test_c_rest_internal_free(def_p);
      test_c_rest_default_free(def_c);
      g_custom_free_calls = 0;
      g_crf_free_hook = custom_free_spy;
      test_c_rest_internal_free(hook_p);
      g_crf_free_hook = NULL;
      ASSERT_EQ(1, g_custom_free_calls);
    }
  }

  /* test c_rest_mem_realloc with size=0 and mutex_lock / mutex_unlock failure
   */
  ASSERT_EQ(C_REST_OK, c_rest_mem_tracker_init());
  ASSERT_EQ(C_REST_OK, c_rest_mem_malloc(10, "file", 1, &ptr));
  g_mock_mutex_lock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_realloc(ptr, 0, "file", 1, &ptr));
  ASSERT(ptr != NULL);
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_realloc(ptr, 0, "file", 1, &ptr));
  ASSERT_EQ(NULL, ptr);

  /* test c_rest_mem_realloc with mutex_lock failure on search */
  ASSERT_EQ(C_REST_OK, c_rest_mem_malloc(10, "file", 1, &ptr));
  g_mock_mutex_lock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_realloc(ptr, 20, "file", 1, &ptr));

  /* test c_rest_mem_realloc OOM with mutex_unlock failure */
  g_crf_realloc_hook = fail_realloc_mock;
  g_mock_mutex_unlock_fail = 1;
  {
    void *oom_out = NULL;
    ASSERT_EQ(C_REST_ERROR_GENERIC,
              c_rest_mem_realloc(ptr, 20, "file", 1, &oom_out));
  }
  g_crf_realloc_hook = NULL;

  /* test c_rest_mem_realloc success with mutex_unlock failure */
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_mem_realloc(ptr, 20, "file", 1, &ptr));

  ASSERT_EQ(C_REST_OK, c_rest_mem_free(ptr));
  ASSERT_EQ(C_REST_OK, c_rest_mem_tracker_cleanup());

  PASS();
}

TEST test_ts_queue_error_branches(void) {
  c_rest_ts_queue *q = malloc(sizeof(c_rest_ts_queue));
  void *item = NULL;
  memset(q, 0, sizeof(*q));

  /* test cond_create failure and mutex_destroy failure in init */
  g_mock_cond_create_fail = 1;
  g_mock_mutex_destroy_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_init(q));

  /* test cond_create failure in init */
  g_mock_cond_create_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_init(q));

  ASSERT_EQ(C_REST_OK, c_rest_ts_queue_init(q));

  /* test push to closed queue with unlock failure */
  q->is_closed = 1;
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_push(q, (void *)1));
  q->is_closed = 0;

  /* test cond_signal failure and unlock failure in push */
  g_mock_cond_signal_fail = 1;
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_push(q, (void *)1));

  /* test c_rest_mutex_unlock failure in push */
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_push(q, (void *)1));

  /* Pop all items so queue is empty for cond_wait test */
  while (q->size > 0) {
    ASSERT_EQ(C_REST_OK, c_rest_ts_queue_pop(q, &item));
  }

  /* test c_rest_cond_wait failure and unlock failure in pop */
  g_mock_cond_wait_fail = 1;
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_pop(q, &item));

  /* test c_rest_cond_wait failure in pop */
  g_mock_cond_wait_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_pop(q, &item));

  /* test pop on empty queue with unlock failure */
  q->is_closed = 1;
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_pop(q, &item));
  q->is_closed = 0;

  /* Test mock_c_rest_cond_wait return when fail is 0 */
  ASSERT_EQ(C_REST_ERROR_GENERIC,
            mock_c_rest_cond_wait((c_rest_cond_t)0, (c_rest_mutex_t)0));

  /* Push an item so queue is not empty when testing unlock failure in pop */
  ASSERT_EQ(C_REST_OK, c_rest_ts_queue_push(q, (void *)2));

  /* test c_rest_mutex_unlock failure in pop */
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_pop(q, &item));

  /* test cond_signal failure and unlock failure in close */
  g_mock_cond_signal_fail = 1;
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_close(q));

  /* test c_rest_mutex_unlock failure in close */
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_close(q));

  /* test c_rest_mutex_unlock failure in destroy */
  g_mock_mutex_unlock_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_destroy(q, NULL));

  /* test c_rest_mutex_destroy failure in destroy */
  ASSERT_EQ(C_REST_OK, c_rest_ts_queue_init(q));
  g_mock_mutex_destroy_fail = 1;
  ASSERT_EQ(C_REST_ERROR_GENERIC, c_rest_ts_queue_destroy(q, NULL));
  free(q);

  PASS();
}

SUITE(mem_mock_suite) {
  SET_SETUP(reset_mocks, NULL);
  RUN_TEST(test_mem_error_branches);
  RUN_TEST(test_ts_queue_error_branches);
}
