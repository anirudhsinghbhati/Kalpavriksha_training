# Memory Allocation Simulator

A command-line C program that simulates a contiguous memory pool and supports First Fit, Best Fit, and Worst Fit allocation strategies.

## Requirements

- GCC or Clang
- A C compiler that supports C11

## Build and Run

### Linux / macOS

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic memory_allocator.c -o memory_allocator
./memory_allocator
```

### Windows (MinGW-w64)

```powershell
gcc -std=c11 -Wall -Wextra -Wpedantic memory_allocator.c -o memory_allocator.exe
./memory_allocator.exe
```

The program first asks for a pool size in bytes (from 1 to 1,000,000), then asks you to select an allocation strategy.

## Menu

| Choice | Operation | Description |
|---|---|---|
| 1 | Allocate Memory | Reserves a contiguous region of the requested size and prints its allocation ID. |
| 2 | Release Memory | Frees an allocation using its ID. Adjacent free blocks are merged. |
| 3 | Resize Allocation | Changes an allocation's size. It can shrink, expand in place, or move to another free region. |
| 4 | Display Memory Map | Shows each allocated and free region, its size, and its starting offset. |
| 5 | Display Memory Statistics | Shows allocated/free bytes, block counts, largest free block, and external fragmentation. |
| 6 | Change Allocation Strategy | Switches between First Fit, Best Fit, and Worst Fit. |
| 7 | Exit | Frees the simulator's resources and exits. |

## Allocation Strategies

- **First Fit:** Uses the first free block that is large enough.
- **Best Fit:** Uses the smallest free block that is large enough.
- **Worst Fit:** Uses the largest free block that is large enough.

## Example Session

The following example uses a 100-byte memory pool and First Fit allocation.

```text
Enter memory pool size: 100
Select allocation strategy (1. First Fit, 2. Best Fit, 3. Worst Fit): 1
Strategy set to First Fit.

Choice: 1
Requested size: 30
Allocation successful. ID: 1, Start: 0, Size: 30

Choice: 1
Requested size: 20
Allocation successful. ID: 2, Start: 30, Size: 20

Choice: 4
Memory Map (100 bytes):
[Allocated #1: 30 bytes, Start: 0]
[Allocated #2: 20 bytes, Start: 30]
[Free: 50 bytes, Start: 50]

Choice: 2
Allocation ID: 1
Allocation released.

Choice: 5
Total memory: 100 bytes
Allocated: 20 bytes
Free: 80 bytes
Allocated blocks: 1
Free blocks: 2
Largest free block: 50 bytes
External fragmentation: 37.50%

Choice: 7
```

### External Fragmentation

External fragmentation occurs when free memory is available but divided into multiple non-contiguous blocks.

The fragmentation percentage is calculated using:

```text
(1 - largest_free_block / total_free_memory) * 100
```

It is reported as 0% when there is no free memory.

## Limitations

- This is a **simulation**, not a replacement for the operating system's memory allocator. It manages a byte array reserved by the program and metadata describing regions inside that array.
- The memory pool is limited to 1,000,000 bytes.
- Allocations must be contiguous. The simulator does not provide virtual memory, paging, or compaction.
- The simulator does not expose commands to read or write user data in allocations.
- The memory pool is initialized to zero, and existing bytes are copied when an allocation must move during resizing.
- No alignment constraints or allocation headers are modeled.
- The program is single-threaded and is not designed for concurrent access.

## Technologies Used

- C Programming Language
- Dynamic Memory Allocation (`malloc`, `realloc`, `free`)
- Memory Management
- First Fit, Best Fit, and Worst Fit Algorithms
- Structures and Arrays
