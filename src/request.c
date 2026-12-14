/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_request.h"
#include "c_rest_str_utils.h"
#include "c_rest_base64.h"
#include "c_rest_testing_mocks.h"
#include "c_rest_log.h"
#include <parson.h>

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
/* clang-format on */

c_rest_error_t c_rest_request_get_header(struct c_rest_request *req,
                                         const char *key,
                                         const char **out_value) {
  struct c_rest_header *h;
  if (!req || !key || !out_value) {
    return C_REST_ERROR_GENERIC;
  }
  for (h = req->headers; h != NULL; h = h->next) {
    int cmp;
    c_rest_error_t rc;
    rc = c_rest_strcasecmp(h->key, key, &cmp);
    if (rc != C_REST_OK)
      return rc;
    if (cmp == 0) {
      *out_value = h->value;
      return C_REST_OK;
    }
  }
  *out_value = NULL;
  return C_REST_ERROR_GENERIC;
}

static void free_header_list(struct c_rest_header **head_ptr) {
  struct c_rest_header *h = *head_ptr;
  struct c_rest_header *next_h;
  while (h) {
    next_h = h->next;
    C_REST_FREE((void *)(h->key));
    C_REST_FREE((void *)(h->value));
    C_REST_FREE((void *)(h));
    h = next_h;
  }
  *head_ptr = NULL;
}

static NO_DISCARD c_rest_error_t
parse_cookies_if_needed(struct c_rest_request *req) {
  c_rest_error_t rc;
  const char *cookie_str;
  const char *p;
  struct c_rest_header *cp = NULL;
  int done = 0;

  if (req->cookies) {
    return C_REST_OK;
  }
  rc = c_rest_request_get_header(req, "Cookie", &cookie_str);
  if (rc != C_REST_OK) {
    return rc;
  }

  p = cookie_str;
  while (!done) {
    if (*p == '\0') {
      done = 1;
    } else {
      while (*p == ' ')
        p++; /* Skip leading spaces */
      if (*p == '\0') {
        done = 1;
      } else {
        const char *eq = strchr(p, '=');
        const char *semi = strchr(p, ';');
        size_t key_len, val_len;

        if (!semi) {
          semi = p + strlen(p);
        }

        if (!eq || eq > semi) {
          /* Invalid cookie format, skip to next */
          p = semi;
          if (*p == ';')
            p++;
        } else {
          key_len = (size_t)(eq - p);
          val_len = (size_t)(semi - eq - 1);

          if (C_REST_MALLOC(sizeof(struct c_rest_header), &cp) != 0) {
            rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
            cp = NULL;
            goto cookie_cleanup;
          }
          cp->key = NULL;
          cp->value = NULL;
          cp->next = NULL;

          if (C_REST_MALLOC(key_len + 1, &cp->key) != 0) {
            rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
            cp->key = NULL;
            goto cookie_cleanup;
          }
          if (C_REST_MALLOC(val_len + 1, &cp->value) != 0) {
            rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
            cp->value = NULL;
            goto cookie_cleanup;
          }

#if defined(_MSC_VER)
          /* CDD_SAFE_CRT */ memcpy_s(cp->key, key_len, p, key_len);
#else
          memcpy(cp->key, p, key_len);
#endif
          cp->key[key_len] = '\0';
#if defined(_MSC_VER)
          /* CDD_SAFE_CRT */ memcpy_s(cp->value, val_len, eq + 1, val_len);
#else
          memcpy(cp->value, eq + 1, val_len);
#endif
          cp->value[val_len] = '\0';

          cp->next = req->cookies;
          req->cookies = cp;
          cp = NULL;

          p = semi;
          if (*p == ';')
            p++;
        }
      }
    }
  }
  return C_REST_OK;

cookie_cleanup:
  if (cp) {
    C_REST_FREE((void *)(cp->key));
    C_REST_FREE((void *)(cp->value));
    C_REST_FREE((void *)(cp));
  }
  free_header_list(&req->cookies);
  return rc;
}

c_rest_error_t c_rest_request_get_cookie(struct c_rest_request *req,
                                         const char *key,
                                         const char **out_value) {
  struct c_rest_header *cp;
  c_rest_error_t rc;
  if (!req || !key || !out_value) {
    return C_REST_ERROR_GENERIC;
  }
  rc = parse_cookies_if_needed(req);
  if (rc != C_REST_OK)
    return rc;
  for (cp = req->cookies; cp != NULL; cp = cp->next) {
    if (strcmp(cp->key, key) == 0) {
      *out_value = cp->value;
      return C_REST_OK;
    }
  }
  return C_REST_ERROR_GENERIC;
}

static NO_DISCARD c_rest_error_t
parse_query_if_needed(struct c_rest_request *req) {
  const char *p;
  c_rest_error_t rc = C_REST_OK;
  struct c_rest_header *qp = NULL;
  if (!req->query || req->query_params) {
    return C_REST_OK; /* Already parsed or no query string */
  }

  p = req->query;
  while (*p) {
    const char *eq = strchr(p, '=');
    const char *amp = strchr(p, '&');
    size_t key_len, val_len;

    if (!amp) {
      amp = p + strlen(p);
    }

    if (C_REST_MALLOC(sizeof(struct c_rest_header), &qp) != 0) {
      rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
      qp = NULL;
      goto query_cleanup;
    }
    qp->key = NULL;
    qp->value = NULL;
    qp->next = NULL;

    if (eq && eq < amp) {
      key_len = (size_t)(eq - p);
      val_len = (size_t)(amp - eq - 1);

      if (C_REST_MALLOC(key_len + 1, &qp->key) != 0) {
        rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
        qp->key = NULL;
        goto query_cleanup;
      }
      rc = c_rest_url_decode(qp->key, p, key_len);
      if (rc != C_REST_OK) {
        goto query_cleanup;
      }

      if (C_REST_MALLOC(val_len + 1, &qp->value) != 0) {
        rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
        qp->value = NULL;
        goto query_cleanup;
      }
      rc = c_rest_url_decode(qp->value, eq + 1, val_len);
      if (rc != C_REST_OK) {
        goto query_cleanup;
      }
    } else {
      key_len = (size_t)(amp - p);
      if (C_REST_MALLOC(key_len + 1, &qp->key) != 0) {
        rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
        qp->key = NULL;
        goto query_cleanup;
      }
      rc = c_rest_url_decode(qp->key, p, key_len);
      if (rc != C_REST_OK) {
        goto query_cleanup;
      }
      if (C_REST_MALLOC(1, &qp->value) != 0) {
        rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
        qp->value = NULL;
        goto query_cleanup;
      }
      qp->value[0] = '\0';
    }

    qp->next = req->query_params;
    req->query_params = qp;
    qp = NULL;

    if (*amp == '\0') {
      break;
    }
    p = amp + 1;
  }
  return C_REST_OK;

query_cleanup:
  if (qp) {
    C_REST_FREE((void *)(qp->key));
    C_REST_FREE((void *)(qp->value));
    C_REST_FREE((void *)(qp));
  }
  free_header_list(&req->query_params);
  return rc;
}

c_rest_error_t c_rest_request_get_query(struct c_rest_request *req,
                                        const char *key,
                                        const char **out_value) {
  struct c_rest_header *qp;

  c_rest_error_t rc;
  if (!req || !key || !out_value) {
    return C_REST_ERROR_GENERIC;
  }

  rc = parse_query_if_needed(req);
  if (rc != C_REST_OK)
    return rc;

  for (qp = req->query_params; qp != NULL; qp = qp->next) {
    if (strcmp(qp->key, key) == 0) {
      *out_value = qp->value;
      return C_REST_OK;
    }
  }

  return C_REST_ERROR_GENERIC;
}

c_rest_error_t c_rest_request_parse_urlencoded(struct c_rest_request *req) {
  const char *p;
  c_rest_error_t rc = C_REST_OK;
  struct c_rest_header *qp = NULL;
  if (!req || req->form_params) {
    return C_REST_OK; /* Already parsed or no body */
  }

  if (!req->body || req->body_len == 0) {
    return C_REST_OK;
  }

  p = req->body;
  while (*p) {
    const char *eq = strchr(p, '=');
    const char *amp = strchr(p, '&');
    size_t key_len, val_len;

    if (!amp) {
      amp = p + strlen(p);
    }

    if (C_REST_MALLOC(sizeof(struct c_rest_header), &qp) != 0) {
      rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
      qp = NULL;
      goto form_cleanup;
    }
    qp->key = NULL;
    qp->value = NULL;
    qp->next = NULL;

    if (eq && eq < amp) {
      key_len = (size_t)(eq - p);
      val_len = (size_t)(amp - eq - 1);

      if (C_REST_MALLOC(key_len + 1, &qp->key) != 0) {
        rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
        qp->key = NULL;
        goto form_cleanup;
      }
      rc = c_rest_url_decode(qp->key, p, key_len);
      if (rc != C_REST_OK) {
        goto form_cleanup;
      }

      if (C_REST_MALLOC(val_len + 1, &qp->value) != 0) {
        rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
        qp->value = NULL;
        goto form_cleanup;
      }
      rc = c_rest_url_decode(qp->value, eq + 1, val_len);
      if (rc != C_REST_OK) {
        goto form_cleanup;
      }
    } else {
      key_len = (size_t)(amp - p);
      if (C_REST_MALLOC(key_len + 1, &qp->key) != 0) {
        rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
        qp->key = NULL;
        goto form_cleanup;
      }
      rc = c_rest_url_decode(qp->key, p, key_len);
      if (rc != C_REST_OK) {
        goto form_cleanup;
      }
      if (C_REST_MALLOC(1, &qp->value) != 0) {
        rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
        qp->value = NULL;
        goto form_cleanup;
      }
      qp->value[0] = '\0';
    }

    qp->next = req->form_params;
    req->form_params = qp;
    qp = NULL;

    if (*amp == '\0') {
      break;
    }
    p = amp + 1;
  }
  return C_REST_OK;

form_cleanup:
  if (qp) {
    C_REST_FREE((void *)(qp->key));
    C_REST_FREE((void *)(qp->value));
    C_REST_FREE((void *)(qp));
  }
  free_header_list(&req->form_params);
  return rc;
}

c_rest_error_t c_rest_request_get_form_param(struct c_rest_request *req,
                                             const char *key,
                                             const char **out_value) {
  c_rest_error_t rc;
  struct c_rest_header *qp;

  if (!req || !key || !out_value) {
    return C_REST_ERROR_GENERIC;
  }

  rc = c_rest_request_parse_urlencoded(req);
  if (rc != C_REST_OK)
    return rc;

  for (qp = req->form_params; qp != NULL; qp = qp->next) {
    if (strcmp(qp->key, key) == 0) {
      *out_value = qp->value;
      return C_REST_OK;
    }
  }

  return C_REST_ERROR_GENERIC;
}

c_rest_error_t c_rest_request_read_body(struct c_rest_request *req, char **body,
                                        size_t *body_len) {
  if (!req || !body || !body_len) {
    return C_REST_ERROR_GENERIC;
  }
  *body = req->body;
  *body_len = req->body_len;
  return C_REST_OK;
}

c_rest_error_t c_rest_request_accepts_encoding(struct c_rest_request *req,
                                               const char *encoding) {
  c_rest_error_t rc;
  const char *accept_enc;
  if (!req || !encoding) {
    return C_REST_OK;
  }
  rc = c_rest_request_get_header(req, "Accept-Encoding", &accept_enc);
  if (rc != C_REST_OK) {
    return rc;
  }
  /* Simple substring search */
  if (strstr(accept_enc, encoding) != NULL) {
    return C_REST_ERROR_GENERIC;
  }
  return C_REST_OK;
}

c_rest_error_t c_rest_request_parse_json(struct c_rest_request *req,
                                         void **json_obj) {
  if (!req || !json_obj) {
    return C_REST_ERROR_GENERIC;
  }
  *json_obj = NULL;
  if (!req->body || req->body_len == 0) {
    return C_REST_ERROR_GENERIC;
  }

  *json_obj = (void *)json_parse_string(req->body);
  if (!*json_obj) {
    return C_REST_ERROR_GENERIC;
  }

  return C_REST_OK;
}

c_rest_error_t c_rest_request_cleanup(struct c_rest_request *req) {
  if (!req) {
    return C_REST_ERROR_GENERIC;
  }

  free_header_list(&req->headers);
  free_header_list(&req->query_params);
  free_header_list(&req->form_params);
  free_header_list(&req->cookies);

  {
    struct c_rest_path_var *pv = req->path_vars;
    struct c_rest_path_var *next_pv;
    while (pv) {
      next_pv = pv->next;
      C_REST_FREE((void *)(pv->name));
      C_REST_FREE((void *)(pv->value));
      C_REST_FREE((void *)(pv));
      pv = next_pv;
    }
    req->path_vars = NULL;
  }

  if (req->body) {
    C_REST_FREE((void *)(req->body));
    req->body = NULL;
    req->body_len = 0;
  }
#ifdef C_REST_TESTING_MALLOC_HOOK
  return crf_seam_req_cleanup_hook();
#else
  return C_REST_OK;
#endif
}

c_rest_error_t c_rest_request_get_auth_bearer(struct c_rest_request *req,
                                              char **out_token) {
  c_rest_error_t rc;
  const char *auth_val;
  if (!req || !out_token)
    return C_REST_ERROR_GENERIC;

  *out_token = NULL;

  rc = c_rest_request_get_header(req, "Authorization", &auth_val);
  if (rc != C_REST_OK) {
    return rc;
  }

  if (strncmp(auth_val, "Bearer ", 7) != 0) {
    return C_REST_ERROR_GENERIC;
  }

  if (C_REST_MALLOC(strlen(auth_val + 7) + 1, out_token) != 0) {
    *out_token = NULL;
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

#if defined(_MSC_VER)
  strcpy_s(*out_token, strlen(auth_val + 7) + 1, auth_val + 7);
#else
  strcpy(*out_token, auth_val + 7);
#endif

  return C_REST_OK;
}

c_rest_error_t c_rest_request_get_auth_basic(struct c_rest_request *req,
                                             char **out_username,
                                             char **out_password) {
  c_rest_error_t rc;
  const char *auth_val;
  char *decoded = NULL;
  size_t decoded_len;
  char *colon;
  size_t auth_len;

  if (!req || !out_username || !out_password)
    return C_REST_ERROR_GENERIC;

  *out_username = NULL;
  *out_password = NULL;

  rc = c_rest_request_get_header(req, "Authorization", &auth_val);
  if (rc != C_REST_OK) {
    return rc;
  }

  if (strncmp(auth_val, "Basic ", 6) != 0) {
    return C_REST_ERROR_GENERIC;
  }

  auth_val += 6;
  auth_len = strlen(auth_val);

  rc = c_rest_base64_decode(auth_val, auth_len, NULL, &decoded_len);
  if (rc != C_REST_OK) {
    return rc;
  }

  if (C_REST_MALLOC(decoded_len + 1, &decoded) != 0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

  rc = c_rest_base64_decode(auth_val, auth_len, (unsigned char *)decoded,
                            &decoded_len);
  if (rc != C_REST_OK) {
    goto basic_cleanup;
  }
  decoded[decoded_len] = '\0';

  colon = strchr(decoded, ':');
  if (!colon) {
    rc = C_REST_ERROR_GENERIC;
    goto basic_cleanup;
  }

  *colon = '\0';
  if (C_REST_MALLOC(strlen(decoded) + 1, out_username) != 0) {
    *out_username = NULL;
    rc = C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
    goto basic_cleanup;
  }
#if defined(_MSC_VER)
  strcpy_s(*out_username, strlen(decoded) + 1, decoded);
#else
  strcpy(*out_username, decoded);
#endif

  if (C_REST_MALLOC(strlen(colon + 1) + 1, out_password) != 0) {
    *out_password = NULL;
    rc = C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
    goto basic_cleanup;
  }
#if defined(_MSC_VER)
  strcpy_s(*out_password, strlen(colon + 1) + 1, colon + 1);
#else
  strcpy(*out_password, colon + 1);
#endif

  C_REST_FREE((void *)(decoded));
  return C_REST_OK;

basic_cleanup:
  C_REST_FREE((void *)(decoded));
  C_REST_FREE((void *)(*out_username));
  *out_username = NULL;
  return rc;
}
