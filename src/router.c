/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_request.h"
#include "c_rest_response.h"
#include "c_rest_router.h"
#include "c_rest_openapi.h"
#include "c_rest_websocket.h"
#include "c_rest_testing_mocks.h"
#include "c_rest_log.h"
#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
#include "c_rest_sse.h"
#endif
#ifdef C_REST_FRAMEWORK_ENABLE_GRAPHQL
#include "c_rest_graphql.h"
#endif
#ifdef C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING
#include "c_rest_template.h"
#endif

#include <stdlib.h>
#include <string.h>
/* clang-format on */

#ifdef C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING
static NO_DISCARD c_rest_error_t c_rest_template_handler(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data);
#endif

static NO_DISCARD c_rest_error_t c_rest_ws_upgrade_handler(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data);

#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
static NO_DISCARD c_rest_error_t c_rest_sse_handler_wrapper(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data);
#endif

struct c_rest_route_handler {
  char *method;
  c_rest_handler_fn handler;
  void *user_data;
  struct c_rest_route_handler *next;
};

struct c_rest_route_node {
  char *segment;
  int is_var;
  int is_wildcard;
  char *var_name;

  struct c_rest_route_node *parent;
  struct c_rest_route_node *children;
  struct c_rest_route_node *next;

  struct c_rest_route_handler *handlers;
};

struct c_rest_middleware_chain {
  char *path_prefix;
  c_rest_middleware_fn middleware;
  void *user_data;
  struct c_rest_middleware_chain *next;
};

struct c_rest_router {
  struct c_rest_route_node *root;
  struct c_rest_middleware_chain *middlewares;
  struct c_rest_middleware_chain *post_middlewares;
  struct c_rest_openapi_spec *openapi_spec;
};

static NO_DISCARD c_rest_error_t create_node(
    const char *segment, size_t len, struct c_rest_route_node **out_node) {
  struct c_rest_route_node *node = NULL;

  if (C_REST_MALLOC(sizeof(struct c_rest_route_node), &node) != C_REST_OK)
    return C_REST_ERROR_GENERIC;

  node->segment = NULL;
  if (C_REST_MALLOC(len + 1, &node->segment) != C_REST_OK) {
    C_REST_FREE((void *)(node));
    return C_REST_ERROR_GENERIC;
  }
#if defined(_MSC_VER)
  /* CDD_SAFE_CRT */ memcpy_s(node->segment, len, segment, len);
#else
  memcpy(node->segment, segment, len);
#endif
  node->segment[len] = '\0';

  node->is_var = 0;
  node->is_wildcard = 0;
  node->var_name = NULL;

  if (len > 0 && node->segment[0] == ':') {
    node->is_var = 1;
    if (C_REST_MALLOC(len, &node->var_name) != C_REST_OK) {
      C_REST_FREE((void *)(node->segment));
      C_REST_FREE((void *)(node));
      return C_REST_ERROR_OOM;
    }
#if defined(_MSC_VER)
    strcpy_s(node->var_name, len, node->segment + 1);
#else
    strcpy(node->var_name, node->segment + 1);
#endif
  } else if (len > 0 && node->segment[0] == '*') {
    node->is_wildcard = 1;
  }

  node->parent = NULL;
  node->children = NULL;
  node->next = NULL;
  node->handlers = NULL;

  *out_node = node;
  return C_REST_OK;
}

static void free_node(struct c_rest_route_node *node) {
  struct c_rest_route_handler *h;
  if (!node)
    return;

  C_REST_FREE((void *)(node->segment));
  if (node->var_name) {
    C_REST_FREE((void *)(node->var_name));
  }

  h = node->handlers;
  while (h) {
    struct c_rest_route_handler *next_h = h->next;
    C_REST_FREE((void *)(h->method));
#ifdef C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING
    if (h->handler == c_rest_template_handler) {
      C_REST_FREE(h->user_data);
    }
#endif
    if (h->handler == c_rest_ws_upgrade_handler) {
      C_REST_FREE(h->user_data);
    }
#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
    if (h->handler == c_rest_sse_handler_wrapper) {
      C_REST_FREE(h->user_data);
    }
#endif
    C_REST_FREE((void *)(h));
    h = next_h;
  }

  if (node->children) {
    free_node(node->children);
  }
  if (node->next) {
    free_node(node->next);
  }
  C_REST_FREE((void *)(node));
}
c_rest_error_t c_rest_router_init(c_rest_router **out_router) {
  struct c_rest_router *router = NULL;
  c_rest_error_t rc;

  if (!out_router)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(struct c_rest_router), &router) != C_REST_OK)
    return C_REST_ERROR_GENERIC;

  rc = create_node("", 0, &router->root);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(router));
    return rc;
  }
  router->middlewares = NULL;
  router->post_middlewares = NULL;
  router->openapi_spec = NULL;
  rc = c_rest_openapi_spec_init(&router->openapi_spec);
  if (rc != C_REST_OK) {
    free_node(router->root);
    C_REST_FREE((void *)(router));
    return rc;
  }

  *out_router = router;
  return C_REST_OK;
}

c_rest_error_t c_rest_router_destroy(c_rest_router *router) {
  struct c_rest_middleware_chain *m;
  c_rest_error_t rc;

  if (!router)
    return C_REST_ERROR_GENERIC;

  free_node(router->root);

  m = router->middlewares;
  while (m) {
    struct c_rest_middleware_chain *next_m = m->next;
    if (m->path_prefix)
      C_REST_FREE((void *)(m->path_prefix));
    C_REST_FREE((void *)(m));
    m = next_m;
  }

  m = router->post_middlewares;
  while (m) {
    struct c_rest_middleware_chain *next_m = m->next;
    if (m->path_prefix)
      C_REST_FREE((void *)(m->path_prefix));
    C_REST_FREE((void *)(m));
    m = next_m;
  }

  rc = C_REST_OK;
  if (router->openapi_spec) {
    rc = c_rest_openapi_spec_destroy(router->openapi_spec);
    if (rc != C_REST_OK)
      goto router_destroy_free;
  }

router_destroy_free:
  C_REST_FREE((void *)(router));
  return rc;
}

/**
 * @brief Find an existing child trie node or create and prepend a new one.
 * @param parent Parent trie node.
 * @param segment Path segment text (not necessarily NUL-terminated).
 * @param len Length of @p segment in bytes.
 * @param out_child Receives the matching or newly created child node.
 * @param out_created Receives 1 if a new child node was allocated, 0 otherwise.
 * @return C_REST_OK on success, or error code on allocation failure.
 */
static NO_DISCARD c_rest_error_t find_or_add_child(
    struct c_rest_route_node *parent, const char *segment, size_t len,
    struct c_rest_route_node **out_child, int *out_created) {
  struct c_rest_route_node *child;
  struct c_rest_route_node *new_node;
  c_rest_error_t rc;

  *out_created = 0;
  child = parent->children;

  while (child) {
    if (strlen(child->segment) == len &&
        strncmp(child->segment, segment, len) == 0) {
      *out_child = child;
      return C_REST_OK;
    }
    child = child->next;
  }

  rc = create_node(segment, len, &new_node);
  if (rc != C_REST_OK)
    return rc;

  new_node->next = parent->children;
  parent->children = new_node;
  new_node->parent = parent;

  *out_child = new_node;
  *out_created = 1;
  return C_REST_OK;
}

/**
 * @brief Roll back a freshly added route handler (and any newly created trie
 * nodes) when post-registration OpenAPI metadata insertion fails.
 * @param added_node Target route node whose head handler was just prepended.
 * @param first_new_node Highest newly created ancestor trie node, or NULL.
 */
static void rolled_back_route_free(struct c_rest_route_node *added_node,
                                   struct c_rest_route_node *first_new_node) {
  struct c_rest_route_handler *h = added_node->handlers;
  added_node->handlers = h->next;
  C_REST_FREE((void *)(h->method));
#ifdef C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING
  if (h->handler == c_rest_template_handler) {
    C_REST_FREE(h->user_data);
    h->user_data = NULL;
  }
#endif
  if (h->handler == c_rest_ws_upgrade_handler) {
    C_REST_FREE(h->user_data);
    h->user_data = NULL;
  }
#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
  if (h->handler == c_rest_sse_handler_wrapper) {
    C_REST_FREE(h->user_data);
    h->user_data = NULL;
  }
#endif
  C_REST_FREE((void *)(h));
  if (first_new_node) {
    first_new_node->parent->children = first_new_node->next;
    first_new_node->next = NULL;
    free_node(first_new_node);
  }
}

/**
 * @brief Internal route insertion helper tracking newly created trie nodes for
 * atomic rollback on error.
 * @param router Router instance.
 * @param method HTTP method string.
 * @param path Route path pattern.
 * @param handler Route handler callback.
 * @param user_data Handler user context.
 * @param out_node Receives the target trie node where the handler was attached.
 * @param out_first_new Receives the highest newly created trie node, or NULL.
 * @return C_REST_OK on success, or error code on invalid args / OOM.
 */
static NO_DISCARD c_rest_error_t
router_add_internal(c_rest_router *router, const char *method, const char *path,
                    c_rest_handler_fn handler, void *user_data,
                    struct c_rest_route_node **out_node,
                    struct c_rest_route_node **out_first_new) {
  const char *p;
  struct c_rest_route_node *curr;
  struct c_rest_route_node *first_new = NULL;
  struct c_rest_route_handler *h = NULL;
  c_rest_error_t rc = C_REST_OK;

  if (!router || !method || !path || !handler)
    return C_REST_ERROR_GENERIC;

  curr = router->root;
  p = path;

  if (*p == '/')
    p++;

  while (*p) {
    const char *next_slash = strchr(p, '/');
    size_t len;
    struct c_rest_route_node *child;
    int created = 0;

    if (next_slash) {
      len = (size_t)(next_slash - p);
    } else {
      len = strlen(p);
    }

    if (len > 0) {
      rc = find_or_add_child(curr, p, len, &child, &created);
      if (rc != C_REST_OK)
        goto router_add_cleanup;
      if (created && !first_new) {
        first_new = child;
      }
      curr = child;
    }

    if (next_slash) {
      p = next_slash + 1;
    } else {
      break;
    }
  }

  if (C_REST_MALLOC(sizeof(struct c_rest_route_handler), &h) != C_REST_OK) {
    h = NULL;
    rc = C_REST_ERROR_GENERIC;
    goto router_add_cleanup;
  }

  h->method = NULL;
  if (C_REST_MALLOC(strlen(method) + 1, &h->method) != C_REST_OK) {
    rc = C_REST_ERROR_GENERIC;
    goto router_add_cleanup;
  }
#if defined(_MSC_VER)
  strcpy_s(h->method, strlen(method) + 1, method);
#else
  strcpy(h->method, method);
#endif
  h->handler = handler;
  h->user_data = user_data;

  h->next = curr->handlers;
  curr->handlers = h;

  *out_node = curr;
  *out_first_new = first_new;
  return C_REST_OK;

router_add_cleanup:
  if (h) {
    C_REST_FREE((void *)(h));
  }
  if (first_new) {
    first_new->parent->children = first_new->next;
    first_new->next = NULL;
    free_node(first_new);
  }
  return rc;
}

c_rest_error_t c_rest_router_add(c_rest_router *router, const char *method,
                                 const char *path, c_rest_handler_fn handler,
                                 void *user_data) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  return router_add_internal(router, method, path, handler, user_data,
                             &added_node, &first_new);
}

c_rest_error_t
c_rest_router_add_openapi(c_rest_router *router, const char *method,
                          const char *path, c_rest_handler_fn handler,
                          void *user_data,
                          const struct c_rest_openapi_operation *op_meta) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  c_rest_error_t res = router_add_internal(router, method, path, handler,
                                           user_data, &added_node, &first_new);
  if (res != C_REST_OK)
    return res;
  if (op_meta) {
    res = c_rest_openapi_spec_add_path(router->openapi_spec, path, method,
                                       op_meta);
    if (res != C_REST_OK) {
      rolled_back_route_free(added_node, first_new);
      return res;
    }
  }
  return C_REST_OK;
}

struct c_rest_ws_route_data {
  c_rest_websocket_on_message_fn on_message;
  c_rest_websocket_on_close_fn on_close;
  void *user_data;
};

static NO_DISCARD c_rest_error_t c_rest_ws_upgrade_handler(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data) {
  (void)user_data; /* Used later by connection logic to call on_message */
  return c_rest_websocket_upgrade(req, res);
}

/**
 * @brief Internal WebSocket route insertion helper returning rollback pointers.
 * @param router Router instance.
 * @param path Route path pattern.
 * @param on_message WebSocket message callback.
 * @param on_close WebSocket close callback.
 * @param user_data Callback user context.
 * @param out_node Receives the target trie node where the handler was attached.
 * @param out_first_new Receives the highest newly created trie node, or NULL.
 * @return C_REST_OK on success, or error code on invalid args / OOM.
 */
static NO_DISCARD c_rest_error_t router_add_websocket_internal(
    c_rest_router *router, const char *path,
    c_rest_websocket_on_message_fn on_message,
    c_rest_websocket_on_close_fn on_close, void *user_data,
    struct c_rest_route_node **out_node,
    struct c_rest_route_node **out_first_new) {
  struct c_rest_ws_route_data *ws_data = NULL;
  c_rest_error_t rc;

  if (!router || !path)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(struct c_rest_ws_route_data), &ws_data) != C_REST_OK)
    return C_REST_ERROR_GENERIC;

  ws_data->on_message = on_message;
  ws_data->on_close = on_close;
  ws_data->user_data = user_data;

  rc = router_add_internal(router, "GET", path, c_rest_ws_upgrade_handler,
                           ws_data, out_node, out_first_new);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(ws_data));
    return rc;
  }
  return C_REST_OK;
}

c_rest_error_t
c_rest_router_add_websocket(c_rest_router *router, const char *path,
                            c_rest_websocket_on_message_fn on_message,
                            c_rest_websocket_on_close_fn on_close,
                            void *user_data) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  return router_add_websocket_internal(router, path, on_message, on_close,
                                       user_data, &added_node, &first_new);
}

c_rest_error_t c_rest_router_add_websocket_openapi(
    c_rest_router *router, const char *path,
    c_rest_websocket_on_message_fn on_message,
    c_rest_websocket_on_close_fn on_close, void *user_data,
    const struct c_rest_openapi_operation *op_meta) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  c_rest_error_t res = router_add_websocket_internal(
      router, path, on_message, on_close, user_data, &added_node, &first_new);
  if (res != C_REST_OK)
    return res;
  if (op_meta) {
    res = c_rest_openapi_spec_add_path(router->openapi_spec, path, "GET",
                                       op_meta);
    if (res != C_REST_OK) {
      rolled_back_route_free(added_node, first_new);
      return res;
    }
  }
  return C_REST_OK;
}

#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
struct c_rest_sse_route_data {
  c_rest_handler_fn handler;
  void *user_data;
};

static NO_DISCARD c_rest_error_t c_rest_sse_handler_wrapper(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data) {
  struct c_rest_sse_route_data *sse_data =
      (struct c_rest_sse_route_data *)user_data;
  c_rest_error_t rc;

  rc = c_rest_sse_init_response(res);
  if (rc != C_REST_OK)
    return rc;

  if (sse_data->handler) {
    return sse_data->handler(req, res, sse_data->user_data);
  }

  return C_REST_OK;
}

/**
 * @brief Internal SSE route insertion helper returning rollback pointers.
 * @param router Router instance.
 * @param path Route path pattern.
 * @param handler SSE stream handler callback.
 * @param user_data Callback user context.
 * @param out_node Receives the target trie node where the handler was attached.
 * @param out_first_new Receives the highest newly created trie node, or NULL.
 * @return C_REST_OK on success, or error code on invalid args / OOM.
 */
static NO_DISCARD c_rest_error_t router_add_sse_internal(
    c_rest_router *router, const char *path, c_rest_handler_fn handler,
    void *user_data, struct c_rest_route_node **out_node,
    struct c_rest_route_node **out_first_new) {
  struct c_rest_sse_route_data *sse_data = NULL;
  c_rest_error_t rc;

  if (!router || !path)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(struct c_rest_sse_route_data), &sse_data) !=
      C_REST_OK)
    return C_REST_ERROR_GENERIC;

  sse_data->handler = handler;
  sse_data->user_data = user_data;

  rc = router_add_internal(router, "GET", path, c_rest_sse_handler_wrapper,
                           sse_data, out_node, out_first_new);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(sse_data));
    return rc;
  }
  return C_REST_OK;
}

c_rest_error_t c_rest_router_add_sse(c_rest_router *router, const char *path,
                                     c_rest_handler_fn handler,
                                     void *user_data) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  return router_add_sse_internal(router, path, handler, user_data, &added_node,
                                 &first_new);
}

c_rest_error_t
c_rest_router_add_sse_openapi(c_rest_router *router, const char *path,
                              c_rest_handler_fn handler, void *user_data,
                              const struct c_rest_openapi_operation *op_meta) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  c_rest_error_t res = router_add_sse_internal(router, path, handler, user_data,
                                               &added_node, &first_new);
  if (res != C_REST_OK)
    return res;
  if (op_meta) {
    res = c_rest_openapi_spec_add_path(router->openapi_spec, path, "GET",
                                       op_meta);
    if (res != C_REST_OK) {
      rolled_back_route_free(added_node, first_new);
      return res;
    }
  }
  return C_REST_OK;
}
#endif

#ifdef C_REST_FRAMEWORK_ENABLE_GRAPHQL

static NO_DISCARD c_rest_error_t c_rest_graphql_handler(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data) {
  struct c_rest_graphql_schema *schema =
      (struct c_rest_graphql_schema *)user_data;
  struct c_rest_graphql_node *doc = NULL;
  char *json = NULL;
  size_t len = 0;
  c_rest_error_t ret;

  if (!req->body) {
    ret = c_rest_response_set_status(res, 400);
    if (ret != C_REST_OK)
      return ret;
    return C_REST_OK;
  }

  ret = c_rest_graphql_parse((const char *)req->body, req->body_len, &doc);
  if (ret != C_REST_OK) {
    c_rest_error_t s_rc = c_rest_response_set_status(res, 400);
    if (s_rc != C_REST_OK)
      return s_rc;
    goto graphql_bad_request;
  }

  ret = c_rest_graphql_resolve(doc, schema, &json, &len);
  if (ret != C_REST_OK) {
    c_rest_error_t f_rc = c_rest_graphql_node_free(doc);
    if (f_rc != C_REST_OK)
      return f_rc;
    return ret;
  }
  {
    c_rest_error_t f_rc = c_rest_graphql_node_free(doc);
    if (f_rc != C_REST_OK) {
      C_REST_FREE((void *)(json));
      return f_rc;
    }
  }

  ret = c_rest_response_set_status(res, 200);
  if (ret != C_REST_OK) {
    C_REST_FREE((void *)(json));
    return ret;
  }
  ret = c_rest_response_json(res, json);
  if (ret != C_REST_OK) {
    goto graphql_free_json;
  }
graphql_free_json:
  C_REST_FREE((void *)(json));
  return ret;

graphql_bad_request:
  return C_REST_OK;
}

c_rest_error_t c_rest_router_add_graphql(c_rest_router *router,
                                         const char *path,
                                         struct c_rest_graphql_schema *schema) {
  if (!schema)
    return C_REST_ERROR_GENERIC;

  return c_rest_router_add(router, "POST", path, c_rest_graphql_handler,
                           schema);
}

c_rest_error_t c_rest_router_add_graphql_openapi(
    c_rest_router *router, const char *path,
    struct c_rest_graphql_schema *schema,
    const struct c_rest_openapi_operation *op_meta) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  c_rest_error_t res;
  if (!schema)
    return C_REST_ERROR_GENERIC;
  res = router_add_internal(router, "POST", path, c_rest_graphql_handler,
                            schema, &added_node, &first_new);
  if (res != C_REST_OK)
    return res;
  if (op_meta) {
    res = c_rest_openapi_spec_add_path(router->openapi_spec, path, "POST",
                                       op_meta);
    if (res != C_REST_OK) {
      rolled_back_route_free(added_node, first_new);
      return res;
    }
  }
  return C_REST_OK;
}
#endif

#ifdef C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING

struct c_rest_template_route_data {
  const struct c_rest_template_context *ctx;
  c_rest_template_data_fn data_provider;
  void *user_data;
};

static NO_DISCARD c_rest_error_t c_rest_template_handler(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data) {
  struct c_rest_template_route_data *route_data =
      (struct c_rest_template_route_data *)user_data;
  const char **keys = NULL;
  const char **values = NULL;
  size_t count = 0;
  c_rest_error_t rc;

  rc = route_data->data_provider(req, &keys, &values, &count,
                                 route_data->user_data);
  if (rc != C_REST_OK) {
    c_rest_error_t s_rc = c_rest_response_set_status(res, 500);
    if (s_rc != C_REST_OK)
      return s_rc;
    return rc;
  }

  rc = c_rest_response_template(res, route_data->ctx, keys, values, count);
  if (rc != C_REST_OK) {
    c_rest_error_t s_rc = c_rest_response_set_status(res, 500);
    if (s_rc != C_REST_OK)
      return s_rc;
    return rc;
  }

  return c_rest_response_set_status(res, 200);
}

/**
 * @brief Internal HTML template route insertion helper returning rollback
 * pointers.
 * @param router Router instance.
 * @param method HTTP method string.
 * @param path Route path pattern.
 * @param ctx Template context.
 * @param data_provider Callback supplying template key/value arrays.
 * @param user_data Callback user context.
 * @param out_node Receives the target trie node where the handler was attached.
 * @param out_first_new Receives the highest newly created trie node, or NULL.
 * @return C_REST_OK on success, or error code on invalid args / OOM.
 */
static NO_DISCARD c_rest_error_t router_add_template_internal(
    c_rest_router *router, const char *method, const char *path,
    const struct c_rest_template_context *ctx,
    c_rest_template_data_fn data_provider, void *user_data,
    struct c_rest_route_node **out_node,
    struct c_rest_route_node **out_first_new) {
  struct c_rest_template_route_data *route_data = NULL;
  c_rest_error_t rc;

  if (!router || !path || !ctx || !data_provider) {
    return C_REST_ERROR_GENERIC;
  }

  if (C_REST_MALLOC(sizeof(struct c_rest_template_route_data), &route_data) !=
      C_REST_OK) {
    return C_REST_ERROR_GENERIC;
  }

  route_data->ctx = ctx;
  route_data->data_provider = data_provider;
  route_data->user_data = user_data;

  rc = router_add_internal(router, method, path, c_rest_template_handler,
                           route_data, out_node, out_first_new);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(route_data));
    return rc;
  }
  return C_REST_OK;
}

c_rest_error_t c_rest_router_add_template(
    c_rest_router *router, const char *method, const char *path,
    const struct c_rest_template_context *ctx,
    c_rest_template_data_fn data_provider, void *user_data) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  return router_add_template_internal(router, method, path, ctx, data_provider,
                                      user_data, &added_node, &first_new);
}

c_rest_error_t c_rest_router_add_template_openapi(
    c_rest_router *router, const char *method, const char *path,
    const struct c_rest_template_context *ctx,
    c_rest_template_data_fn data_provider, void *user_data,
    const struct c_rest_openapi_operation *op_meta) {
  struct c_rest_route_node *added_node = NULL;
  struct c_rest_route_node *first_new = NULL;
  c_rest_error_t res =
      router_add_template_internal(router, method, path, ctx, data_provider,
                                   user_data, &added_node, &first_new);
  if (res != C_REST_OK)
    return res;
  if (op_meta) {
    res = c_rest_openapi_spec_add_path(router->openapi_spec, path, method,
                                       op_meta);
    if (res != C_REST_OK) {
      rolled_back_route_free(added_node, first_new);
      return res;
    }
  }
  return C_REST_OK;
}
#endif

c_rest_error_t
c_rest_router_get_openapi_spec(c_rest_router *router,
                               struct c_rest_openapi_spec **out_spec) {
#ifdef C_REST_TESTING_MALLOC_HOOK
  c_rest_error_t seam_rc = crf_seam_router_openapi_hook();
  if (seam_rc != C_REST_OK)
    return seam_rc;
#endif
  if (!router || !out_spec)
    return C_REST_ERROR_GENERIC;
  *out_spec = router->openapi_spec;
  return C_REST_OK;
}

c_rest_error_t c_rest_router_use(c_rest_router *router, const char *path_prefix,
                                 c_rest_middleware_fn middleware,
                                 void *user_data) {
  struct c_rest_middleware_chain *m = NULL;
  struct c_rest_middleware_chain *tail;

  if (!router || !middleware)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(struct c_rest_middleware_chain), &m) != C_REST_OK)
    return C_REST_ERROR_GENERIC;

  if (path_prefix) {
    m->path_prefix = NULL;
    if (C_REST_MALLOC(strlen(path_prefix) + 1, &m->path_prefix) != C_REST_OK) {
      C_REST_FREE((void *)(m));
      return C_REST_ERROR_GENERIC;
    }
#if defined(_MSC_VER)
    strcpy_s(m->path_prefix, strlen(path_prefix) + 1, path_prefix);
#else
    strcpy(m->path_prefix, path_prefix);
#endif
  } else {
    m->path_prefix = NULL;
  }

  m->middleware = middleware;
  m->user_data = user_data;
  m->next = NULL;

  if (!router->middlewares) {
    router->middlewares = m;
  } else {
    tail = router->middlewares;
    while (tail->next) {
      tail = tail->next;
    }
    tail->next = m;
  }

  return C_REST_OK;
}

c_rest_error_t c_rest_router_use_post(c_rest_router *router,
                                      const char *path_prefix,
                                      c_rest_middleware_fn middleware,
                                      void *user_data) {
  struct c_rest_middleware_chain *m = NULL;
  struct c_rest_middleware_chain *tail;

  if (!router || !middleware)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(struct c_rest_middleware_chain), &m) != C_REST_OK)
    return C_REST_ERROR_GENERIC;

  if (path_prefix) {
    m->path_prefix = NULL;
    if (C_REST_MALLOC(strlen(path_prefix) + 1, &m->path_prefix) != C_REST_OK) {
      C_REST_FREE((void *)(m));
      return C_REST_ERROR_GENERIC;
    }
#if defined(_MSC_VER)
    strcpy_s(m->path_prefix, strlen(path_prefix) + 1, path_prefix);
#else
    strcpy(m->path_prefix, path_prefix);
#endif
  } else {
    m->path_prefix = NULL;
  }

  m->middleware = middleware;
  m->user_data = user_data;
  m->next = NULL;

  if (!router->post_middlewares) {
    router->post_middlewares = m;
  } else {
    tail = router->post_middlewares;
    while (tail->next) {
      tail = tail->next;
    }
    tail->next = m;
  }

  return C_REST_OK;
}

static void free_path_vars_until(struct c_rest_path_var **head_ptr,
                                 struct c_rest_path_var *stop_at) {
  struct c_rest_path_var *pv = *head_ptr;
  while (pv != stop_at) {
    struct c_rest_path_var *next_pv = pv->next;
    C_REST_FREE((void *)(pv->name));
    C_REST_FREE((void *)(pv->value));
    C_REST_FREE((void *)(pv));
    pv = next_pv;
  }
  *head_ptr = stop_at;
}

static NO_DISCARD c_rest_error_t
match_route(struct c_rest_route_node *node, const char *path,
            struct c_rest_request *req, struct c_rest_route_node **out_node) {
  const char *next_slash;
  size_t len;
  struct c_rest_route_node *child;
  struct c_rest_route_node *matched = NULL;
  c_rest_error_t res;

  while (*path == '/')
    path++;

  if (*path == '\0') {
    *out_node = node;
    return C_REST_OK;
  }

  next_slash = strchr(path, '/');
  if (next_slash) {
    len = (size_t)(next_slash - path);
  } else {
    len = strlen(path);
  }

  child = node->children;
  while (child) {
    if (child->is_wildcard) {
      *out_node = child;
      return C_REST_OK;
    }

    if (child->is_var || (strlen(child->segment) == len &&
                          strncmp(child->segment, path, len) == 0)) {
      struct c_rest_path_var *saved_vars = req->path_vars;
      res = match_route(child, next_slash ? next_slash + 1 : "", req, &matched);
      if (res != C_REST_OK) {
        if (res == C_REST_ERROR_OOM) {
          *out_node = NULL;
          return res;
        }
        goto next_child;
      }
      if (child->is_var) {
        struct c_rest_path_var *var = NULL;
        if (C_REST_MALLOC(sizeof(struct c_rest_path_var), &var) != C_REST_OK) {
          var = NULL;
          goto match_var_oom;
        }
        var->name = NULL;
        var->value = NULL;
        var->next = NULL;

        if (C_REST_MALLOC(strlen(child->var_name) + 1, &var->name) !=
            C_REST_OK) {
          var->name = NULL;
          goto match_var_oom;
        }
#if defined(_MSC_VER)
        strcpy_s(var->name, strlen(child->var_name) + 1, child->var_name);
#else
        strcpy(var->name, child->var_name);
#endif

        if (C_REST_MALLOC(len + 1, &var->value) != C_REST_OK) {
          var->value = NULL;
          goto match_var_oom;
        }
#if defined(_MSC_VER)
        /* CDD_SAFE_CRT */ memcpy_s(var->value, len, path, len);
#else
        memcpy(var->value, path, len);
#endif
        var->value[len] = '\0';

        var->next = req->path_vars;
        req->path_vars = var;
        *out_node = matched;
        return C_REST_OK;

      match_var_oom:
        if (var) {
          C_REST_FREE((void *)(var->name));
          C_REST_FREE((void *)(var->value));
          C_REST_FREE((void *)(var));
        }
        free_path_vars_until(&req->path_vars, saved_vars);
        *out_node = NULL;
        return C_REST_ERROR_OOM;
      }
      *out_node = matched;
      return C_REST_OK;
    }
  next_child:
    child = child->next;
  }

  *out_node = NULL;
  res = C_REST_ERROR_GENERIC;
  return res;
}

c_rest_error_t c_rest_router_dispatch(c_rest_router *router,
                                      struct c_rest_request *req,
                                      struct c_rest_response *res) {
  struct c_rest_middleware_chain *m;
  struct c_rest_route_node *matched_node = NULL;
  struct c_rest_route_handler *h;
  c_rest_error_t middleware_res;
  c_rest_error_t match_res;

  if (!router || !req || !res)
    return C_REST_ERROR_GENERIC;

  free_path_vars_until(&req->path_vars, NULL);

  /* 1. Execute middleware chain */
  m = router->middlewares;
  while (m) {
    if (!m->path_prefix ||
        strncmp(req->path, m->path_prefix, strlen(m->path_prefix)) == 0) {
      middleware_res = m->middleware(req, res, m->user_data);
      if (middleware_res != C_REST_OK) {
        if (middleware_res == C_REST_SHORT_CIRCUIT) {
          goto dispatch_post_middlewares;
        }
        /* Middleware failed */
        return middleware_res;
      }
    }
    m = m->next;
  }

  /* 2. Resolve Route */
  match_res = match_route(router->root, req->path, req, &matched_node);
  if (match_res != C_REST_OK) {
    /* 404 Not Found */
    c_rest_error_t status_rc = c_rest_response_set_status(res, 404);
    if (status_rc != C_REST_OK)
      return status_rc;
    goto dispatch_not_found;
  }

  /* 3. Check Method */
  h = matched_node->handlers;
  while (h) {
    if (strcmp(h->method, req->method) == 0) {
      match_res = h->handler(req, res, h->user_data);
      if (match_res != C_REST_OK && match_res != C_REST_SHORT_CIRCUIT)
        return match_res;
      break;
    }
    h = h->next;
  }

  if (!h) {
    /* 405 Method Not Allowed */
    res->status_code = 405;
  }

dispatch_post_middlewares:
  /* 4. Execute post-middleware chain */
  m = router->post_middlewares;
  while (m) {
    if (!m->path_prefix ||
        strncmp(req->path, m->path_prefix, strlen(m->path_prefix)) == 0) {
      middleware_res = m->middleware(req, res, m->user_data);
      if (middleware_res != C_REST_OK) {
        if (middleware_res == C_REST_SHORT_CIRCUIT)
          break;
        return middleware_res;
      }
    }
    m = m->next;
  }

dispatch_not_found:
  return C_REST_OK;
}
