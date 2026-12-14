/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_http23.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>
/* clang-format on */

int main(void) {
  int exit_code = 1;
  c_rest_http23_ctx_t *ctx = NULL;
  c_rest_error_t res;
  static const unsigned char h3_req_frame[4] = {0x01U, 0x02U, 0x82U, 0x84U};
  size_t consumed = 0;
  int ready = 0;
  struct c_rest_request *req = NULL;
  struct c_rest_response resp;
  char resp_body[] = "Hello from HTTP/3!";
  char *out_buf = NULL;
  size_t out_len = 0;

  printf("Starting HTTP/2 & HTTP/3 Example...\n");

  res = c_rest_http23_ctx_init(C_REST_PROTOCOL_HTTP3, &ctx);
  if (res != C_REST_OK) {
    printf("Failed to init HTTP3 ctx\n");
    return 1;
  }

  printf("Processing HTTP/3 HEADERS frame...\n");
  res = c_rest_http23_process(ctx, (const char *)h3_req_frame,
                              sizeof(h3_req_frame), &consumed);
  if (res != C_REST_OK)
    goto cleanup;

  res = c_rest_http23_is_request_ready(ctx, &ready);
  if (res != C_REST_OK || !ready)
    goto cleanup;

  res = c_rest_http23_get_request(ctx, &req);
  if (res != C_REST_OK || !req)
    goto cleanup;

  printf("Request Received: %s %s\n", req->method, req->path);

  memset(&resp, 0, sizeof(resp));
  resp.status_code = 200;
  resp.body = resp_body;
  resp.body_len = strlen(resp_body);

  res = c_rest_http23_format_response(ctx, &resp, &out_buf, &out_len);
  if (res != C_REST_OK)
    goto cleanup;

  printf("Generated HTTP/3 Response Frames (len=%u)\n", (unsigned int)out_len);
  exit_code = 0;

cleanup:
  C_REST_FREE(out_buf);
  if (ctx) {
    res = c_rest_http23_ctx_destroy(ctx);
    if (res != C_REST_OK)
      exit_code = 1;
  }
  if (exit_code == 0) {
    printf("HTTP/2 & HTTP/3 Example Finished.\n");
  }
  return exit_code;
}
