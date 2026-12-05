/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_modality.h"
#include "c_rest_jwt_middleware.h"
#include "c_rest_crypto.h"
#include "c_rest_router.h"
#include "c_rest_request.h"
#include "c_rest_response.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>

/* clang-format on */

#ifdef C_REST_ENABLE_JWT_JSON_WEB_TOKENS_AUTHENTICATION_MIDDLEWARE

static int s_jwt_user123_sentinel = 1;

static c_rest_error_t my_verify_payload(const char *payload,
                                        void **out_auth_context) {
  /* Simple mock payload verifier. In real app, parse the JSON payload here */
  if (strstr(payload, "\"sub\":\"user123\"") != NULL) {
    *out_auth_context = (void *)&s_jwt_user123_sentinel; /* User ID or struct */
    return C_REST_OK;
  }
  return C_REST_ERROR_GENERIC;
}

static c_rest_error_t protected_route_handler(struct c_rest_request *req,
                                              struct c_rest_response *res,
                                              void *user_data) {
  (void)user_data;
  if (req->auth_context == (void *)&s_jwt_user123_sentinel) {
    return c_rest_response_html(
        res, "Hello, User 123! Welcome to the protected route.");
  } else {
    return c_rest_response_html(
        res, "Hello, Unknown User! Welcome to the protected route.");
  }
}

static c_rest_error_t generate_token_handler(struct c_rest_request *req,
                                             struct c_rest_response *res,
                                             void *user_data) {
  const unsigned char *secret = (const unsigned char *)user_data;
  char *token = NULL;
  char response_buf[1024];
  c_rest_error_t sign_rc;
  c_rest_error_t res_rc;

  (void)req;
  sign_rc = c_rest_jwt_sign_hs256("{\"sub\":\"user123\"}", secret,
                                  strlen((const char *)secret), &token);
  if (sign_rc != C_REST_OK) {
    res_rc = c_rest_response_set_status(res, 500);
    if (res_rc != C_REST_OK)
      return res_rc;
    res_rc = c_rest_response_html(res, "Failed to generate token");
    if (res_rc != C_REST_OK)
      return res_rc;
    return sign_rc;
  }

#if defined(_MSC_VER)
  sprintf_s(response_buf, sizeof(response_buf), "Your token is: %s", token);
#elif defined(__APPLE__)
  snprintf(response_buf, sizeof(response_buf), "Your token is: %s", token);
#else
  sprintf(response_buf, "Your token is: %s", token);
#endif
  C_REST_FREE(token);
  res_rc = c_rest_response_html(res, response_buf);
  if (res_rc != C_REST_OK)
    return res_rc;

  return C_REST_OK;
}

static void sig_handler(int sig) {
  (void)sig;
  exit(0);
}

int main(void) {
  struct c_rest_context *ctx = NULL;
  struct c_rest_router *router = NULL;
  struct c_rest_jwt_middleware_config jwt_config;
  const unsigned char secret[] = "my_super_secret_key";
  c_rest_error_t res;
  c_rest_error_t rc;

  printf("Initializing c-rest-framework...\n");
  signal(SIGTERM, sig_handler);
  signal(SIGINT, sig_handler);
  res = c_rest_init(C_REST_MODALITY_SYNC, &ctx);
  if (res != 0) {
    printf("Failed to initialize framework.\n");
    return 1;
  }

  res = c_rest_router_init(&router);
  if (res != 0) {
    printf("Failed to initialize router.\n");
    rc = c_rest_destroy(ctx);
    if (rc != C_REST_OK)
      return 1;
    return 1;
  }

  /* Init JWT middleware config */
  rc = c_rest_jwt_middleware_config_init(&jwt_config, secret,
                                         sizeof(secret) - 1, my_verify_payload);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }

  /* Set up routes */
  rc = c_rest_router_add(router, "GET", "/token", generate_token_handler,
                         (void *)secret);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }

  /* Add middleware to the protected route */
  rc = c_rest_router_use(router, "/protected", c_rest_jwt_middleware,
                         &jwt_config);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }
  rc = c_rest_router_add(router, "GET", "/protected", protected_route_handler,
                         NULL);
  if (rc != C_REST_OK) {
    if (c_rest_router_destroy(router) != C_REST_OK)
      return 1;
    if (c_rest_destroy(ctx) != C_REST_OK)
      return 1;
    return 1;
  }

  /* Attach router to context */
  ctx->router = router;

  printf("Server is ready (Simulated). In a real application, you would call "
         "c_rest_listen().\n");
  printf("Run the application and navigate to /token to get a token, then pass "
         "it to /protected as a Bearer token.\n");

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

#else

static void sig_handler(int sig) {
  (void)sig;
  exit(0);
}

int main(void) {

  printf("JWT Middleware is not enabled. Compile with "
         "-DC_REST_ENABLE_JWT_JSON_WEB_TOKENS_AUTHENTICATION_MIDDLEWARE=ON\n");
  return 0;
}

#endif
