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
/* clang-format on */

struct sync_state {
  c_rest_socket_t server_sock;
  volatile int is_running;
};

static NO_DISCARD c_rest_error_t sync_init(struct c_rest_context *ctx) {
  struct sync_state *state;
  c_rest_error_t rc;
  if (!ctx) {
    return C_REST_ERROR_INVALID_ARG;
  }

  state =
      (struct sync_state *)ctx->allocator.malloc_cb(sizeof(struct sync_state));
  if (!state) {
    return C_REST_ERROR_OOM;
  }

  state->server_sock = C_REST_INVALID_SOCKET;
  state->is_running = 0;

  ctx->internal_state = state;

  if (ctx->logger.log_cb) {
    rc = ctx->logger.log_cb("SYNC modality initialized");
    if (rc != C_REST_OK) {
      ctx->allocator.free_cb(state);
      ctx->internal_state = NULL;
      return rc;
    }
  }

  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t sync_destroy(struct c_rest_context *ctx) {
  struct sync_state *state;
  c_rest_error_t err_rc = C_REST_OK;
  c_rest_error_t rc = C_REST_OK;
  if (!ctx || !ctx->internal_state) {
    return C_REST_ERROR_INVALID_ARG;
  }

  state = (struct sync_state *)ctx->internal_state;

  if (state->server_sock != C_REST_INVALID_SOCKET) {
    c_rest_socket_t sock_to_close = state->server_sock;
    state->server_sock = C_REST_INVALID_SOCKET;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
    if (ctx->cm_env) {
      rc = cm_socket_close(ctx->cm_env, sock_to_close);
      if (rc != C_REST_OK) {
        err_rc = rc;
        goto sync_destroy_free;
      }
    } else {
      rc = c_rest_socket_close(sock_to_close);
      if (rc != C_REST_OK) {
        err_rc = rc;
        goto sync_destroy_free;
      }
    }
#else
    rc = c_rest_socket_close(sock_to_close);
    if (rc != C_REST_OK) {
      err_rc = rc;
      goto sync_destroy_free;
    }
#endif
  }

sync_destroy_free:
  ctx->allocator.free_cb(state);
  ctx->internal_state = NULL;

  if (ctx->logger.log_cb) {
    rc = ctx->logger.log_cb("SYNC modality destroyed");
    if (rc != C_REST_OK) {
      return rc;
    }
  }

  if (err_rc != C_REST_OK) {
    return err_rc;
  }
  return rc;
}

static NO_DISCARD c_rest_error_t sync_run(struct c_rest_context *ctx) {
  struct sync_state *state;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t res = C_REST_OK;
  if (!ctx || !ctx->internal_state) {
    return C_REST_ERROR_INVALID_ARG;
  }

  state = (struct sync_state *)ctx->internal_state;
  state->is_running = 1;

  if (ctx->logger.log_cb) {
    rc = ctx->logger.log_cb("SYNC modality run started");
    if (rc != C_REST_OK) {
      goto sync_run_cleanup;
    }
  }

  if (state->server_sock == C_REST_INVALID_SOCKET &&
      (ctx->listen_address != NULL || ctx->listen_port != 0)) {
    const char *addr = ctx->listen_address ? ctx->listen_address : "0.0.0.0";
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
    if (ctx->cm_env) {
      rc = cm_socket_create(ctx->cm_env, &state->server_sock);
      if (rc != C_REST_OK) {
        goto sync_run_cleanup;
      }
      rc = cm_socket_bind(ctx->cm_env, state->server_sock, addr,
                          ctx->listen_port);
      if (rc != C_REST_OK) {
        c_rest_socket_t sock_to_close = state->server_sock;
        c_rest_error_t cl_rc;
        state->server_sock = C_REST_INVALID_SOCKET;
        cl_rc = cm_socket_close(ctx->cm_env, sock_to_close);
        if (cl_rc != C_REST_OK) {
          state->is_running = 0;
          return cl_rc;
        }
        goto sync_run_cleanup;
      }
      rc = cm_socket_listen(ctx->cm_env, state->server_sock, 128);
      if (rc != C_REST_OK) {
        c_rest_socket_t sock_to_close = state->server_sock;
        c_rest_error_t cl_rc;
        state->server_sock = C_REST_INVALID_SOCKET;
        cl_rc = cm_socket_close(ctx->cm_env, sock_to_close);
        if (cl_rc != C_REST_OK) {
          state->is_running = 0;
          return cl_rc;
        }
        goto sync_run_cleanup;
      }
    } else
#endif
    {
      rc = c_rest_socket_create(&state->server_sock);
      if (rc != C_REST_OK) {
        goto sync_run_cleanup;
      }
      rc = c_rest_socket_bind(state->server_sock, addr, ctx->listen_port);
      if (rc != C_REST_OK) {
        c_rest_socket_t sock_to_close = state->server_sock;
        c_rest_error_t cl_rc;
        state->server_sock = C_REST_INVALID_SOCKET;
        cl_rc = c_rest_socket_close(sock_to_close);
        if (cl_rc != C_REST_OK) {
          state->is_running = 0;
          return cl_rc;
        }
        goto sync_run_cleanup;
      }
      rc = c_rest_socket_listen(state->server_sock, 128);
      if (rc != C_REST_OK) {
        c_rest_socket_t sock_to_close = state->server_sock;
        c_rest_error_t cl_rc;
        state->server_sock = C_REST_INVALID_SOCKET;
        cl_rc = c_rest_socket_close(sock_to_close);
        if (cl_rc != C_REST_OK) {
          state->is_running = 0;
          return cl_rc;
        }
        goto sync_run_cleanup;
      }
    }
  }

  /* Synchronous accept + c_rest_handle_connection loop */
  while (state->is_running) {
    c_rest_socket_t client_sock;
    res = C_REST_ERROR_GENERIC;

#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
    if (ctx->cm_env) {
      res = cm_socket_accept(ctx->cm_env, state->server_sock, &client_sock);
    } else {
      res = c_rest_socket_accept(state->server_sock, &client_sock);
    }
#else
    res = c_rest_socket_accept(state->server_sock, &client_sock);
#endif

    if (res != C_REST_OK) {
      goto sync_loop_done;
    }
    if (client_sock != C_REST_INVALID_SOCKET) {
      c_rest_error_t handle_rc;
      if (ctx->tls_ctx && !ctx->router) {
        struct c_rest_tls_connection *tls_conn = NULL;
        handle_rc = c_rest_tls_accept(ctx->tls_ctx, client_sock, &tls_conn);
        if (handle_rc != C_REST_OK) {
          goto sync_tls_err_close;
        }
        handle_rc = c_rest_tls_close(tls_conn);
        if (handle_rc != C_REST_OK) {
          goto sync_close_client;
        }
        goto sync_close_client;
      sync_tls_err_close:
        if (tls_conn) {
          rc = c_rest_tls_close(tls_conn);
          if (rc != C_REST_OK) {
            goto sync_close_client;
          }
        }
        goto sync_close_client;
      } else {
        handle_rc = c_rest_handle_connection(ctx, client_sock);
        if (handle_rc != C_REST_OK) {
          goto sync_close_client;
        }
      }
    sync_close_client:;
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
        goto sync_run_cleanup;
      }
      if (handle_rc != C_REST_OK) {
        state->is_running = 0;
        return handle_rc;
      }
    }
  }

sync_loop_done:
  state->is_running = 0;

  if (ctx->logger.log_cb) {
    rc = ctx->logger.log_cb("SYNC modality run finished");
    if (rc != C_REST_OK) {
      return rc;
    }
  }
  res = C_REST_OK;
  return res;

sync_run_cleanup:
  state->is_running = 0;
  return rc;
}

static NO_DISCARD c_rest_error_t sync_stop(struct c_rest_context *ctx) {
  struct sync_state *state;
  c_rest_error_t rc;
  if (!ctx || !ctx->internal_state)
    return C_REST_ERROR_GENERIC;
  state = (struct sync_state *)ctx->internal_state;
  state->is_running = 0;
  if (state->server_sock != C_REST_INVALID_SOCKET) {
    c_rest_socket_t sock_to_close = state->server_sock;
    state->server_sock = C_REST_INVALID_SOCKET;
#ifdef C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION
    if (ctx->cm_env) {
      rc = cm_socket_close(ctx->cm_env, sock_to_close);
      if (rc != C_REST_OK)
        return rc;
    } else {
      rc = c_rest_socket_close(sock_to_close);
      if (rc != C_REST_OK)
        return rc;
    }
#else
    rc = c_rest_socket_close(sock_to_close);
    if (rc != C_REST_OK)
      return rc;
#endif
  }
  if (ctx->logger.log_cb) {
    rc = ctx->logger.log_cb("SYNC modality stopped");
    if (rc != C_REST_OK)
      return rc;
  }
  return C_REST_OK;
}

const struct c_rest_modality_vtable sync_vtable = {sync_init, sync_destroy,
                                                   sync_run, sync_stop};
