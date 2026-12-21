/* clang-format off */
#include "c_rest_testing_mocks.h"
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_ts_queue.h"

#include <stdlib.h>
#include "c_rest_log.h"
/* clang-format on */

#ifdef C_REST_TESTING_MALLOC_HOOK
#ifndef c_rest_cond_create
#define c_rest_cond_create crf_seam_tsq_cond_create
#endif
#ifndef c_rest_mutex_destroy
#define c_rest_mutex_destroy crf_seam_tsq_mutex_destroy
#endif
#ifndef c_rest_mutex_lock
#define c_rest_mutex_lock crf_seam_tsq_mutex_lock
#endif
#ifndef c_rest_cond_signal
#define c_rest_cond_signal crf_seam_tsq_cond_signal
#endif
#ifndef c_rest_mutex_unlock
#define c_rest_mutex_unlock crf_seam_tsq_mutex_unlock
#endif
#ifndef c_rest_cond_wait
#define c_rest_cond_wait crf_seam_tsq_cond_wait
#endif
#ifndef c_rest_cond_destroy
#define c_rest_cond_destroy crf_seam_tsq_cond_destroy
#endif
#endif

c_rest_error_t c_rest_ts_queue_init(c_rest_ts_queue *queue) {
  c_rest_error_t rc;
  c_rest_error_t destroy_rc;
  if (!queue)
    return C_REST_ERROR_GENERIC;
  queue->head = NULL;
  queue->tail = NULL;
  queue->size = 0;
  queue->is_closed = 0;

  rc = c_rest_mutex_create(&queue->mutex);
  if (rc != C_REST_OK) {
    return rc;
  }
  rc = c_rest_cond_create(&queue->cond);
  if (rc != C_REST_OK) {
    destroy_rc = c_rest_mutex_destroy(queue->mutex);
    if (destroy_rc != C_REST_OK)
      return destroy_rc;
    return rc;
  }
  return C_REST_OK;
}

c_rest_error_t c_rest_ts_queue_push(c_rest_ts_queue *queue, void *data) {
  c_rest_ts_queue_node *node;
  c_rest_ts_queue_node *prev_tail;
  c_rest_error_t rc;
  c_rest_error_t unlock_rc;

  if (!queue)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(c_rest_ts_queue_node), &node) != 0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

  node->data = data;
  node->next = NULL;

  rc = c_rest_mutex_lock(queue->mutex);
  if (rc != C_REST_OK) {
    C_REST_FREE((void *)(node));
    return rc;
  }

  if (queue->is_closed) {
    C_REST_FREE((void *)(node));
    unlock_rc = c_rest_mutex_unlock(queue->mutex);
    if (unlock_rc != C_REST_OK)
      return unlock_rc;
    return C_REST_ERROR_GENERIC;
  }

  prev_tail = queue->tail;
  if (prev_tail) {
    prev_tail->next = node;
  } else {
    queue->head = node;
  }
  queue->tail = node;
  queue->size++;

  rc = c_rest_cond_signal(queue->cond);
  if (rc != C_REST_OK) {
    if (prev_tail) {
      prev_tail->next = NULL;
    } else {
      queue->head = NULL;
    }
    queue->tail = prev_tail;
    queue->size--;
    C_REST_FREE((void *)(node));
    unlock_rc = c_rest_mutex_unlock(queue->mutex);
    if (unlock_rc != C_REST_OK)
      return unlock_rc;
    return rc;
  }
  rc = c_rest_mutex_unlock(queue->mutex);
  if (rc != C_REST_OK)
    return rc;

  return C_REST_OK;
}

c_rest_error_t c_rest_ts_queue_pop(c_rest_ts_queue *queue, void **out_data) {
  c_rest_ts_queue_node *node;
  void *data;
  c_rest_error_t rc;
  c_rest_error_t unlock_rc;

  if (!queue || !out_data)
    return C_REST_ERROR_GENERIC;
  *out_data = NULL;

  rc = c_rest_mutex_lock(queue->mutex);
  if (rc != C_REST_OK)
    return rc;

  while (queue->size == 0 && !queue->is_closed) {
    rc = c_rest_cond_wait(queue->cond, queue->mutex);
    if (rc != C_REST_OK) {
      unlock_rc = c_rest_mutex_unlock(queue->mutex);
      if (unlock_rc != C_REST_OK)
        return unlock_rc;
      return rc;
    }
#ifdef C_REST_TESTING_MALLOC_HOOK
    break; /* For coverage testing so it doesn't hang forever */
#endif
  }

  if (queue->size == 0) {
    *out_data = NULL;
    rc = c_rest_mutex_unlock(queue->mutex);
    if (rc != C_REST_OK)
      return rc;
    return C_REST_ERROR_GENERIC;
  }

  node = queue->head;
  data = node->data;

  queue->head = node->next;
  if (!queue->head) {
    queue->tail = NULL;
  }
  queue->size--;

  C_REST_FREE((void *)(node));
  *out_data = data;

  rc = c_rest_mutex_unlock(queue->mutex);
  if (rc != C_REST_OK)
    return rc;

  return C_REST_OK;
}

c_rest_error_t c_rest_ts_queue_close(c_rest_ts_queue *queue) {
  c_rest_error_t rc;
  c_rest_error_t unlock_rc;
  if (!queue)
    return C_REST_ERROR_GENERIC;

  rc = c_rest_mutex_lock(queue->mutex);
  if (rc != C_REST_OK)
    return rc;
  queue->is_closed = 1;
  rc = c_rest_cond_signal(queue->cond);
  if (rc != C_REST_OK) {
    unlock_rc = c_rest_mutex_unlock(queue->mutex);
    if (unlock_rc != C_REST_OK)
      return unlock_rc;
    return rc;
  }
  rc = c_rest_mutex_unlock(queue->mutex);
  if (rc != C_REST_OK)
    return rc;

  return C_REST_OK;
}

c_rest_error_t c_rest_ts_queue_destroy(c_rest_ts_queue *queue,
                                       c_rest_ts_queue_free_fn free_data) {
  c_rest_ts_queue_node *node;
  c_rest_ts_queue_node *next;
  c_rest_error_t err_rc = C_REST_OK;
  c_rest_error_t rc;
  int locked = 0;

  if (!queue)
    return C_REST_ERROR_GENERIC;

  rc = c_rest_mutex_lock(queue->mutex);
  if (rc != C_REST_OK) {
    err_rc = rc;
    goto tsq_drain;
  }
  locked = 1;

tsq_drain:
  node = queue->head;
  while (node) {
    next = node->next;
    if (free_data) {
      rc = free_data(node->data);
      if (rc != C_REST_OK) {
        err_rc = rc;
        goto tsq_free_node;
      }
    }
  tsq_free_node:
    C_REST_FREE((void *)(node));
    node = next;
  }
  queue->head = NULL;
  queue->tail = NULL;
  queue->size = 0;

  if (locked) {
    rc = c_rest_mutex_unlock(queue->mutex);
    if (rc != C_REST_OK) {
      err_rc = rc;
      goto tsq_destroy_mutex;
    }
  }

tsq_destroy_mutex:
  rc = c_rest_mutex_destroy(queue->mutex);
  if (rc != C_REST_OK) {
    if (err_rc == C_REST_OK) {
      err_rc = rc;
    }
    goto tsq_destroy_cond;
  }

tsq_destroy_cond:
  rc = c_rest_cond_destroy(queue->cond);
  if (rc != C_REST_OK) {
    if (err_rc == C_REST_OK) {
      err_rc = rc;
    }
    goto tsq_destroy_done;
  }

tsq_destroy_done:
  queue->mutex = (c_rest_mutex_t)0;
  queue->cond = (c_rest_cond_t)0;
  if (err_rc != C_REST_OK)
    return err_rc;
  return rc;
}
