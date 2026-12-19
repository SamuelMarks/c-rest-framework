/* clang-format off */
#include <string.h>
#include "test_protos.h"
#include "crf_oom_test.h"
#include "c_rest_base64.h"
#include "c_rest_endian.h"
#include "c_rest_hashmap.h"
#include "c_rest_list.h"
#include "c_rest_modality.h"
#include "c_rest_multipart.h"
#include "c_rest_openapi.h"
#include "c_rest_parser.h"
#include "c_rest_pool.h"
#include "c_rest_request.h"
#include "c_rest_response.h"
#include "c_rest_router.h"
#include "c_rest_sse.h"
#include "c_rest_str_utils.h"
#include "c_rest_string.h"
#include "c_rest_template.h"
#include "c_rest_websocket.h"
#ifdef C_REST_FRAMEWORK_ENABLE_GRAPHQL
#include "c_rest_graphql.h"
#endif
/* clang-format on */

/**
 * @brief Convert c_rest_error_t values to human-readable enum names for
 * ASSERT_ENUM_EQ diagnostics.
 */
ENUM_STR_CB(c_rest_error_enum_str, value) {
  switch ((c_rest_error_t)value) {
  case C_REST_ERROR_INTERNAL:
    return "C_REST_ERROR_INTERNAL";
  case C_REST_OK:
    return "C_REST_OK";
  case C_REST_ERROR_GENERIC:
    return "C_REST_ERROR_GENERIC";
  case C_REST_ERROR_OOM:
    return "C_REST_ERROR_OOM";
  case C_REST_ERROR_INVALID_ARG:
    return "C_REST_ERROR_INVALID_ARG";
  case C_REST_ERROR_NOT_FOUND:
    return "C_REST_ERROR_NOT_FOUND";
  case C_REST_ERROR_IO:
    return "C_REST_ERROR_IO";
  case C_REST_ERROR_NETWORK:
    return "C_REST_ERROR_NETWORK";
  case C_REST_ERROR_TIMEOUT:
    return "C_REST_ERROR_TIMEOUT";
  case C_REST_ERROR_UNAUTHORIZED:
    return "C_REST_ERROR_UNAUTHORIZED";
  case C_REST_ERROR_NOT_SUPPORTED:
    return "C_REST_ERROR_NOT_SUPPORTED";
  case C_REST_ERROR_PARSE:
    return "C_REST_ERROR_PARSE";
  case C_REST_ERROR_TLS:
    return "C_REST_ERROR_TLS";
  case C_REST_ERROR_DB:
    return "C_REST_ERROR_DB";
  case C_REST_SHORT_CIRCUIT:
    return "C_REST_SHORT_CIRCUIT";
  default:
    return "C_REST_ERROR_UNKNOWN";
  }
}

#ifdef C_REST_TESTING_MALLOC_HOOK
/**
 * @brief Translate a c_rest_error_t failure during an OOM sweep into the
 * expected greatest_err_t outcome.
 * @param rc Framework error code returned by operation under test.
 * @return GREATEST_ERR_SUCCESS on C_REST_OK, GREATEST_ERR_OUT_OF_MEMORY when an
 * OOM fault was injected, or GREATEST_ERR_FAILURE otherwise.
 */
NO_DISCARD static greatest_err_t crf_map_sweep_err(c_rest_error_t rc) {
  if (rc == C_REST_OK) {
    return GREATEST_ERR_SUCCESS;
  }
  if (rc == C_REST_ERROR_OOM || greatest_info.oom.injected_failures > 0UL) {
    return GREATEST_ERR_OUT_OF_MEMORY;
  }
  return GREATEST_ERR_FAILURE;
}

/**
 * @brief Free an allocated item stored in c_rest_list or c_rest_hashmap.
 * @param ptr Heap block allocated via C_REST_MALLOC.
 * @return C_REST_OK.
 */
NO_DISCARD static c_rest_error_t crf_oom_item_free(void *ptr) {
  C_REST_FREE(ptr);
  return C_REST_OK;
}

/**
 * @brief Exhaustive OOM sweep target for c_rest_string lifecycle and growth.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_string_target(void *udata) {
  c_rest_string str;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t d_rc = C_REST_OK;
  (void)udata;
  memset(&str, 0, sizeof(str));

  rc = c_rest_string_init(&str, 4U);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  rc = c_rest_string_append_cstr(&str, "HTTP/1.1 200 OK\r\n");
  if (rc == C_REST_OK) {
    rc = c_rest_string_append(&str, "Content-Type: application/json\r\n\r\n",
                              34U);
  }
  if (rc == C_REST_OK) {
    rc =
        c_rest_string_append_cstr(&str, "{\"status\":\"healthy\",\"ok\":true}");
  }
  d_rc = c_rest_string_destroy(&str);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}

/**
 * @brief Exhaustive OOM sweep target for c_rest_list push, pop, and destroy.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_list_target(void *udata) {
  c_rest_list list;
  int i = 0;
  void *popped = NULL;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t d_rc = C_REST_OK;
  (void)udata;
  memset(&list, 0, sizeof(list));

  rc = c_rest_list_init(&list);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  for (i = 0; i < 4; i++) {
    int *item = NULL;
    rc = C_REST_MALLOC(sizeof(int), &item);
    if (rc != C_REST_OK) {
      break;
    }
    *item = i + 10;
    rc = c_rest_list_push_back(&list, item);
    if (rc != C_REST_OK) {
      C_REST_FREE(item);
      break;
    }
  }
  if (rc == C_REST_OK) {
    rc = c_rest_list_pop_front(&list, &popped);
    if (rc == C_REST_OK && popped != NULL) {
      C_REST_FREE(popped);
    }
  }
  d_rc = c_rest_list_destroy(&list, crf_oom_item_free);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}

/**
 * @brief Exhaustive OOM sweep target for c_rest_hashmap insert, update, get,
 * remove, and destroy.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_hashmap_target(void *udata) {
  c_rest_hashmap map;
  static const char *const keys[4] = {"host", "accept", "x-request-id",
                                      "content-type"};
  int i = 0;
  void *found = NULL;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t d_rc = C_REST_OK;
  (void)udata;
  memset(&map, 0, sizeof(map));

  rc = c_rest_hashmap_init(&map, 4U);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  for (i = 0; i < 4; i++) {
    char *val = NULL;
    rc = c_rest_internal_strdup(keys[i], &val);
    if (rc != C_REST_OK) {
      break;
    }
    rc = c_rest_hashmap_put(&map, keys[i], val);
    if (rc != C_REST_OK) {
      C_REST_FREE(val);
      break;
    }
  }
  if (rc == C_REST_OK) {
    rc = c_rest_hashmap_get(&map, "accept", &found);
  }
  if (rc == C_REST_OK && found != NULL) {
    C_REST_FREE(found);
    rc = c_rest_hashmap_remove(&map, "accept");
  }
  d_rc = c_rest_hashmap_destroy(&map, crf_oom_item_free);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}

/**
 * @brief Exhaustive OOM sweep target for c_rest_pool block allocation and
 * recycling.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_pool_target(void *udata) {
  c_rest_pool pool;
  void *b1 = NULL;
  void *b2 = NULL;
  void *b3 = NULL;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t f_rc = C_REST_OK;
  c_rest_error_t d_rc = C_REST_OK;
  (void)udata;
  memset(&pool, 0, sizeof(pool));

  rc = c_rest_pool_init(&pool, 32U);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  rc = c_rest_pool_allocate(&pool, &b1);
  if (rc == C_REST_OK) {
    rc = c_rest_pool_allocate(&pool, &b2);
  }
  if (rc == C_REST_OK) {
    rc = c_rest_pool_free(&pool, b1);
    b1 = NULL;
  }
  if (rc == C_REST_OK) {
    rc = c_rest_pool_allocate(&pool, &b3);
  }
  if (b1 != NULL) {
    f_rc = c_rest_pool_free(&pool, b1);
    if (f_rc != C_REST_OK) {
      return GREATEST_ERR_FAILURE;
    }
  }
  if (b2 != NULL) {
    f_rc = c_rest_pool_free(&pool, b2);
    if (f_rc != C_REST_OK) {
      return GREATEST_ERR_FAILURE;
    }
  }
  if (b3 != NULL) {
    f_rc = c_rest_pool_free(&pool, b3);
    if (f_rc != C_REST_OK) {
      return GREATEST_ERR_FAILURE;
    }
  }
  d_rc = c_rest_pool_destroy(&pool);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}

/**
 * @brief Route handler used during router/response OOM sweeps.
 * @param req Incoming HTTP request.
 * @param res Outgoing HTTP response.
 * @param user_data Optional closure pointer.
 * @return C_REST_OK on success, or percolated error code.
 */
NO_DISCARD static c_rest_error_t
oom_sweep_route_handler(struct c_rest_request *req, struct c_rest_response *res,
                        void *user_data) {
  c_rest_error_t rc = C_REST_OK;
  (void)req;
  (void)user_data;
  rc = c_rest_response_set_header(res, "X-Framework", "c-rest-framework");
  if (rc != C_REST_OK) {
    return rc;
  }
  rc = c_rest_response_set_cookie(res, "sid", "abc123",
                                  "HttpOnly; SameSite=Lax");
  if (rc != C_REST_OK) {
    return rc;
  }
  return c_rest_response_json(res, "{\"ok\":true}");
}

/**
 * @brief Pre/post middleware used during router OOM sweeps.
 * @param req Incoming HTTP request.
 * @param res Outgoing HTTP response.
 * @param user_data Header name string to attach.
 * @return C_REST_OK on success, or percolated error code.
 */
NO_DISCARD static c_rest_error_t
oom_sweep_middleware(struct c_rest_request *req, struct c_rest_response *res,
                     void *user_data) {
  const char *hdr = user_data != NULL ? (const char *)user_data : "X-MW";
  (void)req;
  return c_rest_response_set_header(res, hdr, "1");
}

/**
 * @brief Exhaustive OOM sweep target for c_rest_router registration, dispatch,
 * and HTTP response serialization.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_router_dispatch_target(void *udata) {
  c_rest_router *router = NULL;
  struct c_rest_request req;
  struct c_rest_response res;
  char *wire = NULL;
  size_t wire_len = 0U;
  static char method_get[] = "GET";
  static char path_val[] = "/api/v1/users/42/items/7";
  static char mw_pre[] = "X-Pre";
  static char mw_post[] = "X-Post";
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t c_rc = C_REST_OK;
  (void)udata;

  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));
  req.method = method_get;
  req.path = path_val;

  rc = c_rest_router_init(&router);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  rc = c_rest_router_use(router, "/api", oom_sweep_middleware, mw_pre);
  if (rc == C_REST_OK) {
    rc = c_rest_router_use_post(router, "/api", oom_sweep_middleware, mw_post);
  }
  if (rc == C_REST_OK) {
    rc = c_rest_router_add(router, "GET", "/api/v1/users/:uid/items/:iid",
                           oom_sweep_route_handler, NULL);
  }
  if (rc == C_REST_OK) {
    rc = c_rest_router_dispatch(router, &req, &res);
  }
  if (rc == C_REST_OK) {
    rc = c_rest_response_serialize(&res, &wire, &wire_len);
  }
  if (wire != NULL) {
    C_REST_FREE(wire);
  }
  c_rc = c_rest_request_cleanup(&req);
  if (c_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  c_rc = c_rest_response_cleanup(&res);
  if (c_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  c_rc = c_rest_router_destroy(router);
  if (c_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}

/**
 * @brief Exhaustive OOM sweep target for c_rest_init and c_rest_destroy.
 * @param udata Pointer to enum c_rest_modality_type.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_modality_init_target(void *udata) {
  struct c_rest_context *ctx = NULL;
  enum c_rest_modality_type mod =
      udata != NULL ? *(const enum c_rest_modality_type *)udata
                    : C_REST_MODALITY_SYNC;
  c_rest_error_t rc = c_rest_init(mod, &ctx);
  c_rest_error_t d_rc = C_REST_OK;
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  d_rc = c_rest_destroy(ctx);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return GREATEST_ERR_SUCCESS;
}

#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
/**
 * @brief Exhaustive OOM sweep target for SSE event cloning and serialization.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_sse_target(void *udata) {
  struct c_rest_sse_context *ctx = NULL;
  struct c_rest_sse_event src_ev;
  struct c_rest_sse_event cloned_ev;
  char *buf = NULL;
  size_t len = 0U;
  static char id_s[] = "evt-99";
  static char name_s[] = "update";
  static char data_s[] = "line1\nline2";
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t d_rc = C_REST_OK;
  (void)udata;

  memset(&src_ev, 0, sizeof(src_ev));
  memset(&cloned_ev, 0, sizeof(cloned_ev));
  src_ev.id = id_s;
  src_ev.event = name_s;
  src_ev.data = data_s;
  src_ev.retry = 2500;

  rc = c_rest_sse_context_init(&ctx);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  rc = c_rest_sse_event_clone(&src_ev, &cloned_ev);
  if (rc == C_REST_OK) {
    rc = c_rest_sse_serialize(&cloned_ev, &buf, &len);
  }
  if (buf != NULL) {
    C_REST_FREE(buf);
  }
  d_rc = c_rest_sse_event_destroy(&cloned_ev);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  d_rc = c_rest_sse_context_destroy(ctx);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}
#endif /* C_REST_ENABLE_SERVER_SENT_EVENTS_SSE */

#ifdef C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING
/**
 * @brief Exhaustive OOM sweep target for server-side HTML template rendering.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_template_target(void *udata) {
  struct c_rest_template_context tpl;
  const char *keys[2];
  const char *vals[2];
  char *rendered = NULL;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t d_rc = C_REST_OK;
  (void)udata;

  memset(&tpl, 0, sizeof(tpl));
  keys[0] = "title";
  keys[1] = "body";
  vals[0] = "c-rest-framework OOM Sweep";
  vals[1] = "Strict ANSI C89 template expansion with buffer growth";

  rc = c_rest_template_init(&tpl, "<h1>{{title}}</h1><p>{{body}}</p>");
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  rc = c_rest_template_render(&tpl, keys, vals, 2U, &rendered);
  if (rendered != NULL) {
    C_REST_FREE(rendered);
  }
  d_rc = c_rest_template_destroy(&tpl);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}
#endif /* C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING */

#ifdef C_REST_ENABLE_FULL_MULTIPART_FORM_STREAMING
/**
 * @brief Exhaustive OOM sweep target for multipart form parser lifecycle.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_multipart_target(void *udata) {
  c_rest_multipart_parser *mp = NULL;
  c_rest_multipart_parser *clone_mp = NULL;
  struct c_rest_multipart_callbacks cbs;
  static const char body[] =
      "--BOUND\r\nContent-Disposition: form-data; name=\"f\"\r\n\r\nabc\r\n"
      "--BOUND--\r\n";
  size_t parsed = 0U;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t d_rc = C_REST_OK;
  (void)udata;

  memset(&cbs, 0, sizeof(cbs));
  rc = c_rest_multipart_parser_init(&mp, "BOUND", &cbs, NULL);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  rc = c_rest_multipart_parser_clone(mp, &clone_mp);
  if (rc == C_REST_OK) {
    rc = c_rest_multipart_parser_execute(mp, body, strlen(body), &parsed);
  }
  if (clone_mp != NULL) {
    d_rc = c_rest_multipart_parser_destroy(clone_mp);
    if (d_rc != C_REST_OK) {
      return GREATEST_ERR_FAILURE;
    }
  }
  d_rc = c_rest_multipart_parser_destroy(mp);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}
#endif /* C_REST_ENABLE_FULL_MULTIPART_FORM_STREAMING */

#if !defined(CDD_DOS) && defined(C_REST_FRAMEWORK_ENABLE_GRAPHQL)
/**
 * @brief Resolver callback used during GraphQL OOM sweeps.
 * @param field_name Field being resolved.
 * @param out_json Output allocated JSON value string.
 * @param out_len Output string length.
 * @param user_data Optional closure pointer.
 * @return C_REST_OK on success, or C_REST_ERROR_OOM on allocation failure.
 */
NO_DISCARD static c_rest_error_t oom_graphql_resolver(const char *field_name,
                                                      char **out_json,
                                                      size_t *out_len,
                                                      void *user_data) {
  char *dup = NULL;
  c_rest_error_t rc = C_REST_OK;
  (void)field_name;
  (void)user_data;
  rc = c_rest_internal_strdup("{\"id\":1,\"name\":\"Ada\"}", &dup);
  if (rc != C_REST_OK) {
    return rc;
  }
  *out_json = dup;
  *out_len = strlen(dup);
  return C_REST_OK;
}

/**
 * @brief Exhaustive OOM sweep target for GraphQL AST parsing and resolution.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_graphql_target(void *udata) {
  static const char query[] = "query GetUser { profile: user { id name } }";
  struct c_rest_graphql_node *doc = NULL;
  struct c_rest_graphql_schema *schema = NULL;
  char *json_out = NULL;
  size_t json_len = 0U;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t f_rc = C_REST_OK;
  (void)udata;

  rc = c_rest_graphql_parse(query, strlen(query), &doc);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  rc = c_rest_graphql_schema_init(&schema);
  if (rc == C_REST_OK) {
    rc = c_rest_graphql_schema_add_resolver(schema, "user",
                                            oom_graphql_resolver, NULL);
  }
  if (rc == C_REST_OK) {
    rc = c_rest_graphql_resolve(doc, schema, &json_out, &json_len);
  }
  if (json_out != NULL) {
    C_REST_FREE(json_out);
  }
  if (schema != NULL) {
    f_rc = c_rest_graphql_schema_free(schema);
    if (f_rc != C_REST_OK) {
      return GREATEST_ERR_FAILURE;
    }
  }
  f_rc = c_rest_graphql_node_free(doc);
  if (f_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}
#endif /* !CDD_DOS && C_REST_FRAMEWORK_ENABLE_GRAPHQL */

#ifndef CDD_DOS
/**
 * @brief Exhaustive OOM sweep target for OpenAPI 3.2 spec serialization.
 * @param udata Unused closure pointer.
 * @return GREATEST_ERR_SUCCESS or GREATEST_ERR_OUT_OF_MEMORY.
 */
NO_DISCARD static greatest_err_t sweep_openapi_target(void *udata) {
  c_rest_router *router = NULL;
  struct c_rest_openapi_spec *spec = NULL;
  struct c_rest_openapi_operation op_meta;
  char *json_spec = NULL;
  c_rest_error_t rc = C_REST_OK;
  c_rest_error_t d_rc = C_REST_OK;
  (void)udata;

  memset(&op_meta, 0, sizeof(op_meta));
  op_meta.summary = "Get user item";
  op_meta.operation_id = "getUserItem";

  rc = c_rest_router_init(&router);
  if (rc != C_REST_OK) {
    return crf_map_sweep_err(rc);
  }
  rc = c_rest_router_add_openapi(router, "GET", "/users/{id}",
                                 oom_sweep_route_handler, NULL, &op_meta);
  if (rc == C_REST_OK) {
    rc = c_rest_router_get_openapi_spec(router, &spec);
  }
  if (rc == C_REST_OK && spec != NULL) {
    rc = c_rest_openapi_spec_add_component_schema(
        spec, "User",
        "{\"type\":\"object\",\"properties\":{\"id\":{\"type\":"
        "\"string\"}}}");
  }
  if (rc == C_REST_OK && spec != NULL) {
    rc = c_rest_openapi_spec_to_json(spec, &json_spec);
  }
  if (json_spec != NULL) {
    C_REST_FREE(json_spec);
  }
  d_rc = c_rest_router_destroy(router);
  if (d_rc != C_REST_OK) {
    return GREATEST_ERR_FAILURE;
  }
  return crf_map_sweep_err(rc);
}
#endif /* !CDD_DOS */

TEST test_greatest_oom_sweeps(void) {
  static enum c_rest_modality_type sync_mod = C_REST_MODALITY_SYNC;
  static enum c_rest_modality_type async_mod = C_REST_MODALITY_ASYNC;

  DEFER(crf_oom_bridge_detach, NULL);
  TRY(crf_oom_bridge_attach());

  /* Sticky (1) and single-shot (0) OOM sweeps across core data structures */
  ASSERT_OOM_SWEEP(sweep_string_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_string_target, NULL, 0);
  ASSERT_OOM_SWEEP(sweep_list_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_list_target, NULL, 0);
  ASSERT_OOM_SWEEP(sweep_hashmap_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_hashmap_target, NULL, 0);
  ASSERT_OOM_SWEEP(sweep_pool_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_pool_target, NULL, 0);

  /* Router, request/response lifecycle, and modality initialization sweeps */
  ASSERT_OOM_SWEEP(sweep_router_dispatch_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_router_dispatch_target, NULL, 0);
  ASSERT_OOM_SWEEP(sweep_modality_init_target, &sync_mod, 1);
  ASSERT_OOM_SWEEP(sweep_modality_init_target, &async_mod, 0);

#ifdef C_REST_ENABLE_SERVER_SENT_EVENTS_SSE
  ASSERT_OOM_SWEEP(sweep_sse_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_sse_target, NULL, 0);
#endif
#ifdef C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING
  ASSERT_OOM_SWEEP(sweep_template_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_template_target, NULL, 0);
#endif
#ifdef C_REST_ENABLE_FULL_MULTIPART_FORM_STREAMING
  ASSERT_OOM_SWEEP(sweep_multipart_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_multipart_target, NULL, 0);
#endif
#if !defined(CDD_DOS) && defined(C_REST_FRAMEWORK_ENABLE_GRAPHQL)
  ASSERT_OOM_SWEEP(sweep_graphql_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_graphql_target, NULL, 0);
#endif
#ifndef CDD_DOS
  ASSERT_OOM_SWEEP(sweep_openapi_target, NULL, 1);
  ASSERT_OOM_SWEEP(sweep_openapi_target, NULL, 0);
#endif

  OOM_RESET();
  PASS();
}

TEST test_greatest_oom_budgets_and_zero_allocs(void) {
  c_rest_string str;
  c_rest_pool pool;
  void *b1 = NULL;
  void *b2 = NULL;
  void *defer_buf = NULL;
  void *tracked_p = NULL;
  char b64_buf[32];
  size_t b64_len = sizeof(b64_buf);
  unsigned long net_val = 0UL;
  unsigned char ws_payload[4];
  unsigned char ws_mask[4];
  unsigned long total_allocs = 0UL;
  unsigned long total_frees = 0UL;
  size_t live_bytes = 0U;
  size_t peak_bytes = 0U;
  greatest_allocator_t vtable_alloc;
  void *vt_mem = NULL;
  c_rest_error_t crf_rc = C_REST_OK;
  greatest_err_t rc = GREATEST_ERR_SUCCESS;

  memset(&str, 0, sizeof(str));
  memset(&pool, 0, sizeof(pool));
  memset(&vtable_alloc, 0, sizeof(vtable_alloc));
  ws_payload[0] = 0x11U;
  ws_payload[1] = 0x22U;
  ws_payload[2] = 0x33U;
  ws_payload[3] = 0x44U;
  ws_mask[0] = 0xAAU;
  ws_mask[1] = 0xBBU;
  ws_mask[2] = 0xCCU;
  ws_mask[3] = 0xDDU;

  defer_buf = GREATEST_MALLOC(16U);
  ASSERT_NOT_NULL(defer_buf);
  DEFER_FREE(defer_buf);

  DEFER(crf_oom_bridge_detach, NULL);
  OOM_RESET();
  TRY(crf_oom_bridge_attach());

  /* 1. Verify zero heap allocations on stack-only codec/endian/WS helpers */
  ASSERT_ZERO_ALLOCS({
    crf_rc = c_rest_base64_encode((const unsigned char *)"ping", 4U, b64_buf,
                                  &b64_len);
    ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
    crf_rc = c_rest_htonl(0x12345678UL, &net_val);
    ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
    crf_rc = c_rest_websocket_unmask_payload(ws_payload, 4U, ws_mask);
    ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  });

  /* 2. Verify max allocation count and peak heap ceiling on c_rest_pool */
  ASSERT_MAX_ALLOCS(2UL, {
    ASSERT_MAX_PEAK_BYTES(256U, {
      crf_rc = c_rest_pool_init(&pool, 32U);
      ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
      crf_rc = c_rest_pool_allocate(&pool, &b1);
      ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
      crf_rc = c_rest_pool_free(&pool, b1);
      ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
      /* Re-allocating from free list must perform 0 additional heap allocs */
      crf_rc = c_rest_pool_allocate(&pool, &b2);
      ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
      ASSERT_EQ_PTR(b1, b2);
      crf_rc = c_rest_pool_free(&pool, b2);
      ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
      crf_rc = c_rest_pool_destroy(&pool);
      ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
    });
  });
  ASSERT_NO_LEAKS();

  /* 3. Verify 1-line OOM_ALLOC / OOM_REALLOC / OOM_FREE & OOM_SET_MAX_SINGLE */
  OOM_RESET();
  OOM_ALLOC(8U, &tracked_p);
  ASSERT_NOT_NULL(tracked_p);
  OOM_REALLOC(tracked_p, 12U, &tracked_p);
  ASSERT_NOT_NULL(tracked_p);
  OOM_FREE(tracked_p);
  ASSERT_NO_LEAKS();

  OOM_RESET();
  OOM_SET_MAX_SINGLE(16U);
  {
    char *too_long = NULL;
    crf_rc = c_rest_internal_strdup("allocation larger than sixteen bytes",
                                    &too_long);
    ASSERT_ENUM_EQ(C_REST_ERROR_OOM, crf_rc, c_rest_error_enum_str);
    ASSERT_NULL(too_long);
  }
  crf_rc = c_rest_string_init(&str, 64U);
  ASSERT_ENUM_EQ(C_REST_ERROR_GENERIC, crf_rc, c_rest_error_enum_str);
  ASSERT_NO_LEAKS();

  /* 4. Verify OOM_SET_BUDGET live heap ceiling during growth */
  OOM_RESET();
  OOM_SET_BUDGET(24U);
  crf_rc = c_rest_string_init(&str, 8U);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc = c_rest_string_append_cstr(
      &str, "payload exceeding twenty-four byte budget");
  ASSERT_ENUM_EQ(C_REST_ERROR_GENERIC, crf_rc, c_rest_error_enum_str);
  crf_rc = c_rest_string_destroy(&str);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  ASSERT_NO_LEAKS();

  /* 5. Verify OOM_FAIL_EVERY periodic fault cadence & vtable API */
  OOM_RESET();
  OOM_GET_ALLOCATOR(&vtable_alloc);
  OOM_FAIL_EVERY(2UL);
  rc = vtable_alloc.alloc_fn(12U, vtable_alloc.udata, &vt_mem);
  ASSERT_OK(rc);
  ASSERT_NOT_NULL(vt_mem);
  {
    void *vt_second = NULL;
    rc = vtable_alloc.alloc_fn(12U, vtable_alloc.udata, &vt_second);
    ASSERT_EQ(GREATEST_ERR_OUT_OF_MEMORY, rc);
    ASSERT_NULL(vt_second);
  }
  rc = vtable_alloc.free_fn(vt_mem, vtable_alloc.udata);
  ASSERT_OK(rc);
  rc = greatest_oom_get_stats(&total_allocs, &total_frees, &live_bytes,
                              &peak_bytes);
  ASSERT_OK(rc);
  EXPECT_EQ_ULONG(2UL, total_allocs);
  EXPECT_EQ_ULONG(1UL, total_frees);
  EXPECT_EQ_SIZE(0U, live_bytes);
  EXPECT_EQ_SIZE(12U, peak_bytes);
  ASSERT_NO_LEAKS();
  EMIT_DART_INT("OomTestPeakBytes", (greatest_i64_t)peak_bytes);

  OOM_RESET();
  PASS();
}
#endif /* C_REST_TESTING_MALLOC_HOOK */

/** @brief Capture buffer for chunked HTTP wire parser stream test. */
struct crf_wire_capture {
  char method[16];
  char url[64];
  char last_hdr_key[32];
  char last_hdr_val[32];
  char body[64];
  size_t body_len;
  int completed;
};

/**
 * @brief Parser method callback recording into crf_wire_capture.
 * @param ctx Active parser context.
 * @param method Non-NUL method slice.
 * @param len Byte length of method slice.
 * @return C_REST_OK.
 */
NO_DISCARD static c_rest_error_t
wire_on_method(c_rest_parser_context *ctx, const char *method, size_t len) {
  struct crf_wire_capture *cap = (struct crf_wire_capture *)ctx->user_data;
  size_t n = len < sizeof(cap->method) - 1U ? len : sizeof(cap->method) - 1U;
  if (greatest_memcpy(cap->method, sizeof(cap->method), method, n) !=
      GREATEST_ERR_SUCCESS) {
    return C_REST_ERROR_GENERIC;
  }
  cap->method[n] = '\0';
  return C_REST_OK;
}

/**
 * @brief Parser URL callback recording into crf_wire_capture.
 * @param ctx Active parser context.
 * @param url Non-NUL URL slice.
 * @param len Byte length of URL slice.
 * @return C_REST_OK.
 */
NO_DISCARD static c_rest_error_t wire_on_url(c_rest_parser_context *ctx,
                                             const char *url, size_t len) {
  struct crf_wire_capture *cap = (struct crf_wire_capture *)ctx->user_data;
  size_t n = len < sizeof(cap->url) - 1U ? len : sizeof(cap->url) - 1U;
  if (greatest_memcpy(cap->url, sizeof(cap->url), url, n) !=
      GREATEST_ERR_SUCCESS) {
    return C_REST_ERROR_GENERIC;
  }
  cap->url[n] = '\0';
  return C_REST_OK;
}

/**
 * @brief Parser header callback recording into crf_wire_capture.
 * @param ctx Active parser context.
 * @param key Header name slice.
 * @param key_len Header name byte length.
 * @param value Header value slice.
 * @param value_len Header value byte length.
 * @return C_REST_OK.
 */
NO_DISCARD static c_rest_error_t wire_on_header(c_rest_parser_context *ctx,
                                                const char *key, size_t key_len,
                                                const char *value,
                                                size_t value_len) {
  struct crf_wire_capture *cap = (struct crf_wire_capture *)ctx->user_data;
  size_t kn = key_len < sizeof(cap->last_hdr_key) - 1U
                  ? key_len
                  : sizeof(cap->last_hdr_key) - 1U;
  size_t vn = value_len < sizeof(cap->last_hdr_val) - 1U
                  ? value_len
                  : sizeof(cap->last_hdr_val) - 1U;
  if (greatest_memcpy(cap->last_hdr_key, sizeof(cap->last_hdr_key), key, kn) !=
          GREATEST_ERR_SUCCESS ||
      greatest_memcpy(cap->last_hdr_val, sizeof(cap->last_hdr_val), value,
                      vn) != GREATEST_ERR_SUCCESS) {
    return C_REST_ERROR_GENERIC;
  }
  cap->last_hdr_key[kn] = '\0';
  cap->last_hdr_val[vn] = '\0';
  return C_REST_OK;
}

/**
 * @brief Parser body callback appending into crf_wire_capture.
 * @param ctx Active parser context.
 * @param data Body chunk slice.
 * @param len Body chunk length.
 * @return C_REST_OK.
 */
NO_DISCARD static c_rest_error_t wire_on_body(c_rest_parser_context *ctx,
                                              const char *data, size_t len) {
  struct crf_wire_capture *cap = (struct crf_wire_capture *)ctx->user_data;
  size_t avail = sizeof(cap->body) - 1U - cap->body_len;
  size_t n = len < avail ? len : avail;
  if (n > 0U) {
    if (greatest_memcpy(&cap->body[cap->body_len], avail + 1U, data, n) !=
        GREATEST_ERR_SUCCESS) {
      return C_REST_ERROR_GENERIC;
    }
    cap->body_len += n;
    cap->body[cap->body_len] = '\0';
  }
  return C_REST_OK;
}

/**
 * @brief Parser completion callback setting completed flag.
 * @param ctx Active parser context.
 * @return C_REST_OK.
 */
NO_DISCARD static c_rest_error_t wire_on_complete(c_rest_parser_context *ctx) {
  struct crf_wire_capture *cap = (struct crf_wire_capture *)ctx->user_data;
  cap->completed = 1;
  return C_REST_OK;
}

/**
 * @brief Reusable sub-assertion helper wrapped with CHECK_CALL.
 * @param cap Completed wire capture structure.
 * @return GREATEST_TEST_RES_PASS or failure result.
 */
TEST assert_captured_http_request(const struct crf_wire_capture *cap) {
  ASSERT_NOT_NULL(cap);
  EXPECT_EQ_INT(1, cap->completed);
  EXPECT_STR_EQ("POST", cap->method);
  EXPECT_STR_EQ("/api/v1/echo", cap->url);
  EXPECT_SPAN_CASE_EQ("transfer-encoding", 17U, cap->last_hdr_key,
                      strlen(cap->last_hdr_key));
  EXPECT_STR_SPAN_EQ("hello world", cap->body, cap->body_len);
  PASS();
}

TEST test_parser_chunked_mock_stream_and_vclock(void) {
  static const char wire_req[] = "POST /api/v1/echo HTTP/1.1\r\n"
                                 "Host: localhost\r\n"
                                 "Transfer-Encoding: chunked\r\n\r\n"
                                 "5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n";
  greatest_mock_stream_t stream;
  greatest_vclock_t clk_start;
  greatest_vclock_t clk_now;
  unsigned char tx_buf[32];
  char chunk_buf[8];
  const struct c_rest_parser_vtable *vt = NULL;
  c_rest_parser_context parser;
  struct c_rest_parser_callbacks cbs;
  struct crf_wire_capture cap;
  size_t got = 0U;
  size_t parsed = 0U;
  int is_done = 0;
  int keep_alive = 0;
  int cmp_clk = 0;
  unsigned long elapsed_ms = 0UL;
  c_rest_error_t crf_rc = C_REST_OK;
  greatest_err_t rc = GREATEST_ERR_SUCCESS;

  memset(&stream, 0, sizeof(stream));
  memset(&clk_start, 0, sizeof(clk_start));
  memset(&clk_now, 0, sizeof(clk_now));
  memset(tx_buf, 0, sizeof(tx_buf));
  memset(chunk_buf, 0, sizeof(chunk_buf));
  memset(&parser, 0, sizeof(parser));
  memset(&cbs, 0, sizeof(cbs));
  memset(&cap, 0, sizeof(cap));

  cbs.on_method = wire_on_method;
  cbs.on_url = wire_on_url;
  cbs.on_header = wire_on_header;
  cbs.on_body = wire_on_body;
  cbs.on_complete = wire_on_complete;

  crf_rc = c_rest_parser_get_basic_vtable(&vt);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc = c_rest_parser_init(&parser, vt, &cbs, &cap);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);

  /* 1. Simulate 3-byte TCP segmentation using greatest_mock_stream_t */
  MOCK_STREAM_INIT(&stream, wire_req, strlen(wire_req), tx_buf, sizeof(tx_buf));
  MOCK_STREAM_SET_CHUNKING(&stream, 3U, 4U);

  for (;;) {
    MOCK_STREAM_READ(&stream, chunk_buf, sizeof(chunk_buf), &got);
    if (got == 0U) {
      break;
    }
    crf_rc = c_rest_parser_execute(&parser, chunk_buf, got, &parsed);
    ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
    ASSERT_LTE(parsed, got);
    crf_rc = c_rest_parser_is_complete(&parser, &is_done);
    ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
    if (is_done) {
      break;
    }
  }

  SCOPED_TRACE_BEGIN("chunked_http11_wire_capture");
  CHECK_CALL(assert_captured_http_request(&cap));
  SCOPED_TRACE_END();

  crf_rc = c_rest_parser_is_complete(&parser, &is_done);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  EXPECT_EQ_INT(1, is_done);
  crf_rc = c_rest_parser_should_keep_alive(&parser, &keep_alive);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  EXPECT_EQ_INT(1, keep_alive);

  crf_rc = c_rest_parser_destroy(&parser);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);

  /* 2. Simulate mid-stream ECONNRESET / GREATEST_ERR_IO fault injection */
  MOCK_STREAM_INIT(&stream, wire_req, strlen(wire_req), tx_buf, sizeof(tx_buf));
  MOCK_STREAM_SET_CHUNKING(&stream, 4U, 4U);
  MOCK_STREAM_INJECT_FAULT(&stream, 2UL, GREATEST_ERR_IO);
  MOCK_STREAM_READ(&stream, chunk_buf, sizeof(chunk_buf), &got);
  ASSERT_EQ_SIZE(4U, got);
  rc = greatest_mock_stream_read(&stream, chunk_buf, sizeof(chunk_buf), &got);
  ASSERT_EQ(GREATEST_ERR_IO, rc);

  /* 3. Verify deterministic virtual monotonic clock progression */
  VCLOCK_INIT(&clk_start, 0UL, 0UL);
  VCLOCK_INIT(&clk_now, 0UL, 0UL);
  VCLOCK_ADVANCE_MS(&clk_now, 1500UL);
  VCLOCK_ADVANCE_US(&clk_now, 2000UL);
  VCLOCK_NOW_MS(&clk_now, &elapsed_ms);
  EXPECT_EQ_ULONG(1502UL, elapsed_ms);
  rc = greatest_vclock_cmp(&clk_start, &clk_now, &cmp_clk);
  ASSERT_OK(rc);
  EXPECT_EQ_INT(-1, cmp_clk);
  PASS();
}

/** @brief Closure pairing a greatest_spy_t with an event label. */
struct crf_spy_stage {
  greatest_spy_t *spy;
  const char *label;
};

/**
 * @brief Middleware recording its stage name into greatest_spy_t.
 * @param req Incoming HTTP request.
 * @param res Outgoing HTTP response.
 * @param user_data Pointer to struct crf_spy_stage.
 * @return C_REST_OK on success, or C_REST_ERROR_GENERIC on spy error.
 */
NO_DISCARD static c_rest_error_t
spy_record_middleware(struct c_rest_request *req, struct c_rest_response *res,
                      void *user_data) {
  struct crf_spy_stage *st = (struct crf_spy_stage *)user_data;
  greatest_err_t rc = GREATEST_ERR_SUCCESS;
  (void)req;
  (void)res;
  if (st == NULL || st->spy == NULL) {
    return C_REST_ERROR_INVALID_ARG;
  }
  rc = greatest_spy_record(st->spy, st->label);
  return rc == GREATEST_ERR_SUCCESS ? C_REST_OK : C_REST_ERROR_GENERIC;
}

/**
 * @brief Route handler recording execution into greatest_spy_t and emitting
 * JSON.
 * @param req Incoming HTTP request.
 * @param res Outgoing HTTP response.
 * @param user_data Pointer to struct crf_spy_stage.
 * @return C_REST_OK on success, or percolated error code.
 */
NO_DISCARD static c_rest_error_t spy_record_handler(struct c_rest_request *req,
                                                    struct c_rest_response *res,
                                                    void *user_data) {
  struct crf_spy_stage *st = (struct crf_spy_stage *)user_data;
  greatest_err_t rc = GREATEST_ERR_SUCCESS;
  (void)req;
  if (st == NULL || st->spy == NULL) {
    return C_REST_ERROR_INVALID_ARG;
  }
  rc = greatest_spy_record(st->spy, st->label);
  if (rc != GREATEST_ERR_SUCCESS) {
    return C_REST_ERROR_GENERIC;
  }
  {
    c_rest_error_t st_rc = c_rest_response_set_status(res, 200);
    if (st_rc != C_REST_OK) {
      return st_rc;
    }
  }
  return c_rest_response_json(res, "{\n  \"pipeline\": \"verified\"\n}");
}

TEST test_middleware_pipeline_spy_and_text_diff(void) {
  greatest_spy_t spy;
  struct crf_spy_stage s_pre_cors;
  struct crf_spy_stage s_pre_auth;
  struct crf_spy_stage s_handler;
  struct crf_spy_stage s_post_tx;
  struct crf_spy_stage s_post_log;
  c_rest_router *router = NULL;
  struct c_rest_request req;
  struct c_rest_response res;
  static char method_get[] = "GET";
  static char path_str[] = "/api/v1/orders";
  char *serialized = NULL;
  size_t serialized_len = 0U;
  c_rest_error_t crf_rc = C_REST_OK;

  memset(&spy, 0, sizeof(spy));
  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));
  req.method = method_get;
  req.path = path_str;

  SPY_INIT(&spy);

  s_pre_cors.spy = &spy;
  s_pre_cors.label = "pre_cors";
  s_pre_auth.spy = &spy;
  s_pre_auth.label = "pre_auth";
  s_handler.spy = &spy;
  s_handler.label = "handler";
  s_post_tx.spy = &spy;
  s_post_tx.label = "post_tx";
  s_post_log.spy = &spy;
  s_post_log.label = "post_log";

  crf_rc = c_rest_router_init(&router);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc =
      c_rest_router_use(router, "/api", spy_record_middleware, &s_pre_cors);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc =
      c_rest_router_use(router, "/api/v1", spy_record_middleware, &s_pre_auth);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc = c_rest_router_use_post(router, "/api/v1", spy_record_middleware,
                                  &s_post_tx);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc = c_rest_router_use_post(router, "/api", spy_record_middleware,
                                  &s_post_log);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc = c_rest_router_add(router, "GET", "/api/v1/orders",
                             spy_record_handler, &s_handler);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);

  crf_rc = c_rest_router_dispatch(router, &req, &res);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);

  ASSERT_SPY_CSV(&spy, "pre_cors,pre_auth,handler,post_tx,post_log");
  EXPECT_EQ_INT(200, res.status_code);
  ASSERT_NOT_NULL(res.body);
  ASSERT_TEXT_EQ("{\n  \"pipeline\": \"verified\"\n}", res.body);

  crf_rc = c_rest_response_serialize(&res, &serialized, &serialized_len);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  ASSERT_NOT_NULL(serialized);
  EXPECT_STR_PREFIX(serialized, "HTTP/1.1 200 OK\r\n");
  EXPECT_STR_CONTAINS(serialized, "Content-Type: application/json\r\n");
  EXPECT_STR_SUFFIX(serialized, "{\n  \"pipeline\": \"verified\"\n}");
  C_REST_FREE(serialized);

  crf_rc = c_rest_request_cleanup(&req);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc = c_rest_response_cleanup(&res);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  crf_rc = c_rest_router_destroy(router);
  ASSERT_ENUM_EQ(C_REST_OK, crf_rc, c_rest_error_enum_str);
  PASS();
}

/** @brief Parametric row for RUN_TABLE URL-decoding matrix. */
struct crf_url_decode_row {
  const char *name;
  const char *encoded;
  c_rest_error_t expected_rc;
  const char *expected_out;
};

/**
 * @brief Parametric test callback executed via RUN_TABLE.
 * @param raw_row Pointer to struct crf_url_decode_row.
 * @return GREATEST_TEST_RES_PASS or failure result.
 */
TEST check_url_decode_table_row(const void *raw_row) {
  const struct crf_url_decode_row *row =
      (const struct crf_url_decode_row *)raw_row;
  char buf[64];
  c_rest_error_t rc = C_REST_OK;
  ASSERT_NOT_NULL(row);
  memset(buf, 0, sizeof(buf));
  rc = c_rest_url_decode(buf, row->encoded, strlen(row->encoded));
  ASSERT_ENUM_EQ(row->expected_rc, rc, c_rest_error_enum_str);
  if (row->expected_rc == C_REST_OK) {
    ASSERT_STR_EQ(row->expected_out, buf);
  }
  PASS();
}

SUITE(greatest_oom_suite) {
  static const struct crf_url_decode_row decode_rows[4] = {
      {"plain_ascii", "hello_world", C_REST_OK, "hello_world"},
      {"plus_and_hex", "Ada+Lovelace%21", C_REST_OK, "Ada Lovelace!"},
      {"utf8_percent", "%2Fapi%2Fv1%3Fq%3D1", C_REST_OK, "/api/v1?q=1"},
      {"trailing_percent", "bad%2", C_REST_OK, "bad%2"}};

#ifdef C_REST_TESTING_MALLOC_HOOK
  SUITE_TRY(crf_oom_bridge_attach());
  RUN_OOM_TEST(sweep_string_target, NULL, 1);
  RUN_OOM_TEST(sweep_hashmap_target, NULL, 1);
  SUITE_TRY(crf_oom_bridge_detach(NULL));
  RUN_TEST(test_greatest_oom_sweeps);
  RUN_TEST(test_greatest_oom_budgets_and_zero_allocs);
#endif
  RUN_TEST(test_parser_chunked_mock_stream_and_vclock);
  RUN_TEST(test_middleware_pipeline_spy_and_text_diff);
  RUN_TABLE(decode_rows, 4U, name, check_url_decode_table_row);
}
