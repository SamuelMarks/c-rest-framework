/**
 * @file c_rest_client_hooks.h
 * @brief HTTP client hooks.
 */
#ifndef C_REST_CLIENT_HOOKS_H
#define C_REST_CLIENT_HOOKS_H

/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_export.h"
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Hooks for HTTP client. */
struct c_rest_client_hooks {
  /** @brief Init hook */
  c_rest_error_t (*init)(struct HttpClient *client);
  /** @brief Request hook */
  c_rest_error_t (*request)(struct HttpTransportContext *ctx, const char *url,
                            const char *method,
                            const struct HttpHeader *headers,
                            size_t header_count, const char *body,
                            size_t body_len, struct HttpResponse *out_response);
  /** @brief Async request hook */
  c_rest_error_t (*request_async)(
      struct HttpTransportContext *ctx, const char *url, const char *method,
      const struct HttpHeader *headers, size_t header_count, const char *body,
      size_t body_len,
      c_rest_error_t (*callback)(struct HttpResponse *res, void *data),
      void *user_data);
  /** @brief Destroy hook */
  c_rest_error_t (*destroy)(struct HttpTransportContext *ctx);
};

/** @brief Set HTTP client hooks.
 * @param hooks Pointer to hooks.
 * @return C_REST_OK on success. */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_client_set_hooks(const struct c_rest_client_hooks *hooks);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_REST_CLIENT_HOOKS_H */
