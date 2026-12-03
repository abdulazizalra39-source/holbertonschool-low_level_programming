# Memory Maps

Programs analysed: `stack_example.c` (mandatory), `aliasing_example.c` (mandatory), `heap_example.c` (optional, included).
Build: `make` (flags `-Wall -Wextra -Werror -pedantic -std=gnu89 -g`), x86-64 Linux.
Addresses below come from real runs; they change between runs (ASLR), the relative layout does not.

---

## 1. stack_example.c — recursion and stack frames

### What the program does

`main` calls `walk_stack(0, 3)`. `walk_stack` stores `marker = depth * 10`, calls `dump_frame("enter", depth)`, recurses until `depth == 3`, then on the way back calls `dump_frame("exit", depth)`. No heap memory is used at all.

### Observed output (one run)

| depth | `&marker` (walk_stack) | `&local_int` (dump_frame) | `local_buf` (dump_frame) |
|---|---|---|---|
| 0 | `0x7ffecc586294` | `0x7ffecc586244` | `0x7ffecc586250` |
| 1 | `0x7ffecc586264` | `0x7ffecc586214` | `0x7ffecc586220` |
| 2 | `0x7ffecc586234` | `0x7ffecc5861e4` | `0x7ffecc5861f0` |
| 3 | `0x7ffecc586204` | `0x7ffecc5861b4` | `0x7ffecc5861c0` |

The `exit` lines print exactly the same addresses and values as the `enter` lines for the same depth.

### Step-by-step memory map

Stack grows **downward** (towards lower addresses). Each line is one stack frame.

```
Step 1  main() running
  [main]                         (no locals of interest)

Step 2  walk_stack(0,3) entered
  [main]
  [walk_stack d=0]  marker=0     @ ...294

Step 3  dump_frame("enter",0) entered
  [main]
  [walk_stack d=0]  marker=0     @ ...294
  [dump_frame d=0]  local_int=100 @ ...244
                    local_buf="A" @ ...250   (16 bytes, only [0] and [1] written)
                    p_local=&local_int  -> points INTO this same frame

Step 4  dump_frame returns  -> its frame is popped
  [main]
  [walk_stack d=0]  marker=0
  (local_int, local_buf, p_local are now dead: their lifetime ended at the '}' of dump_frame)

Step 5  walk_stack(1,3) entered (recursive call)
  [main]
  [walk_stack d=0]  marker=0     @ ...294
  [walk_stack d=1]  marker=10    @ ...264   <- a NEW, separate 'marker'

Step 6..  same pattern for d=2 (marker=20 @ ...234) and d=3 (marker=30 @ ...204)
  Maximum depth: 4 walk_stack frames alive at once + 1 dump_frame frame.

Step 7  unwinding: dump_frame("exit",3), walk_stack(3) returns, then d=2, d=1, d=0
  Each walk_stack frame is popped in reverse order (LIFO). When walk_stack(0) returns,
  no 'marker' exists any more.
```

### Lifetimes (explicit)

| Object | Storage | Created | Destroyed |
|---|---|---|---|
| `marker` (one per call) | stack, frame of that `walk_stack` call | entry of that call | `}` of that call |
| `local_int` | stack, `dump_frame` frame | entry of `dump_frame` | return of `dump_frame` |
| `local_buf[16]` | stack, `dump_frame` frame | entry of `dump_frame` | return of `dump_frame` |
| `p_local` | stack, `dump_frame` frame | entry of `dump_frame` | return of `dump_frame` |
| `label` string literals `"enter"`, `"exit"` | read-only data (.rodata), not stack, not heap | program load | program exit |

### Pointer relationships

- `p_local == &local_int` (both print the same address). `p_local` is an alias of `local_int` and it is valid only while `dump_frame` is running, because both live in the same frame. It is never returned, so there is no dangling pointer in this program.
- `label` points to a string literal in read-only memory, not to the caller's stack.

### Why the "exit" addresses equal the "enter" addresses

At depth `d`, both `dump_frame` calls are made from the same `walk_stack(d)` frame, so the stack pointer is at the same place both times. The second `dump_frame` frame is built in exactly the same bytes as the first one. This does **not** mean the first frame "survived": it was destroyed and a new frame was created in the same location. `local_int` prints the same value only because the code assigns `100 + depth` again.

### Frame size check

`marker` addresses differ by `0x30` (48 bytes) per recursion level. The disassembly confirms it: `walk_stack` reserves `sub $0x20,%rsp` (32 bytes for locals/arguments/canary) + 8 bytes saved `rbp` + 8 bytes return address = 48 bytes. `dump_frame` reserves `0x40` bytes for its locals.

---

## 2. aliasing_example.c — two pointers, one heap block

### Step-by-step memory map

```
Step 1  main entry
  STACK [main]: a=NULL  b=NULL  n=5
  HEAP : (nothing)

Step 2  make_numbers(5) running (line 12-17)
  STACK [make_numbers]: n=5, i, arr=0x...2b0
  HEAP  block #1 @0x...2b0, 20 bytes (5 ints): [0, 11, 22, 33, 44]
  Owner: arr (local to make_numbers)

Step 3  make_numbers returns (line 19 -> 30)
  make_numbers frame popped: 'arr' and 'i' no longer exist.
  The HEAP block is NOT freed by the return. Its address is copied into a.
  STACK [main]: a=0x...2b0  b=NULL
  HEAP  block #1 alive. Owner: a.

Step 4  b = a  (line 34)
  STACK [main]: a=0x...2b0  b=0x...2b0     <- aliasing: 2 pointers, 1 block
  b is NOT a copy of the array, it is a copy of the address.
  a[2] and b[2] are the same int (22).

Step 5  free(a)  (line 38)
  HEAP  block #1 returned to the allocator -> its lifetime ENDS.
  STACK [main]: a=0x...2b0 (dangling)  b=0x...2b0 (dangling)
  free() does not change a or b: both still hold the old address.

Step 6  printf b (line 40)
  Only the pointer VALUE is printed (%p). No memory is dereferenced -> this line is legal.

Step 7  b[2] (line 42)  -> read of 4 bytes at block+8  -> USE-AFTER-FREE (read)
Step 8  b[3] = 1234 (line 44) -> write of 4 bytes at block+12 -> USE-AFTER-FREE (write)
Step 9  b[3] (line 45) -> read at block+12 -> USE-AFTER-FREE (read)
Step 10 return 0: nothing is leaked (the block was freed once), but 3 invalid accesses happened.
```

### Ownership

- Allocated by `make_numbers`, ownership transferred to `main` through the return value.
- After `b = a`, two pointers alias the block, but only **one** `free` is allowed. The program frees it through `a`, which ends the block's life for **both** names. The error is assuming `b` is still usable because `b` itself was never freed.

---

## 3. heap_example.c — structs with heap members (optional)

```
After person_new("Alice", 30) and person_new("Bob", 41):

STACK [main]: alice=0x...080   bob=0x...120

HEAP:
  Person(alice) @0x...080 (16 bytes) { name=0x...0d0, age=30 }
  "Alice\0"     @0x...0d0 (6 bytes)  <- owned through alice->name
  Person(bob)   @0x...120 (16 bytes) { name=0x...170, age=41 }
  "Bob\0"       @0x...170 (4 bytes)  <- owned through bob->name
```

- `bob`: `free(bob->name)` then `free(bob)`: correct order, the inner block is freed while the pointer to it is still reachable.
- `alice`: `person_free_partial(alice)` frees only the `Person` struct. The only pointer to `"Alice\0"` was `alice->name`, which lived **inside** the freed struct. Once the struct is freed, nothing in the program can reach that 6-byte block any more -> leak due to lost ownership.

---

## 4. AI usage and corrections

AI tool used: Claude, to draft first-pass memory maps from the source code. Every claim was then checked against a real run, Valgrind and the disassembly.

### Correction 1 (incorrect): "a freed block still contains its old values"

- **AI first-pass hypothesis:** after `free(a)`, reading `b[2]` "will still print 22, because `free` does not erase memory".
- **Evidence:** under Valgrind it printed `22`, but a normal run printed `reading b[2]=1074340447`.
- **Why the hypothesis was wrong:** `free` does not promise to keep or erase the bytes. glibc's allocator reuses the first bytes of a freed chunk for its own bookkeeping (free-list pointer and key), which overwrote `b[2]`'s bytes. Valgrind replaces `malloc`/`free` with its own versions and keeps freed blocks in quarantine, so the old value happened to survive there. The correct statement is: the value read after free is **undefined**; it may look correct, look like garbage, or crash.

### Correction 2 (misleading): "line 40 is also a use-after-free"

- **AI first-pass hypothesis:** printing `b` on line 40 is already an invalid access.
- **Why it is wrong:** `%p` prints the pointer's own value, which lives on `main`'s stack and is still valid. Only dereferencing (`b[2]`, `b[3]`) touches the freed heap block. Valgrind confirms this: it reports lines 42, 44 and 45 only.

### Correction 3 (incomplete): "the second stack frame is the same frame"

- **AI first-pass hypothesis:** because "exit" prints the same addresses as "enter", `dump_frame`'s variables "stay on the stack" between the two calls.
- **Correction:** they are two different frames built in the same bytes (see section 1). The first frame's lifetime ended at its `return`.
