/* clang-format off */
#include "c_rest_error.h"
#include "test_protos.h"
#include "c_rest_hot_reload.h"
#include "c_rest_mem.h"
#include "c_rest_router.h"
#include "c_rest_sse.h"
#include "c_rest_request.h"
#include "c_rest_response.h"
#include "c_rest_platform.h"
#include "c_rest_testing_mocks.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__) || defined(_MSC_VER)
#include <winsock2.h>
#else
#include <sys/socket.h>
#include <unistd.h>
#endif
/* clang-format on */

typedef enum c_rest_hot_reload_state {
  C_REST_HOT_RELOAD_STATE_INIT = 0,
  C_REST_HOT_RELOAD_STATE_WATCHING,
  C_REST_HOT_RELOAD_STATE_CHANGED,
  C_REST_HOT_RELOAD_STATE_RELOADING,
  C_REST_HOT_RELOAD_STATE_STOPPED
} c_rest_hot_reload_state_t;

struct c_rest_hot_reload_ctx {
  char **watched_paths;
  time_t *last_modified_times;
  size_t watch_count;
  size_t watch_capacity;
  c_rest_hot_reload_state_t state;
  struct c_rest_logger *logger;
  c_rest_thread_t watcher_thread;
  c_rest_hot_reload_callback_t on_reload;
  void *user_data;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
  cm_env_t cm_env;
#endif
};

static void sleep_seconds(int seconds) {
#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__) ||           \
    defined(_MSC_VER)
  Sleep((unsigned long)(seconds * 1000));
#else
  sleep((unsigned int)seconds);
#endif
}

TEST test_hot_reload_init_destroy(void) {
  c_rest_hot_reload_ctx_t *ctx = NULL;
  int res;

  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_OK, res);
  ASSERT(ctx != NULL);

  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);
  PASS();
}

TEST test_hot_reload_add_watch(void) {
  c_rest_hot_reload_ctx_t *ctx = NULL;
  int res;

  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_OK, res);

  {
    FILE *f1 = NULL;
#if defined(_MSC_VER)
    fopen_s(&f1, "test_file.txt", "w");
#else
    f1 = fopen("test_file.txt", "w");
#endif
    fclose(f1);
  }
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_file.txt");
  ASSERT_EQ(C_REST_OK, res);

  {
    FILE *f2 = NULL;
#if defined(_MSC_VER)
    fopen_s(&f2, "another_file.txt", "w");
#else
    f2 = fopen("another_file.txt", "w");
#endif
    fclose(f2);
  }
  res = (int)c_rest_hot_reload_add_watch(ctx, "another_file.txt");
  ASSERT_EQ(C_REST_OK, res);

  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);
  remove("test_file.txt");
  remove("another_file.txt");
  PASS();
}

static c_rest_error_t dummy_fail_reload(void *user_data) {
  (void)user_data;
  return C_REST_ERROR_GENERIC;
}

static c_rest_error_t dummy_reload_callback(void *user_data) {
  int *called = (int *)user_data;
  if (called)
    *called = 1;
  return C_REST_OK;
}

TEST test_hot_reload_start(void) {
  c_rest_hot_reload_ctx_t *ctx = NULL;
  int res;
  int called = 0;

  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_OK, res);

  res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, &called);
  ASSERT_EQ(C_REST_OK, res);
  ASSERT_EQ(0, called);

  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);
  PASS();
}

TEST test_hot_reload_modification(void) {
  c_rest_hot_reload_ctx_t *ctx = NULL;
  int res;
  int called = 0;
  FILE *f;
  const char *test_filename = "test_hot_reload_tmp.txt";

/* Create file */
#if defined(_MSC_VER)
  fopen_s(&f, test_filename, "w");
#else
  f = fopen(test_filename, "w");
#endif
  ASSERT(f != NULL);
  fprintf(f, "hello\n");
  fclose(f);

  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_OK, res);

  res = (int)c_rest_hot_reload_add_watch(ctx, test_filename);
  ASSERT_EQ(C_REST_OK, res);

  /* Poll immediately, shouldn't be called because nothing changed */
  res = (int)c_rest_hot_reload_poll(ctx, dummy_reload_callback, &called);
  ASSERT_EQ(C_REST_OK, res);
  ASSERT_EQ(0, called);

  /* Backdate last_modified_times so modified file is immediately detected */
  sleep_seconds(0);
  ctx->last_modified_times[0] -= 2;

/* Modify file */
#if defined(_MSC_VER)
  fopen_s(&f, test_filename, "a");
#else
  f = fopen(test_filename, "a");
#endif
  ASSERT(f != NULL);
  fprintf(f, "world\n");
  fclose(f);

  /* Poll again, should detect change */
  res = (int)c_rest_hot_reload_poll(ctx, dummy_reload_callback, &called);
  ASSERT_EQ(C_REST_OK, res);
  ASSERT_EQ(1, called);

  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);

  /* Trigger watcher_thread_func returning rc on poll failure */
  {
    c_rest_hot_reload_ctx_t *poll_ctx = NULL;
    int dummy_called = 0;
    ASSERT_EQ(C_REST_OK, c_rest_hot_reload_init(&poll_ctx, NULL));
    poll_ctx->on_reload = dummy_fail_reload;
    poll_ctx->user_data = &dummy_called;
    {
      FILE *fp = NULL;
#if defined(_MSC_VER)
      if (fopen_s(&fp, "test_poll_fail.txt", "w") != 0) {
        fp = NULL;
      }
#else
      fp = fopen("test_poll_fail.txt", "w");
#endif
      ASSERT(fp != NULL);
      fprintf(fp, "data\n");
      fclose(fp);
    }
    ASSERT_EQ(C_REST_OK,
              c_rest_hot_reload_add_watch(poll_ctx, "test_poll_fail.txt"));
    poll_ctx->last_modified_times[0] -= 2;
    {
      FILE *fp = NULL;
#if defined(_MSC_VER)
      if (fopen_s(&fp, "test_poll_fail.txt", "a") != 0) {
        fp = NULL;
      }
#else
      fp = fopen("test_poll_fail.txt", "a");
#endif
      ASSERT(fp != NULL);
      fprintf(fp, "changed\n");
      fclose(fp);
    }
    ASSERT_EQ(C_REST_OK, c_rest_hot_reload_start(poll_ctx, dummy_fail_reload,
                                                 &dummy_called));
    ASSERT_EQ(
        C_REST_ERROR_GENERIC,
        c_rest_hot_reload_start(poll_ctx, dummy_fail_reload, &dummy_called));
    ASSERT_EQ(C_REST_OK, c_rest_hot_reload_destroy(poll_ctx));
    remove("test_poll_fail.txt");
  }

  remove(test_filename);
  PASS();
}

TEST test_hot_reload_edge_cases(void) {
  c_rest_hot_reload_ctx_t *ctx = NULL;
  int res;

  ASSERT_EQ(C_REST_OK, dummy_reload_callback(NULL));

  /* Invalid init */
  res = (int)c_rest_hot_reload_init(NULL, NULL);

  /* Test logger with NULL log_cb */
  {
    struct c_rest_logger logger_null_cb;
    c_rest_hot_reload_ctx_t *ctx_null_cb = NULL;
    memset(&logger_null_cb, 0, sizeof(logger_null_cb));
    ASSERT_EQ(C_REST_OK, c_rest_hot_reload_init(&ctx_null_cb, &logger_null_cb));
    ASSERT_EQ(C_REST_OK, c_rest_hot_reload_destroy(ctx_null_cb));
  }

  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  /* Invalid watch */
  res = (int)c_rest_hot_reload_add_watch(NULL, "test");
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_OK, res);

  res = (int)c_rest_hot_reload_add_watch(ctx, NULL);
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  /* invalid file watch */
  res = (int)c_rest_hot_reload_add_watch(ctx, "does_not_exist_file.txt");
  ASSERT_EQ(C_REST_ERROR_NOT_FOUND, res);

  /* Invalid start */
  res = (int)c_rest_hot_reload_start(NULL, dummy_reload_callback, NULL);
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  res = (int)c_rest_hot_reload_start(ctx, NULL, NULL);
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  /* Invalid poll */
  res = (int)c_rest_hot_reload_poll(NULL, dummy_reload_callback, NULL);
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  res = (int)c_rest_hot_reload_poll(ctx, NULL, NULL);
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  /* Invalid destroy */
  res = (int)c_rest_hot_reload_destroy(NULL);
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  /* Trigger cfs_path_init_str failure in get_file_mtime */
  g_mock_lib_fail = 10;
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_file.txt");
  ASSERT_EQ(C_REST_ERROR_NOT_FOUND, res);
  g_mock_lib_fail = 0;

  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);

  /* Trigger get_file_mtime with NULL path (via check_changes) */
  {
    c_rest_hot_reload_ctx_t *ctx_null = NULL;
    char *saved_path;
    int dummy_called = 0;
    FILE *f_tmp = NULL;
#if defined(_MSC_VER)
    fopen_s(&f_tmp, "test_file_tmp.txt", "w");
#else
    f_tmp = fopen("test_file_tmp.txt", "w");
#endif
    fclose(f_tmp);

    res = (int)c_rest_hot_reload_init(&ctx_null, NULL);
    ASSERT_EQ(C_REST_OK, res);
    res = (int)c_rest_hot_reload_add_watch(ctx_null, "test_file_tmp.txt");
    ASSERT_EQ(C_REST_OK, res);
    saved_path = ctx_null->watched_paths[0];
    ctx_null->watched_paths[0] = NULL;
    res = (int)c_rest_hot_reload_poll(ctx_null, dummy_reload_callback,
                                      &dummy_called);
    ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);
    ctx_null->watched_paths[0] = saved_path;
    res = (int)c_rest_hot_reload_destroy(ctx_null);
    ASSERT_EQ(C_REST_OK, res);
    remove("test_file_tmp.txt");
  }

  PASS();
}

static c_rest_error_t mock_logger_cb(const char *msg) {
  (void)msg;
  return C_REST_OK;
}

static c_rest_error_t mock_logger_err_cb(const char *msg) {
  (void)msg;
  return C_REST_ERROR_GENERIC;
}

TEST test_hot_reload_logger(void) {
  c_rest_hot_reload_ctx_t *ctx = NULL;
  struct c_rest_logger logger;
  struct c_rest_logger err_logger;
  int res;

  logger.log_cb = mock_logger_cb;
  res = (int)c_rest_hot_reload_init(&ctx, &logger);
  ASSERT_EQ(C_REST_OK, res);

  {
    FILE *f = NULL;
#if defined(_MSC_VER)
    fopen_s(&f, "test_log.txt", "w");
#else
    f = fopen("test_log.txt", "w");
#endif
    fclose(f);
  }
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_log.txt");
  ASSERT_EQ(C_REST_OK, res);

  /* Poll with no changes, should be OK */
  res = (int)c_rest_hot_reload_poll(ctx, dummy_reload_callback, NULL);
  ASSERT_EQ(C_REST_OK, res);

  /* Modify file to trigger a change in poll */
  ctx->last_modified_times[0] -= 2;
  {
    FILE *f = NULL;
#if defined(_MSC_VER)
    fopen_s(&f, "test_log.txt", "a");
#else
    f = fopen("test_log.txt", "a");
#endif
    fprintf(f, "a");
    fclose(f);
  }

  /* Temporarily make logger fail so poll fails */
  logger.log_cb = mock_logger_err_cb;
  res = (int)c_rest_hot_reload_poll(ctx, dummy_reload_callback, NULL);
  ASSERT_EQ(C_REST_ERROR_GENERIC, res);
  logger.log_cb = mock_logger_cb;

  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);

  err_logger.log_cb = mock_logger_err_cb;
  res = (int)c_rest_hot_reload_init(&ctx, &logger);
  ASSERT_EQ(C_REST_OK, res);
  ctx->logger = &err_logger;
  /* the add_watch fails because the logger returns error */
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_log.txt");
  ASSERT_EQ(C_REST_ERROR_GENERIC, res);

  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);

#ifdef C_REST_TESTING_MALLOC_HOOK
  {
    res = (int)c_rest_hot_reload_init(&ctx, &logger);
    ASSERT_EQ(C_REST_OK, res);
#ifdef C_REST_NO_THREADS
    ctx->watcher_thread = (c_rest_thread_t)1;
#else
    res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, NULL);
    ASSERT_EQ(C_REST_OK, res);
#endif
    g_mock_hot_reload_fail = 1;
    res = (int)c_rest_hot_reload_destroy(ctx);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);
    g_mock_hot_reload_fail = 0;

    /* Also test join failure with logger returning error */
    res = (int)c_rest_hot_reload_init(&ctx, &logger);
    ASSERT_EQ(C_REST_OK, res);
#ifdef C_REST_NO_THREADS
    ctx->watcher_thread = (c_rest_thread_t)1;
#else
    res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, NULL);
    ASSERT_EQ(C_REST_OK, res);
#endif
    ctx->logger = &err_logger;
    g_mock_hot_reload_fail = 1;
    res = (int)c_rest_hot_reload_destroy(ctx);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);
    g_mock_hot_reload_fail = 0;

#ifndef C_REST_NO_THREADS
    /* Test start failure when post-start log fails (both join ok & join fail)
     */
    res = (int)c_rest_hot_reload_init(&ctx, &err_logger);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);
    res = (int)c_rest_hot_reload_init(&ctx, NULL);
    ASSERT_EQ(C_REST_OK, res);
    ctx->logger = &err_logger;
    res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, NULL);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);
    g_mock_hot_reload_fail = 1;
    res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, NULL);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);
    g_mock_hot_reload_fail = 0;
    ASSERT_EQ(C_REST_OK, (int)c_rest_hot_reload_destroy(ctx));
#endif

    /* Test init failure when logger fails */
    res = (int)c_rest_hot_reload_init(&ctx, &err_logger);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);

    /* Test get_file_mtime failure with g_mock_hot_reload_fail == 10 */
    {
      c_rest_hot_reload_ctx_t *ctx_fail = NULL;
      res = (int)c_rest_hot_reload_init(&ctx_fail, NULL);
      ASSERT_EQ(C_REST_OK, res);
      g_mock_hot_reload_fail = 10;
      res = (int)c_rest_hot_reload_add_watch(ctx_fail, "test_log.txt");
      ASSERT_EQ(C_REST_ERROR_OOM, res);
      g_mock_hot_reload_fail = 0;

      res = (int)c_rest_hot_reload_add_watch(ctx_fail, "test_log.txt");
      ASSERT_EQ(C_REST_OK, res);

      g_mock_hot_reload_fail = 10;
      res = (int)c_rest_hot_reload_poll(ctx_fail, dummy_reload_callback, NULL);
      ASSERT_EQ(C_REST_ERROR_OOM, res);
      g_mock_hot_reload_fail = 0;

      res = (int)c_rest_hot_reload_destroy(ctx_fail);
      ASSERT_EQ(C_REST_OK, res);
    }
  }
#endif

  remove("test_log.txt");
  PASS();
}

#ifdef C_REST_TESTING_MALLOC_HOOK
static int g_malloc_fail_count = -1;
static void *hook_malloc(size_t size) {
  if (g_malloc_fail_count == 0) {
    return NULL;
  }
  if (g_malloc_fail_count > 0) {
    g_malloc_fail_count--;
  }
  return malloc(size);
}
static void *hook_realloc(void *ptr, size_t size) {
  if (g_malloc_fail_count == 0) {
    return NULL;
  }
  if (g_malloc_fail_count > 0) {
    g_malloc_fail_count--;
  }
  return realloc(ptr, size);
}

TEST test_hot_reload_oom(void) {
  c_rest_hot_reload_ctx_t *ctx = NULL;
  int res;

  g_crf_malloc_hook = hook_malloc;
  g_crf_realloc_hook = hook_realloc;

  /* init OOM */
  g_malloc_fail_count = 0;
  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_ERROR_OOM, res);

  /* add watch path OOM */
  {
    FILE *f = NULL;
#if defined(_MSC_VER)
    fopen_s(&f, "test_oom.txt", "w");
#else
    f = fopen("test_oom.txt", "w");
#endif
    fclose(f);
  }
  g_malloc_fail_count = -1;
  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_OK, res);

  /* we will fail on allocating watched_paths or times */
  g_malloc_fail_count = 0;
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_oom.txt");
  ASSERT_EQ(C_REST_ERROR_OOM, res);

  g_malloc_fail_count = 1;
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_oom.txt");
  ASSERT_EQ(C_REST_ERROR_OOM, res);

  g_malloc_fail_count = 2;
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_oom.txt");
  ASSERT_EQ(C_REST_ERROR_OOM, res);

  /* realloc OOM */
  g_malloc_fail_count = -1;
  /* Add 8 watches to fill capacity */
  {
    int i;
    for (i = 0; i < 8; i++) {
      res = (int)c_rest_hot_reload_add_watch(ctx, "test_oom.txt");
      ASSERT_EQ(C_REST_OK, res);
    }
  }
  /* Now it will realloc */
  g_malloc_fail_count = 0;
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_oom.txt");
  ASSERT_EQ(C_REST_ERROR_OOM, res);

  g_malloc_fail_count = 1;
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_oom.txt");
  ASSERT_EQ(C_REST_ERROR_OOM, res);

  /* Now allow it to succeed */
  g_malloc_fail_count = -1;
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_oom.txt");
  ASSERT_EQ(C_REST_OK, res);

  g_malloc_fail_count = -1;
  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);

  g_malloc_fail_count = -1;
  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_OK, res);

  g_crf_malloc_hook = hook_malloc;
  g_malloc_fail_count = 0;
  res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, NULL);
  ASSERT_EQ(C_REST_ERROR_GENERIC, res);
  g_crf_malloc_hook = NULL;
  g_malloc_fail_count = -1;

  g_crf_malloc_hook = NULL;
  g_malloc_fail_count = -1;
  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);

  /* OOM test for start with err_logger */
  {
    struct c_rest_logger err_logger;
    struct c_rest_logger normal_logger;
    normal_logger.log_cb = mock_logger_cb;
    err_logger.log_cb = mock_logger_err_cb;
    res = (int)c_rest_hot_reload_init(&ctx, &normal_logger);
    ASSERT_EQ(C_REST_OK, res);
    ctx->logger = &err_logger;

    g_crf_malloc_hook = hook_malloc;
    g_malloc_fail_count = 0;
    res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, NULL);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);
    g_crf_malloc_hook = NULL;
    g_malloc_fail_count = -1;

    g_crf_malloc_hook = NULL;
    g_malloc_fail_count = -1;
    res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, NULL);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);
  }

  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);
  g_crf_malloc_hook = NULL;
  g_crf_realloc_hook = NULL;
  remove("test_oom.txt");
  PASS();
}
#endif

#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
TEST test_hot_reload_sse_routes(void) {
  struct c_rest_router *router = NULL;
  c_rest_hot_reload_ctx_t *hr_ctx = NULL;
  struct c_rest_context fw_ctx;
  struct c_rest_connection_context conn_ctx;
  struct c_rest_request req;
  struct c_rest_response res;
  c_rest_error_t rc;
  c_rest_socket_t client_sock = C_REST_INVALID_SOCKET;
  c_rest_socket_t accepted_sock = C_REST_INVALID_SOCKET;

  (void)client_sock;

  memset(&fw_ctx, 0, sizeof(fw_ctx));
  memset(&conn_ctx, 0, sizeof(conn_ctx));
  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));

  /* Create connected sockets so c_rest_socket_send doesn't fail */
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  {
    int fds[2];
    int sp_rc = socketpair(AF_UNIX, SOCK_STREAM, 0, fds);
    ASSERT_EQ(0, sp_rc);
    accepted_sock = (c_rest_socket_t)(ptrdiff_t)fds[0];
    client_sock = (c_rest_socket_t)(ptrdiff_t)fds[1];
  }
#else
#ifdef C_REST_TESTING_MALLOC_HOOK
  g_mock_socket_fail = 200;
#endif
  accepted_sock = (c_rest_socket_t)1;
#endif

  rc = c_rest_hot_reload_init(&hr_ctx, NULL);
  ASSERT_EQ(C_REST_OK, rc);
  fw_ctx.hot_reload_ctx = hr_ctx;
  conn_ctx.framework_ctx = &fw_ctx;
  conn_ctx.sock = accepted_sock;

  /* Create a file and add it */
  {
    FILE *f = NULL;
#if defined(_MSC_VER)
    fopen_s(&f, "test_sse_file.txt", "w");
#else
    f = fopen("test_sse_file.txt", "w");
#endif
    fprintf(f, "a");
    fclose(f);
  }
  rc = c_rest_hot_reload_add_watch(hr_ctx, "test_sse_file.txt");
  ASSERT_EQ(C_REST_OK, rc);

  rc = c_rest_hot_reload_register_routes(NULL, "/test");
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, rc);

  rc = c_rest_router_init(&router);
  ASSERT_EQ(C_REST_OK, rc);

  g_crf_malloc_hook = hook_malloc;
  g_crf_realloc_hook = hook_realloc;
  g_malloc_fail_count = 0;
  rc = c_rest_hot_reload_register_routes(router, "/hot-reload");
  ASSERT_EQ(C_REST_ERROR_GENERIC, rc);
  g_crf_malloc_hook = NULL;
  g_crf_realloc_hook = NULL;
  g_malloc_fail_count = -1;

  rc = c_rest_hot_reload_register_routes(router, "/hot-reload");
  ASSERT_EQ(C_REST_OK, rc);

  /* Dispatch with NULL res.context */
  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));
  req.method = "GET";
  req.path = "/hot-reload";
  res.context = NULL;
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG,
            c_rest_router_dispatch(router, &req, &res));

  /* First dispatch: no change */
  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));
  req.method = "GET";
  req.path = "/hot-reload";
  res.context = &conn_ctx;

  rc = c_rest_router_dispatch(router, &req, &res);
  ASSERT_EQ(C_REST_OK, rc);
  ASSERT_EQ(200, res.status_code);
  ASSERT_EQ(C_REST_OK, c_rest_response_cleanup(&res));
  ASSERT_EQ(C_REST_OK, c_rest_request_cleanup(&req));

  /* Second dispatch: modify file, poll, then dispatch */
  hr_ctx->last_modified_times[0] -= 2;
  {
    FILE *f = NULL;
#if defined(_MSC_VER)
    fopen_s(&f, "test_sse_file.txt", "a");
#else
    f = fopen("test_sse_file.txt", "a");
#endif
    fprintf(f, "b");
    fclose(f);
  }

  {
    int dummy_called = 0;
    rc = c_rest_hot_reload_poll(hr_ctx, dummy_reload_callback, &dummy_called);
    ASSERT_EQ(C_REST_OK, rc);
    ASSERT_EQ(1, dummy_called);
  }

  /* OOM loop for SSE handler */
  {
    int oom_idx;
    g_crf_malloc_hook = hook_malloc;
    g_crf_realloc_hook = hook_realloc;
    for (oom_idx = 0; oom_idx < 20; oom_idx++) {
      g_malloc_fail_count = oom_idx;
      memset(&req, 0, sizeof(req));
      memset(&res, 0, sizeof(res));
      req.method = "GET";
      req.path = "/hot-reload";
      res.context = &conn_ctx;

      rc = c_rest_router_dispatch(router, &req, &res);
      ASSERT_EQ(C_REST_OK, c_rest_response_cleanup(&res));
      ASSERT_EQ(C_REST_OK, c_rest_request_cleanup(&req));
    }
    g_crf_malloc_hook = NULL;
    g_crf_realloc_hook = NULL;
    g_malloc_fail_count = -1;
  }

  /* This dispatch should succeed and reset the state */
  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));
  req.method = "GET";
  req.path = "/hot-reload";
  res.context = &conn_ctx;
#if !defined(__unix__) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
  g_mock_socket_fail = 200;
#endif

  rc = c_rest_router_dispatch(router, &req, &res);
#if !defined(__unix__) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
  g_mock_socket_fail = 0;
#endif
  ASSERT_EQ(C_REST_OK, rc);
  ASSERT_EQ(200, res.status_code);

  /* Also test dispatch when hr_ctx is missing */
  ASSERT_EQ(C_REST_OK, c_rest_response_cleanup(&res));
  ASSERT_EQ(C_REST_OK, c_rest_request_cleanup(&req));

  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));
  req.method = "GET";
  req.path = "/hot-reload";
  conn_ctx.framework_ctx = NULL; /* remove context */
  res.context = &conn_ctx;

  rc = c_rest_router_dispatch(router, &req, &res);
  ASSERT_EQ(C_REST_OK, rc);
  ASSERT_EQ(503, res.status_code);

  /* Clean up */
  ASSERT_EQ(C_REST_OK, c_rest_response_cleanup(&res));
  ASSERT_EQ(C_REST_OK, c_rest_request_cleanup(&req));

  /* Also test when malloc fails inside 503 response */
  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));
  req.method = "GET";
  req.path = "/hot-reload";
  res.context = &conn_ctx;
  g_crf_malloc_hook = hook_malloc;
  g_malloc_fail_count = 0;
  rc = c_rest_router_dispatch(router, &req, &res);
  g_crf_malloc_hook = NULL;
  g_malloc_fail_count = -1;
  ASSERT_EQ(C_REST_OK, rc);
  ASSERT_EQ(503, res.status_code);

  ASSERT_EQ(C_REST_OK, c_rest_response_cleanup(&res));
  ASSERT_EQ(C_REST_OK, c_rest_request_cleanup(&req));

  /* Test event init failure in SSE handler */
  {
    conn_ctx.framework_ctx = &fw_ctx;
    memset(&req, 0, sizeof(req));
    memset(&res, 0, sizeof(res));
    req.method = "GET";
    req.path = "/hot-reload";
    res.context = &conn_ctx;
    hr_ctx->state = C_REST_HOT_RELOAD_STATE_CHANGED;
    g_mock_hot_reload_fail = 4;
#if !defined(__unix__) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
    g_mock_socket_fail = 200;
#endif
    rc = c_rest_router_dispatch(router, &req, &res);
    g_mock_hot_reload_fail = 0;
#if !defined(__unix__) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
    g_mock_socket_fail = 0;
#endif
    ASSERT_EQ(C_REST_ERROR_GENERIC, rc);
    ASSERT_EQ(C_REST_OK, c_rest_response_cleanup(&res));
    ASSERT_EQ(C_REST_OK, c_rest_request_cleanup(&req));
  }

  /* Test send event failure in SSE handler */
  {
    memset(&req, 0, sizeof(req));
    memset(&res, 0, sizeof(res));
    req.method = "GET";
    req.path = "/hot-reload";
    res.context = &conn_ctx;
    hr_ctx->state = C_REST_HOT_RELOAD_STATE_CHANGED;
    g_mock_socket_fail = 202;
    rc = c_rest_router_dispatch(router, &req, &res);
    g_mock_socket_fail = 0;
    ASSERT_EQ(C_REST_ERROR_GENERIC, rc);
    ASSERT_EQ(C_REST_OK, c_rest_response_cleanup(&res));
    ASSERT_EQ(C_REST_OK, c_rest_request_cleanup(&req));
  }

  /* Test event destroy failure in SSE handler */
  {
    memset(&req, 0, sizeof(req));
    memset(&res, 0, sizeof(res));
    req.method = "GET";
    req.path = "/hot-reload";
    res.context = &conn_ctx;
    hr_ctx->state = C_REST_HOT_RELOAD_STATE_CHANGED;
    g_mock_hot_reload_fail = 3;
#if !defined(__unix__) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
    g_mock_socket_fail = 200;
#endif
    rc = c_rest_router_dispatch(router, &req, &res);
    g_mock_hot_reload_fail = 0;
#if !defined(__unix__) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
    g_mock_socket_fail = 0;
#endif
    ASSERT_EQ(C_REST_ERROR_GENERIC, rc);
    ASSERT_EQ(C_REST_OK, c_rest_response_cleanup(&res));
    ASSERT_EQ(C_REST_OK, c_rest_request_cleanup(&req));
  }

  ASSERT_EQ(C_REST_OK, c_rest_router_destroy(router));
  ASSERT_EQ(C_REST_OK, c_rest_hot_reload_destroy(hr_ctx));
  remove("test_sse_file.txt");

#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  ASSERT_EQ(C_REST_OK, c_rest_socket_close(accepted_sock));
  ASSERT_EQ(C_REST_OK, c_rest_socket_close(client_sock));
#endif

  PASS();
}
#endif

#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
TEST test_hot_reload_multiplatform(void) {
  c_rest_hot_reload_ctx_t *ctx = NULL;
  int res;
  int dummy_called = 0;

  res = (int)c_rest_hot_reload_init(&ctx, NULL);
  ASSERT_EQ(C_REST_OK, res);

  res = (int)c_rest_hot_reload_set_multiplatform_env(NULL, (cm_env_t)1);
  ASSERT_EQ(C_REST_ERROR_INVALID_ARG, res);

  res = (int)c_rest_hot_reload_set_multiplatform_env(ctx, (cm_env_t)1);
  ASSERT_EQ(C_REST_OK, res);

  {
    FILE *f = NULL;
#if defined(_MSC_VER)
    fopen_s(&f, "test_mp_file.txt", "w");
#else
    f = fopen("test_mp_file.txt", "w");
#endif
    fclose(f);
  }
  res = (int)c_rest_hot_reload_add_watch(ctx, "test_mp_file.txt");
  ASSERT_EQ(C_REST_OK, res);

  g_mock_cm_file_fail = 1;
  res = (int)c_rest_hot_reload_poll(ctx, dummy_reload_callback, &dummy_called);
  g_mock_cm_file_fail = 0;

  g_mock_cm_thread_fail = 1;
  res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, &dummy_called);
  ASSERT_EQ(C_REST_ERROR_GENERIC, res);

  /* Test logger failure during start failure */
  {
    struct c_rest_logger err_logger;
    err_logger.log_cb = mock_logger_err_cb;
    ctx->logger = &err_logger;
    res =
        (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, &dummy_called);
    ASSERT_EQ(C_REST_ERROR_GENERIC, res);
    ctx->logger = NULL;
  }
  g_mock_cm_thread_fail = 0;

  res = (int)c_rest_hot_reload_start(ctx, dummy_reload_callback, &dummy_called);
  ASSERT_EQ(C_REST_OK, res);

  g_mock_cm_join_fail = 1;
  res = (int)c_rest_hot_reload_destroy(ctx);
  ASSERT_EQ(C_REST_OK, res);
  g_mock_cm_join_fail = 0;

  remove("test_mp_file.txt");
  PASS();
}
#endif

SUITE(hot_reload_suite) {
  RUN_TEST(test_hot_reload_init_destroy);
  RUN_TEST(test_hot_reload_add_watch);
  RUN_TEST(test_hot_reload_start);
  RUN_TEST(test_hot_reload_modification);
  RUN_TEST(test_hot_reload_edge_cases);
  RUN_TEST(test_hot_reload_logger);
#ifdef C_REST_TESTING_MALLOC_HOOK
  RUN_TEST(test_hot_reload_oom);
#endif
#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
  RUN_TEST(test_hot_reload_sse_routes);
#endif
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
  RUN_TEST(test_hot_reload_multiplatform);
#endif
}
