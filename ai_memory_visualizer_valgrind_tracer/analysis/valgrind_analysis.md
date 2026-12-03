# Valgrind Analysis

Programs analysed: `heap_example.c`, `aliasing_example.c` (mandatory). `crash_example.c` is covered in `crash_report.md`.

Command used for every run:

```bash
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./<program>
```

- `--leak-check=full`: shows each leaked block with the stack trace of its `malloc`.
- `--show-leak-kinds=all`: also shows "still reachable" and "indirectly lost" blocks.
- `--track-origins=yes`: if an uninitialised value is used, shows where it came from.

Build note: with GCC 13, `make` refuses to build `aliasing_example` because GCC itself detects the bug at compile time (`-Werror=use-after-free` on lines 44 and 45). It was built with the same flags plus `-Wno-use-after-free` so the bug could be observed at runtime. On Ubuntu 20.04 (GCC 9) the Makefile builds it as is.

---

## 1. heap_example.c

### Valgrind output (relevant part)

```
HEAP SUMMARY:
    in use at exit: 6 bytes in 1 blocks
  total heap usage: 5 allocs, 4 frees, 4,138 bytes allocated

6 bytes in 1 blocks are definitely lost in loss record 1 of 1
   at malloc
   by person_new (heap_example.c:21)
   by main (heap_example.c:51)

LEAK SUMMARY:
   definitely lost: 6 bytes in 1 blocks
ERROR SUMMARY: 1 errors from 1 contexts
```

### Issue 1: memory leak, "definitely lost", 6 bytes

| | |
|---|---|
| Type | Memory leak, category **definitely lost** |
| Memory object | the string `"Alice\0"` (5 letters + `'\0'` = 6 bytes), allocated at line 21 during the call from line 51 |
| Owner | `alice->name`, a field stored **inside** the `Person` block of `alice` |
| Misuse | `person_free_partial(alice)` (line 69 -> line 41) frees the `Person` struct but never frees `p->name` first |

**Why it is "definitely lost":** after `free(p)` on line 41, the only pointer to the name block was inside memory that no longer belongs to the program. At exit, Valgrind scans the stack, globals and live heap blocks and finds **no pointer at all** to the 6-byte block. That is the definition of "definitely lost": leak due to lost ownership.

**Why the 5 allocations / 4 frees add up:** 4 program allocations (2 `Person` + 2 names) plus 1 allocation of 4,096 bytes made by `printf` for the stdout buffer (it is freed by glibc at exit). Program frees: `bob->name`, `bob`, `alice` = 3, plus the stdout buffer = 4. The only block never freed is `alice->name`.

**Why Bob is not reported:** `main` frees `bob->name` (line 66) **before** `bob` (line 67), while the pointer to the name is still reachable.

**What is NOT wrong here:** there is no invalid read or write: every access happens while its block is alive. The struct is freed correctly; the bug is only the missing inner `free`.

---

## 2. aliasing_example.c

### Valgrind output (relevant part)

```
Invalid read of size 4
   at main (aliasing_example.c:42)
 Address 0x4a7f088 is 8 bytes inside a block of size 20 free'd
   at free
   by main (aliasing_example.c:38)
 Block was alloc'd at
   at malloc
   by make_numbers (aliasing_example.c:12)
   by main (aliasing_example.c:30)

Invalid write of size 4
   at main (aliasing_example.c:44)
 Address 0x4a7f08c is 12 bytes inside a block of size 20 free'd   (same free / alloc trace)

Invalid read of size 4
   at main (aliasing_example.c:45)
 Address 0x4a7f08c is 12 bytes inside a block of size 20 free'd   (same free / alloc trace)

All heap blocks were freed -- no leaks are possible
ERROR SUMMARY: 3 errors from 3 contexts
```

### The memory object involved

One heap block of **20 bytes** = 5 `int` of 4 bytes, allocated in `make_numbers` (line 12). After `b = a` (line 34) the block has two names, `a` and `b`. `free(a)` (line 38) ends the lifetime of the block for **both** names.

### Issue 2: invalid read of size 4 (line 42) -> use-after-free (read)

- `b[2]` reads the `int` at offset `2 * 4 = 8` -> "8 bytes inside a block of size 20".
- "size 4" = one `int`.
- The block was freed at line 38, through the alias `a`. `b` was never freed explicitly, but it points to the same block, so it is a **dangling pointer**.

### Issue 3: invalid write of size 4 (line 44) -> use-after-free (write)

- `b[3] = 1234` writes 4 bytes at offset `3 * 4 = 12` -> "12 bytes inside".
- A write is more dangerous than a read: the freed chunk may already belong to the allocator's free list or to another allocation, so the write can corrupt heap metadata or someone else's data.

### Issue 4: invalid read of size 4 (line 45) -> use-after-free (read)

- `printf` reads `b[3]` again, same address as issue 3.

### Why there is no leak report

The block was freed exactly once (line 38). Valgrind's "no leaks are possible" is correct and does **not** mean the program is correct: lifetime errors and leaks are different categories.

### Why line 40 is not reported

`printf("%p", (void *)b)` reads the variable `b` (8 bytes on `main`'s stack, still alive). It does not dereference it. Holding a dangling pointer is not an error; **using** it is.

---

## 3. Classification summary

| # | Program:line | Valgrind message | Correct classification | Object |
|---|---|---|---|---|
| 1 | heap_example.c:21 (alloc) | 6 bytes definitely lost | Leak due to lost ownership (inner member not freed before its container) | `alice->name` |
| 2 | aliasing_example.c:42 | Invalid read of size 4 | Use-after-free (read through an alias) | 20-byte array, offset 8 |
| 3 | aliasing_example.c:44 | Invalid write of size 4 | Use-after-free (write through an alias) | 20-byte array, offset 12 |
| 4 | aliasing_example.c:45 | Invalid read of size 4 | Use-after-free (read) | 20-byte array, offset 12 |

No "uninitialised value" (`Conditional jump depends on uninitialised value`) errors were reported in either program: every value read had been written first.

---

## 4. AI usage and corrections

AI tool used: Claude, to give a first interpretation of each Valgrind message. Each interpretation was checked against the source and the memory maps.

### Correction 1 (incorrect): "both Alice and Bob leak"

- **AI first-pass hypothesis:** both persons leak their name because both are freed "partially".
- **Evidence:** Valgrind reports exactly **one** lost block of **6** bytes. Bob's name would be 4 bytes (`"Bob\0"`) and does not appear.
- **Correction:** `main` frees Bob manually and correctly (lines 66–67); only Alice goes through `person_free_partial`.

### Correction 2 (incomplete): "use-after-free = the program will crash"

- **AI first-pass hypothesis:** the invalid write on line 44 will make the program crash.
- **Evidence:** the program finishes normally and prints `wrote b[3]=1234`, both natively and under Valgrind.
- **Correction:** the freed chunk is still mapped memory owned by the process (the allocator keeps it for reuse), so the CPU does not fault. A use-after-free is **undefined behaviour**, not a guaranteed crash. Valgrind detects it because it tracks the state of each heap byte, not because the hardware complained.

### Correction 3 (misleading): "4,138 bytes allocated means the program leaked about 4 KB"

- **Correction:** 4,096 of those bytes are the stdout buffer allocated by `printf`, and they are freed at exit. "Total heap usage" counts everything ever allocated, not what is still held. The only leak is the 6 bytes in the leak summary.
