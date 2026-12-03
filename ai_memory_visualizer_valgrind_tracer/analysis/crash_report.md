# Crash Report: crash_example.c

## 1. Description of the crash

```
$ ./crash_example
crash_example: deterministic NULL dereference (segmentation fault)
  requesting n=0
Segmentation fault (core dumped)
$ echo $?
139
```

Exit status `139 = 128 + 11`: the process was killed by signal 11, **SIGSEGV**. The line `nums[0]=...` is never printed, so the program dies before line 34.

Evidence collected:

**gdb**

```
Program received signal SIGSEGV, Segmentation fault.
0x000055555555528a in main () at crash_example.c:32
32          nums[0] = 42;
(gdb) p nums
$1 = (int *) 0x0
(gdb) p n
$2 = 0
```

**Valgrind**

```
Invalid write of size 4
   at main (crash_example.c:32)
 Address 0x0 is not stack'd, malloc'd or (recently) free'd
Process terminating with default action of signal 11 (SIGSEGV)
 Access not within mapped region at address 0x0
```

---

## 2. Root cause analysis

The causal chain, step by step:

1. `main` sets `n = 0` (line 25) and calls `allocate_numbers(0)` (line 30).
2. In `allocate_numbers`, the guard `if (n <= 0) return NULL;` (lines 9–10) is true. The function returns `NULL` **by design**, before any `malloc`. No heap memory is ever allocated.
3. `main` stores that value: `nums = NULL`.
4. **`main` does not check the return value.** This is the root cause: the function's contract says "may return NULL", and the caller ignores it.
5. Line 32, `nums[0] = 42;`, is the same as `*(nums + 0) = 42;`, so it writes 4 bytes (`sizeof(int)`) to address `0x0`.
6. Address 0 belongs to a page that is never mapped in a Linux process. The CPU's MMU finds no valid mapping for that virtual address and raises a page fault; the kernel sees the address is not part of any mapped region and sends **SIGSEGV** to the process.
7. The default action for SIGSEGV is to terminate the process. Lines 34–37 never run.

The crash is **deterministic**: `n` is a constant `0`, so `allocate_numbers` returns `NULL` on every run, and address `0` is unmapped on every run. It does not depend on timing, input or ASLR.

The bug is not in `allocate_numbers`: returning `NULL` for an invalid size is correct, documented behaviour. The bug is the missing check in the caller.

---

## 3. Why the memory access is invalid

- `nums` does not point to any object. `NULL` is a value meaning "no object", not an address of memory.
- Valgrind's message "Address 0x0 is not stack'd, malloc'd or (recently) free'd" confirms the address does not belong to:
  - any stack frame (it is not a local variable),
  - any heap block (no `malloc` happened, step 2),
  - any recently freed block (so it is **not** a use-after-free).
- "Invalid **write** of size 4": the fault happens on the first access, which is the store of one `int`. The read on line 34 is never reached.
- Category: **NULL pointer dereference** (CERT EXP34-C: do not dereference null pointers).

About the "still reachable: 4,096 bytes" in the Valgrind leak summary: it is the stdout buffer that `printf` allocated (trace: `puts` -> `_IO_file_doallocate`). The process was killed before glibc could free it. It is not caused by the bug and is not a leak in the program's logic.

---

## 4. (Optional) Suggested fix: clearly labelled, not applied

Check the return value before using it:

```c
nums = allocate_numbers(n);
if (nums == NULL)
{
	fprintf(stderr, "allocate_numbers failed or n <= 0\n");
	return (1);
}
nums[0] = 42;
```

This keeps `allocate_numbers` unchanged and makes `main` respect its contract.

---

## 5. AI usage and corrections

AI tool used: Claude, to draft a first explanation of the crash. Each claim was checked with gdb and Valgrind.

### Correction 1 (incorrect): "`malloc` failed and returned NULL"

- **AI first-pass hypothesis:** the crash happens because `malloc` ran out of memory.
- **Evidence:** Valgrind's heap summary shows only **1** allocation, the 4,096-byte stdout buffer. The program's `malloc` on line 12 was **never called**.
- **Correction:** `NULL` came from the explicit guard `if (n <= 0) return NULL;`, not from an allocation failure. Both paths return `NULL`, but saying "malloc failed" points the reader to the wrong line.

### Correction 2 (misleading): "the crash is random / depends on memory state"

- **Correction:** the access is to address `0x0`, which is never mapped. The crash happens on every run, at the same instruction (line 32). It is not a sometimes-crash like a use-after-free.

### Correction 3 (incomplete): "Valgrind found a memory leak too"

- **Correction:** the 4,096 bytes "still reachable" are the stdio buffer, left allocated only because the process was killed by the signal. "Still reachable" means a pointer to the block still existed at exit; it is not "definitely lost".
