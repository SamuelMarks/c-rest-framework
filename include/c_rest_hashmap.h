/**
 * @file c_rest_hashmap.h
 * @brief Header file for c_rest_hashmap.h
 */
#ifndef C_REST_HASHMAP_H
#define C_REST_HASHMAP_H
/* clang-format off */
#include <stddef.h>
#include "c_rest_error.h"
#include "c_rest_export.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Hash map entry */
typedef struct c_rest_hashmap_entry {
  /** @brief Key */
  char *key;
  /** @brief Value */
  void *value;
  /** @brief Pointer to next element */
  struct c_rest_hashmap_entry *next;
} c_rest_hashmap_entry;

/** @brief Hash map structure */
typedef struct c_rest_hashmap {
  /** @brief Array of buckets */
  c_rest_hashmap_entry **buckets;
  /** @brief Total capacity */
  size_t capacity;
  /** @brief Current size */
  size_t size;
} c_rest_hashmap;

/**
 * @brief Initializes a hash map.
 *
 * @param map The hash map to initialize.
 * @param capacity The number of buckets.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_hashmap_init(c_rest_hashmap *map, size_t capacity);

/**
 * @brief Puts a key-value pair into the hash map.
 *
 * @param map The hash map.
 * @param key The key string.
 * @param value The value pointer.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_hashmap_put(c_rest_hashmap *map, const char *key, void *value);

/**
 * @brief Gets a value from the hash map by key.
 *
 * @param map The hash map.
 * @param key The key string.
 * @param out_value Pointer to hold the retrieved value.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_hashmap_get(c_rest_hashmap *map, const char *key, void **out_value);

/**
 * @brief Removes an entry from the hash map by key.
 *
 * @param map The hash map.
 * @param key The key string.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_hashmap_remove(c_rest_hashmap *map, const char *key);

/**
 * @brief Callback signature for freeing values stored in a hash map.
 *
 * @param value Pointer to the value to free.
 * @return C_REST_OK on success, or an error code on failure.
 */
typedef c_rest_error_t (*c_rest_hashmap_free_fn)(void *value);

/**
 * @brief Destroys the hash map.
 *
 * @param map The hash map to destroy.
 * @param free_value Function to free the values stored in the map.
 * @return 0 on success, non-zero on error.
 */
NO_DISCARD C_REST_EXPORT extern c_rest_error_t
c_rest_hashmap_destroy(c_rest_hashmap *map, c_rest_hashmap_free_fn free_value);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_REST_HASHMAP_H */
