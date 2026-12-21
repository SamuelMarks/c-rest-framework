/* clang-format off */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _GNU_SOURCE
#undef _GNU_SOURCE
#endif

#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_endian.h"
#include "c_rest_platform.h"
#include "c_rest_testing_mocks.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "c_rest_log.h"
#include <stdio.h>
#include <errno.h>

#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
#include <unistd.h>
#ifndef C_REST_NO_THREADS
#include <pthread.h>
#endif
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#endif
/* clang-format on */

c_rest_error_t c_rest_platform_init(void) { return C_REST_OK; }

c_rest_error_t c_rest_platform_cleanup(void) {
#ifdef C_REST_TESTING_MALLOC_HOOK
  return crf_seam_platform_cleanup_hook();
#else
  return C_REST_OK;
#endif
}

c_rest_error_t c_rest_socket_create(c_rest_socket_t *out_sock) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  int sock;
  c_rest_error_t seam_rc = C_REST_ERROR_NETWORK;
  if (!out_sock)
    return C_REST_ERROR_GENERIC;

#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_socket_check(300, C_REST_ERROR_NETWORK);
  if (seam_rc != C_REST_OK) {
    sock = -1;
    goto posix_sock_check;
  }
#endif
  sock = socket(AF_INET, SOCK_STREAM, 0);
  seam_rc = C_REST_ERROR_NETWORK;
#ifdef C_REST_TESTING_MALLOC_HOOK
posix_sock_check:
#endif
  if (sock < 0)
    return seam_rc;

  *out_sock = (c_rest_socket_t)(ptrdiff_t)sock;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_socket_bind(c_rest_socket_t sock, const char *host,
                                  unsigned short port) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  struct sockaddr_in addr;
  int s = (int)(ptrdiff_t)sock;
  int res;
  int opt = 1;
  c_rest_error_t rc;

  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  rc = c_rest_htons(port, &addr.sin_port);
  if (rc != C_REST_OK)
    return rc;
  if (!host)
    return C_REST_ERROR_GENERIC;
  addr.sin_addr.s_addr = inet_addr(host);
#ifndef INADDR_NONE
#define INADDR_NONE ((in_addr_t) - 1)
#endif
  if (addr.sin_addr.s_addr == (in_addr_t)INADDR_NONE &&
      strcmp(host, "255.255.255.255") != 0)
    return C_REST_ERROR_GENERIC;

  res = bind(s, (struct sockaddr *)&addr, sizeof(addr));
  if (res < 0)
    return C_REST_ERROR_GENERIC;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_socket_listen(c_rest_socket_t sock, int backlog) {
#if defined(__EMSCRIPTEN__)
  (void)sock;
  (void)backlog;
  return C_REST_ERROR_NOT_SUPPORTED;
#elif defined(__unix__) || defined(__APPLE__)
  int s = (int)(ptrdiff_t)sock;
  int res = listen(s, backlog);
  if (res < 0)
    return C_REST_ERROR_GENERIC;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_socket_accept(c_rest_socket_t server_sock,
                                    c_rest_socket_t *out_client_sock) {
#if defined(__EMSCRIPTEN__)
  (void)server_sock;
  (void)out_client_sock;
  return C_REST_ERROR_NOT_SUPPORTED;
#elif defined(__unix__) || defined(__APPLE__)
  int s = (int)(ptrdiff_t)server_sock;
  int client;
  struct sockaddr_in client_addr;
  socklen_t addr_len = sizeof(client_addr);

  if (!out_client_sock)
    return C_REST_ERROR_GENERIC;

  client = accept(s, (struct sockaddr *)&client_addr, &addr_len);
  if (client < 0)
    return C_REST_ERROR_GENERIC;

  *out_client_sock = (c_rest_socket_t)(ptrdiff_t)client;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_socket_set_nonblocking(c_rest_socket_t sock,
                                             int nonblocking) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  int s = (int)(ptrdiff_t)sock;
  int flags = fcntl(s, F_GETFL, 0);
  int fcntl_rc;
  c_rest_error_t seam_rc = C_REST_ERROR_GENERIC;
  if (flags < 0)
    return C_REST_ERROR_GENERIC;

  if (nonblocking) {
    flags |= O_NONBLOCK;
  } else {
    flags &= ~O_NONBLOCK;
  }

#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_socket_check(301, C_REST_ERROR_GENERIC);
  if (seam_rc != C_REST_OK) {
    fcntl_rc = -1;
    goto posix_fcntl_check;
  }
#endif
  fcntl_rc = fcntl(s, F_SETFL, flags);
  seam_rc = C_REST_ERROR_GENERIC;
#ifdef C_REST_TESTING_MALLOC_HOOK
posix_fcntl_check:
#endif
  if (fcntl_rc < 0)
    return seam_rc;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_socket_close(c_rest_socket_t sock) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  int s = (int)(ptrdiff_t)sock;
  int res = close(s);
  if (res != 0) {
    return C_REST_ERROR_NETWORK;
  }
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

#if defined(C_REST_NO_THREADS)
c_rest_error_t c_rest_thread_create(c_rest_thread_t *out_thread,
                                    c_rest_thread_fn func, void *arg) {
  (void)arg;
  if (!out_thread || !func)
    return C_REST_ERROR_GENERIC;
  return C_REST_ERROR_NOT_SUPPORTED;
}

c_rest_error_t c_rest_thread_join(c_rest_thread_t thread) {
  if (!thread || thread == (c_rest_thread_t)-1)
    return C_REST_ERROR_GENERIC;
  return C_REST_ERROR_NOT_SUPPORTED;
}

c_rest_error_t c_rest_mutex_create(c_rest_mutex_t *out_mutex) {
  int *m;
  if (!out_mutex)
    return C_REST_ERROR_GENERIC;
  if (C_REST_MALLOC(sizeof(int), (void **)&m) != 0)
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  *m = 0;
  *out_mutex = (c_rest_mutex_t)m;
  return C_REST_OK;
}

c_rest_error_t c_rest_mutex_lock(c_rest_mutex_t mutex) {
  int *m = (int *)mutex;
  if (!m)
    return C_REST_ERROR_GENERIC;
  *m = 1;
  return C_REST_OK;
}

c_rest_error_t c_rest_mutex_unlock(c_rest_mutex_t mutex) {
  int *m = (int *)mutex;
  if (!m)
    return C_REST_ERROR_GENERIC;
  *m = 0;
  return C_REST_OK;
}

c_rest_error_t c_rest_mutex_destroy(c_rest_mutex_t mutex) {
  int *m = (int *)mutex;
  if (!m)
    return C_REST_ERROR_GENERIC;
  C_REST_FREE((void *)m);
  return C_REST_OK;
}

c_rest_error_t c_rest_cond_create(c_rest_cond_t *out_cond) {
  int *c;
  if (!out_cond)
    return C_REST_ERROR_GENERIC;
  if (C_REST_MALLOC(sizeof(int), (void **)&c) != 0)
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  *c = 0;
  *out_cond = (c_rest_cond_t)c;
  return C_REST_OK;
}

c_rest_error_t c_rest_cond_wait(c_rest_cond_t c, c_rest_mutex_t m) {
  if (!c || !m)
    return C_REST_ERROR_GENERIC;
  return C_REST_OK;
}

c_rest_error_t c_rest_cond_signal(c_rest_cond_t c) {
  if (!c)
    return C_REST_ERROR_GENERIC;
  return C_REST_OK;
}

c_rest_error_t c_rest_cond_destroy(c_rest_cond_t c) {
  int *cond = (int *)c;
  if (!cond)
    return C_REST_ERROR_GENERIC;
  C_REST_FREE((void *)cond);
  return C_REST_OK;
}
#else
struct thread_wrapper_args {
  c_rest_thread_fn func;
  void *arg;
};

static void *thread_wrapper(void *arg) {
  c_rest_error_t rc;
  struct thread_wrapper_args *args = (struct thread_wrapper_args *)arg;
  c_rest_thread_fn fn = args->func;
  void *fn_arg = args->arg;
  C_REST_FREE((void *)(args));
  rc = fn(fn_arg);
  if (rc != C_REST_OK) {
    return (void *)(unsigned long)rc;
  }
  return (void *)(unsigned long)C_REST_OK;
}

c_rest_error_t c_rest_thread_create(c_rest_thread_t *out_thread,
                                    c_rest_thread_fn func, void *arg) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_t thread;
  struct thread_wrapper_args *args = NULL;
  int create_rc;
  c_rest_error_t seam_rc = C_REST_ERROR_GENERIC;

  if (!out_thread || !func)
    return C_REST_ERROR_GENERIC;

  *out_thread = (c_rest_thread_t)0;

  if (C_REST_MALLOC(sizeof(struct thread_wrapper_args), (void **)&(args)) !=
      0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

  args->func = func;
  args->arg = arg;

#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_socket_check(303, C_REST_ERROR_GENERIC);
  if (seam_rc != C_REST_OK) {
    create_rc = -1;
    goto posix_thread_create_check;
  }
#endif
  create_rc = pthread_create(&thread, NULL, thread_wrapper, args);
  seam_rc = C_REST_ERROR_GENERIC;
#ifdef C_REST_TESTING_MALLOC_HOOK
posix_thread_create_check:
#endif
  if (create_rc != 0) {
    C_REST_FREE((void *)(args));
    return seam_rc;
  }

  /* In C89, pthread_t is an opaque type, often an int or a pointer.
   * We cast it via ptrdiff_t. This is technically unportable if pthread_t >
   * size_t, but standard on POSIX platforms. */
  *out_thread = (c_rest_thread_t)thread;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_thread_join(c_rest_thread_t thread) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_t t;
  int join_rc;
  c_rest_error_t seam_rc = C_REST_ERROR_GENERIC;
  if (!thread || thread == (c_rest_thread_t)-1) {
    return C_REST_ERROR_GENERIC;
  }
  t = (pthread_t)thread;
  if (pthread_equal(t, pthread_self())) {
    return C_REST_ERROR_GENERIC;
  }
#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_socket_check(302, C_REST_ERROR_GENERIC);
  if (seam_rc != C_REST_OK) {
    join_rc = -1;
    goto posix_join_check;
  }
#endif
  join_rc = pthread_join(t, NULL);
  seam_rc = C_REST_ERROR_GENERIC;
#ifdef C_REST_TESTING_MALLOC_HOOK
posix_join_check:
#endif
  if (join_rc != 0) {
    return seam_rc;
  }
  return C_REST_OK;

#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_mutex_create(c_rest_mutex_t *out_mutex) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_mutex_t *m = NULL;
  int init_rc;
  c_rest_error_t seam_rc = C_REST_ERROR_GENERIC;

  if (!out_mutex)
    return C_REST_ERROR_GENERIC;

  *out_mutex = (c_rest_mutex_t)0;

  if (C_REST_MALLOC(sizeof(pthread_mutex_t), (void **)&m) != 0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_socket_check(304, C_REST_ERROR_GENERIC);
  if (seam_rc != C_REST_OK) {
    init_rc = -1;
    goto posix_mutex_init_check;
  }
#endif
  init_rc = pthread_mutex_init(m, NULL);
  seam_rc = C_REST_ERROR_GENERIC;
#ifdef C_REST_TESTING_MALLOC_HOOK
posix_mutex_init_check:
#endif
  if (init_rc != 0) {
    C_REST_FREE((void *)(m));
    return seam_rc;
  }

  *out_mutex = (c_rest_mutex_t)m;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_mutex_lock(c_rest_mutex_t mutex) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_mutex_t *m = (pthread_mutex_t *)mutex;
  if (!m)
    return C_REST_ERROR_GENERIC;

  pthread_mutex_lock(m);
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_mutex_unlock(c_rest_mutex_t mutex) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_mutex_t *m = (pthread_mutex_t *)mutex;
  if (!m)
    return C_REST_ERROR_GENERIC;

  pthread_mutex_unlock(m);
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_mutex_destroy(c_rest_mutex_t mutex) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_mutex_t *m = (pthread_mutex_t *)mutex;
  if (!m)
    return C_REST_ERROR_GENERIC;

  pthread_mutex_destroy(m);
  C_REST_FREE((void *)(m));
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_cond_create(c_rest_cond_t *out_cond) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_cond_t *cond = NULL;
  int init_rc;
  c_rest_error_t seam_rc = C_REST_ERROR_GENERIC;

  if (!out_cond)
    return C_REST_ERROR_GENERIC;

  *out_cond = (c_rest_cond_t)0;

  if (C_REST_MALLOC(sizeof(pthread_cond_t), (void **)&cond) != 0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_socket_check(305, C_REST_ERROR_GENERIC);
  if (seam_rc != C_REST_OK) {
    init_rc = -1;
    goto posix_cond_init_check;
  }
#endif
  init_rc = pthread_cond_init(cond, NULL);
  seam_rc = C_REST_ERROR_GENERIC;
#ifdef C_REST_TESTING_MALLOC_HOOK
posix_cond_init_check:
#endif
  if (init_rc != 0) {
    C_REST_FREE((void *)(cond));
    return seam_rc;
  }

  *out_cond = (c_rest_cond_t)cond;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_cond_wait(c_rest_cond_t c, c_rest_mutex_t m) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_cond_t *cond = (pthread_cond_t *)c;
  pthread_mutex_t *mutex = (pthread_mutex_t *)m;

  if (!cond || !mutex)
    return C_REST_ERROR_GENERIC;

  pthread_cond_wait(cond, mutex);
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_cond_signal(c_rest_cond_t c) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_cond_t *cond = (pthread_cond_t *)c;

  if (!cond)
    return C_REST_ERROR_GENERIC;

  pthread_cond_signal(cond);
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_cond_destroy(c_rest_cond_t c) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  pthread_cond_t *cond = (pthread_cond_t *)c;

  if (!cond)
    return C_REST_ERROR_GENERIC;

  pthread_cond_destroy(cond);
  C_REST_FREE((void *)(cond));
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}
#endif

c_rest_error_t c_rest_process_create(c_rest_process_t *out_proc,
                                     const char *executable,
                                     char *const argv[]) {
#if defined(__EMSCRIPTEN__)
  (void)out_proc;
  (void)executable;
  (void)argv;
  return C_REST_ERROR_NOT_SUPPORTED;
#elif defined(__unix__) || defined(__APPLE__)
  pid_t pid;
  c_rest_error_t seam_rc = C_REST_ERROR_GENERIC;

  if (!out_proc || !executable)
    return C_REST_ERROR_GENERIC;

  fflush(NULL);
#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_fork_hook();
  if (seam_rc != C_REST_OK) {
    pid = -1;
    goto posix_fork_check;
  }
#endif
  pid = fork();
  seam_rc = C_REST_ERROR_GENERIC;
#ifdef C_REST_TESTING_MALLOC_HOOK
posix_fork_check:
#endif
  if (pid < 0)
    return seam_rc;

  if (pid == 0) {
    /* Child */
    char arg0_buf[2];
    char *fallback_argv[2];
    char *const *exec_argv = argv;
    if (!exec_argv) {
      arg0_buf[0] = 'x';
      arg0_buf[1] = '\0';
      fallback_argv[0] = arg0_buf;
      fallback_argv[1] = NULL;
      exec_argv = fallback_argv;
    }
    execvp(executable, exec_argv);
#ifdef C_REST_TESTING_MALLOC_HOOK
    exit(127);
#else
    _exit(127);
#endif
  }

  *out_proc = (c_rest_process_t)(ptrdiff_t)pid;
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_process_wait(c_rest_process_t proc, int *out_exit_code) {
#if defined(__EMSCRIPTEN__)
  (void)proc;
  (void)out_exit_code;
  return C_REST_ERROR_NOT_SUPPORTED;
#elif defined(__unix__) || defined(__APPLE__)
  pid_t pid = (pid_t)(ptrdiff_t)proc;
  int status = 0;

  if (pid <= 0)
    return C_REST_ERROR_GENERIC;

  if (waitpid(pid, &status, 0) < 0)
    return C_REST_ERROR_GENERIC;

  if (out_exit_code) {
    if (WIFEXITED(status)) {
      *out_exit_code = WEXITSTATUS(status);
    } else {
      *out_exit_code = 1;
      /* Terminated by signal or otherwise */
    }
  }

  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_timer_get_ms(unsigned long *out_ms) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  struct timespec ts;
  if (!out_ms)
    return C_REST_ERROR_GENERIC;

  /* Strict C89 lacks clock_gettime, but POSIX has it */
  clock_gettime(CLOCK_MONOTONIC, &ts);
  *out_ms = (unsigned long)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
  return C_REST_OK;
#else
  return C_REST_ERROR_GENERIC;
#endif
}

c_rest_error_t c_rest_sleep_ms(unsigned long ms) {
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
  struct timeval tv;
  tv.tv_sec = (long)(ms / 1000UL);
  tv.tv_usec = (long)((ms % 1000UL) * 1000UL);
  select(0, NULL, NULL, NULL, &tv);
  return C_REST_OK;
#else
  (void)ms;
  return C_REST_ERROR_NOT_SUPPORTED;
#endif
}

c_rest_error_t c_rest_random_get(void *buffer, size_t size) {
  if (!buffer || size == 0)
    return C_REST_ERROR_GENERIC;
  /* Strict C89 fallback: */
  {
    size_t i;
    char *buf = (char *)buffer;
    for (i = 0; i < size; ++i) {
      buf[i] = (char)(rand() % 256);
    }
  }
  return C_REST_OK;
}

c_rest_error_t c_rest_get_last_error(int *out_error) {
  if (!out_error)
    return C_REST_ERROR_GENERIC;
  *out_error = errno;
  return C_REST_OK;
}

c_rest_error_t c_rest_socket_recv(c_rest_socket_t sock, void *buf, size_t len,
                                  size_t *out_read) {
  ssize_t ret;
  if (!buf || !out_read)
    return C_REST_ERROR_GENERIC;
  *out_read = 0;
  ret = recv((int)(ptrdiff_t)sock, buf, len, 0);
  if (ret <= 0)
    return C_REST_ERROR_GENERIC;
  *out_read = (size_t)ret;
  return C_REST_OK;
}

c_rest_error_t c_rest_socket_send(c_rest_socket_t sock, const void *buf,
                                  size_t len, size_t *out_written) {
  ssize_t ret;
#ifdef C_REST_TESTING_MALLOC_HOOK
  int intercepted = 0;
  c_rest_error_t seam_rc;
#endif
  if (!buf || !out_written)
    return C_REST_ERROR_GENERIC;
  *out_written = 0;
#ifdef C_REST_TESTING_MALLOC_HOOK
  seam_rc = crf_seam_socket_send(len, out_written, &intercepted);
  if (intercepted)
    return seam_rc;
#endif
#ifdef MSG_NOSIGNAL
  ret = send((int)(ptrdiff_t)sock, buf, len, MSG_NOSIGNAL);
#elif defined(SO_NOSIGPIPE)
  {
    int val = 1;
    setsockopt((int)(ptrdiff_t)sock, SOL_SOCKET, SO_NOSIGPIPE, &val,
               sizeof(val));
    ret = send((int)(ptrdiff_t)sock, buf, len, 0);
  }
#else
  ret = send((int)(ptrdiff_t)sock, buf, len, 0);
#endif
  if (ret <= 0)
    return C_REST_ERROR_GENERIC;
  *out_written = (size_t)ret;
  return C_REST_OK;
}
