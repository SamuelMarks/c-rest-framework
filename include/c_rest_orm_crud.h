/**
 * @file c_rest_orm_crud.h
 * @brief Header file for c_rest_orm_crud.h
 */
#ifndef C_REST_ORM_CRUD_H
#define C_REST_ORM_CRUD_H
/* clang-format off */
#include <stddef.h>
#include "c_rest_error.h"
#include "c_rest_router.h"
#include "c_rest_orm.h"
#include "c_rest_export.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Supported column types for the CRUD ORM models */
typedef enum {
  /** @brief Integer column type */
  C_REST_ORM_TYPE_INT,
  /** @brief String column type */
  C_REST_ORM_TYPE_STRING,
  /** @brief Boolean column type */
  C_REST_ORM_TYPE_BOOL,
  /** @brief Floating-point column type */
  C_REST_ORM_TYPE_FLOAT
} c_rest_orm_type_t;

/** @brief ORM column definition */
struct c_rest_orm_column {
  /** @brief Column name */
  const char *name;
  /** @brief Column data type */
  c_rest_orm_type_t type;
};

/** @brief ORM model */
struct c_rest_orm_model {
  /** @brief Database table name */
  const char *table_name;
  /** @brief Primary key field */
  const char *primary_key;
  /** @brief Array of column definitions */
  struct c_rest_orm_column *columns;
  /** @brief Number of columns in the array */
  size_t num_columns;
};

/**
 * @brief Generates a GET handler for retrieving a list of resources.
 *
 * @param req The HTTP request.
 * @param res The HTTP response.
 * @param user_data Pointer to the c_rest_orm_model.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_orm_crud_get_list(struct c_rest_request *req,
                         struct c_rest_response *res, void *user_data);

/**
 * @brief Generates a GET handler for retrieving a specific resource by ID.
 * Expects a path variable (e.g. :id) matching the model's primary key.
 *
 * @param req The HTTP request.
 * @param res The HTTP response.
 * @param user_data Pointer to the c_rest_orm_model.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_orm_crud_get_one(struct c_rest_request *req, struct c_rest_response *res,
                        void *user_data);

/**
 * @brief Generates a POST handler for creating a new resource.
 *
 * @param req The HTTP request.
 * @param res The HTTP response.
 * @param user_data Pointer to the c_rest_orm_model.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_orm_crud_create(struct c_rest_request *req, struct c_rest_response *res,
                       void *user_data);

/**
 * @brief Generates a PUT/PATCH handler for updating a resource.
 *
 * @param req The HTTP request.
 * @param res The HTTP response.
 * @param user_data Pointer to the c_rest_orm_model.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_orm_crud_update(struct c_rest_request *req, struct c_rest_response *res,
                       void *user_data);

/**
 * @brief Generates a DELETE handler for removing a resource.
 *
 * @param req The HTTP request.
 * @param res The HTTP response.
 * @param user_data Pointer to the c_rest_orm_model.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_orm_crud_delete(struct c_rest_request *req, struct c_rest_response *res,
                       void *user_data);

/**
 * @brief Utility handler to perform a database health check.
 * Returns 200 OK if the database connection pool is healthy, 503 otherwise.
 *
 * @param req The HTTP request.
 * @param res The HTTP response.
 * @param user_data User data.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_orm_health_check(struct c_rest_request *req, struct c_rest_response *res,
                        void *user_data);

struct c_rest_context;

/**
 * @brief Executes database migrations from the specified directory.
 * @param ctx The framework context containing the DB pool.
 * @param migration_dir The path to the directory containing migration files.
 * @return 0 on success, non-zero error code on failure.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_orm_run_migrations(struct c_rest_context *ctx,
                          const char *migration_dir);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_REST_ORM_CRUD_H */
