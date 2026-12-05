/**
 * @file c_rest_middleware.h
 * @brief Header file for c_rest_middleware.h
 */
#ifndef C_REST_MIDDLEWARE_H
#define C_REST_MIDDLEWARE_H
/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_router.h"
#include "c_rest_export.h"
#include "c_rest_no_discard.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Built-in CORS Middleware
 *
 * @param req The request.
 * @param res The response.
 * @param user_data User data.
 * @return C_REST_OK to continue, C_REST_SHORT_CIRCUIT for 204 OPTIONS
 * preflight, or error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_cors_middleware(struct c_rest_request *req, struct c_rest_response *res,
                       void *user_data);

/**
 * @brief Built-in Logger Middleware
 *
 * Delegates formatted request log messages to a struct c_rest_logger pointer
 * passed via user_data, falling back to the connection's framework logger or
 * debug logger when user_data is NULL.
 *
 * @param req The request.
 * @param res The response.
 * @param user_data Optional pointer to struct c_rest_logger.
 * @return C_REST_OK on success, or error code if logger fails.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_logger_middleware(struct c_rest_request *req,
                         struct c_rest_response *res, void *user_data);

/**
 * @brief Built-in Static File Middleware
 * user_data should be a string representing the physical root path.
 *
 * @param req The request.
 * @param res The response.
 * @param user_data Pointer to the physical root path string.
 * @return C_REST_SHORT_CIRCUIT when a file or 403 traversal rejection is
 * served, C_REST_OK to pass through, or error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_static_middleware(struct c_rest_request *req,
                         struct c_rest_response *res, void *user_data);

/**
 * @brief Built-in HSTS (HTTP Strict Transport Security) Middleware
 *
 * @param req The request.
 * @param res The response.
 * @param user_data User data.
 * @return C_REST_OK to continue, or error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_hsts_middleware(struct c_rest_request *req, struct c_rest_response *res,
                       void *user_data);

/**
 * @brief Built-in HTTP-to-HTTPS redirect Middleware
 *
 * @param req The request.
 * @param res The response.
 * @param user_data User data.
 * @return C_REST_OK to continue, C_REST_SHORT_CIRCUIT on 301 redirect, or error
 * code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_https_redirect_middleware(struct c_rest_request *req,
                                 struct c_rest_response *res, void *user_data);

/**
 * @brief Authentication verifiers for middleware.
 */
struct c_rest_auth_verifier {
  /** @brief Verify a bearer token. Return C_REST_OK if valid. */
  c_rest_error_t (*verify_bearer)(const char *token, void **out_auth_context);
  /** @brief Verify basic auth credentials. Return C_REST_OK if valid. */
  c_rest_error_t (*verify_basic)(const char *username, const char *password,
                                 void **out_auth_context);
};

/**
 * @brief Universal Authentication Middleware.
 * Handles both Bearer and Basic authentication, safely injecting the verified
 * credential object into req->auth_context.
 * user_data should be a pointer to a struct c_rest_auth_verifier.
 * @param req The request.
 * @param res The response.
 * @param user_data Pointer to the struct c_rest_auth_verifier.
 * @return 0 to continue, non-zero to stop (e.g., sending 401).
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_auth_middleware(struct c_rest_request *req, struct c_rest_response *res,
                       void *user_data);

/**
 * @brief OAuth2 Bearer Token Middleware verification callback.
 * @param token The extracted bearer token.
 * @param out_auth_context Pointer to store the resolved user context.
 * @return 0 if token is valid, non-zero otherwise.
 */
typedef c_rest_error_t (*c_rest_oauth2_verify_fn)(const char *token,
                                                  void **out_auth_context);

/**
 * @brief Built-in OAuth2 Middleware.
 * user_data should be a pointer to a c_rest_oauth2_verify_fn.
 * @param req The request.
 * @param res The response.
 * @param user_data Pointer to the verification function.
 * @return 0 to continue, non-zero to stop (e.g., sending 401).
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_oauth2_middleware(struct c_rest_request *req,
                         struct c_rest_response *res, void *user_data);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_REST_MIDDLEWARE_H */
