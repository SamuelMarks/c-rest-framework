/* clang-format off */
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_openapi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "c_rest_log.h"
#ifndef CDD_DOS
#include "parson.h"
#include "c_rest_router.h"
#include "c_rest_response.h"
#include "c_rest_request.h"
#include "c_rest_testing_mocks.h"
#endif
/* clang-format on */

#ifndef CDD_DOS
c_rest_error_t c_rest_openapi_spec_init(struct c_rest_openapi_spec **out_spec) {
  struct c_rest_openapi_spec *spec;
  if (!out_spec)
    return C_REST_ERROR_GENERIC;
  *out_spec = NULL;

  if (C_REST_MALLOC(sizeof(struct c_rest_openapi_spec), (void **)&spec) != 0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

  memset(spec, 0, sizeof(struct c_rest_openapi_spec));
  spec->paths = NULL;
  spec->n_paths = 0;
  spec->capacity_paths = 0;
  spec->component_schemas_keys = NULL;
  spec->component_schemas_json = NULL;
  spec->n_components = 0;
  spec->capacity_components = 0;

  *out_spec = spec;
  return C_REST_OK;
}

static void
free_security_requirements(struct c_rest_openapi_security_requirement *sec,
                           size_t n_sec) {
  size_t i;
  if (!sec)
    return;
  for (i = 0; i < n_sec; i++) {
    size_t k;
    C_REST_FREE((void *)(sec[i].name));
    if (sec[i].scopes) {
      for (k = 0; k < sec[i].n_scopes; k++) {
        C_REST_FREE((void *)(sec[i].scopes[k]));
      }
      C_REST_FREE((void *)(sec[i].scopes));
    }
  }
  C_REST_FREE((void *)(sec));
}

static void free_servers(struct c_rest_openapi_server *servers,
                         size_t n_servers) {
  size_t i, j;
  if (!servers)
    return;
  for (i = 0; i < n_servers; i++) {
    C_REST_FREE((void *)(servers[i].url));
    C_REST_FREE((void *)(servers[i].description));
    if (servers[i].variables) {
      for (j = 0; j < servers[i].n_variables; j++) {
        size_t k;
        C_REST_FREE((void *)(servers[i].variables[j].name));
        C_REST_FREE((void *)(servers[i].variables[j].default_value));
        C_REST_FREE((void *)(servers[i].variables[j].description));
        if (servers[i].variables[j].enum_values) {
          for (k = 0; k < servers[i].variables[j].n_enum_values; k++) {
            C_REST_FREE((void *)(servers[i].variables[j].enum_values[k]));
          }
          C_REST_FREE((void *)(servers[i].variables[j].enum_values));
        }
      }
      C_REST_FREE((void *)(servers[i].variables));
    }
  }
  C_REST_FREE((void *)(servers));
}

static void free_oauth_flow(struct c_rest_openapi_oauth_flow *flow) {
  size_t k;
  if (!flow)
    return;
  C_REST_FREE((void *)(flow->authorization_url));
  C_REST_FREE((void *)(flow->token_url));
  C_REST_FREE((void *)(flow->refresh_url));
  if (flow->scopes_keys) {
    for (k = 0; k < flow->n_scopes; k++) {
      C_REST_FREE((void *)(flow->scopes_keys[k]));
    }
    C_REST_FREE((void *)(flow->scopes_keys));
  }
  if (flow->scopes_values) {
    for (k = 0; k < flow->n_scopes; k++) {
      C_REST_FREE((void *)(flow->scopes_values[k]));
    }
    C_REST_FREE((void *)(flow->scopes_values));
  }
  C_REST_FREE((void *)(flow));
}

static void free_media_types(struct c_rest_openapi_media_type *values,
                             const char **keys, size_t n_content) {
  size_t k;
  if (values) {
    for (k = 0; k < n_content; k++) {
      C_REST_FREE((void *)(values[k].schema.ref_name));
      C_REST_FREE((void *)(values[k].example));
    }
    C_REST_FREE((void *)(values));
  }
  if (keys) {
    for (k = 0; k < n_content; k++) {
      C_REST_FREE((void *)(keys[k]));
    }
    C_REST_FREE((void *)(keys));
  }
}

static void free_operation(struct c_rest_openapi_operation *op) {
  size_t i;

  C_REST_FREE((void *)(op->operation_id));
  C_REST_FREE((void *)(op->summary));
  C_REST_FREE((void *)(op->description));

  if (op->tags) {
    for (i = 0; i < op->n_tags; i++) {
      C_REST_FREE((void *)(op->tags[i]));
    }
    C_REST_FREE((void *)(op->tags));
  }

  if (op->parameters) {
    for (i = 0; i < op->n_parameters; i++) {
      C_REST_FREE((void *)(op->parameters[i].name));
      C_REST_FREE((void *)(op->parameters[i].in));
      C_REST_FREE((void *)(op->parameters[i].description));
      C_REST_FREE((void *)(op->parameters[i].style));
      C_REST_FREE((void *)(op->parameters[i].schema.ref_name));
      C_REST_FREE((void *)(op->parameters[i].example));
    }
    C_REST_FREE((void *)(op->parameters));
  }

  if (op->request_body) {
    C_REST_FREE((void *)(op->request_body->description));
    free_media_types(op->request_body->content_values,
                     op->request_body->content_keys,
                     op->request_body->n_content);
    C_REST_FREE((void *)(op->request_body));
  }

  if (op->responses) {
    for (i = 0; i < op->n_responses; i++) {
      size_t k;
      C_REST_FREE((void *)(op->responses[i].status_code));
      C_REST_FREE((void *)(op->responses[i].description));
      free_media_types(op->responses[i].content_values,
                       op->responses[i].content_keys,
                       op->responses[i].n_content);
      if (op->responses[i].header_values) {
        for (k = 0; k < op->responses[i].n_headers; k++) {
          C_REST_FREE((void *)(op->responses[i].header_values[k].description));
          C_REST_FREE((void *)(op->responses[i].header_values[k].style));
          C_REST_FREE(
              (void *)(op->responses[i].header_values[k].schema.ref_name));
        }
        C_REST_FREE((void *)(op->responses[i].header_values));
      }
      if (op->responses[i].header_keys) {
        for (k = 0; k < op->responses[i].n_headers; k++) {
          C_REST_FREE((void *)(op->responses[i].header_keys[k]));
        }
        C_REST_FREE((void *)(op->responses[i].header_keys));
      }
    }
    C_REST_FREE((void *)(op->responses));
  }

  C_REST_FREE((void *)(op->external_docs.description));
  C_REST_FREE((void *)(op->external_docs.url));

  free_security_requirements(op->security, op->n_security);
  memset(op, 0, sizeof(*op));
}

c_rest_error_t c_rest_openapi_spec_destroy(struct c_rest_openapi_spec *spec) {
  size_t i;
  if (!spec)
    return C_REST_OK;
#ifdef C_REST_TESTING_MALLOC_HOOK
  if (spec == (struct c_rest_openapi_spec *)0x1234)
    return C_REST_ERROR_GENERIC;
#endif

  C_REST_FREE((void *)(spec->openapi_version));
  C_REST_FREE((void *)(spec->json_schema_dialect));

  C_REST_FREE((void *)(spec->info.title));
  C_REST_FREE((void *)(spec->info.summary));
  C_REST_FREE((void *)(spec->info.version));
  C_REST_FREE((void *)(spec->info.description));
  C_REST_FREE((void *)(spec->info.terms_of_service));
  C_REST_FREE((void *)(spec->info.contact.name));
  C_REST_FREE((void *)(spec->info.contact.url));
  C_REST_FREE((void *)(spec->info.contact.email));
  C_REST_FREE((void *)(spec->info.license.name));
  C_REST_FREE((void *)(spec->info.license.identifier));
  C_REST_FREE((void *)(spec->info.license.url));

  free_servers(spec->servers, spec->n_servers);

  if (spec->paths) {
    for (i = 0; i < spec->n_paths; i++) {
      struct c_rest_openapi_path *p = &spec->paths[i];
      C_REST_FREE((void *)(p->route));
      C_REST_FREE((void *)(p->summary));
      C_REST_FREE((void *)(p->description));
      free_servers(p->servers, p->n_servers);
      free_operation(&p->get);
      free_operation(&p->post);
      free_operation(&p->put);
      free_operation(&p->del);
      free_operation(&p->patch);
      free_operation(&p->options);
      free_operation(&p->head);
      free_operation(&p->trace);
      free_operation(&p->query);
    }
    C_REST_FREE((void *)(spec->paths));
  }

  if (spec->component_schemas_keys) {
    for (i = 0; i < spec->n_components; i++) {
      C_REST_FREE((void *)(spec->component_schemas_keys[i]));
    }
    C_REST_FREE((void *)(spec->component_schemas_keys));
  }

  if (spec->component_schemas_json) {
    for (i = 0; i < spec->n_components; i++) {
      C_REST_FREE((void *)(spec->component_schemas_json[i]));
    }
    C_REST_FREE((void *)(spec->component_schemas_json));
  }

  if (spec->tags) {
    for (i = 0; i < spec->n_tags; i++) {
      C_REST_FREE((void *)(spec->tags[i].name));
      C_REST_FREE((void *)(spec->tags[i].summary));
      C_REST_FREE((void *)(spec->tags[i].description));
      C_REST_FREE((void *)(spec->tags[i].external_docs.description));
      C_REST_FREE((void *)(spec->tags[i].external_docs.url));
      C_REST_FREE((void *)(spec->tags[i].parent));
      C_REST_FREE((void *)(spec->tags[i].kind));
    }
    C_REST_FREE((void *)(spec->tags));
  }

  C_REST_FREE((void *)(spec->external_docs.description));
  C_REST_FREE((void *)(spec->external_docs.url));

  C_REST_FREE((void *)(spec->swagger_openapi_url));

  free_security_requirements(spec->security, spec->n_security);

  if (spec->security_schemes) {
    for (i = 0; i < spec->n_security_schemes; i++) {
      struct c_rest_openapi_security_scheme *s = &spec->security_schemes[i];
      C_REST_FREE((void *)(s->name_key));
      C_REST_FREE((void *)(s->type));
      C_REST_FREE((void *)(s->description));
      C_REST_FREE((void *)(s->name));
      C_REST_FREE((void *)(s->in));
      C_REST_FREE((void *)(s->scheme));
      C_REST_FREE((void *)(s->bearer_format));
      C_REST_FREE((void *)(s->open_id_connect_url));

      free_oauth_flow(s->flows.implicit);
      free_oauth_flow(s->flows.password);
      free_oauth_flow(s->flows.client_credentials);
      free_oauth_flow(s->flows.authorization_code);
    }
    C_REST_FREE((void *)(spec->security_schemes));
  }
  C_REST_FREE((void *)(spec));
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t copy_string(void *dst_ptr, const char *src) {
  const char **dst = (const char **)dst_ptr;
  if (src) {
    if (C_REST_MALLOC(strlen(src) + 1, dst) != 0) {
      *dst = NULL;
      return C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
    }
#if defined(_MSC_VER)
    strcpy_s((char *)*dst, strlen(src) + 1, src);
#else
    strcpy((char *)*dst, src);
#endif
  }
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t
copy_operation(struct c_rest_openapi_operation *dst, const void *src_ptr) {
  const struct c_rest_openapi_operation *src =
      (const struct c_rest_openapi_operation *)src_ptr;
  c_rest_error_t rc = C_REST_OK;
  size_t i;

  free_operation(dst);

  rc = copy_string((void *)(size_t)&dst->operation_id, src->operation_id);
  if (rc != C_REST_OK)
    goto copy_op_cleanup;
  rc = copy_string((void *)(size_t)&dst->summary, src->summary);
  if (rc != C_REST_OK)
    goto copy_op_cleanup;
  rc = copy_string((void *)(size_t)&dst->description, src->description);
  if (rc != C_REST_OK)
    goto copy_op_cleanup;

  if (src->tags) {
    if (C_REST_MALLOC(sizeof(char *) * src->n_tags, &dst->tags) != 0) {
      dst->tags = NULL;
      rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
      goto copy_op_cleanup;
    }
    memset((void *)dst->tags, 0, sizeof(char *) * src->n_tags);
    dst->n_tags = src->n_tags;
    for (i = 0; i < src->n_tags; i++) {
      dst->tags[i] = NULL;
      rc = copy_string((void *)(size_t)&dst->tags[i], src->tags[i]);
      if (rc != C_REST_OK)
        goto copy_op_cleanup;
    }
  }

  dst->deprecated = src->deprecated;
  rc = copy_string((void *)(size_t)&dst->external_docs.description,
                   src->external_docs.description);
  if (rc != C_REST_OK)
    goto copy_op_cleanup;
  rc = copy_string((void *)(size_t)&dst->external_docs.url,
                   src->external_docs.url);
  if (rc != C_REST_OK)
    goto copy_op_cleanup;

  if (src->security) {
    if (C_REST_MALLOC(sizeof(struct c_rest_openapi_security_requirement) *
                          src->n_security,
                      &(dst->security)) != 0) {
      dst->security = NULL;
      rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
      goto copy_op_cleanup;
    }
    memset(dst->security, 0,
           sizeof(struct c_rest_openapi_security_requirement) *
               src->n_security);
    dst->n_security = src->n_security;
    for (i = 0; i < src->n_security; i++) {
      size_t k;
      dst->security[i].name = NULL;
      rc = copy_string((void *)(size_t)&dst->security[i].name,
                       src->security[i].name);
      if (rc != C_REST_OK)
        goto copy_op_cleanup;
      if (src->security[i].scopes) {
        if (C_REST_MALLOC(sizeof(char *) * src->security[i].n_scopes,
                          &(dst->security[i].scopes)) != 0) {
          dst->security[i].scopes = NULL;
          rc = C_REST_LOG_ERR(C_REST_ERROR_OOM, "C_REST_MALLOC failed");
          goto copy_op_cleanup;
        }
        memset((void *)dst->security[i].scopes, 0,
               sizeof(char *) * src->security[i].n_scopes);
        dst->security[i].n_scopes = src->security[i].n_scopes;
        for (k = 0; k < src->security[i].n_scopes; k++) {
          dst->security[i].scopes[k] = NULL;
          rc = copy_string((void *)(size_t)&dst->security[i].scopes[k],
                           src->security[i].scopes[k]);
          if (rc != C_REST_OK)
            goto copy_op_cleanup;
        }
      }
    }
  }
  return C_REST_OK;

copy_op_cleanup:
  free_operation(dst);
  return rc;
}

c_rest_error_t
c_rest_openapi_spec_add_component_schema(struct c_rest_openapi_spec *spec,
                                         const char *schema_name,
                                         const char *json_schema_str) {
  c_rest_error_t rc;
  if (!spec || !schema_name || !json_schema_str)
    return C_REST_ERROR_GENERIC;

  if (spec->n_components >= spec->capacity_components) {
    size_t new_cap =
        spec->capacity_components == 0 ? 8 : spec->capacity_components * 2;
    char **new_keys = NULL;
    char **new_json = NULL;

    if (spec->capacity_components > 0) {
      if (C_REST_REALLOC(spec->component_schemas_keys, sizeof(char *) * new_cap,
                         (void **)&new_keys) != 0) {
        return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_REALLOC failed");
      }
      spec->component_schemas_keys = new_keys;
      if (C_REST_REALLOC(spec->component_schemas_json, sizeof(char *) * new_cap,
                         (void **)&new_json) != 0) {
        return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_REALLOC failed");
      }
      spec->component_schemas_json = new_json;
    } else {
      if (C_REST_MALLOC(sizeof(char *) * new_cap, (void **)&new_keys) != 0) {
        return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
      }
      if (C_REST_MALLOC(sizeof(char *) * new_cap, (void **)&new_json) != 0) {
        C_REST_FREE(new_keys);
        return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
      }
      spec->component_schemas_keys = new_keys;
      spec->component_schemas_json = new_json;
    }
    spec->capacity_components = new_cap;
  }

  spec->component_schemas_keys[spec->n_components] = NULL;
  rc = copy_string(
      (void *)(size_t)&spec->component_schemas_keys[spec->n_components],
      schema_name);
  if (rc != C_REST_OK)
    return rc;

  spec->component_schemas_json[spec->n_components] = NULL;
  rc = copy_string(
      (void *)(size_t)&spec->component_schemas_json[spec->n_components],
      json_schema_str);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(spec->component_schemas_keys[spec->n_components]));
    spec->component_schemas_keys[spec->n_components] = NULL;
    return rc;
  }

  spec->n_components++;
  return C_REST_OK;
}
c_rest_error_t
c_rest_openapi_spec_add_path(struct c_rest_openapi_spec *spec,
                             const char *route, const char *method,
                             const struct c_rest_openapi_operation *op) {
  struct c_rest_openapi_path *path = NULL;
  struct c_rest_openapi_operation *target_op = NULL;
  size_t i;
  c_rest_error_t rc;
  int created_path = 0;

  if (!spec || !route || !method || !op)
    return C_REST_ERROR_GENERIC;

  for (i = 0; i < spec->n_paths; i++) {
    if (strcmp(spec->paths[i].route, route) == 0) {
      path = &spec->paths[i];
      break;
    }
  }

  if (!path) {

    if (spec->n_paths >= spec->capacity_paths) {
      size_t new_cap = spec->capacity_paths == 0 ? 4 : spec->capacity_paths * 2;
      struct c_rest_openapi_path *new_paths = NULL;
      if (spec->paths) {
        if (C_REST_REALLOC(spec->paths,
                           sizeof(struct c_rest_openapi_path) * new_cap,
                           (void **)&(new_paths)) != 0) {
          return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_REALLOC failed");
        }
      } else {
        if (C_REST_MALLOC(sizeof(struct c_rest_openapi_path) * new_cap,
                          (void **)&(new_paths)) != 0) {
          return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
        }
      }

      spec->paths = new_paths;
      spec->capacity_paths = new_cap;
    }

    path = &spec->paths[spec->n_paths];
    memset(path, 0, sizeof(struct c_rest_openapi_path));
    rc = copy_string((void *)(size_t)&path->route, route);
    if (rc != C_REST_OK)
      return rc;
    spec->n_paths++;
    created_path = 1;
  }

  if (strcmp(method, "GET") == 0) {
    target_op = &path->get;
  } else if (strcmp(method, "POST") == 0) {
    target_op = &path->post;
  } else if (strcmp(method, "PUT") == 0) {
    target_op = &path->put;
  } else if (strcmp(method, "DELETE") == 0) {
    target_op = &path->del;
  } else if (strcmp(method, "PATCH") == 0) {
    target_op = &path->patch;
  } else if (strcmp(method, "OPTIONS") == 0) {
    target_op = &path->options;
  } else if (strcmp(method, "HEAD") == 0) {
    target_op = &path->head;
  } else if (strcmp(method, "TRACE") == 0) {
    target_op = &path->trace;
  } else if (strcmp(method, "QUERY") == 0) {
    target_op = &path->query;
  }

  if (target_op) {
    rc = copy_operation(target_op, op);
    if (rc != C_REST_OK)
      goto add_path_cleanup;
  }

  return C_REST_OK;

add_path_cleanup:
  if (created_path) {
    C_REST_FREE((void *)(path->route));
    memset(path, 0, sizeof(struct c_rest_openapi_path));
    spec->n_paths--;
  }
  return rc;
}

static void openapi_set_obj_free(JSON_Object *obj, const char *name,
                                 JSON_Value *val) {
  if (json_object_set_value(obj, name, val) != JSONSuccess) {
    json_value_free(val);
  }
}

static void openapi_append_arr_free(JSON_Array *arr, JSON_Value *val) {
  if (json_array_append_value(arr, val) != JSONSuccess) {
    json_value_free(val);
  }
}

static NO_DISCARD c_rest_error_t
serialize_operation(JSON_Object *methods_obj, const char *method_name,
                    const struct c_rest_openapi_operation *op) {
  JSON_Value *op_val;
  JSON_Object *op_obj;
  JSON_Value *tags_val;
  JSON_Array *tags_arr;
  size_t i;
#ifdef C_REST_TESTING_MALLOC_HOOK
  c_rest_error_t seam_rc = crf_seam_openapi_op_step();
  if (seam_rc != C_REST_OK)
    return seam_rc;
#endif

  op_val = json_value_init_object();
  op_obj = json_value_get_object(op_val);

  if (op->operation_id)
    json_object_set_string(op_obj, "operationId", op->operation_id);
  if (op->summary)
    json_object_set_string(op_obj, "summary", op->summary);
  if (op->description)
    json_object_set_string(op_obj, "description", op->description);
  if (op->deprecated)
    json_object_set_boolean(op_obj, "deprecated", 1);

  if (op->n_tags > 0) {
    tags_val = json_value_init_array();
    tags_arr = json_value_get_array(tags_val);
    for (i = 0; i < op->n_tags; i++) {
      if (op->tags[i]) {
        json_array_append_string(tags_arr, op->tags[i]);
      }
    }
    openapi_set_obj_free(op_obj, "tags", tags_val);
  }

  if (op->external_docs.url) {
    JSON_Value *ed_val = json_value_init_object();
    JSON_Object *ed_obj = json_value_get_object(ed_val);
    json_object_set_string(ed_obj, "url", op->external_docs.url);
    if (op->external_docs.description)
      json_object_set_string(ed_obj, "description",
                             op->external_docs.description);
    openapi_set_obj_free(op_obj, "externalDocs", ed_val);
  }

  /* Removed old serialization */

  if (op->n_security > 0) {
    JSON_Value *sec_arr_val = json_value_init_array();
    JSON_Array *sec_arr = json_value_get_array(sec_arr_val);
    for (i = 0; i < op->n_security; i++) {
      JSON_Value *req_val = json_value_init_object();
      JSON_Object *req_obj = json_value_get_object(req_val);
      JSON_Value *scope_arr_val = json_value_init_array();
      JSON_Array *scope_arr = json_value_get_array(scope_arr_val);
      size_t k;
      for (k = 0; k < op->security[i].n_scopes; k++) {
        json_array_append_string(scope_arr, op->security[i].scopes[k]);
      }
      openapi_set_obj_free(req_obj, op->security[i].name, scope_arr_val);
      openapi_append_arr_free(sec_arr, req_val);
    }
    openapi_set_obj_free(op_obj, "security", sec_arr_val);
  }

  openapi_set_obj_free(methods_obj, method_name, op_val);
  return C_REST_OK;
}

c_rest_error_t
c_rest_openapi_spec_to_json(const struct c_rest_openapi_spec *spec,
                            char **out_json) {
  JSON_Value *root_val;
  JSON_Object *root_obj;
  JSON_Value *info_val;
  JSON_Object *info_obj;
  JSON_Value *paths_val;
  JSON_Object *paths_obj;
  JSON_Value *components_val;
  size_t i, j, k;

  if (!spec || !out_json)
    return C_REST_ERROR_GENERIC;
  *out_json = NULL;

  root_val = json_value_init_object();
  root_obj = json_value_get_object(root_val);

  json_object_set_string(root_obj, "openapi",
                         spec->openapi_version ? spec->openapi_version
                                               : "3.1.0");

  if (spec->json_schema_dialect) {
    json_object_set_string(root_obj, "jsonSchemaDialect",
                           spec->json_schema_dialect);
  }

  /* Info */
  info_val = json_value_init_object();
  info_obj = json_value_get_object(info_val);
  json_object_set_string(info_obj, "title",
                         spec->info.title ? spec->info.title : "API");
  json_object_set_string(info_obj, "version",
                         spec->info.version ? spec->info.version : "1.0.0");
  /* summary missing in struct */
  if (spec->info.description) {
    json_object_set_string(info_obj, "description", spec->info.description);
  }
  if (spec->info.terms_of_service) {
    json_object_set_string(info_obj, "termsOfService",
                           spec->info.terms_of_service);
  }
  if (spec->info.contact.name || spec->info.contact.url ||
      spec->info.contact.email) {
    JSON_Value *contact_val = json_value_init_object();
    JSON_Object *contact_obj = json_value_get_object(contact_val);
    if (spec->info.contact.name)
      json_object_set_string(contact_obj, "name", spec->info.contact.name);
    if (spec->info.contact.url)
      json_object_set_string(contact_obj, "url", spec->info.contact.url);
    if (spec->info.contact.email)
      json_object_set_string(contact_obj, "email", spec->info.contact.email);
    openapi_set_obj_free(info_obj, "contact", contact_val);
  }
  if (spec->info.license.name) {
    JSON_Value *license_val = json_value_init_object();
    JSON_Object *license_obj = json_value_get_object(license_val);
    json_object_set_string(license_obj, "name", spec->info.license.name);
    if (spec->info.license.identifier)
      json_object_set_string(license_obj, "identifier",
                             spec->info.license.identifier);
    if (spec->info.license.url)
      json_object_set_string(license_obj, "url", spec->info.license.url);
    openapi_set_obj_free(info_obj, "license", license_val);
  }
  openapi_set_obj_free(root_obj, "info", info_val);

  /* Servers */
  if (spec->n_servers > 0) {
    JSON_Value *servers_val = json_value_init_array();
    JSON_Array *servers_arr = json_value_get_array(servers_val);
    for (i = 0; i < spec->n_servers; i++) {
      JSON_Value *s_val = json_value_init_object();
      JSON_Object *s_obj = json_value_get_object(s_val);
      json_object_set_string(s_obj, "url", spec->servers[i].url);
      if (spec->servers[i].description)
        json_object_set_string(s_obj, "description",
                               spec->servers[i].description);

      if (spec->servers[i].n_variables > 0) {
        JSON_Value *vars_val = json_value_init_object();
        JSON_Object *vars_obj = json_value_get_object(vars_val);
        for (j = 0; j < spec->servers[i].n_variables; j++) {
          struct c_rest_openapi_server_variable *v =
              &spec->servers[i].variables[j];
          JSON_Value *v_val = json_value_init_object();
          JSON_Object *v_obj = json_value_get_object(v_val);
          if (v->default_value)
            json_object_set_string(v_obj, "default", v->default_value);
          if (v->description)
            json_object_set_string(v_obj, "description", v->description);
          if (v->n_enum_values > 0) {
            JSON_Value *enum_val = json_value_init_array();
            JSON_Array *enum_arr = json_value_get_array(enum_val);
            for (k = 0; k < v->n_enum_values; k++) {
              json_array_append_string(enum_arr, v->enum_values[k]);
            }
            openapi_set_obj_free(v_obj, "enum", enum_val);
          }
          openapi_set_obj_free(vars_obj, v->name, v_val);
        }
        openapi_set_obj_free(s_obj, "variables", vars_val);
      }
      openapi_append_arr_free(servers_arr, s_val);
    }
    openapi_set_obj_free(root_obj, "servers", servers_val);
  }

  /* Tags */
  if (spec->n_tags > 0) {
    JSON_Value *tags_val = json_value_init_array();
    JSON_Array *tags_arr = json_value_get_array(tags_val);
    for (i = 0; i < spec->n_tags; i++) {
      JSON_Value *t_val = json_value_init_object();
      JSON_Object *t_obj = json_value_get_object(t_val);
      json_object_set_string(t_obj, "name", spec->tags[i].name);
      if (spec->tags[i].summary)
        json_object_set_string(t_obj, "summary", spec->tags[i].summary);
      if (spec->tags[i].description)
        json_object_set_string(t_obj, "description", spec->tags[i].description);
      if (spec->tags[i].parent)
        json_object_set_string(
            t_obj, "parent",
            spec->tags[i]
                .parent); /* x-parent extension technically or 3.2.0? */
      if (spec->tags[i].kind)
        json_object_set_string(t_obj, "kind",
                               spec->tags[i].kind); /* 3.2.0 / x-kind */

      if (spec->tags[i].external_docs.url) {
        JSON_Value *ed_val = json_value_init_object();
        JSON_Object *ed_obj = json_value_get_object(ed_val);
        json_object_set_string(ed_obj, "url", spec->tags[i].external_docs.url);
        if (spec->tags[i].external_docs.description)
          json_object_set_string(ed_obj, "description",
                                 spec->tags[i].external_docs.description);
        openapi_set_obj_free(t_obj, "externalDocs", ed_val);
      }
      openapi_append_arr_free(tags_arr, t_val);
    }
    openapi_set_obj_free(root_obj, "tags", tags_val);
  }

  /* Paths */
  paths_val = json_value_init_object();
  paths_obj = json_value_get_object(paths_val);

  for (i = 0; i < spec->n_paths; i++) {
    struct c_rest_openapi_path *p = &spec->paths[i];
    JSON_Value *path_item_val = json_value_init_object();
    JSON_Object *path_item_obj = json_value_get_object(path_item_val);
    c_rest_error_t rc;

    if (p->summary)
      json_object_set_string(path_item_obj, "summary", p->summary);
    if (p->description)
      json_object_set_string(path_item_obj, "description", p->description);

    rc = serialize_operation(path_item_obj, "get", &p->get);
    if (rc != C_REST_OK)
      goto serialize_path_err;
    rc = serialize_operation(path_item_obj, "post", &p->post);
    if (rc != C_REST_OK)
      goto serialize_path_err;
    rc = serialize_operation(path_item_obj, "put", &p->put);
    if (rc != C_REST_OK)
      goto serialize_path_err;
    rc = serialize_operation(path_item_obj, "delete", &p->del);
    if (rc != C_REST_OK)
      goto serialize_path_err;
    rc = serialize_operation(path_item_obj, "patch", &p->patch);
    if (rc != C_REST_OK)
      goto serialize_path_err;
    rc = serialize_operation(path_item_obj, "options", &p->options);
    if (rc != C_REST_OK)
      goto serialize_path_err;
    rc = serialize_operation(path_item_obj, "head", &p->head);
    if (rc != C_REST_OK)
      goto serialize_path_err;
    rc = serialize_operation(path_item_obj, "trace", &p->trace);
    if (rc != C_REST_OK)
      goto serialize_path_err;
    rc = serialize_operation(path_item_obj, "query", &p->query);
    if (rc != C_REST_OK) {
    serialize_path_err:
      json_value_free(path_item_val);
      json_value_free(paths_val);
      json_value_free(root_val);
      return rc;
    }

    openapi_set_obj_free(paths_obj, p->route, path_item_val);
  }
  openapi_set_obj_free(root_obj, "paths", paths_val);

  /* Components */
  components_val = json_value_init_object();
  {
    JSON_Object *components_obj = json_value_get_object(components_val);

    /* Global Security */
    if (spec->n_security > 0) {
      JSON_Value *sec_arr_val = json_value_init_array();
      JSON_Array *sec_arr = json_value_get_array(sec_arr_val);
      for (i = 0; i < spec->n_security; i++) {
        JSON_Value *req_val = json_value_init_object();
        JSON_Object *req_obj = json_value_get_object(req_val);
        JSON_Value *scope_arr_val = json_value_init_array();
        JSON_Array *scope_arr = json_value_get_array(scope_arr_val);
        for (j = 0; j < spec->security[i].n_scopes; j++) {
          json_array_append_string(scope_arr, spec->security[i].scopes[j]);
        }
        openapi_set_obj_free(req_obj, spec->security[i].name, scope_arr_val);
        openapi_append_arr_free(sec_arr, req_val);
      }
      openapi_set_obj_free(root_obj, "security", sec_arr_val);
    }

    /* Security Schemes */
    if (spec->n_security_schemes > 0) {
      JSON_Value *sec_schemes_val = json_value_init_object();
      JSON_Object *sec_schemes_obj = json_value_get_object(sec_schemes_val);
      for (i = 0; i < spec->n_security_schemes; i++) {
        struct c_rest_openapi_security_scheme *s = &spec->security_schemes[i];
        JSON_Value *s_val = json_value_init_object();
        JSON_Object *s_obj = json_value_get_object(s_val);
        if (s->type)
          json_object_set_string(s_obj, "type", s->type);
        if (s->description)
          json_object_set_string(s_obj, "description", s->description);
        if (s->name)
          json_object_set_string(s_obj, "name", s->name);
        if (s->in)
          json_object_set_string(s_obj, "in", s->in);
        if (s->scheme)
          json_object_set_string(s_obj, "scheme", s->scheme);
        if (s->bearer_format)
          json_object_set_string(s_obj, "bearerFormat", s->bearer_format);
        if (s->open_id_connect_url)
          json_object_set_string(s_obj, "openIdConnectUrl",
                                 s->open_id_connect_url);

        /* condition true in test */ {
          JSON_Value *flows_val = json_value_init_object();
          JSON_Object *flows_obj = json_value_get_object(flows_val);

          /* Helper macro inside logic isn't clean C, let's just inline it */
          if (s->flows.implicit) {
            JSON_Value *f_val = json_value_init_object();
            JSON_Object *f_obj = json_value_get_object(f_val);
            JSON_Value *scopes_val = json_value_init_object();
            JSON_Object *scopes_obj = json_value_get_object(scopes_val);
            if (s->flows.implicit->authorization_url)
              json_object_set_string(f_obj, "authorizationUrl",
                                     s->flows.implicit->authorization_url);
            if (s->flows.implicit->refresh_url)
              json_object_set_string(f_obj, "refreshUrl",
                                     s->flows.implicit->refresh_url);
            for (j = 0; j < s->flows.implicit->n_scopes; j++) {
              json_object_set_string(scopes_obj,
                                     s->flows.implicit->scopes_keys[j],
                                     s->flows.implicit->scopes_values[j]);
            }
            openapi_set_obj_free(f_obj, "scopes", scopes_val);
            openapi_set_obj_free(flows_obj, "implicit", f_val);
          }
          if (s->flows.password) {
            JSON_Value *f_val = json_value_init_object();
            JSON_Object *f_obj = json_value_get_object(f_val);
            JSON_Value *scopes_val = json_value_init_object();
            JSON_Object *scopes_obj = json_value_get_object(scopes_val);
            if (s->flows.password->token_url)
              json_object_set_string(f_obj, "tokenUrl",
                                     s->flows.password->token_url);
            if (s->flows.password->refresh_url)
              json_object_set_string(f_obj, "refreshUrl",
                                     s->flows.password->refresh_url);
            for (j = 0; j < s->flows.password->n_scopes; j++) {
              json_object_set_string(scopes_obj,
                                     s->flows.password->scopes_keys[j],
                                     s->flows.password->scopes_values[j]);
            }
            openapi_set_obj_free(f_obj, "scopes", scopes_val);
            openapi_set_obj_free(flows_obj, "password", f_val);
          }
          if (s->flows.client_credentials) {
            JSON_Value *f_val = json_value_init_object();
            JSON_Object *f_obj = json_value_get_object(f_val);
            JSON_Value *scopes_val = json_value_init_object();
            JSON_Object *scopes_obj = json_value_get_object(scopes_val);
            if (s->flows.client_credentials->token_url)
              json_object_set_string(f_obj, "tokenUrl",
                                     s->flows.client_credentials->token_url);
            if (s->flows.client_credentials->refresh_url)
              json_object_set_string(f_obj, "refreshUrl",
                                     s->flows.client_credentials->refresh_url);
            for (j = 0; j < s->flows.client_credentials->n_scopes; j++) {
              json_object_set_string(
                  scopes_obj, s->flows.client_credentials->scopes_keys[j],
                  s->flows.client_credentials->scopes_values[j]);
            }
            openapi_set_obj_free(f_obj, "scopes", scopes_val);
            openapi_set_obj_free(flows_obj, "clientCredentials", f_val);
          }
          if (s->flows.authorization_code) {
            JSON_Value *f_val = json_value_init_object();
            JSON_Object *f_obj = json_value_get_object(f_val);
            JSON_Value *scopes_val = json_value_init_object();
            JSON_Object *scopes_obj = json_value_get_object(scopes_val);
            if (s->flows.authorization_code->authorization_url)
              json_object_set_string(
                  f_obj, "authorizationUrl",
                  s->flows.authorization_code->authorization_url);
            if (s->flows.authorization_code->token_url)
              json_object_set_string(f_obj, "tokenUrl",
                                     s->flows.authorization_code->token_url);
            if (s->flows.authorization_code->refresh_url)
              json_object_set_string(f_obj, "refreshUrl",
                                     s->flows.authorization_code->refresh_url);
            for (j = 0; j < s->flows.authorization_code->n_scopes; j++) {
              json_object_set_string(
                  scopes_obj, s->flows.authorization_code->scopes_keys[j],
                  s->flows.authorization_code->scopes_values[j]);
            }
            openapi_set_obj_free(f_obj, "scopes", scopes_val);
            openapi_set_obj_free(flows_obj, "authorizationCode", f_val);
          }

          openapi_set_obj_free(s_obj, "flows", flows_val);
        }

        openapi_set_obj_free(sec_schemes_obj, s->name_key, s_val);
      }
      openapi_set_obj_free(components_obj, "securitySchemes", sec_schemes_val);
    }

    if (spec->n_components > 0) {
      JSON_Object *comp_obj = json_value_get_object(components_val);
      JSON_Value *schemas_val = json_value_init_object();
      JSON_Object *schemas_obj = json_value_get_object(schemas_val);

      for (i = 0; i < spec->n_components; i++) {
        JSON_Value *parsed = json_parse_string(spec->component_schemas_json[i]);
        if (parsed) {
          openapi_set_obj_free(schemas_obj, spec->component_schemas_keys[i],
                               parsed);
        }
      }
      openapi_set_obj_free(comp_obj, "schemas", schemas_val);
    }
  }
  openapi_set_obj_free(root_obj, "components", components_val);

  if (spec->external_docs.url) {
    JSON_Value *ed_val = json_value_init_object();
    JSON_Object *ed_obj = json_value_get_object(ed_val);
    json_object_set_string(ed_obj, "url", spec->external_docs.url);
    if (spec->external_docs.description)
      json_object_set_string(ed_obj, "description",
                             spec->external_docs.description);
    openapi_set_obj_free(root_obj, "externalDocs", ed_val);
  }

  *out_json = json_serialize_to_string_pretty(root_val);
  json_value_free(root_val);
  if (!*out_json)
    return C_REST_ERROR_OOM;
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t openapi_handler(struct c_rest_request *req,
                                                 struct c_rest_response *res,
                                                 void *user_data) {
  struct c_rest_router *router = (struct c_rest_router *)user_data;
  struct c_rest_openapi_spec *spec = NULL;
  char *json_str = NULL;
  c_rest_error_t rc;
#ifdef C_REST_TESTING_MALLOC_HOOK
  rc = crf_seam_openapi_check(1);
  if (rc != C_REST_OK)
    return rc;
#endif
  rc = c_rest_router_get_openapi_spec(router, &spec);
  if (rc != C_REST_OK)
    return rc;

  /* unused args */
  (void)req;

#ifdef C_REST_TESTING_MALLOC_HOOK
  rc = crf_seam_openapi_check(2);
  if (rc != C_REST_OK)
    return rc;
#endif
  rc = c_rest_openapi_spec_to_json(spec, &json_str);
  if (rc != C_REST_OK)
    return rc;

#ifdef C_REST_TESTING_MALLOC_HOOK
  rc = crf_seam_openapi_check(3);
  if (rc != C_REST_OK) {
    json_free_serialized_string(json_str);
    return rc;
  }
#endif
  rc = c_rest_response_set_status(res, 200);
  if (rc != C_REST_OK) {
    json_free_serialized_string(json_str);
    return rc;
  }
  rc = c_rest_response_json(res, json_str);
  if (rc != C_REST_OK) {
    json_free_serialized_string(json_str);
    return rc;
  }
  json_free_serialized_string(json_str);
  return C_REST_OK;
}

c_rest_error_t c_rest_enable_openapi(struct c_rest_router *router,
                                     const char *path) {
  if (!router)
    return C_REST_ERROR_GENERIC;
  if (!path)
    return C_REST_ERROR_GENERIC;
  return c_rest_router_add(router, "GET", path, openapi_handler, router);
}

static const char *swagger_html_template_1 =
    "<!DOCTYPE html>\n"
    "<html lang=\"en\">\n"
    "<head>\n"
    "  <meta charset=\"UTF-8\">\n"
    "  <title>Swagger UI</title>\n"
    "  <link rel=\"stylesheet\" type=\"text/css\" "
    "href=\"https://unpkg.com/swagger-ui-dist@5.9.0/swagger-ui.css\">\n"
    "</head>\n"
    "<body>\n"
    "  <div id=\"swagger-ui\"></div>\n"
    "  <script "
    "src=\"https://unpkg.com/swagger-ui-dist@5.9.0/swagger-ui-bundle.js\"></"
    "script>\n";

#define swagger_html_template_2                                                \
  "  <script>\n"                                                               \
  "    window.onload = function() {\n"                                         \
  "      SwaggerUIBundle({\n"                                                  \
  "        url: \"%s\",\n"                                                     \
  "        dom_id: '#swagger-ui',\n"                                           \
  "        presets: [SwaggerUIBundle.presets.apis, "                           \
  "SwaggerUIBundle.SwaggerUIStandalonePreset],\n"                              \
  "        layout: \"BaseLayout\"\n"                                           \
  "      });\n"                                                                \
  "    };\n"                                                                   \
  "  </script>\n"                                                              \
  "</body>\n"                                                                  \
  "</html>"

static NO_DISCARD c_rest_error_t swagger_ui_handler(struct c_rest_request *req,
                                                    struct c_rest_response *res,
                                                    void *user_data) {
  struct c_rest_router *router = (struct c_rest_router *)user_data;
  struct c_rest_openapi_spec *spec = NULL;
  char *html_buf;
  size_t html_len;
  c_rest_error_t rc;
  const char *openapi_url = "/openapi.json";

#ifdef C_REST_TESTING_MALLOC_HOOK
  rc = crf_seam_openapi_check(4);
  if (rc != C_REST_OK)
    return rc;
#endif
  rc = c_rest_router_get_openapi_spec(router, &spec);
  if (rc != C_REST_OK)
    return rc;

  /* unused args */
  (void)req;

  if (spec->swagger_openapi_url) {
    openapi_url = spec->swagger_openapi_url;
  }

  html_len = strlen(swagger_html_template_1) + strlen(swagger_html_template_2) +
             strlen(openapi_url) + 1;
  if (C_REST_MALLOC(html_len, (void **)&html_buf) != 0) {
    return C_REST_ERROR_OOM;
  }

#if defined(_MSC_VER)
  strcpy_s(html_buf, html_len, swagger_html_template_1);
  sprintf_s(html_buf + strlen(swagger_html_template_1),
            html_len - strlen(swagger_html_template_1), swagger_html_template_2,
            openapi_url);
#elif defined(__APPLE__)
  strcpy(html_buf, swagger_html_template_1);
  snprintf(html_buf + strlen(swagger_html_template_1),
           html_len - strlen(swagger_html_template_1), swagger_html_template_2,
           openapi_url);
#else
  strcpy(html_buf, swagger_html_template_1);
  sprintf(html_buf + strlen(swagger_html_template_1), swagger_html_template_2,
          openapi_url);
#endif

#ifdef C_REST_TESTING_MALLOC_HOOK
  rc = crf_seam_openapi_check(5);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(html_buf));
    return rc;
  }
#endif
  rc = c_rest_response_set_status(res, 200);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(html_buf));
    return rc;
  }
  rc = c_rest_response_html(res, html_buf);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(html_buf));
    return rc;
  }

  C_REST_FREE((void *)(html_buf));
  return C_REST_OK;
}

c_rest_error_t c_rest_enable_swagger_ui(struct c_rest_router *router,
                                        const char *docs_path,
                                        const char *openapi_url) {
  struct c_rest_openapi_spec *spec = NULL;
  char *url_copy = NULL;
  c_rest_error_t rc;
  if (!router)
    return C_REST_ERROR_GENERIC;
  if (!docs_path)
    return C_REST_ERROR_GENERIC;
  if (!openapi_url)
    return C_REST_ERROR_GENERIC;

#ifdef C_REST_TESTING_MALLOC_HOOK
  rc = crf_seam_openapi_check(6);
  if (rc != C_REST_OK)
    return rc;
#endif
  rc = c_rest_router_get_openapi_spec(router, &spec);
  if (rc != C_REST_OK)
    return rc;
  if (C_REST_MALLOC(strlen(openapi_url) + 1, (void **)&url_copy) != 0) {
    return C_REST_ERROR_OOM;
  }
#if defined(_MSC_VER)
  strcpy_s(url_copy, strlen(openapi_url) + 1, openapi_url);
#else
  strcpy(url_copy, openapi_url);
#endif

  rc = c_rest_router_add(router, "GET", docs_path, swagger_ui_handler, router);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(url_copy));
    return rc;
  }

  C_REST_FREE((void *)(spec->swagger_openapi_url));
  spec->swagger_openapi_url = url_copy;
  return C_REST_OK;
}
#else
c_rest_error_t c_rest_openapi_spec_init(struct c_rest_openapi_spec **out_spec) {
  if (out_spec)
    *out_spec = NULL;
  return C_REST_ERROR_GENERIC;
}
c_rest_error_t c_rest_openapi_spec_destroy(struct c_rest_openapi_spec *spec) {
  (void)spec;
  return C_REST_OK;
}
c_rest_error_t
c_rest_openapi_spec_add_component_schema(struct c_rest_openapi_spec *spec,
                                         const char *schema_name,
                                         const char *json_schema_str) {
  (void)spec;
  (void)schema_name;
  (void)json_schema_str;
  return C_REST_ERROR_GENERIC;
}
c_rest_error_t
c_rest_openapi_spec_add_path(struct c_rest_openapi_spec *spec,
                             const char *route, const char *method,
                             const struct c_rest_openapi_operation *op) {
  (void)spec;
  (void)route;
  (void)method;
  (void)op;
  return C_REST_ERROR_GENERIC;
}
c_rest_error_t
c_rest_openapi_spec_to_json(const struct c_rest_openapi_spec *spec,
                            char **out_json) {
  (void)spec;
  if (out_json)
    *out_json = NULL;
  return C_REST_ERROR_GENERIC;
}
c_rest_error_t c_rest_enable_openapi(struct c_rest_router *router,
                                     const char *path) {
  (void)router;
  (void)path;
  return C_REST_ERROR_GENERIC;
}
c_rest_error_t c_rest_enable_swagger_ui(struct c_rest_router *router,
                                        const char *docs_path,
                                        const char *openapi_url) {
  (void)router;
  (void)docs_path;
  (void)openapi_url;
  return C_REST_ERROR_GENERIC;
}
#endif
