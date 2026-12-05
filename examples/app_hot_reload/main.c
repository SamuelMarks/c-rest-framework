/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_hot_reload.h"
#include "c_rest_router.h"
#include "c_rest_request.h"
#include "c_rest_response.h"
#include "c_rest_modality.h"
#include "c_rest_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>

#include <string.h>
/* clang-format on */

static c_rest_error_t handle_home(struct c_rest_request *req,
                                  struct c_rest_response *res,
                                  void *user_data) {
  const char *html =
      "<html><body><h1>Hello, Hot-Reload!</h1><script>const evtSource = new "
      "EventSource('/_hot_reload'); evtSource.onmessage = function(e) { if "
      "(e.data === 'true') { window.location.reload(); } "
      "};</script></body></html>";
  (void)user_data;
  (void)req;
  res->body = (char *)html;
  res->body_len = strlen(html);
  return C_REST_OK;
}

static c_rest_error_t on_file_changed(void *user_data) {
  (void)user_data;
  printf("File changed! Sending SSE event to clients...\n");
  return C_REST_OK;
}

static void sig_handler(int sig) {
  (void)sig;
  exit(0);
}

int main(void) {
  struct c_rest_context *ctx;
  c_rest_router *router;
  c_rest_hot_reload_ctx_t *hr_ctx = NULL;
  c_rest_error_t rc;

  rc = c_rest_platform_init();
  if (rc != C_REST_OK)
    return 1;
  signal(SIGTERM, sig_handler);
  signal(SIGINT, sig_handler);
  rc = c_rest_init(C_REST_MODALITY_MULTI_THREAD, &ctx);
  if (rc != C_REST_OK) {
    if (c_rest_platform_cleanup() != C_REST_OK)
      return 1;
    return 1;
  }

  rc = c_rest_router_init(&router);
  if (rc != C_REST_OK) {
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    if (c_rest_platform_cleanup() != C_REST_OK)
      return 1;
    return 1;
  }
  rc = c_rest_router_add(router, "GET", "/", handle_home, NULL);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    if (c_rest_platform_cleanup() != C_REST_OK)
      return 1;
    return 1;
  }

  rc = c_rest_hot_reload_init(&hr_ctx, NULL);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    if (c_rest_platform_cleanup() != C_REST_OK)
      return 1;
    return 1;
  }
  rc = c_rest_hot_reload_add_watch(hr_ctx, "examples/app_hot_reload/main.c");
  if (rc != C_REST_OK) {
    rc = c_rest_hot_reload_add_watch(hr_ctx,
                                     "../examples/app_hot_reload/main.c");
  }
  if (rc != C_REST_OK) {
    rc = c_rest_hot_reload_add_watch(hr_ctx,
                                     "../../examples/app_hot_reload/main.c");
  }
  if (rc != C_REST_OK) {
    if (c_rest_hot_reload_destroy(hr_ctx) != C_REST_OK)
      return 1;
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    if (c_rest_platform_cleanup() != C_REST_OK)
      return 1;
    return 1;
  }
  rc = c_rest_hot_reload_register_routes(router, "/_hot_reload");
  if (rc != C_REST_OK) {
    if (c_rest_hot_reload_destroy(hr_ctx) != C_REST_OK)
      return 1;
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    if (c_rest_platform_cleanup() != C_REST_OK)
      return 1;
    return 1;
  }
  rc = c_rest_hot_reload_start(hr_ctx, on_file_changed, NULL);
  if (rc != C_REST_OK) {
    if (c_rest_hot_reload_destroy(hr_ctx) != C_REST_OK)
      return 1;
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    if (c_rest_platform_cleanup() != C_REST_OK)
      return 1;
    return 1;
  }

  /* Associate with framework context if needed. */
#ifdef C_REST_ENABLE_HOT_RELOADING_AUTO_RESTART
  ctx->hot_reload_ctx = hr_ctx;
#endif

  rc = c_rest_set_router(ctx, router);
  if (rc != C_REST_OK) {
    if (c_rest_hot_reload_destroy(hr_ctx) != C_REST_OK)
      return 1;
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    if (c_rest_platform_cleanup() != C_REST_OK)
      return 1;
    return 1;
  }

  ctx->listen_port = 8080;
  ctx->listen_address = "127.0.0.1";

  printf("Server running at http://127.0.0.1:8080\n");
  rc = c_rest_run(ctx);
  if (rc != C_REST_OK) {
    printf("Server stopped with error: %d\n", rc);
  }

  rc = c_rest_hot_reload_destroy(hr_ctx);
  if (rc != C_REST_OK)
    return 1;
  rc = c_rest_router_destroy(router);
  if (rc != C_REST_OK)
    return 1;
  rc = c_rest_destroy(ctx);
  if (rc != C_REST_OK)
    return 1;
  rc = c_rest_platform_cleanup();
  if (rc != C_REST_OK)
    return 1;

  return 0;
}
