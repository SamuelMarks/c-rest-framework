/* clang-format off */
#include "c_rest_testing_mocks.h"
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_modality.h"


#ifdef C_REST_TESTING_MALLOC_HOOK
c_rest_error_t mock_c_rest_socket_create(c_rest_socket_t *sock);
c_rest_error_t mock_c_rest_socket_bind(c_rest_socket_t sock, const char *host, unsigned short port);
c_rest_error_t mock_c_rest_socket_listen(c_rest_socket_t sock, int backlog);
c_rest_error_t mock_c_rest_tls_accept(struct c_rest_tls_context *ctx, c_rest_socket_t sock, struct c_rest_tls_connection **out_conn);
c_rest_error_t mock_c_rest_tls_close(struct c_rest_tls_connection *conn);

#define c_rest_socket_create mock_c_rest_socket_create
#define c_rest_socket_bind mock_c_rest_socket_bind
#define c_rest_socket_listen mock_c_rest_socket_listen
#define c_rest_socket_accept mock_c_rest_socket_accept
#define c_rest_thread_create mock_c_rest_thread_create
#define c_rest_socket_close mock_c_rest_socket_close
#define c_rest_tls_accept mock_c_rest_tls_accept
#define c_rest_tls_close mock_c_rest_tls_close
#define c_rest_handle_connection mock_c_rest_handle_connection
#endif
#include "c_rest_platform.h"

#include <stdlib.h>
#include "c_rest_log.h"
#include <stdio.h>
/* clang-format on */

struct multi_thread_state {
  c_rest_socket_t server_sock;
  volatile int is_running;
  /* In a full implementation, we would have a thread pool and work queue here
   */
  c_rest_thread_t *workers;
  int worker_count;
};

static NO_DISCARD c_rest_error_t multi_thread_init(struct c_rest_context *ctx) {
#if defined(CDD_DOS) || defined(C_REST_NO_THREADS)
  c_rest_error_t rc;
  if (ctx && ctx->logger.log_cb) {
    rc = ctx->logger.log_cb(
        "FATAL ERROR: MULTI_THREAD modality initialized without "
        "native threading.");
    if (rc != C_REST_OK) {
      return rc;
    }
  }
  return C_REST_ERROR_NOT_SUPPORTED;
#else
  struct multi_thread_state *state;
  c_rest_error_t rc;

  if (!ctx) {
    return C_REST_ERROR_INVALID_ARG;
  }

  state = (struct multi_thread_state *)ctx->allocator.malloc_cb(
      sizeof(struct multi_thread_state));
  if (!state) {
    return C_REST_ERROR_OOM;
  }

  state->server_sock = C_REST_INVALID_SOCKET;
  state->is_running = 0;
  state->workers =
      (c_rest_thread_t *)ctx->allocator.malloc_cb(sizeof(c_rest_thread_t) * 64);
  if (!state->workers) {
    ctx->allocator.free_cb(state);
    return C_REST_ERROR_OOM;
  }
  memset(state->workers, 0, sizeof(c_rest_thread_t) * 64);
  state->worker_count = 0;

  ctx->internal_state = state;

  /* OpenSSL < 1.1.0 requires locking callbacks for multithreading.
   * We target newer TLS backends (OpenSSL 3+ / mbedTLS 3+), so this is natively
   * safe. C_REST_USE_OPENSSL_LEGACY would register thread-id and lock callbacks
   * here. */
  if (ctx->logger.log_cb) {
    rc = ctx->logger.log_cb("MULTI_THREAD modality initialized");
    if (rc != C_REST_OK) {
      ctx->allocator.free_cb(state->workers);
      ctx->allocator.free_cb(state);
      ctx->internal_state = NULL;
      return rc;
    }
  }

  return C_REST_OK;
#endif
}

static NO_DISCARD c_rest_error_t
join_all_workers(struct multi_thread_state *state) {
  c_rest_error_t err_rc = C_REST_OK;
  c_rest_error_t rc = C_REST_OK;
  int i;
  int count = state->worker_count;
  state->worker_count = 0;
  if (state->workers) {
    for (i = 0; i < count; i++) {
      c_rest_thread_t th = state->workers[i];
      state->workers[i] = (c_rest_thread_t)0;
      if (th) {
        rc = c_rest_thread_join(th);
        if (rc != C_REST_OK) {
          err_rc = rc;
          goto join_next_worker;
        }
      join_next_worker:;
      }
    }
  }
  if (err_rc != C_REST_OK)
    return err_rc;
  return rc;
}

static NO_DISCARD c_rest_error_t
multi_thread_destroy(struct c_rest_context *ctx) {
  struct multi_thread_state *state;
  c_rest_error_t err_rc = C_REST_OK;
  c_rest_error_t rc = C_REST_OK;
  if (!ctx || !ctx->internal_state) {
    return C_REST_ERROR_INVALID_ARG;
  }

  state = (struct multi_thread_state *)ctx->internal_state;
  state->is_running = 0;

  if (state->server_sock != C_REST_INVALID_SOCKET) {
    c_rest_socket_t sock_to_close = state->server_sock;
    state->server_sock = C_REST_INVALID_SOCKET;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
    if (ctx->cm_env) {
      rc = cm_socket_close(ctx->cm_env, sock_to_close);
      if (rc != C_REST_OK) {
        err_rc = rc;
        goto mt_destroy_workers;
      }
    } else {
      rc = c_rest_socket_close(sock_to_close);
      if (rc != C_REST_OK) {
        err_rc = rc;
        goto mt_destroy_workers;
      }
    }
#else
    rc = c_rest_socket_close(sock_to_close);
    if (rc != C_REST_OK) {
      err_rc = rc;
      goto mt_destroy_workers;
    }
#endif
  }

mt_destroy_workers:;
  rc = join_all_workers(state);
  if (rc != C_REST_OK) {
    err_rc = rc;
    goto mt_destroy_free;
  }

mt_destroy_free:
  ctx->allocator.free_cb(state->workers);
  ctx->allocator.free_cb(state);
  ctx->internal_state = NULL;

  /* OpenSSL < 1.1.0 requires locking callbacks for multithreading.
   * We target newer TLS backends (OpenSSL 3+ / mbedTLS 3+), so this is natively
   * safe. C_REST_USE_OPENSSL_LEGACY would register thread-id and lock callbacks
   * here. */
  if (ctx->logger.log_cb) {
    rc = ctx->logger.log_cb("MULTI_THREAD modality destroyed");
    if (rc != C_REST_OK) {
      return rc;
    }
  }

  if (err_rc != C_REST_OK) {
    return err_rc;
  }
  return rc;
}

struct connection_worker_args {
  struct c_rest_context *ctx;
  c_rest_socket_t client_sock;
  c_rest_free_fn free_cb;
};

static NO_DISCARD c_rest_error_t worker_thread(void *arg) {
  struct connection_worker_args *wargs = (struct connection_worker_args *)arg;
  c_rest_error_t rc;
  c_rest_error_t close_rc;
  c_rest_free_fn free_cb = wargs->free_cb;

  rc = c_rest_handle_connection(wargs->ctx, wargs->client_sock);
  if (rc != C_REST_OK)
    goto worker_close_sock;

worker_close_sock:;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
  if (wargs->ctx->cm_env) {
    close_rc = cm_socket_close(wargs->ctx->cm_env, wargs->client_sock);
    if (close_rc != C_REST_OK) {
      if (free_cb)
        free_cb(wargs);
      return close_rc;
    }
  } else {
    close_rc = c_rest_socket_close(wargs->client_sock);
    if (close_rc != C_REST_OK) {
      if (free_cb)
        free_cb(wargs);
      return close_rc;
    }
  }
#else
  close_rc = c_rest_socket_close(wargs->client_sock);
  if (close_rc != C_REST_OK) {
    if (free_cb) {
      free_cb(wargs);
    }
    return close_rc;
  }
#endif

  if (free_cb) {
    free_cb(wargs);
  }
  return rc;
}

static NO_DISCARD c_rest_error_t multi_thread_run(struct c_rest_context *ctx) {
  struct multi_thread_state *state;
  c_rest_error_t err_rc = C_REST_OK;
  c_rest_error_t rc = C_REST_OK;
  if (!ctx || !ctx->internal_state) {
    return C_REST_ERROR_INVALID_ARG;
  }

  state = (struct multi_thread_state *)ctx->internal_state;
  state->is_running = 1;

  /* OpenSSL < 1.1.0 requires locking callbacks for multithreading.
   * We target newer TLS backends (OpenSSL 3+ / mbedTLS 3+), so this is natively
   * safe. C_REST_USE_OPENSSL_LEGACY would register thread-id and lock callbacks
   * here. */
#if defined(_WIN32)
  if (ctx->logger.log_cb) {
    rc = ctx->logger.log_cb("MULTI_THREAD modality run started");
    if (rc != C_REST_OK) {
      err_rc = rc;
      goto mt_run_cleanup;
    }
  }
#endif

  if (state->server_sock == C_REST_INVALID_SOCKET) {
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
    if (ctx->cm_env) {
      rc = cm_socket_create(ctx->cm_env, &state->server_sock);
      if (rc != C_REST_OK) {
        fprintf(stderr, "MULTI_THREAD: Failed to create socket\n");
        err_rc = rc;
        goto mt_run_cleanup;
      }

      rc = cm_socket_bind(ctx->cm_env, state->server_sock, ctx->listen_address,
                          ctx->listen_port);
      if (rc != C_REST_OK) {
        c_rest_socket_t sock_to_close = state->server_sock;
        fprintf(stderr, "MULTI_THREAD: Failed to bind socket to %s:%d\n",
                ctx->listen_address, ctx->listen_port);
        state->server_sock = C_REST_INVALID_SOCKET;
        err_rc = cm_socket_close(ctx->cm_env, sock_to_close);
        if (err_rc != C_REST_OK) {
          goto mt_run_cleanup;
        }
        err_rc = rc;
        goto mt_run_cleanup;
      }

      rc = cm_socket_listen(ctx->cm_env, state->server_sock, 128);
      if (rc != C_REST_OK) {
        c_rest_socket_t sock_to_close = state->server_sock;
        fprintf(stderr, "MULTI_THREAD: Failed to listen on socket\n");
        state->server_sock = C_REST_INVALID_SOCKET;
        err_rc = cm_socket_close(ctx->cm_env, sock_to_close);
        if (err_rc != C_REST_OK) {
          goto mt_run_cleanup;
        }
        err_rc = rc;
        goto mt_run_cleanup;
      }
    } else
#endif
    {
      rc = c_rest_socket_create(&state->server_sock);
      if (rc != C_REST_OK) {
        fprintf(stderr, "MULTI_THREAD: Failed to create socket\n");
        err_rc = rc;
        goto mt_run_cleanup;
      }

      rc = c_rest_socket_bind(state->server_sock, ctx->listen_address,
                              ctx->listen_port);
      if (rc != C_REST_OK) {
        c_rest_socket_t sock_to_close = state->server_sock;
        fprintf(stderr, "MULTI_THREAD: Failed to bind socket to %s:%d\n",
                ctx->listen_address, ctx->listen_port);
        state->server_sock = C_REST_INVALID_SOCKET;
        err_rc = c_rest_socket_close(sock_to_close);
        if (err_rc != C_REST_OK) {
          goto mt_run_cleanup;
        }
        err_rc = rc;
        goto mt_run_cleanup;
      }

      rc = c_rest_socket_listen(state->server_sock, 128);
      if (rc != C_REST_OK) {
        c_rest_socket_t sock_to_close = state->server_sock;
        fprintf(stderr, "MULTI_THREAD: Failed to listen on socket\n");
        state->server_sock = C_REST_INVALID_SOCKET;
        err_rc = c_rest_socket_close(sock_to_close);
        if (err_rc != C_REST_OK) {
          goto mt_run_cleanup;
        }
        err_rc = rc;
        goto mt_run_cleanup;
      }
    }
  }

  /* Thread-per-connection conceptual implementation */
  while (state->is_running) {
    c_rest_socket_t client_sock;

#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
    if (ctx->cm_env) {
      rc = cm_socket_accept(ctx->cm_env, state->server_sock, &client_sock);
    } else {
      rc = c_rest_socket_accept(state->server_sock, &client_sock);
    }
#else
    rc = c_rest_socket_accept(state->server_sock, &client_sock);
#endif

    if (rc != C_REST_OK) {
      if (!state->is_running)
        continue;
      err_rc = rc;
      goto mt_run_cleanup;
    }

    if (client_sock != C_REST_INVALID_SOCKET) {
      c_rest_thread_t thread_handle = (c_rest_thread_t)0;
      struct connection_worker_args *wargs;
      if (state->workers && state->worker_count >= 64) {
        rc = join_all_workers(state);
        if (rc != C_REST_OK) {
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
          if (ctx->cm_env) {
            err_rc = cm_socket_close(ctx->cm_env, client_sock);
          } else {
            err_rc = c_rest_socket_close(client_sock);
          }
#else
          err_rc = c_rest_socket_close(client_sock);
#endif
          if (err_rc != C_REST_OK) {
            goto mt_run_cleanup;
          }
          err_rc = rc;
          goto mt_run_cleanup;
        }
      }
      wargs = (struct connection_worker_args *)ctx->allocator.malloc_cb(
          sizeof(struct connection_worker_args));
      if (wargs) {
        wargs->ctx = ctx;
        wargs->client_sock = client_sock;
        wargs->free_cb = ctx->allocator.free_cb;
        rc = c_rest_thread_create(&thread_handle, worker_thread, wargs);
        if (rc != C_REST_OK) {
          fprintf(stderr, "MULTI_THREAD: Failed to create thread\n");
          if (ctx->allocator.free_cb) {
            ctx->allocator.free_cb(wargs);
          } else {
            C_REST_FREE((void *)(wargs));
          }
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
          if (ctx->cm_env) {
            err_rc = cm_socket_close(ctx->cm_env, client_sock);
          } else {
            err_rc = c_rest_socket_close(client_sock);
          }
#else
          err_rc = c_rest_socket_close(client_sock);
#endif
          if (err_rc != C_REST_OK) {
            goto mt_run_cleanup;
          }
          err_rc = rc;
          goto mt_run_cleanup;
        }
        if (state->workers) {
          state->workers[state->worker_count++] = thread_handle;
        }
      } else {
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
        if (ctx->cm_env) {
          rc = cm_socket_close(ctx->cm_env, client_sock);
        } else {
          rc = c_rest_socket_close(client_sock);
        }
#else
        rc = c_rest_socket_close(client_sock);
#endif
        if (rc != C_REST_OK) {
          err_rc = rc;
          goto mt_run_cleanup;
        }
      }
    } else {
      break;
    }
  }

mt_run_cleanup:
  state->is_running = 0;

  rc = join_all_workers(state);
  if (rc != C_REST_OK) {
    if (err_rc != C_REST_OK)
      return err_rc;
    return rc;
  }

  if (err_rc != C_REST_OK) {
    return err_rc;
  }

  /* OpenSSL < 1.1.0 requires locking callbacks for multithreading.
   * We target newer TLS backends (OpenSSL 3+ / mbedTLS 3+), so this is natively
   * safe. C_REST_USE_OPENSSL_LEGACY would register thread-id and lock callbacks
   * here. */
  if (ctx->logger.log_cb) {
#if defined(_WIN32)
    rc = ctx->logger.log_cb("MULTI_THREAD modality run finished");
    if (rc != C_REST_OK) {
      return rc;
    }
#endif
  }

  return rc;
}

static NO_DISCARD c_rest_error_t multi_thread_stop(struct c_rest_context *ctx) {
  struct multi_thread_state *state;
  c_rest_error_t err_rc = C_REST_OK;
  c_rest_error_t rc = C_REST_OK;
  if (!ctx || !ctx->internal_state) {
    return C_REST_ERROR_GENERIC;
  }

  state = (struct multi_thread_state *)ctx->internal_state;
  state->is_running = 0;

  if (state->server_sock != C_REST_INVALID_SOCKET) {
    c_rest_socket_t sock_to_close = state->server_sock;
    state->server_sock = C_REST_INVALID_SOCKET;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
    if (ctx->cm_env) {
      rc = cm_socket_close(ctx->cm_env, sock_to_close);
      if (rc != C_REST_OK) {
        err_rc = rc;
        goto mt_stop_workers;
      }
    } else {
      rc = c_rest_socket_close(sock_to_close);
      if (rc != C_REST_OK) {
        err_rc = rc;
        goto mt_stop_workers;
      }
    }
#else
    rc = c_rest_socket_close(sock_to_close);
    if (rc != C_REST_OK) {
      err_rc = rc;
      goto mt_stop_workers;
    }
#endif
  }

mt_stop_workers:;
  rc = join_all_workers(state);
  if (rc != C_REST_OK) {
    if (err_rc != C_REST_OK)
      return err_rc;
    return rc;
  }

  if (err_rc != C_REST_OK) {
    return err_rc;
  }

  if (ctx->logger.log_cb) {
#if defined(_WIN32)
    rc = ctx->logger.log_cb("MULTI_THREAD modality stopped");
    if (rc != C_REST_OK) {
      return rc;
    }
#endif
  }

  return rc;
}

const struct c_rest_modality_vtable multi_thread_vtable = {
    multi_thread_init, multi_thread_destroy, multi_thread_run,
    multi_thread_stop};
