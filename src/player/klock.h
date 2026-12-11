// Every call into the payload SDK's kernel and debugger helpers goes through these wrappers, never to the SDK directly.
//
// The SDK's kernel read and write (kernel_copyin, kernel_copyout and all that is built on them: the process copies, the
// memory protection, the library lookups, dlopen of a system library) drive one pipe and one socket pair of the
// process in several steps; mdbg_copyin and mdbg_copyout raise the process's own credentials for the call and put
// them back after it. None of that is per thread, and none of it may run in two threads at once: two interleaved
// kernel writes point the pipe at the wrong kernel address and can bring the PS5 down. So each wrapper holds one
// process-wide mutex for exactly one SDK call. A caller never holds it across sleeps, network or file I/O.
// tools/check_klock.py (run by make test) fails on a direct use of the SDK helpers outside klock.c.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

int kx_mdbg_copyout(pid_t pid, intptr_t addr, void *buf, size_t len);
int kx_mdbg_copyin(pid_t pid, const void *buf, intptr_t addr, size_t len);
int kx_proc_copyout(pid_t pid, intptr_t addr, void *buf, size_t len);
int kx_proc_copyin(pid_t pid, const void *buf, intptr_t addr, size_t len);
int kx_get_vmem_protection(pid_t pid, intptr_t addr, size_t len);
int kx_mprotect(pid_t pid, intptr_t addr, size_t len, int prot);
int kx_dynlib_handle(pid_t pid, const char *basename, uint32_t *handle);
intptr_t kx_dynlib_dlsym(pid_t pid, uint32_t handle, const char *sym);
void *kx_dlopen(const char *name, int flags);
uint32_t kx_get_fw_version(void);
/* Takes the mutex for good: called right before the process ends, so that no other thread is inside an SDK call
   when the process goes away. */
void klock_hold(void);
