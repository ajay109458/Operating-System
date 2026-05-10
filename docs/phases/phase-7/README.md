# Phase 7 — Processes & IPC

## Overview

Phase 7 completes the process management layer and adds inter-process
communication primitives.  By the end of this phase, NovOS can:

- Fork a process (copy-on-write address space cloning)
- Load and execute ELF64 binaries
- Exit and wait (zombie reaping, SIGCHLD)
- Send and receive POSIX signals (pending/blocked bitmask model)
- Communicate via anonymous pipes, semaphores, mutexes, and condition variables

---

## 1. Process Model

### 1.1 The Process Control Block (PCB)

Every process is represented by a `process_t` (`kernel/proc/process.h`).
Key fields:

| Field | Purpose |
|---|---|
| `pid` / `ppid` | POSIX process identity |
| `thread` | The kernel thread executing this process |
| `pml4_phys` | CR3 value — the root of this process's page tables |
| `first_child` / `next_sibling` | Intrusive linked-list of child processes |
| `sig_pending` / `sig_blocked` | 32-bit signal bitmasks |
| `sigactions[NSIG]` | Per-signal disposition (handler / SIG_DFL / SIG_IGN) |
| `fds[PROC_MAX_FDS]` | Open file-descriptor table |
| `brk` / `brk_start` | Current and initial heap break |

### 1.2 PID Allocator

`kernel/proc/pid.c` maintains a 1024-bit bitmap.  `pid_alloc()` finds the
first clear bit with `__builtin_ctzll`, sets it, and returns the PID.
`pid_free()` asserts the bit was set (double-free guard), then clears it.

---

## 2. Fork — Copy-on-Write

`proc_fork()` (`kernel/proc/fork.c`):

1. Creates a new PCB via `proc_create()`.
2. Calls `copy_page_tables(dst_pml4, src_pml4)`:
   - Walks PML4 indices 0–255 (user half).
   - Allocates fresh PDPT/PD/PT pages for the child.
   - For each 4 KB leaf PTE, marks **both** parent and child PTEs
     **read-only** and sets the `PTE_COW` flag (bit 9, a software-defined
     available bit).
   - Kernel indices 256–511 are copied by reference (shared kernel mappings).
3. Flushes the TLB (`vmm_flush_tlb_all()`).
4. Copies the FD table and signal dispositions.
5. Creates a kernel thread for the child; patches its `RAX` context register
   to 0 (so the child returns 0 from `fork()`).

### Copy-on-Write Page Fault

When either process writes to a CoW page, the hardware raises a page fault
(error code bit 1 = write, bit 0 = present).  The fault handler checks
`PTE_COW`:

```
if (PTE_COW set) {
    pa_new = pmm_alloc_page();
    memcpy(pa_new, pa_old, PAGE_SIZE);
    replace PTE with writable, non-CoW entry pointing to pa_new;
    INVLPG(faulting_vaddr);
}
```

> **Exercise 7-1**: Implement this CoW fault handler in `exceptions.c`.
> Hint: check `error_code & 3 == 3` (write to present page) and then
> look up the PTE with `vmm_virt_to_phys` extended to return the PTE pointer.

---

## 3. Exec — ELF Loader

`proc_exec_elf(elf_data, elf_size, argv, envp)` (`kernel/proc/exec.c`):

1. Validates the ELF64 header (magic, class, machine type).
2. Allocates a **fresh address space** (`vmm_new_address_space()`).
3. Maps each `PT_LOAD` segment:
   - Allocates physical pages (zeroed for BSS).
   - Copies file bytes for the initialised portion.
   - Sets PTE flags from `p_flags` (R/W/X).
4. Maps an 8 MB user stack at the top of user space.
5. Builds the `argc`/`argv`/`envp` ABI on the user stack (strings first,
   then pointer arrays, then `argc` at the lowest address — the System V
   AMD64 ABI's initial stack layout).
6. Updates `thread->context.rip` = entry point, `thread->context.rsp` = SP.

---

## 4. Exit & Wait

### proc_exit (`kernel/proc/exit.c`)

1. Records `exit_code`, sets state to `PROC_ZOMBIE`.
2. **Reparents** all children to `g_init_proc` (PID 1).  If any child is
   already a zombie, wakes init so it can reap it.
3. Wakes the parent thread (it may be sleeping in `waitpid()`).
4. Sends `SIGCHLD` to the parent.
5. Sets the kernel thread state to `THREAD_ZOMBIE` and calls `schedule()`.

### proc_waitpid

Loops looking for a zombie child matching `pid` (-1 = any).
If found, extracts `exit_code`, removes the child from the sibling list,
calls `proc_destroy()`, and returns the child's PID.
If not found and `WNOHANG` is not set, calls `thread_block()`.

```c
// wstatus encoding (POSIX)
#define W_EXITCODE(ret)  ((ret) << 8)    // normal exit
#define WEXITSTATUS(s)   (((s) >> 8) & 0xFF)
#define WIFEXITED(s)     (((s) & 0xFF) == 0)
```

---

## 5. Signals

NovOS implements a POSIX-compatible subset of signals.

### 5.1 Sending

`proc_signal_send(target, signo)` sets the bit `1 << signo` in
`target->sig_pending`.  `SIGKILL` and `SIGSTOP` are always delivered (they
cannot be blocked).  If the target is `THREAD_BLOCKED` or `THREAD_SLEEPING`,
it is unblocked so it can process the signal on the next scheduler tick.

### 5.2 Delivery

`proc_signal_deliver()` is called on **every return from kernel mode**
(syscall exit, interrupt return to user).  It computes:

```c
uint32_t deliverable = proc->sig_pending & ~proc->sig_blocked;
```

and processes **one** signal per return (avoids unbounded latency).

Default actions:

| Action | Signals |
|---|---|
| `SIG_ACTION_TERM` | SIGHUP, SIGINT, SIGTERM, SIGPIPE, … |
| `SIG_ACTION_CORE` | SIGSEGV, SIGILL, SIGBUS, SIGFPE, … |
| `SIG_ACTION_STOP` | SIGSTOP, SIGTSTP |
| `SIG_ACTION_CONT` | SIGCONT |
| `SIG_ACTION_IGN`  | SIGCHLD (default: ignore) |

### 5.3 Blocking and Masking

`proc_sigprocmask(how, set, oldset)` modifies `sig_blocked`:

```c
SIG_BLOCK    → sig_blocked |=  mask;
SIG_UNBLOCK  → sig_blocked &= ~mask;
SIG_SETMASK  → sig_blocked  =  mask;
```

`SIGKILL` and `SIGSTOP` are stripped from any mask — they can never be
blocked.

---

## 6. IPC Primitives

All four primitives live in `kernel/proc/ipc/`.  They share the
`wait_queue_t` infrastructure from `waitqueue.h`.

### 6.1 Wait Queue

A wait queue is a **LIFO stack of stack-allocated `wait_node_t` records**.
Each sleeping thread embeds one node on its own kernel stack — no heap
allocation is needed.

The critical protocol for blocking:

```
IRQs disabled (CLI)
while (condition not satisfied) {
    wq_add(&queue, &node);           // add self to wait list
    g_current_thread->state = BLOCKED;  // mark blocked BEFORE re-enabling
    irq_restore(rflags);            // re-enable — any concurrent wakeup
                                    // now sees BLOCKED and enqueues us
    schedule();                     // switch away
    rflags = irq_save();            // re-disable for next loop iteration
    wq_remove(&queue, &node);       // defensive cleanup
}
IRQs restored (STI)
```

This pattern prevents the **lost-wakeup** race: if a wakeup arrives between
the condition check and the block, it finds the thread BLOCKED and
re-enqueues it, so `schedule()` will pick it up almost immediately.

### 6.2 Pipe

```
+--------+--------+--------+     ring buffer     +--------+
| write  | write  | write  | ──────────────────► | read   |
|  end   |  end   |  end   |     4 KB FIFO       |  end   |
+--------+--------+--------+                     +--------+
  pipe_write()                                   pipe_read()
```

- `pipe_read` blocks while `len == 0` and write end is open.
- `pipe_write` blocks while `len == PIPE_BUF_SIZE` (buffer full).
- Closing the write end sends **EOF** to blocked readers.
- Closing the read end sends **-EPIPE** to blocked writers.

### 6.3 Semaphore

```
sem_down (P):                     sem_up (V):
  if count > 0:                     count++
    count--                         wake one waiter (if any)
  else:
    block until count > 0
```

`sem_try_down` is the non-blocking variant (returns `false` if count == 0).

### 6.4 Mutex

A non-recursive binary mutex with **simplified priority inheritance**:
when thread A blocks on a mutex held by thread B and A's MLFQ level is
higher priority (lower number), B's `mlfq_level` is promoted to 0.  This
prevents B from being demoted while holding a lock that A urgently needs.

```c
mutex_lock(&m);
// ... critical section ...
mutex_unlock(&m);
```

### 6.5 Condition Variable (Mesa semantics)

```c
// Producer
mutex_lock(&m);
buffer[head] = item;
condvar_signal(&cv);    // wake one consumer
mutex_unlock(&m);

// Consumer — ALWAYS re-test in a while loop
mutex_lock(&m);
while (buffer_empty())
    condvar_wait(&cv, &m);  // atomically releases m, blocks, re-acquires m
item = buffer[tail];
mutex_unlock(&m);
```

`condvar_wait` must atomically release the mutex and block.  NovOS does
this by disabling IRQs, adding itself to the condvar's wait queue, setting
state=BLOCKED, **then** unlocking the mutex (using the IRQ-disabled
`_mutex_unlock_irqdisabled` variant), and only then calling `schedule()`.

---

## 7. Exercises

### Beginner

**7-B1** — Implement `proc_fork()` with the `fork()`/`waitpid()` dance:
create a child that prints "hello from child" and exits, and have the parent
wait for it and print the exit code.

**7-B2** — Use a semaphore to implement a counting resource pool (e.g., limit
concurrent "database connections" to 3 in a multi-threaded kernel test).

### Intermediate

**7-I1** — Implement the CoW page-fault handler in `exceptions.c` and verify
with a test that modifies a variable after `fork()` and checks that parent
and child have independent copies.

**7-I2** — Implement a bounded producer–consumer queue using a mutex +
two condition variables (one for "not empty", one for "not full").  Write
a kernel-space unit test with 2 producer threads and 3 consumer threads.

### Advanced

**7-A1** — Implement transitive priority inheritance for the mutex: if A
blocks on mutex held by B, and B blocks on another mutex held by C, then C's
priority should also be boosted to A's level.  This requires a
"lock dependency graph" traversal.

**7-A2** — Implement `SIGALRM` using the PIT tick counter: `sys_alarm(n)`
sends `SIGALRM` to the calling process after `n` seconds.  Store
`alarm_tick = g_pit_ticks + n * 1000` in the PCB and check it in
`scheduler_tick()`.

**7-A3** — Extend `proc_waitpid` to support `WUNTRACED`: also return when a
child process is **stopped** (state = `PROC_STOPPED`), not just when it exits.
Encode the stop status as `(signo << 8) | 0x7F` in `wstatus`.

---

## 8. Milestone Checklist

- [ ] `proc_init()` creates the idle process (PID 0) and init stub (PID 1)
- [ ] `proc_fork()` produces a runnable child with a separate address space
- [ ] CoW fault handler copies a page on first write after fork
- [ ] `proc_exec_elf()` loads a minimal ELF; child returns from SYSRET to entry
- [ ] `proc_exit()` / `proc_waitpid()` work: no zombie leaks
- [ ] `proc_signal_send()` + `proc_signal_deliver()` terminate a process on SIGTERM
- [ ] `pipe_write` / `pipe_read` transfer data between two kernel threads
- [ ] `semaphore` correctly limits concurrent access in a multi-thread test
- [ ] `mutex` + `condvar` producer–consumer example produces correct output

---

## Further Reading

- *The Design and Implementation of the FreeBSD Operating System* — Chapter 4 (Process Management), Chapter 11 (IPC)
- *Understanding the Linux Kernel* — McKusick et al., Chapter 3 (Processes)
- POSIX.1-2017 — `fork(2)`, `execve(2)`, `waitpid(2)`, `signal(2)`, `pipe(2)`
- Dijkstra, E.W. — "Co-operating sequential processes" (1965) — semaphore paper
- Hoare, C.A.R. — "Monitors: An Operating System Structuring Concept" (1974)
