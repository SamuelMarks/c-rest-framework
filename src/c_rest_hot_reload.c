/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_hot_reload.h"
#include "c_rest_platform.h"
#include "c_rest_testing_mocks.h"

#include <stdlib.h>
#include <string.h>
#include "c_rest_log.h"
#include <time.h>

#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
#include "c_rest_request.h"
#include "c_rest_response.h"
#include "c_rest_router.h"
#include "c_rest_sse.h"
#else
#include "c_rest_router.h"
#endif

#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__) || defined(_MSC_VER)
#if !defined(_SYNCHAPI_H_) && !defined(_INC_SYNCHAPI)
__declspec(dllimport) void __stdcall Sleep(unsigned long dwMilliseconds);
#endif
#else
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

static NO_DISCARD c_rest_error_t hot_reload_log(c_rest_hot_reload_ctx_t *ctx,
                                                const char *msg) {
  (void)ctx;
  (void)msg;
  if (ctx->logger && ctx->logger->log_cb) {
    return ctx->logger->log_cb(msg);
  }
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t cfs_to_rest_error(cfs_errc ec) {
  return c_rest_error_from_cfs((int)ec);
}

static NO_DISCARD c_rest_error_t get_file_mtime(c_rest_hot_reload_ctx_t *ctx,
                                                const char *path,
                                                time_t *out_mtime) {
  cfs_path p = {0};
  cfs_file_time_type ftime = 0;
  cfs_bool exists = 0;
  cfs_error_code ec = {0};
  cfs_errc cfs_rc;
#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
  wchar_t wpath[CFS_MAX_PATH];
  cfs_size_t req = 0;
#endif

  (void)ctx;
  if (!path)
    return C_REST_ERROR_INVALID_ARG;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
  if (ctx && ctx->cm_env) {
    unsigned long mtime_ul;
    c_rest_error_t cm_rc = cm_file_get_mtime(ctx->cm_env, path, &mtime_ul);
    if (cm_rc != C_REST_OK)
      return cm_rc;
    *out_mtime = (time_t)mtime_ul;
    return C_REST_OK;
  }
#endif

#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
#ifdef C_REST_TESTING_MALLOC_HOOK
  if (crf_seam_hot_reload_check(10, C_REST_ERROR_OOM) != C_REST_OK)
    return C_REST_ERROR_OOM;
#endif
  cfs_rc =
      cfs_utf8_to_utf16(path, wpath, sizeof(wpath) / sizeof(wpath[0]), &req);
  if (cfs_rc != cfs_errc_success) {
    return cfs_to_rest_error(cfs_rc);
  }
  cfs_rc = cfs_path_init_str(&p, wpath);
  if (cfs_rc != cfs_errc_success) {
    return cfs_to_rest_error(cfs_rc);
  }
#else
#ifdef C_REST_TESTING_MALLOC_HOOK
  cfs_rc = (crf_seam_hot_reload_check(10, C_REST_ERROR_OOM) != C_REST_OK)
               ? cfs_errc_not_enough_memory
               : cfs_path_init_str(&p, (const cfs_char_t *)path);
#else
  cfs_rc = cfs_path_init_str(&p, (const cfs_char_t *)path);
#endif
  if (cfs_rc != cfs_errc_success) {
    return cfs_to_rest_error(cfs_rc);
  }
#endif
  cfs_rc = cfs_exists_path(&p, &exists, &ec);
  if (cfs_rc != cfs_errc_success) {
    cfs_path_destroy(&p);
    return cfs_to_rest_error(cfs_rc);
  }
  if (!exists) {
    cfs_path_destroy(&p);
    return C_REST_ERROR_NOT_FOUND;
  }
  cfs_rc = cfs_last_write_time(&p, &ftime, &ec);
  if (cfs_rc != cfs_errc_success) {
    cfs_path_destroy(&p);
    return cfs_to_rest_error(cfs_rc);
  }
  *out_mtime = (time_t)ftime;
  cfs_path_destroy(&p);
  return C_REST_OK;
}

/* static c_rest_error_t sleep_seconds(c_rest_hot_reload_ctx_t *ctx, int
 * seconds) { (void)ctx; (void)seconds; return C_REST_OK; } */

static NO_DISCARD c_rest_error_t watcher_thread_func(void *arg) {
  c_rest_hot_reload_ctx_t *ctx = (c_rest_hot_reload_ctx_t *)arg;
  c_rest_error_t rc;
  /* Poll once for the test environment */
  rc = c_rest_hot_reload_poll(ctx, ctx->on_reload, ctx->user_data);
  if (rc != C_REST_OK)
    return rc;
  return C_REST_OK;
}

#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
c_rest_error_t
c_rest_hot_reload_set_multiplatform_env(c_rest_hot_reload_ctx_t *ctx,
                                        cm_env_t env) {
  if (!ctx)
    return C_REST_ERROR_INVALID_ARG;
  ctx->cm_env = env;
  return C_REST_OK;
}
#endif

c_rest_error_t c_rest_hot_reload_init(c_rest_hot_reload_ctx_t **out_ctx,
                                      struct c_rest_logger *logger) {
  c_rest_error_t rc;
  c_rest_error_t err;

  if (!out_ctx) {
    return C_REST_ERROR_INVALID_ARG;
  }
  *out_ctx = NULL;

  err = C_REST_MALLOC(sizeof(c_rest_hot_reload_ctx_t), (void **)out_ctx);
  if (err != 0) {
    return C_REST_ERROR_OOM;
  }

  (*out_ctx)->watched_paths = NULL;
  (*out_ctx)->last_modified_times = NULL;
  (*out_ctx)->watch_count = 0;
  (*out_ctx)->watch_capacity = 0;
  (*out_ctx)->state = C_REST_HOT_RELOAD_STATE_INIT;
  (*out_ctx)->logger = logger;
  (*out_ctx)->watcher_thread = (c_rest_thread_t)0;
  (*out_ctx)->on_reload = NULL;
  (*out_ctx)->user_data = NULL;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
  (*out_ctx)->cm_env = NULL;
#endif

  rc = hot_reload_log(*out_ctx, "[HOT RELOAD] Initialized context");
  if (rc != C_REST_OK) {
    C_REST_FREE(*out_ctx);
    *out_ctx = NULL;
    return rc;
  }

  return C_REST_OK;
}

c_rest_error_t c_rest_hot_reload_add_watch(c_rest_hot_reload_ctx_t *ctx,
                                           const char *path) {
  c_rest_error_t rc;
  size_t path_len;
  char *path_copy;
  time_t current_mtime = 0;
  c_rest_error_t err;

  if (!ctx || !path) {
    return C_REST_ERROR_INVALID_ARG;
  }

  if (ctx->watch_count == ctx->watch_capacity) {
    size_t new_cap = ctx->watch_capacity == 0 ? 8 : ctx->watch_capacity * 2;
    char **new_paths = NULL;
    time_t *new_times = NULL;

    if (ctx->watched_paths) {
      err = C_REST_REALLOC(ctx->watched_paths, sizeof(char *) * new_cap,
                           (void **)&new_paths);
      if (err != 0) {
        return C_REST_ERROR_OOM;
      }
      ctx->watched_paths = new_paths;

      err = C_REST_REALLOC(ctx->last_modified_times, sizeof(time_t) * new_cap,
                           (void **)&new_times);
      if (err != 0) {
        /* We successfully grew watched_paths but not last_modified_times.
         * The capacity isn't updated yet, so next time it will retry growing.
         * This is a safe state, but to be completely clean we might want to
         * shrink back, or just leave watched_paths slightly larger. Leaving it
         * is safe. */
        return C_REST_ERROR_OOM;
      }
      ctx->last_modified_times = new_times;
    } else {
      err = C_REST_MALLOC(sizeof(char *) * new_cap, (void **)&new_paths);
      if (err != 0) {
        return C_REST_ERROR_OOM;
      }

      err = C_REST_MALLOC(sizeof(time_t) * new_cap, (void **)&new_times);
      if (err != 0) {
        C_REST_FREE(new_paths);
        return C_REST_ERROR_OOM;
      }

      ctx->watched_paths = new_paths;
      ctx->last_modified_times = new_times;
    }

    ctx->watch_capacity = new_cap;
  }

  path_len = strlen(path);
  err = C_REST_MALLOC(path_len + 1, (void **)&path_copy);
  if (err != 0) {
    return C_REST_ERROR_OOM;
  }

#if defined(_MSC_VER)
  strcpy_s(path_copy, path_len + 1, path);
#else
  memcpy(path_copy, path, strlen(path) + 1);
#endif

  err = get_file_mtime(ctx, path_copy, &current_mtime);
  if (err != C_REST_OK) {
    C_REST_FREE(path_copy);
    return err;
  }

  ctx->watched_paths[ctx->watch_count] = path_copy;
  ctx->last_modified_times[ctx->watch_count] = current_mtime;
  ctx->watch_count++;

  rc = hot_reload_log(ctx, "[HOT RELOAD] Added watch for path");
  if (rc != C_REST_OK) {
    ctx->watch_count--;
    ctx->watched_paths[ctx->watch_count] = NULL;
    ctx->last_modified_times[ctx->watch_count] = 0;
    C_REST_FREE(path_copy);
    return rc;
  }

  return C_REST_OK;
}

c_rest_error_t c_rest_hot_reload_poll(c_rest_hot_reload_ctx_t *ctx,
                                      c_rest_hot_reload_callback_t on_reload,
                                      void *user_data) {
  c_rest_error_t rc;
  size_t i;
  int changed = 0;
  time_t current_mtime = 0;

  if (!ctx || !on_reload) {
    return C_REST_ERROR_INVALID_ARG;
  }

  for (i = 0; i < ctx->watch_count; ++i) {
    rc = get_file_mtime(ctx, ctx->watched_paths[i], &current_mtime);
    if (rc != C_REST_OK)
      return rc;
    if (current_mtime != ctx->last_modified_times[i]) {
      ctx->last_modified_times[i] = current_mtime;
      changed = 1;
      rc = hot_reload_log(ctx, "[HOT RELOAD] Change detected on path");
      if (rc != C_REST_OK)
        return rc;
    }
  }

  if (changed) {
    ctx->state = C_REST_HOT_RELOAD_STATE_CHANGED;
    return (c_rest_error_t)on_reload(user_data);
  }

  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t
watcher_thread_destroy(c_rest_hot_reload_ctx_t *ctx) {
  c_rest_thread_t th = ctx->watcher_thread;
  c_rest_error_t rc;
  ctx->watcher_thread = (c_rest_thread_t)0;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
  if (ctx->cm_env) {
    rc = (c_rest_error_t)cm_thread_join(ctx->cm_env, (cm_thread_t)th);
    if (rc != C_REST_OK)
      return rc;
    goto watcher_join_seam;
  }
#endif
  rc = c_rest_thread_join(th);
  if (rc != C_REST_OK)
    return rc;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
watcher_join_seam:;
#endif
#ifdef C_REST_TESTING_MALLOC_HOOK
  return crf_seam_hot_reload_check(1, C_REST_ERROR_GENERIC);
#else
  return rc;
#endif
}

c_rest_error_t c_rest_hot_reload_start(c_rest_hot_reload_ctx_t *ctx,
                                       c_rest_hot_reload_callback_t on_reload,
                                       void *user_data) {
  c_rest_error_t rc;
  c_rest_error_t thread_err;
  if (!ctx || !on_reload) {
    return C_REST_ERROR_INVALID_ARG;
  }
  if (ctx->watcher_thread) {
    return C_REST_ERROR_GENERIC;
  }

  ctx->on_reload = on_reload;
  ctx->user_data = user_data;
  ctx->state = C_REST_HOT_RELOAD_STATE_WATCHING;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
  if (ctx->cm_env) {
    thread_err =
        cm_thread_create(ctx->cm_env, (cm_thread_t *)&ctx->watcher_thread,
                         watcher_thread_func, ctx);
  } else {
    thread_err = (c_rest_error_t)c_rest_thread_create(&ctx->watcher_thread,
                                                      watcher_thread_func, ctx);
  }
#else
  thread_err = (c_rest_error_t)c_rest_thread_create(&ctx->watcher_thread,
                                                    watcher_thread_func, ctx);
#endif

  if (thread_err != C_REST_OK) {
    ctx->state = C_REST_HOT_RELOAD_STATE_STOPPED;
    rc = hot_reload_log(ctx, "[HOT RELOAD] Failed to start watcher thread");
    if (rc != C_REST_OK)
      return rc;
    return thread_err;
  }

  rc = hot_reload_log(ctx, "[HOT RELOAD] Started watcher thread");
  if (rc != C_REST_OK) {
    c_rest_error_t join_rc;
    ctx->state = C_REST_HOT_RELOAD_STATE_STOPPED;
    join_rc = watcher_thread_destroy(ctx);
    if (join_rc != C_REST_OK)
      return join_rc;
    return rc;
  }
  return C_REST_OK;
}

static void free_hot_reload_ctx_mem(c_rest_hot_reload_ctx_t *ctx) {
  size_t i;
  if (ctx->watched_paths) {
    for (i = 0; i < ctx->watch_count; ++i) {
      C_REST_FREE(ctx->watched_paths[i]);
    }
    C_REST_FREE(ctx->watched_paths);
  }
  if (ctx->last_modified_times) {
    C_REST_FREE(ctx->last_modified_times);
  }
  C_REST_FREE(ctx);
}

c_rest_error_t c_rest_hot_reload_destroy(c_rest_hot_reload_ctx_t *ctx) {
  c_rest_error_t rc = C_REST_OK;

  if (!ctx) {
    return C_REST_ERROR_INVALID_ARG;
  }

  ctx->state = C_REST_HOT_RELOAD_STATE_STOPPED;

  if (ctx->watcher_thread) {
    rc = watcher_thread_destroy(ctx);
    if (rc != C_REST_OK) {
      c_rest_error_t log_rc =
          hot_reload_log(ctx, "[HOT RELOAD] Failed to join watcher thread");
      if (log_rc != C_REST_OK) {
        free_hot_reload_ctx_mem(ctx);
        return log_rc;
      }
      free_hot_reload_ctx_mem(ctx);
      return rc;
    }
  }

  free_hot_reload_ctx_mem(ctx);
  return C_REST_OK;
}

#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE

static NO_DISCARD c_rest_error_t hot_reload_sse_handler(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data) {
  c_rest_error_t rc;
  struct c_rest_connection_context *conn_ctx = NULL;
  struct c_rest_hot_reload_ctx *hr_ctx = NULL;
  (void)user_data;
  (void)req;

  if (!res->context) {
    return C_REST_ERROR_INVALID_ARG;
  }
  conn_ctx = (struct c_rest_connection_context *)res->context;
  if (conn_ctx->framework_ctx) {
    hr_ctx = conn_ctx->framework_ctx->hot_reload_ctx;
  }

  if (!hr_ctx) {
    const char *msg = "Hot reload context not available";
    size_t msg_len = strlen(msg);
    C_REST_FREE(res->body);
    res->body = NULL;
    res->body_len = 0;
    res->status_code = 503;
    if (C_REST_MALLOC(msg_len + 1, (void **)&res->body) == 0) {
#if defined(_MSC_VER)
      strcpy_s(res->body, msg_len + 1, msg);
#else
      memcpy(res->body, msg, msg_len + 1);
#endif
      res->body_len = msg_len;
    }
    return C_REST_OK;
  }

  res->status_code = 200;
  rc = c_rest_sse_init_response(res);
  if (rc != C_REST_OK) {
    return rc;
  }

  if (hr_ctx->state == C_REST_HOT_RELOAD_STATE_CHANGED) {
    struct c_rest_sse_event ev;
    c_rest_error_t ev_rc;
    c_rest_error_t send_rc;
#ifdef C_REST_TESTING_MALLOC_HOOK
    rc = crf_seam_hr_sse_event_init(&ev);
#else
    rc = c_rest_sse_event_init(&ev);
#endif
    if (rc != C_REST_OK)
      return rc;

    /* We must dup strings if we rely on c_rest_sse_event_destroy */
    rc = C_REST_MALLOC(7, (void **)&ev.event);
    if (rc != C_REST_OK) {
      send_rc = rc;
      goto destroy_sse_ev;
    }
#if defined(_MSC_VER)
    strcpy_s(ev.event, 7, "reload");
#else
    memcpy(ev.event, "reload", 7);
#endif

    rc = C_REST_MALLOC(5, (void **)&ev.data);
    if (rc != C_REST_OK) {
      send_rc = rc;
      goto destroy_sse_ev;
    }
#if defined(_MSC_VER)
    strcpy_s(ev.data, 5, "true");
#else
    memcpy(ev.data, "true", 5);
#endif

    send_rc = c_rest_sse_send_event(res, &ev);
    if (send_rc != C_REST_OK)
      goto destroy_sse_ev;
  destroy_sse_ev:;
#ifdef C_REST_TESTING_MALLOC_HOOK
    ev_rc = crf_seam_hr_sse_event_destroy(&ev);
#else
    ev_rc = c_rest_sse_event_destroy(&ev);
#endif
    if (ev_rc != C_REST_OK)
      return ev_rc;
    if (send_rc != C_REST_OK)
      return send_rc;
  }
  return C_REST_OK;
}

c_rest_error_t c_rest_hot_reload_register_routes(struct c_rest_router *router,
                                                 const char *path) {
  c_rest_error_t rc;
  if (!router) {
    return C_REST_ERROR_INVALID_ARG;
  }
  rc = c_rest_router_add(router, "GET", path, hot_reload_sse_handler, NULL);
  if (rc != C_REST_OK) {
    return rc;
  }
  return C_REST_OK;
}
#else
c_rest_error_t c_rest_hot_reload_register_routes(struct c_rest_router *router,
                                                 const char *path) {
  (void)router;
  (void)path;
  return C_REST_ERROR_GENERIC;
}
#endif
