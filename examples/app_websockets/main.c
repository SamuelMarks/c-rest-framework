/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_modality.h"
#include "c_rest_router.h"
#include "c_rest_request.h"
#include "c_rest_response.h"

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>

#include <string.h>
/* clang-format on */

static c_rest_error_t my_ws_on_message(struct c_rest_request *req,
                                       const unsigned char *payload,
                                       size_t payload_len, int is_binary,
                                       void *user_data) {
  (void)req;
  (void)user_data;

  if (is_binary) {
    printf("Received binary message: %u bytes\n", (unsigned int)payload_len);
  } else {
    printf("Received text message: %.*s\n", (int)payload_len, payload);
  }

  /* Echo server logic would go here if modality was fully implemented */
  return C_REST_OK;
}

static c_rest_error_t my_ws_on_close(struct c_rest_request *req,
                                     int status_code, void *user_data) {
  (void)req;
  (void)user_data;
  printf("WebSocket closed with status: %d\n", status_code);
  return C_REST_OK;
}

static void sig_handler(int sig) {
  (void)sig;
  exit(0);
}

int main(void) {
  int exit_code = 1;
  struct c_rest_context *ctx = NULL;
  c_rest_router *router = NULL;
  c_rest_error_t res;

  printf("Starting WebSocket Server Example...\n");

  /* 1. Initialize context */
  signal(SIGTERM, sig_handler);
  signal(SIGINT, sig_handler);
  res = c_rest_init(C_REST_MODALITY_SYNC, &ctx);
  if (res != 0) {
    printf("Failed to init context\n");
    goto cleanup;
  }

  /* 2. Initialize router */
  res = c_rest_router_init(&router);
  if (res != 0) {
    printf("Failed to init router\n");
    goto cleanup;
  }

  /* 3. Add WebSocket Route */
  res = c_rest_router_add_websocket(router, "/ws", my_ws_on_message,
                                    my_ws_on_close, NULL);
  if (res != 0) {
    printf("Failed to add WebSocket route\n");
    goto cleanup;
  }

  /* Assign router to context */
  ctx->router = router;

  /* 4. Run the server loop (simulated by modality for now) */
  printf("Server listening on ws://localhost:8080/ws\n");
  res = c_rest_run(ctx);
  if (res != C_REST_OK) {
    printf("Server stopped with code: %d\n", res);
  }
  exit_code = 0;

  /* 5. Cleanup */
cleanup:
  if (ctx) {
    res = c_rest_destroy(ctx);
    if (res != C_REST_OK)
      exit_code = 1;
  }
  if (router) {
    res = c_rest_router_destroy(router);
    if (res != C_REST_OK)
      exit_code = 1;
  }

  if (exit_code == 0) {
    printf("Server stopped.\n");
  }
  return exit_code;
}
