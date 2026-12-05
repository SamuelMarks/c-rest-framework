/* clang-format off */
#include "c_rest_modality.h"
#include "c_rest_orm_middleware.h"
#include "c_rest_request.h"
#include "c_rest_response.h"

#include <stddef.h>
#include "c_rest_error.h"
/* clang-format on */

/* #ifndef C_REST_FRAMEWORK_USE_REAL_C_ORM */

c_rest_error_t c_rest_orm_transaction_start_middleware(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data) {
  struct c_rest_context *ctx = (struct c_rest_context *)user_data;
  (void)res;

  if (!req || !ctx) {
    return C_REST_ERROR_GENERIC;
  }

  if (ctx->db_pool) {
    /* Mock: Assign a dummy pointer to db_conn and pretend to start transaction
     */
    static int s_mock_db_conn_sentinel = 0;
    req->db_conn = (struct c_orm_connection *)&s_mock_db_conn_sentinel;
  }

  return C_REST_OK;
}

c_rest_error_t c_rest_orm_transaction_end_middleware(
    struct c_rest_request *req, struct c_rest_response *res, void *user_data) {
  (void)user_data;

  if (!req || !req->db_conn) {
    return C_REST_OK;
  }

  /* Mock: if status >= 400 rollback, else commit, then return to pool */
  if (res && res->status_code >= 400) {
    /* Rollback mock */
  } else {
    /* Commit mock */
  }

  req->db_conn = NULL;
  return C_REST_OK;
}

/* #else */

/* Here we would include c-orm real headers and call c_orm_pool_borrow(),
   c_orm_begin(), c_orm_commit(), c_orm_rollback(), c_orm_pool_release(). */
/* ... */

/* #endif C_REST_FRAMEWORK_USE_REAL_C_ORM */

typedef int c_orm_middleware_dummy_declaration;
