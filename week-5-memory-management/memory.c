#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_POOL 1000000
#define INPUT_BUFFER_SIZE 128
#define INITIAL_BLOCK_CAPACITY 8

typedef enum {
    FIRST_FIT = 1,
    BEST_FIT,
    WORST_FIT
} AllocationStrategy;

typedef enum {
    MENU_ALLOCATE = 1,
    MENU_RELEASE,
    MENU_RESIZE,
    MENU_DISPLAY_MAP,
    MENU_DISPLAY_STATS,
    MENU_CHANGE_STRATEGY,
    MENU_EXIT
} MenuChoice;

typedef enum {
    INPUT_EOF = -1,
    INPUT_INVALID = 0,
    INPUT_OK = 1
} InputStatus;

typedef struct {
    size_t start;
    size_t size;
    int alloc_id;
    bool is_free;
} Block;

static unsigned char *pool = NULL;
static size_t pool_size = 0;
static Block *blocks = NULL;
static size_t block_count = 0;
static size_t block_capacity = 0;
static int next_alloc_id = 1;
static AllocationStrategy strategy = FIRST_FIT;

/* Reads one complete integer line and distinguishes EOF from invalid input. */
static InputStatus read_number(const char *prompt, long *result)
{
    char line[INPUT_BUFFER_SIZE];
    char *end_ptr;
    size_t length;

    printf("%s", prompt);
    if (fgets(line, sizeof line, stdin) == NULL) {
        return INPUT_EOF;
    }

    length = strlen(line);
    if (length > 0 && line[length - 1] != '\n' && !feof(stdin)) {
        int character;

        while ((character = getchar()) != '\n' && character != EOF) { }
        return INPUT_INVALID;
    }

    errno = 0;
    *result = strtol(line, &end_ptr, 10);
    if (end_ptr == line || errno == ERANGE) {
        return INPUT_INVALID;
    }

    while (*end_ptr == ' ' || *end_ptr == '\t' ||
           *end_ptr == '\n' || *end_ptr == '\r') {
        end_ptr++;
    }

    return *end_ptr == '\0' ? INPUT_OK : INPUT_INVALID;
}

/* Grows the block metadata array while preserving its existing entries. */
static bool ensure_capacity(size_t needed)
{
    size_t new_capacity;
    Block *resized;

    if (needed <= block_capacity) {
        return true;
    }

    new_capacity = block_capacity ? block_capacity : INITIAL_BLOCK_CAPACITY;
    while (new_capacity < needed) {
        if (new_capacity > (size_t)-1 / 2) {
            return false;
        }
        new_capacity *= 2;
    }

    if (new_capacity > (size_t)-1 / sizeof *blocks) {
        return false;
    }

    resized = realloc(blocks, new_capacity * sizeof *blocks);
    if (resized == NULL) {
        return false;
    }

    blocks = resized;
    block_capacity = new_capacity;
    return true;
}

/* Inserts a block descriptor at the requested position in the metadata array. */
static void insert_block(size_t position, Block new_block)
{
    memmove(&blocks[position + 1], &blocks[position],
            (block_count - position) * sizeof *blocks);
    blocks[position] = new_block;
    block_count++;
}

/* Removes a block descriptor and shifts later descriptors one position left. */
static void remove_block(size_t position)
{
    memmove(&blocks[position], &blocks[position + 1],
            (block_count - position - 1) * sizeof *blocks);
    block_count--;
}

/* Coalesces adjacent free blocks to reduce external fragmentation. */
static void merge_free_blocks(void)
{
    size_t index = 0;

    while (index + 1 < block_count) {
        if (blocks[index].is_free && blocks[index + 1].is_free) {
            blocks[index].size += blocks[index + 1].size;
            remove_block(index + 1);
        } else {
            index++;
        }
    }
}

/* Returns the metadata index for an allocated ID, or -1 when it is absent. */
static int find_block_by_id(int alloc_id)
{
    size_t index;

    if (alloc_id <= 0) {
        return -1;
    }

    for (index = 0; index < block_count; index++) {
        if (!blocks[index].is_free && blocks[index].alloc_id == alloc_id) {
            return (int)index;
        }
    }
    return -1;
}

/* Finds the first free block large enough for the requested allocation. */
static int first_fit(size_t size)
{
    size_t index;

    for (index = 0; index < block_count; index++) {
        if (blocks[index].is_free && blocks[index].size >= size) {
            return (int)index;
        }
    }
    return -1;
}

/* Finds the smallest free block that can satisfy the requested allocation. */
static int best_fit(size_t size)
{
    int best = -1;
    size_t index;

    for (index = 0; index < block_count; index++) {
        if (blocks[index].is_free && blocks[index].size >= size &&
            (best < 0 || blocks[index].size < blocks[best].size)) {
            best = (int)index;
        }
    }
    return best;
}

/* Finds the largest free block that can satisfy the requested allocation. */
static int worst_fit(size_t size)
{
    int worst = -1;
    size_t index;

    for (index = 0; index < block_count; index++) {
        if (blocks[index].is_free && blocks[index].size >= size &&
            (worst < 0 || blocks[index].size > blocks[worst].size)) {
            worst = (int)index;
        }
    }
    return worst;
}

/* Selects a suitable free block using the currently configured fit strategy. */
static int find_fit(size_t size)
{
    switch (strategy) {
        case BEST_FIT:
            return best_fit(size);
        case WORST_FIT:
            return worst_fit(size);
        case FIRST_FIT:
        default:
            return first_fit(size);
    }
}

/* Calculates the total number of bytes currently held in free blocks. */
static size_t total_free(void)
{
    size_t total = 0;
    size_t index;

    for (index = 0; index < block_count; index++) {
        if (blocks[index].is_free) {
            total += blocks[index].size;
        }
    }
    return total;
}

/* Returns the size of the largest currently available free block. */
static size_t largest_free(void)
{
    size_t largest = 0;
    size_t index;

    for (index = 0; index < block_count; index++) {
        if (blocks[index].is_free && blocks[index].size > largest) {
            largest = blocks[index].size;
        }
    }
    return largest;
}

/* Explains allocation failure when total free space exists but is noncontiguous. */
static void report_fragmentation(size_t needed)
{
    size_t free_total = total_free();
    size_t index;

    if (free_total >= needed) {
        printf("External fragmentation: need %zu bytes, %zu bytes free in total,\n"
               "but no single free block is large enough. Free blocks:",
               needed, free_total);
        for (index = 0; index < block_count; index++) {
            if (blocks[index].is_free) {
                printf(" [%zu @ %zu]", blocks[index].size, blocks[index].start);
            }
        }
        printf("\n");
    }
}

/* Displays allocated/free byte counts and the external-fragmentation percentage. */
static void display_stats(void)
{
    size_t allocated_bytes = 0;
    size_t free_bytes = 0;
    size_t allocated_count = 0;
    size_t free_count = 0;
    size_t index;
    size_t largest = largest_free();
    double fragmentation = 0.0;

    for (index = 0; index < block_count; index++) {
        if (blocks[index].is_free) {
            free_bytes += blocks[index].size;
            free_count++;
        } else {
            allocated_bytes += blocks[index].size;
            allocated_count++;
        }
    }

    if (free_bytes > 0) {
        fragmentation = (1.0 - (double)largest / (double)free_bytes) * 100.0;
    }

    printf("Total memory: %zu bytes\n", pool_size);
    printf("Allocated: %zu bytes\n", allocated_bytes);
    printf("Free: %zu bytes\n", free_bytes);
    printf("Allocated blocks: %zu\n", allocated_count);
    printf("Free blocks: %zu\n", free_count);
    printf("Largest free block: %zu bytes\n", largest);
    printf("External fragmentation: %.2f%%\n", fragmentation);
}

/* Prints each memory segment with its offset, size, and allocation ID if used. */
static void display_map(void)
{
    size_t index;

    printf("Memory Map (%zu bytes):\n", pool_size);
    for (index = 0; index < block_count; index++) {
        if (blocks[index].is_free) {
            printf("[Free: %zu bytes, Start: %zu]\n",
                   blocks[index].size, blocks[index].start);
        } else {
            printf("[Allocated #%d: %zu bytes, Start: %zu]\n",
                   blocks[index].alloc_id, blocks[index].size, blocks[index].start);
        }
    }
}

/* Allocates a contiguous region, splitting the selected free block when needed. */
static void allocate_memory(size_t size)
{
    int block_index = find_fit(size);
    size_t start;
    size_t remainder;
    int new_id;

    if (block_index < 0) {
        printf("Allocation failed: no contiguous free block is large enough.\n");
        report_fragmentation(size);
        return;
    }

    if (blocks[block_index].size > size &&
        !ensure_capacity(block_count + 1)) {
        printf("Allocation failed: could not grow metadata array.\n");
        return;
    }

    start = blocks[block_index].start;
    remainder = blocks[block_index].size - size;
    blocks[block_index].size = size;
    blocks[block_index].is_free = false;
    blocks[block_index].alloc_id = next_alloc_id++;
    new_id = blocks[block_index].alloc_id;

    if (remainder > 0) {
        Block free_block = {start + size, remainder, 0, true};
        insert_block((size_t)block_index + 1, free_block);
    }

    printf("Allocation successful. ID: %d, Start: %zu, Size: %zu\n",
           new_id, start, size);
}

/* Releases an allocation by ID and merges the newly free space with its neighbors. */
static void release_memory(int alloc_id)
{
    int block_index = find_block_by_id(alloc_id);

    if (block_index < 0) {
        printf("Release failed: invalid, unknown, or already-free allocation ID.\n");
        return;
    }

    blocks[block_index].is_free = true;
    blocks[block_index].alloc_id = 0;
    merge_free_blocks();
    printf("Allocation released.\n");
}

/* Shrinks an allocation and returns the unused tail to the free-space list. */
static bool shrink_allocation(int block_index, int alloc_id, size_t new_size)
{
    Block free_block;

    if (!ensure_capacity(block_count + 1)) {
        printf("Resize failed: could not grow metadata array.\n");
        return false;
    }

    free_block.start = blocks[block_index].start + new_size;
    free_block.size = blocks[block_index].size - new_size;
    free_block.alloc_id = 0;
    free_block.is_free = true;

    blocks[block_index].size = new_size;
    insert_block((size_t)block_index + 1, free_block);
    merge_free_blocks();

    printf("Resize successful. ID: %d, Start: %zu, Size: %zu\n",
           alloc_id, blocks[block_index].start, new_size);
    return true;
}

/* Expands an allocation into the free block immediately following it, if possible. */
static bool expand_in_place(int block_index, int alloc_id, size_t new_size)
{
    size_t extra_bytes = new_size - blocks[block_index].size;
    size_t next_index = (size_t)block_index + 1;

    if (next_index >= block_count || !blocks[next_index].is_free ||
        blocks[next_index].size < extra_bytes) {
        return false;
    }

    if (blocks[next_index].size == extra_bytes) {
        remove_block(next_index);
    } else {
        blocks[next_index].start += extra_bytes;
        blocks[next_index].size -= extra_bytes;
    }

    blocks[block_index].size = new_size;
    printf("Resize successful (in place). ID: %d, Start: %zu, Size: %zu\n",
           alloc_id, blocks[block_index].start, new_size);
    return true;
}

/* Moves an allocation to another free region when it cannot expand in place. */
static bool move_allocation(int block_index, int alloc_id, size_t new_size)
{
    int target_index = find_fit(new_size);
    size_t old_size = blocks[block_index].size;
    size_t old_start;
    size_t new_start;
    size_t leftover;

    if (target_index < 0) {
        printf("Resize failed: no suitable free region. Original allocation unchanged.\n");
        report_fragmentation(new_size);
        return false;
    }

    if (!ensure_capacity(block_count + 1)) {
        printf("Resize failed: could not grow metadata array. Original unchanged.\n");
        return false;
    }

    old_start = blocks[block_index].start;
    new_start = blocks[target_index].start;
    leftover = blocks[target_index].size - new_size;
    memmove(pool + new_start, pool + old_start, old_size);

    blocks[target_index].is_free = false;
    blocks[target_index].alloc_id = alloc_id;
    blocks[target_index].size = new_size;

    if (leftover > 0) {
        Block free_block = {new_start + new_size, leftover, 0, true};
        insert_block((size_t)target_index + 1, free_block);
        if (block_index > target_index) {
            block_index++;
        }
    }

    blocks[block_index].is_free = true;
    blocks[block_index].alloc_id = 0;
    merge_free_blocks();

    printf("Resize successful (moved). ID: %d, Start: %zu, Size: %zu\n",
           alloc_id, new_start, new_size);
    return true;
}

/* Resizes an allocation by shrinking, expanding in place, or moving it if required. */
static void resize_allocation(int alloc_id, size_t new_size)
{
    int block_index = find_block_by_id(alloc_id);
    size_t old_size;

    if (block_index < 0) {
        printf("Resize failed: unknown allocation ID %d.\n", alloc_id);
        return;
    }

    old_size = blocks[block_index].size;
    if (new_size == old_size) {
        printf("Size unchanged.\n");
    } else if (new_size < old_size) {
        (void)shrink_allocation(block_index, alloc_id, new_size);
    } else if (!expand_in_place(block_index, alloc_id, new_size)) {
        (void)move_allocation(block_index, alloc_id, new_size);
    }
}

/* Prompts for and applies one of the three supported allocation strategies. */
static bool choose_strategy(void)
{
    long choice;
    InputStatus status;

    while (true) {
        status = read_number(
            "Select allocation strategy (1. First Fit, 2. Best Fit, 3. Worst Fit): ",
            &choice);
        if (status == INPUT_EOF) {
            return false;
        }
        if (status == INPUT_OK && choice >= FIRST_FIT && choice <= WORST_FIT) {
            break;
        }
        printf("Invalid strategy.\n");
    }

    strategy = (AllocationStrategy)choice;
    switch (strategy) {
        case FIRST_FIT:
            printf("Strategy set to First Fit.\n");
            break;
        case BEST_FIT:
            printf("Strategy set to Best Fit.\n");
            break;
        case WORST_FIT:
            printf("Strategy set to Worst Fit.\n");
            break;
    }
    return true;
}

/* Reads and validates the memory-pool size selected at program startup. */
static bool read_pool_size(void)
{
    long input_value;
    InputStatus status;

    while (true) {
        status = read_number("Enter memory pool size: ", &input_value);
        if (status == INPUT_EOF) {
            return false;
        }
        if (status == INPUT_OK && input_value >= 1 && input_value <= MAX_POOL) {
            pool_size = (size_t)input_value;
            return true;
        }
        printf("Invalid pool size (1 - %d).\n", MAX_POOL);
    }
}

/* Prints the available operations in the interactive allocator menu. */
static void print_menu(void)
{
    printf("\nMenu:\n"
           "1. Allocate memory\n"
           "2. Release memory\n"
           "3. Resize allocation\n"
           "4. Display memory map\n"
           "5. Display memory statistics\n"
           "6. Change allocation strategy\n"
           "7. Exit\n");
}

/* Reads the requested allocation size and passes valid input to the allocator. */
static bool handle_allocate(void)
{
    long requested_size;
    InputStatus status = read_number("Requested size: ", &requested_size);

    if (status == INPUT_EOF) {
        return false;
    }
    if (status != INPUT_OK || requested_size <= 0 ||
        (size_t)requested_size > pool_size) {
        printf("Invalid size (1 - %zu).\n", pool_size);
    } else {
        allocate_memory((size_t)requested_size);
    }
    return true;
}

/* Reads an allocation ID and releases that allocation when the ID is valid. */
static bool handle_release(void)
{
    long alloc_id;
    InputStatus status = read_number("Allocation ID: ", &alloc_id);

    if (status == INPUT_EOF) {
        return false;
    }
    if (status != INPUT_OK || alloc_id <= 0 || alloc_id > INT_MAX) {
        printf("Invalid ID.\n");
    } else {
        release_memory((int)alloc_id);
    }
    return true;
}

/* Reads an allocation ID and its new size, then performs the requested resize. */
static bool handle_resize(void)
{
    long alloc_id;
    long requested_size;
    InputStatus status = read_number("Allocation ID: ", &alloc_id);

    if (status == INPUT_EOF) {
        return false;
    }
    if (status != INPUT_OK || alloc_id <= 0 || alloc_id > INT_MAX) {
        printf("Invalid ID.\n");
        return true;
    }

    status = read_number("New size: ", &requested_size);
    if (status == INPUT_EOF) {
        return false;
    }
    if (status != INPUT_OK || requested_size <= 0 ||
        (size_t)requested_size > pool_size) {
        printf("Invalid size (1 - %zu).\n", pool_size);
    } else {
        resize_allocation((int)alloc_id, (size_t)requested_size);
    }
    return true;
}

/* Dispatches one menu selection and returns false when the application should stop. */
static bool dispatch_menu_choice(long choice)
{
    switch (choice) {
        case MENU_ALLOCATE:
            return handle_allocate();
        case MENU_RELEASE:
            return handle_release();
        case MENU_RESIZE:
            return handle_resize();
        case MENU_DISPLAY_MAP:
            display_map();
            break;
        case MENU_DISPLAY_STATS:
            display_stats();
            break;
        case MENU_CHANGE_STRATEGY:
            return choose_strategy();
        case MENU_EXIT:
            return false;
        default:
            printf("Invalid choice.\n");
            break;
    }
    return true;
}

/* Runs the menu loop and ensures EOF exits through the normal cleanup path. */
static void run_menu(void)
{
    long choice;
    InputStatus status;

    while (true) {
        print_menu();
        status = read_number("Choice: ", &choice);

        if (status == INPUT_EOF) {
            break;
        }
        if (status != INPUT_OK) {
            printf("Invalid choice.\n");
            continue;
        }
        if (!dispatch_menu_choice(choice)) {
            break;
        }
    }
}

/* Initializes the simulated memory pool and its initial single free block. */
static bool initialize_pool(void)
{
    pool = malloc(pool_size);
    if (pool == NULL) {
        printf("Failed to allocate memory pool.\n");
        return false;
    }
    memset(pool, 0, pool_size);

    if (!ensure_capacity(INITIAL_BLOCK_CAPACITY)) {
        printf("Failed to allocate metadata.\n");
        return false;
    }

    blocks[0].start = 0;
    blocks[0].size = pool_size;
    blocks[0].alloc_id = 0;
    blocks[0].is_free = true;
    block_count = 1;
    return true;
}

/* Releases all dynamically allocated resources used by the memory simulator. */
static void cleanup(void)
{
    free(blocks);
    free(pool);
}

/* Program entry point: initializes the pool, runs the menu, and frees resources. */
int main(void)
{
    if (!read_pool_size()) {
        return 0;
    }

    if (!initialize_pool()) {
        cleanup();
        return 1;
    }

    if (choose_strategy()) {
        run_menu();
    }

    cleanup();
    return 0;
}
