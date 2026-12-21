/* clang-format off */
#include "c_rest_testing_mocks.h"
#include "c_rest_error.h"
#include "c_rest_mem.h"
#include "c_rest_platform.h"

#include <stdlib.h>
#include <string.h>
#include "c_rest_log.h"
#include <stdio.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#ifndef C_REST_NO_THREADS
#include <process.h>
#endif
/* clang-format on */

/*
 * Implementation of Windows platform layer.
 */

c_rest_error_t c_rest_platform_init(void) {
  WSADATA wsaData;
  int res = WSAStartup(MAKEWORD(2, 2), &wsaData);
  if (res != 0)
    return C_REST_ERROR_NETWORK;
  return C_REST_OK;
}

c_rest_error_t c_rest_platform_cleanup(void) {
  int res = WSACleanup();
#ifdef C_REST_TESTING_MALLOC_HOOK
  c_rest_error_t seam_rc = crf_seam_platform_cleanup_hook();
  if (seam_rc != C_REST_OK)
    return seam_rc;
#endif
  if (res != 0)
    return C_REST_ERROR_NETWORK;
  return C_REST_OK;
}

c_rest_error_t c_rest_socket_create(c_rest_socket_t *out_sock) {
  SOCKET sock;
  if (!out_sock)
    return C_REST_ERROR_GENERIC;

  sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (sock == INVALID_SOCKET)
    return C_REST_ERROR_NETWORK;
  *out_sock = (c_rest_socket_t)sock;
  return C_REST_OK;
}

c_rest_error_t c_rest_socket_bind(c_rest_socket_t sock, const char *host,
                                  unsigned short port) {
  struct sockaddr_in addr;
  SOCKET s = (SOCKET)sock;
  int res;
  unsigned int b0 = 0, b1 = 0, b2 = 0, b3 = 0;
  char tail = '\0';
  unsigned char *ip_bytes;

  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  if (!host)
    return C_REST_ERROR_GENERIC;
#if defined(_MSC_VER)
  if (sscanf_s(host, "%u.%u.%u.%u%c", &b0, &b1, &b2, &b3, &tail, 1) != 4 ||
      (b0 | b1 | b2 | b3) > 255U)
    return C_REST_ERROR_GENERIC;
#else
  if (sscanf(host, "%u.%u.%u.%u%c", &b0, &b1, &b2, &b3, &tail) != 4 ||
      (b0 | b1 | b2 | b3) > 255U)
    return C_REST_ERROR_GENERIC;
#endif
  ip_bytes = (unsigned char *)&addr.sin_addr.s_addr;
  ip_bytes[0] = (unsigned char)b0;
  ip_bytes[1] = (unsigned char)b1;
  ip_bytes[2] = (unsigned char)b2;
  ip_bytes[3] = (unsigned char)b3;

  res = bind(s, (struct sockaddr *)&addr, sizeof(addr));
  if (res == SOCKET_ERROR) {
    return C_REST_ERROR_GENERIC;
  }

  return C_REST_OK;
}

c_rest_error_t c_rest_socket_listen(c_rest_socket_t sock, int backlog) {
  SOCKET s = (SOCKET)sock;
  int res = listen(s, backlog);
  if (res == SOCKET_ERROR) {
    return C_REST_ERROR_GENERIC;
  }
  return C_REST_OK;
}

c_rest_error_t c_rest_socket_accept(c_rest_socket_t server_sock,
                                    c_rest_socket_t *out_client_sock) {
  SOCKET s = (SOCKET)server_sock;
  SOCKET client;
  struct sockaddr_in client_addr;
  int addr_len = sizeof(client_addr);

  if (!out_client_sock)
    return C_REST_ERROR_GENERIC;

  client = accept(s, (struct sockaddr *)&client_addr, &addr_len);
  if (client == INVALID_SOCKET) {
    return C_REST_ERROR_GENERIC;
  }

  *out_client_sock = (c_rest_socket_t)client;
  return C_REST_OK;
}

c_rest_error_t c_rest_socket_set_nonblocking(c_rest_socket_t sock,
                                             int nonblocking) {
  SOCKET s = (SOCKET)sock;
  u_long mode = nonblocking ? 1 : 0;
  int res = ioctlsocket(s, (long)FIONBIO, &mode);
  if (res != NO_ERROR) {
    return C_REST_ERROR_GENERIC;
  }
  return C_REST_OK;
}

c_rest_error_t c_rest_socket_close(c_rest_socket_t sock) {
  SOCKET s = (SOCKET)sock;
  int res = closesocket(s);
  if (res == SOCKET_ERROR) {
    return C_REST_ERROR_GENERIC;
  }
  return C_REST_OK;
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
  HANDLE hThread = (HANDLE)thread;
  if (!hThread || hThread == INVALID_HANDLE_VALUE)
    return C_REST_ERROR_GENERIC;
  return C_REST_ERROR_NOT_SUPPORTED;
}

c_rest_error_t c_rest_mutex_create(c_rest_mutex_t *out_mutex) {
  int *m;
  if (!out_mutex)
    return C_REST_ERROR_GENERIC;
  if (C_REST_MALLOC(sizeof(int), &m) != 0)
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
  if (C_REST_MALLOC(sizeof(int), &c) != 0)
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

static NO_DISCARD c_rest_error_t __stdcall thread_wrapper(void *arg) {
  c_rest_error_t rc;
  struct thread_wrapper_args *args = (struct thread_wrapper_args *)arg;
  c_rest_thread_fn fn = args->func;
  void *fn_arg = args->arg;
  C_REST_FREE((void *)(args));
  rc = fn(fn_arg);
  if (rc != C_REST_OK)
    return rc;
  return C_REST_OK;
}

c_rest_error_t c_rest_thread_create(c_rest_thread_t *out_thread,
                                    c_rest_thread_fn func, void *arg) {
  HANDLE hThread;
  unsigned threadID;
  struct thread_wrapper_args *args;

  if (!out_thread || !func)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(struct thread_wrapper_args), &(args)) != 0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

  args->func = func;
  args->arg = arg;

  hThread = (HANDLE)_beginthreadex(
      NULL, 0, (unsigned(__stdcall *)(void *))(void (*)(void))thread_wrapper,
      args, 0, &threadID);
  if (!hThread) {
    C_REST_FREE((void *)(args));
    return C_REST_ERROR_GENERIC;
  }

  *out_thread = (c_rest_thread_t)hThread;
  return C_REST_OK;
}

c_rest_error_t c_rest_thread_join(c_rest_thread_t thread) {
  HANDLE hThread = (HANDLE)thread;
  DWORD res;
  c_rest_error_t rc = C_REST_OK;

  if (!hThread || hThread == INVALID_HANDLE_VALUE)
    return C_REST_ERROR_GENERIC;

  res = WaitForSingleObject(hThread, INFINITE);
  if (res != WAIT_OBJECT_0) {
    rc = C_REST_ERROR_GENERIC;
    goto cleanup;
  }

cleanup:
  CloseHandle(hThread);
  return rc;
}

c_rest_error_t c_rest_mutex_create(c_rest_mutex_t *out_mutex) {
  CRITICAL_SECTION *cs;

  if (!out_mutex)
    return C_REST_ERROR_GENERIC;

  if (C_REST_MALLOC(sizeof(CRITICAL_SECTION), &cs) != 0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

  InitializeCriticalSection(cs);
  *out_mutex = (c_rest_mutex_t)cs;
  return C_REST_OK;
}

c_rest_error_t c_rest_mutex_lock(c_rest_mutex_t mutex) {
  CRITICAL_SECTION *cs = (CRITICAL_SECTION *)mutex;
  if (!cs)
    return C_REST_ERROR_GENERIC;

  EnterCriticalSection(cs);
  return C_REST_OK;
}

c_rest_error_t c_rest_mutex_unlock(c_rest_mutex_t mutex) {
  CRITICAL_SECTION *cs = (CRITICAL_SECTION *)mutex;
  if (!cs)
    return C_REST_ERROR_GENERIC;

  LeaveCriticalSection(cs);
  return C_REST_OK;
}

c_rest_error_t c_rest_mutex_destroy(c_rest_mutex_t mutex) {
  CRITICAL_SECTION *cs = (CRITICAL_SECTION *)mutex;
  if (!cs)
    return C_REST_ERROR_GENERIC;

  DeleteCriticalSection(cs);
  C_REST_FREE((void *)(cs));
  return C_REST_OK;
}

/* Cond vars are not trivial on pre-Vista windows natively.
 * We can implement a naive approach for MSVC 2005 compatibility.
 */
struct cond_impl {
  HANDLE events[2];
  unsigned int waiters_count;
  CRITICAL_SECTION waiters_count_lock;
};

c_rest_error_t c_rest_cond_create(c_rest_cond_t *out_cond) {
  struct cond_impl *cond;

  if (!out_cond)
    return C_REST_ERROR_GENERIC;

  *out_cond = (c_rest_cond_t)0;

  if (C_REST_MALLOC(sizeof(struct cond_impl), &cond) != 0) {
    return C_REST_LOG_ERR(C_REST_ERROR_GENERIC, "C_REST_MALLOC failed");
  }

  cond->waiters_count = 0;
  InitializeCriticalSection(&cond->waiters_count_lock);

  cond->events[0] =
      CreateEventA(NULL, FALSE, FALSE, NULL); /* Auto-reset signal */
  cond->events[1] = NULL;
  if (!cond->events[0]) {
    DeleteCriticalSection(&cond->waiters_count_lock);
    C_REST_FREE((void *)(cond));
    return C_REST_ERROR_GENERIC;
  }

  *out_cond = (c_rest_cond_t)cond;
  return C_REST_OK;
}

c_rest_error_t c_rest_cond_wait(c_rest_cond_t c, c_rest_mutex_t m) {
  struct cond_impl *cond = (struct cond_impl *)c;
  CRITICAL_SECTION *cs = (CRITICAL_SECTION *)m;

  if (!cond || !m)
    return C_REST_ERROR_GENERIC;

  EnterCriticalSection(&cond->waiters_count_lock);
  cond->waiters_count++;
  LeaveCriticalSection(&cond->waiters_count_lock);

  LeaveCriticalSection(cs);

  WaitForSingleObject(cond->events[0], INFINITE);

  EnterCriticalSection(&cond->waiters_count_lock);
  cond->waiters_count--;
  LeaveCriticalSection(&cond->waiters_count_lock);

  EnterCriticalSection(cs);
  return C_REST_OK;
}

c_rest_error_t c_rest_cond_signal(c_rest_cond_t c) {
  struct cond_impl *cond = (struct cond_impl *)c;
  int have_waiters;

  if (!cond)
    return C_REST_ERROR_GENERIC;

  EnterCriticalSection(&cond->waiters_count_lock);
  have_waiters = cond->waiters_count > 0;
  LeaveCriticalSection(&cond->waiters_count_lock);

  if (have_waiters) {
    SetEvent(cond->events[0]);
  }

  return C_REST_OK;
}

c_rest_error_t c_rest_cond_destroy(c_rest_cond_t c) {
  struct cond_impl *cond = (struct cond_impl *)c;

  if (!cond)
    return C_REST_ERROR_GENERIC;

  CloseHandle(cond->events[0]);
  DeleteCriticalSection(&cond->waiters_count_lock);
  C_REST_FREE((void *)(cond));

  return C_REST_OK;
}
#endif

c_rest_error_t c_rest_process_create(c_rest_process_t *out_proc,
                                     const char *executable,
                                     char *const argv[]) {
  STARTUPINFOA si;
  PROCESS_INFORMATION pi;
  char cmdline[1024];
  char full_path[MAX_PATH];
  const char *target_exec = executable;
  int i = 0;
  size_t len = 0;

  if (!out_proc || !executable)
    return C_REST_ERROR_GENERIC;

#ifdef C_REST_TESTING_MALLOC_HOOK
  {
    c_rest_error_t seam_rc = crf_seam_fork_hook();
    if (seam_rc != C_REST_OK)
      return seam_rc;
  }
#endif

  memset(&si, 0, sizeof(si));
  si.cb = sizeof(si);
  memset(&pi, 0, sizeof(pi));

  cmdline[0] = '\0';

  if (SearchPathA(NULL, executable, ".exe", MAX_PATH, full_path, NULL) > 0) {
    target_exec = full_path;
  }

  /* Naive command line building - real implementation needs escaping */
  if (argv) {
    while (argv[i]) {
      size_t arg_len = strlen(argv[i]);
      if (len + arg_len + 2 < sizeof(cmdline)) {
#if defined(_MSC_VER) && _MSC_VER >= 1400
        strcat_s(cmdline, sizeof(cmdline), argv[i]);
        strcat_s(cmdline, sizeof(cmdline), " ");
#else
        strcat(cmdline, argv[i]);
        strcat(cmdline, " ");
#endif
        len += arg_len + 1;
      }
      i++;
    }
  }

  if (!CreateProcessA(target_exec, cmdline[0] ? cmdline : NULL, NULL, NULL,
                      FALSE, 0, NULL, NULL, &si, &pi)) {
    return C_REST_ERROR_GENERIC;
  }

  CloseHandle(pi.hThread);
  *out_proc = (c_rest_process_t)pi.hProcess;
  return C_REST_OK;
}

c_rest_error_t c_rest_process_wait(c_rest_process_t proc, int *out_exit_code) {
  HANDLE hProc = (HANDLE)proc;
  DWORD res;
  DWORD exit_code = 0;
  c_rest_error_t rc = C_REST_OK;

  if (!hProc || hProc == INVALID_HANDLE_VALUE)
    return C_REST_ERROR_GENERIC;

  res = WaitForSingleObject(hProc, INFINITE);
  if (res != WAIT_OBJECT_0) {
    rc = C_REST_ERROR_GENERIC;
    goto cleanup;
  }

  if (out_exit_code) {
    if (!GetExitCodeProcess(hProc, &exit_code)) {
      rc = C_REST_ERROR_GENERIC;
      goto cleanup;
    }
    *out_exit_code = (int)exit_code;
  }

cleanup:
  CloseHandle(hProc);
  return rc;
}

c_rest_error_t c_rest_timer_get_ms(unsigned long *out_ms) {
  if (!out_ms)
    return C_REST_ERROR_GENERIC;
#if defined(_WIN32_WINNT) && _WIN32_WINNT >= 0x0600
  *out_ms = (unsigned long)GetTickCount64();
#else
  *out_ms = GetTickCount();
#endif
  return C_REST_OK;
}

c_rest_error_t c_rest_sleep_ms(unsigned long ms) {
  Sleep((DWORD)ms);
  return C_REST_OK;
}

c_rest_error_t c_rest_random_get(void *buffer, size_t size) {
  if (!buffer || size == 0)
    return C_REST_ERROR_GENERIC;
  /* Basic placeholder for RNG - we can use rand for now or proper
   * CryptGenRandom */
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
  *out_error = (int)GetLastError();
  return C_REST_OK;
}

c_rest_error_t c_rest_socket_recv(c_rest_socket_t sock, void *buf, size_t len,
                                  size_t *out_read) {
  int ret;
  if (!buf || !out_read)
    return C_REST_ERROR_GENERIC;
  *out_read = 0;
  ret = recv((SOCKET)sock, (char *)buf, (int)len, 0);
  if (ret > 0) {
    *out_read = (size_t)ret;
    return C_REST_OK;
  }
  return C_REST_ERROR_GENERIC;
}

c_rest_error_t c_rest_socket_send(c_rest_socket_t sock, const void *buf,
                                  size_t len, size_t *out_written) {
  int ret;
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
  ret = send((SOCKET)sock, (const char *)buf, (int)len, 0);
  if (ret > 0) {
    *out_written = (size_t)ret;
    return C_REST_OK;
  }
  return C_REST_ERROR_GENERIC;
}
