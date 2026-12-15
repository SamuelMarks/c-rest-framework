/* clang-format off */
#include "c_rest_testing_mocks.h"
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_graphql.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "c_rest_log.h"
/* clang-format on */

#ifdef C_REST_FRAMEWORK_ENABLE_GRAPHQL

/**
 * @brief Allocates a new node.
 */
static NO_DISCARD c_rest_error_t alloc_node(
    enum c_rest_graphql_node_type type, struct c_rest_graphql_node **out_node) {
  struct c_rest_graphql_node *node = NULL;
  if (C_REST_MALLOC(sizeof(struct c_rest_graphql_node), &node) != 0) {
    return C_REST_ERROR_GENERIC;
  }
  node->type = type;
  node->name = NULL;
  node->alias = NULL;
  node->value = NULL;
  node->op_type = C_REST_GRAPHQL_OP_QUERY;
  node->arguments = NULL;
  node->selection_set = NULL;
  node->definitions = NULL;
  *out_node = node;
  return C_REST_OK;
}

/**
 * @brief Allocates a new node list.
 */
static NO_DISCARD c_rest_error_t
alloc_list(struct c_rest_graphql_node_list **out_list) {
  struct c_rest_graphql_node_list *list = NULL;
  if (C_REST_MALLOC(sizeof(struct c_rest_graphql_node_list), &list) != 0) {
    return C_REST_ERROR_GENERIC;
  }
  list->nodes = NULL;
  list->count = 0;
  list->capacity = 0;
  *out_list = list;
  return C_REST_OK;
}

/**
 * @brief Appends a node to a list.
 */
static NO_DISCARD c_rest_error_t list_append(
    struct c_rest_graphql_node_list *list, struct c_rest_graphql_node *node) {
  size_t new_cap;
  struct c_rest_graphql_node **new_nodes;
  size_t i;

  if (list->count < list->capacity) {
    list->nodes[list->count++] = node;
    return C_REST_OK;
  }

  new_cap = list->capacity == 0 ? 4 : list->capacity * 2;
  new_nodes = NULL;

  if (C_REST_MALLOC(new_cap * sizeof(struct c_rest_graphql_node *),
                    &new_nodes) != 0) {
    return C_REST_ERROR_GENERIC;
  }

  if (list->nodes != NULL) {
    for (i = 0; i < list->count; i++) {
      new_nodes[i] = list->nodes[i];
    }
    C_REST_FREE(list->nodes);
  }
  list->nodes = new_nodes;
  list->capacity = new_cap;

  list->nodes[list->count++] = node;
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t
skip_whitespace(struct c_rest_graphql_context *ctx) {
  int done = 0;
#ifdef C_REST_TESTING_MALLOC_HOOK
  c_rest_error_t seam_rc = crf_seam_graphql_ws_step();
  if (seam_rc != C_REST_OK)
    return seam_rc;
#endif
  while (!done) {
    if (ctx->position >= ctx->length) {
      done = 1;
    } else {
      char c = ctx->input[ctx->position];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',') {
        ctx->position++;
      } else if (c == '#') {
        while (ctx->position < ctx->length) {
          if (ctx->input[ctx->position] == '\n' ||
              ctx->input[ctx->position] == '\r') {
            break;
          }
          ctx->position++;
        }
      } else {
        done = 1;
      }
    }
  }
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t parse_name(struct c_rest_graphql_context *ctx,
                                            char **out_name) {
  size_t start;
  size_t len;
  char *str;
  int c;
  c_rest_error_t rc;

  rc = skip_whitespace(ctx);
  if (rc != C_REST_OK)
    return rc;
  if (ctx->position >= ctx->length) {
    return C_REST_ERROR_GENERIC;
  }

  start = ctx->position;
  c = (unsigned char)ctx->input[ctx->position];
  if (isalpha(c) || c == '_') {
    ctx->position++;
    for (;;) {
      if (ctx->position >= ctx->length)
        break;
      c = (unsigned char)ctx->input[ctx->position];
      if (isalnum(c) || c == '_') {
        ctx->position++;
      } else {
        break;
      }
    }
  } else {
    return C_REST_ERROR_GENERIC;
  }

  len = ctx->position - start;
  str = NULL;
  if (C_REST_MALLOC(len + 1, &str) != 0) {
    return C_REST_ERROR_GENERIC;
  }
#if defined(_MSC_VER)
  /* CDD_SAFE_CRT */ memcpy_s(str, len, &ctx->input[start], len);
#else
  memcpy(str, &ctx->input[start], len);
#endif
  str[len] = '\0';
  *out_name = str;
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t parse_field(
    struct c_rest_graphql_context *ctx, struct c_rest_graphql_node **out_node);

static NO_DISCARD c_rest_error_t
parse_selection_set(struct c_rest_graphql_context *ctx,
                    struct c_rest_graphql_node_list **out_list) {
  struct c_rest_graphql_node_list *list = NULL;
  size_t i;
  c_rest_error_t rc;
  c_rest_error_t clean_err = C_REST_OK;

  rc = skip_whitespace(ctx);
  if (rc != C_REST_OK)
    return rc;

  ctx->position++; /* skip '{' */

  rc = alloc_list(&list);
  if (rc != C_REST_OK)
    return rc;

  while (ctx->position < ctx->length) {
    struct c_rest_graphql_node *field = NULL;
    rc = skip_whitespace(ctx);
    if (rc != C_REST_OK)
      goto selection_err;
    if (ctx->position < ctx->length && ctx->input[ctx->position] == '}') {
      ctx->position++; /* skip '}' */
      if (list->count == 0) {
        rc = C_REST_ERROR_GENERIC;
        goto selection_err;
      }
      *out_list = list;
      return C_REST_OK;
    }

    rc = parse_field(ctx, &field);
    if (rc != C_REST_OK)
      goto selection_err;

    rc = list_append(list, field);
    if (rc != C_REST_OK) {
      c_rest_error_t free_rc = c_rest_graphql_node_free(field);
      if (free_rc != C_REST_OK)
        clean_err = free_rc;
      goto selection_err;
    }
  }
  rc = C_REST_ERROR_GENERIC;

selection_err:
  /* Error handling: EOF without '}' or parse error inside */
  for (i = 0; i < list->count; i++) {
    c_rest_error_t free_rc = c_rest_graphql_node_free(list->nodes[i]);
    if (free_rc != C_REST_OK)
      clean_err = free_rc;
  }
  if (list->nodes)
    C_REST_FREE(list->nodes);
  C_REST_FREE(list);
  if (clean_err != C_REST_OK)
    return clean_err;
  return rc;
}

static NO_DISCARD c_rest_error_t parse_field(
    struct c_rest_graphql_context *ctx, struct c_rest_graphql_node **out_node) {
  char *name = NULL;
  struct c_rest_graphql_node *node;
  c_rest_error_t rc;

  rc = parse_name(ctx, &name);
  if (rc != C_REST_OK) {
    return rc;
  }

  rc = alloc_node(C_REST_GRAPHQL_NODE_FIELD, &node);
  if (rc != C_REST_OK) {
    C_REST_FREE(name);
    return rc;
  }

  rc = skip_whitespace(ctx);
  if (rc != C_REST_OK) {
    C_REST_FREE(name);
    C_REST_FREE(node);
    return rc;
  }
  if (ctx->position < ctx->length && ctx->input[ctx->position] == ':') {
    /* This was an alias */
    ctx->position++; /* skip ':' */
    node->alias = name;
    rc = parse_name(ctx, &node->name);
    if (rc != C_REST_OK) {
      c_rest_error_t free_rc;
      node->name = NULL;
      free_rc = c_rest_graphql_node_free(node);
      if (free_rc != C_REST_OK)
        return free_rc;
      return rc;
    }
  } else {
    node->name = name;
  }

  /* parse selection set if any */
  rc = skip_whitespace(ctx);
  if (rc != C_REST_OK) {
    C_REST_FREE(node->alias);
    C_REST_FREE(node->name);
    C_REST_FREE(node);
    return rc;
  }
  if (ctx->position < ctx->length && ctx->input[ctx->position] == '{') {
    rc = parse_selection_set(ctx, &node->selection_set);
    if (rc != C_REST_OK) {
      c_rest_error_t free_rc = c_rest_graphql_node_free(node);
      if (free_rc != C_REST_OK)
        return free_rc;
      return rc;
    }
  }

  *out_node = node;
  return C_REST_OK;
}

static NO_DISCARD c_rest_error_t parse_operation(
    struct c_rest_graphql_context *ctx, struct c_rest_graphql_node **out_node) {
  struct c_rest_graphql_node *node;
  char *name = NULL;
  enum c_rest_graphql_operation_type op_type = C_REST_GRAPHQL_OP_QUERY;
  c_rest_error_t rc;

  rc = skip_whitespace(ctx);
  if (rc != C_REST_OK)
    return rc;

  /* Very basic check for query/mutation */
  if (ctx->position + 5 <= ctx->length &&
      strncmp(&ctx->input[ctx->position], "query", 5) == 0) {
    ctx->position += 5;
    op_type = C_REST_GRAPHQL_OP_QUERY;
    rc = skip_whitespace(ctx);
    if (rc != C_REST_OK)
      return rc;
    if (ctx->position < ctx->length && ctx->input[ctx->position] != '{') {
      rc = parse_name(ctx, &name);
      if (rc != C_REST_OK)
        return rc;
    }
  } else if (ctx->position + 8 <= ctx->length &&
             strncmp(&ctx->input[ctx->position], "mutation", 8) == 0) {
    ctx->position += 8;
    op_type = C_REST_GRAPHQL_OP_MUTATION;
    rc = skip_whitespace(ctx);
    if (rc != C_REST_OK)
      return rc;
    if (ctx->position < ctx->length && ctx->input[ctx->position] != '{') {
      rc = parse_name(ctx, &name);
      if (rc != C_REST_OK)
        return rc;
    }
  }

  rc = alloc_node(C_REST_GRAPHQL_NODE_OPERATION, &node);
  if (rc != C_REST_OK) {

    if (name)
      C_REST_FREE(name);
    return rc;
  }

  node->op_type = op_type;
  node->name = name;

  rc = skip_whitespace(ctx);
  if (rc != C_REST_OK) {
    C_REST_FREE(node->name);
    C_REST_FREE(node);
    return rc;
  }
  if (ctx->position < ctx->length) {
    if (ctx->input[ctx->position] == '{') {
      rc = parse_selection_set(ctx, &node->selection_set);
      if (rc != C_REST_OK) {
        c_rest_error_t free_rc = c_rest_graphql_node_free(node);
        if (free_rc != C_REST_OK)
          return free_rc;
        return rc;
      }
      *out_node = node;
      return C_REST_OK;
    }
  }

  {
    c_rest_error_t free_rc = c_rest_graphql_node_free(node);
    if (free_rc != C_REST_OK)
      return free_rc;
  }
  return C_REST_ERROR_GENERIC;
}

c_rest_error_t c_rest_graphql_parse(const char *query, size_t query_len,
                                    struct c_rest_graphql_node **out_doc) {
  struct c_rest_graphql_context ctx;
  struct c_rest_graphql_node *doc;
  struct c_rest_graphql_node *op = NULL;
  c_rest_error_t rc;
  c_rest_error_t clean_err = C_REST_OK;

  if (!out_doc)
    return C_REST_ERROR_GENERIC;
  *out_doc = NULL;
  if (!query)
    return C_REST_ERROR_GENERIC;

  ctx.input = query;
  ctx.length = query_len;
  ctx.position = 0;
  ctx.error_message = NULL;
  ctx.error_pos = -1;

  rc = alloc_node(C_REST_GRAPHQL_NODE_DOCUMENT, &doc);
  if (rc != C_REST_OK)
    return rc;

  rc = alloc_list(&doc->definitions);
  if (rc != C_REST_OK) {
    c_rest_error_t free_rc = c_rest_graphql_node_free(doc);
    if (free_rc != C_REST_OK)
      return free_rc;
    return rc;
  }

  rc = skip_whitespace(&ctx);
  if (rc != C_REST_OK) {
    C_REST_FREE(doc->definitions);
    C_REST_FREE(doc);
    return rc;
  }
  while (ctx.position < ctx.length) {
    rc = parse_operation(&ctx, &op);
    if (rc != C_REST_OK)
      goto doc_parse_err;
    rc = list_append(doc->definitions, op);
    if (rc != C_REST_OK) {
      c_rest_error_t free_rc = c_rest_graphql_node_free(op);
      if (free_rc != C_REST_OK)
        clean_err = free_rc;
      goto doc_parse_err;
    }
    rc = skip_whitespace(&ctx);
    if (rc != C_REST_OK) {
      ctx.position = 0;
      goto doc_parse_err;
    }
  }

  if (doc->definitions->count == 0) {
    rc = C_REST_ERROR_GENERIC;
    goto doc_parse_err;
  }

  *out_doc = doc;
  return C_REST_OK;

doc_parse_err: {
  c_rest_error_t free_rc = c_rest_graphql_node_free(doc);
  if (free_rc != C_REST_OK)
    return free_rc;
}
  if (clean_err != C_REST_OK)
    return clean_err;
  return rc;
}

c_rest_error_t c_rest_graphql_node_free(struct c_rest_graphql_node *node) {
  size_t i;
  c_rest_error_t ret_rc = C_REST_OK;
#ifdef C_REST_TESTING_MALLOC_HOOK
  c_rest_error_t seam_rc;
#endif

  if (!node)
    return C_REST_OK;

  if (node->name)
    C_REST_FREE(node->name);
  if (node->alias)
    C_REST_FREE(node->alias);
  if (node->value)
    C_REST_FREE(node->value);

  if (node->arguments) {
    for (i = 0; i < node->arguments->count; i++) {
      c_rest_error_t free_rc =
          c_rest_graphql_node_free(node->arguments->nodes[i]);
      if (free_rc != C_REST_OK)
        ret_rc = free_rc;
    }
    C_REST_FREE(node->arguments->nodes);
    C_REST_FREE(node->arguments);
  }

  if (node->selection_set) {
    for (i = 0; i < node->selection_set->count; i++) {
      c_rest_error_t free_rc =
          c_rest_graphql_node_free(node->selection_set->nodes[i]);
      if (free_rc != C_REST_OK)
        ret_rc = free_rc;
    }
    C_REST_FREE(node->selection_set->nodes);
    C_REST_FREE(node->selection_set);
  }

  if (node->definitions) {
    for (i = 0; i < node->definitions->count; i++) {
      c_rest_error_t free_rc =
          c_rest_graphql_node_free(node->definitions->nodes[i]);
      if (free_rc != C_REST_OK)
        ret_rc = free_rc;
    }
    C_REST_FREE(node->definitions->nodes);
    C_REST_FREE(node->definitions);
  }

  C_REST_FREE(node);
#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_graphql_free_step();
  if (seam_rc != C_REST_OK)
    ret_rc = seam_rc;
#endif
  return ret_rc;
}

struct c_rest_graphql_resolver_entry {
  char *field_name;
  c_rest_graphql_resolver_fn resolver;
  void *user_data;
  struct c_rest_graphql_resolver_entry *next;
};

c_rest_error_t
c_rest_graphql_schema_init(struct c_rest_graphql_schema **schema) {
  if (!schema)
    return C_REST_ERROR_GENERIC;
  *schema = NULL;
  if (C_REST_MALLOC(sizeof(struct c_rest_graphql_schema), schema) != 0)
    return C_REST_ERROR_GENERIC;
  (*schema)->resolvers = NULL;
  return C_REST_OK;
}

c_rest_error_t
c_rest_graphql_schema_free(struct c_rest_graphql_schema *schema) {
  struct c_rest_graphql_resolver_entry *entry, *next;
  if (!schema)
    return C_REST_OK;
  entry = schema->resolvers;
  while (entry) {
    next = entry->next;
    C_REST_FREE(entry->field_name);
    C_REST_FREE(entry);
    entry = next;
  }
  C_REST_FREE(schema);
  return C_REST_OK;
}

c_rest_error_t c_rest_graphql_schema_add_resolver(
    struct c_rest_graphql_schema *schema, const char *field_name,
    c_rest_graphql_resolver_fn resolver, void *user_data) {
  struct c_rest_graphql_resolver_entry *entry;
  size_t len;

  if (!schema || !field_name || !resolver)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(struct c_rest_graphql_resolver_entry), &entry) != 0)
    return C_REST_ERROR_GENERIC;

  len = strlen(field_name);
  if (C_REST_MALLOC(len + 1, &entry->field_name) != 0) {
    C_REST_FREE(entry);
    return C_REST_ERROR_GENERIC;
  }
#if defined(_MSC_VER)
  /* CDD_SAFE_CRT */ memcpy_s(entry->field_name, len + 1, field_name, len + 1);
#else
  memcpy(entry->field_name, field_name, len + 1);
#endif

  entry->resolver = resolver;
  entry->user_data = user_data;
  entry->next = schema->resolvers;
  schema->resolvers = entry;

  return C_REST_OK;
}

c_rest_error_t c_rest_graphql_resolve(struct c_rest_graphql_node *doc,
                                      struct c_rest_graphql_schema *schema,
                                      char **out_json, size_t *out_len) {
  const char *dummy = "{\"data\": {}}";
  size_t len = strlen(dummy);
  size_t i, j;

  if (!doc || !out_json || !out_len)
    return C_REST_ERROR_GENERIC;

  *out_json = NULL;
  *out_len = 0;

  /* Basic mock traversal: look for requested fields and trigger resolvers */
  if (schema && doc->definitions) {
    for (i = 0; i < doc->definitions->count; i++) {
      struct c_rest_graphql_node *op = doc->definitions->nodes[i];
      if (op->type == C_REST_GRAPHQL_NODE_OPERATION && op->selection_set) {
        for (j = 0; j < op->selection_set->count; j++) {
          struct c_rest_graphql_node *field = op->selection_set->nodes[j];
          if (field->type == C_REST_GRAPHQL_NODE_FIELD) {
            struct c_rest_graphql_resolver_entry *entry = schema->resolvers;
            while (entry) {
              if (strcmp(entry->field_name, field->name) == 0) {
                char *res_json = NULL;
                size_t res_len = 0;
                c_rest_error_t res_rc = entry->resolver(
                    field->name, &res_json, &res_len, entry->user_data);
                if (res_rc != C_REST_OK) {
                  if (res_json) {
                    C_REST_FREE(res_json);
                  }
                  return res_rc;
                }
                if (res_json) {
                  C_REST_FREE(res_json);
                }
              }
              entry = entry->next;
            }
          }
        }
      }
    }
  }

  if (C_REST_MALLOC(len + 1, out_json) != 0)
    return C_REST_ERROR_GENERIC;

#if defined(_MSC_VER)
  /* CDD_SAFE_CRT */ memcpy_s(*out_json, len + 1, dummy, len + 1);
#else
  memcpy(*out_json, dummy, len + 1);
#endif
  *out_len = len;

  return C_REST_OK;
}

#endif /* C_REST_FRAMEWORK_ENABLE_GRAPHQL */

typedef int c_rest_graphql_dummy_declaration;
