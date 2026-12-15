/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_modality.h"
#include "c_rest_request.h"
#include "c_rest_response.h"
#include "c_rest_router.h"

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>

/* clang-format on */

static c_rest_error_t my_log_cb(const char *message) {
  printf("[MP] %s\n", message);
  return C_REST_OK;
}

static c_rest_error_t handle_work(struct c_rest_request *req,
                                  struct c_rest_response *res,
                                  void *user_data) {
  (void)req;
  (void)user_data;
  return c_rest_response_json(res, "{\"worker_id\": 1, \"status\": \"done\"}");
}

static void sig_handler(int sig) {
  (void)sig;
  exit(0);
}

int main(void) {
  int exit_code = 1;
  struct c_rest_context *ctx = NULL;
  c_rest_router *router = NULL;
  c_rest_error_t rc;

  printf("Initializing Multi-Process Prefork Application...\n");

  signal(SIGTERM, sig_handler);
  signal(SIGINT, sig_handler);
  rc = c_rest_init(C_REST_MODALITY_MULTI_PROCESS, &ctx);
  if (rc != 0) {
    fprintf(stderr, "Failed to initialize framework.\n");
    goto cleanup;
  }

  ctx->logger.log_cb = my_log_cb;

  rc = c_rest_router_init(&router);
  if (rc != 0) {
    fprintf(stderr, "Failed to initialize router.\n");
    goto cleanup;
  }

  rc = c_rest_set_router(ctx, router);
  if (rc != C_REST_OK)
    goto cleanup;
  rc = c_rest_router_add(router, "GET", "/api/v0/work", handle_work, NULL);
  if (rc != C_REST_OK)
    goto cleanup;

  printf("Forking workers and starting master loop...\n");
  rc = c_rest_run(ctx);
  if (rc != 0) {
    fprintf(stderr, "Framework runtime error.\n");
  }
  exit_code = 0;

  printf("Shutting down...\n");
cleanup:
  if (ctx) {
    rc = c_rest_destroy(ctx);
    if (rc != C_REST_OK)
      exit_code = 1;
  }
  if (router) {
    rc = c_rest_router_destroy(router);
    if (rc != C_REST_OK)
      exit_code = 1;
  }

  return exit_code;
}
