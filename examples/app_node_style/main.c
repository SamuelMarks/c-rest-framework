/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_modality.h"
#include "c_rest_request.h"
#include "c_rest_response.h"
#include "c_rest_router.h"

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>

#include <string.h>
/* clang-format on */

static c_rest_error_t my_log_cb(const char *message) {
  printf("[APP] %s\n", message);
  return C_REST_OK;
}

static c_rest_error_t handle_hello_world(struct c_rest_request *req,
                                         struct c_rest_response *res,
                                         void *user_data) {
  (void)req;
  (void)user_data;
  return c_rest_response_json(
      res, "{\"message\": \"Hello from Async Node Style!\"}");
}

static c_rest_error_t handle_echo(struct c_rest_request *req,
                                  struct c_rest_response *res,
                                  void *user_data) {
  char buf[512];
  const char *name = "Guest";
  (void)user_data;

  if (req->query) {
    /* simplistic query handling for demo purposes */
    if (strncmp(req->query, "name=", 5) == 0) {
      name = req->query + 5;
    }
  }

#if defined(_MSC_VER)
  sprintf_s(buf, sizeof(buf), "{\"echo\": \"Hello %s\"}", name);
#elif defined(__APPLE__)
  snprintf(buf, sizeof(buf), "{\"echo\": \"Hello %s\"}", name);
#else
  sprintf(buf, "{\"echo\": \"Hello %s\"}", name);
#endif

  return c_rest_response_json(res, buf);
}

static void sig_handler(int sig) {
  (void)sig;
  exit(0);
}

int main(void) {
  struct c_rest_context *ctx = NULL;
  c_rest_router *router = NULL;
  c_rest_error_t rc;

  printf("Initializing Node-style Async Application...\n");

  signal(SIGTERM, sig_handler);
  signal(SIGINT, sig_handler);
  rc = c_rest_init(C_REST_MODALITY_ASYNC, &ctx);
  if (rc != 0) {
    fprintf(stderr, "Failed to initialize framework.\n");
    return 1;
  }

  ctx->logger.log_cb = my_log_cb;

  rc = c_rest_router_init(&router);
  if (rc != 0) {
    fprintf(stderr, "Failed to initialize router.\n");
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }

  rc = c_rest_set_router(ctx, router);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }
  rc = c_rest_router_add(router, "GET", "/api/v0/hello", handle_hello_world,
                         NULL);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }
  rc = c_rest_router_add(router, "GET", "/api/v0/echo", handle_echo, NULL);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }

  /* In a real app, router is hooked into ctx here */

  printf("Starting framework event loop...\n");
  rc = c_rest_run(ctx);
  if (rc != 0) {
    fprintf(stderr, "Framework runtime error.\n");
  }

  printf("Shutting down...\n");
  rc = c_rest_router_destroy(router);
  if (rc != C_REST_OK) {
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }
  rc = c_rest_destroy(ctx);
  if (rc != C_REST_OK)
    return 1;

  return 0;
}
