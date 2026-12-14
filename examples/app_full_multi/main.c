/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_modality.h"
#include "c_rest_multipart.h"
#include "c_rest_request.h"
#include "c_rest_response.h"
#include "c_rest_router.h"
#include <signal.h>
#include <stdio.h>
/* clang-format on */

static c_rest_error_t on_part_begin(c_rest_multipart_parser *parser) {
  (void)parser;
  printf("[Multipart] Part begin\n");
  return C_REST_OK;
}

static c_rest_error_t on_header_field(c_rest_multipart_parser *parser,
                                      const char *at, size_t length) {
  (void)parser;
  printf("[Multipart] Header field: %.*s\n", (int)length, at);
  return C_REST_OK;
}

static c_rest_error_t on_header_value(c_rest_multipart_parser *parser,
                                      const char *at, size_t length) {
  (void)parser;
  printf("[Multipart] Header value: %.*s\n", (int)length, at);
  return C_REST_OK;
}

static c_rest_error_t on_headers_complete(c_rest_multipart_parser *parser) {
  (void)parser;
  printf("[Multipart] Headers complete\n");
  return C_REST_OK;
}

static c_rest_error_t on_part_data(c_rest_multipart_parser *parser,
                                   const char *at, size_t length) {
  (void)parser;
  printf("[Multipart] Part data: %.*s\n", (int)length, at);
  return C_REST_OK;
}

static c_rest_error_t on_part_end(c_rest_multipart_parser *parser) {
  (void)parser;
  printf("[Multipart] Part end\n");
  return C_REST_OK;
}

static c_rest_error_t on_body_end(c_rest_multipart_parser *parser) {
  (void)parser;
  printf("[Multipart] Body end\n");
  return C_REST_OK;
}

static c_rest_error_t upload_handler(struct c_rest_request *req,
                                     struct c_rest_response *res, void *ctx) {
  c_rest_multipart_parser *parser = NULL;
  struct c_rest_multipart_callbacks callbacks = {0};
  size_t parsed = 0;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t destroy_res = C_REST_OK;
  (void)ctx;

  callbacks.on_part_begin = on_part_begin;
  callbacks.on_header_field = on_header_field;
  callbacks.on_header_value = on_header_value;
  callbacks.on_headers_complete = on_headers_complete;
  callbacks.on_part_data = on_part_data;
  callbacks.on_part_end = on_part_end;
  callbacks.on_body_end = on_body_end;

  /* In a real app, you would parse the boundary from the Content-Type header.
   */
  rc = c_rest_multipart_parser_init(&parser, "boundary", &callbacks, NULL);
  if (rc != C_REST_OK) {
    return rc;
  }
  if (req->body && req->body_len > 0) {
    rc = c_rest_multipart_parser_execute(parser, req->body, req->body_len,
                                         &parsed);
    if (rc != C_REST_OK) {
      printf("[Multipart] Failed to parse multipart data.\n");
      goto upload_cleanup;
    }
  }

upload_cleanup:
  destroy_res = c_rest_multipart_parser_destroy(parser);
  if (destroy_res != C_REST_OK) {
    return destroy_res;
  }
  if (rc != C_REST_OK) {
    return rc;
  }

  return c_rest_response_json(res, "{\"status\": \"ok\"}");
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

  printf("Initializing Full Multipart Form Streaming App...\n");

  signal(SIGTERM, sig_handler);
  signal(SIGINT, sig_handler);
  if (c_rest_init(C_REST_MODALITY_SYNC, &ctx) != C_REST_OK) {
    return 1;
  }

  rc = c_rest_router_init(&router);
  if (rc != C_REST_OK)
    goto cleanup;
  rc = c_rest_router_add(router, "POST", "/upload", upload_handler, NULL);
  if (rc != C_REST_OK)
    goto cleanup;
  rc = c_rest_set_router(ctx, router);
  if (rc != C_REST_OK)
    goto cleanup;

  /* Uncomment to run server */
  /* c_rest_run(ctx); */
  exit_code = 0;

cleanup:
  if (router) {
    rc = c_rest_router_destroy(router);
    if (rc != C_REST_OK)
      exit_code = 1;
  }
  if (ctx) {
    rc = c_rest_destroy(ctx);
    if (rc != C_REST_OK)
      exit_code = 1;
  }
  if (exit_code == 0) {
    printf("Done.\n");
  }
  return exit_code;
}
