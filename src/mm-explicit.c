/*
 * mm-explicit.c - Explicit free list allocator with footers and immediate coalescing.
 */

#include <stdint.h>
#include <string.h>

#include "mm.h"
#include "memlib.h"

const size_t ALIGNMENT = 2 * sizeof(size_t);

typedef struct block_t block_t;

struct block_t {
    size_t header;
    union {
        struct {
            block_t *next;
            block_t *prev;
        };
        uint8_t payload[0];
    };
};

static block_t *mm_heap_first = NULL;
static block_t *mm_heap_last = NULL;
static block_t *free_list_head = NULL;

static size_t round_up(size_t size, size_t n) { return (size + (n - 1)) / n * n; }
static size_t get_size(block_t *block) { return block->header & ~1; }
static bool is_allocated(block_t *block) { return block->header & 1; }
static size_t *get_footer(block_t *block) { return (size_t *)((void *)block + get_size(block) - sizeof(size_t)); }
static void set_header(block_t *block, size_t size, bool allocated) { block->header = size | allocated; *get_footer(block) = size | allocated; }
static block_t *next_block(block_t *block) { return (void *)block + get_size(block); }
static block_t *get_prev_block(block_t *block) { size_t s = *((size_t *)((void *)block - sizeof(size_t))) & ~1; return (void *)block - s; }
static block_t *block_from_payload(void *ptr) { return ptr - offsetof(block_t, payload); }

static void list_add(block_t *block) {
    block->next = free_list_head;
    block->prev = NULL;
    if (free_list_head != NULL) free_list_head->prev = block;
    free_list_head = block;
}

static void list_remove(block_t *block) {
    if (block->prev != NULL) block->prev->next = block->next;
    else free_list_head = block->next;
    if (block->next != NULL) block->next->prev = block->prev;
    block->next = NULL;
    block->prev = NULL;
}

static block_t *find_fit(size_t size) {
    for (block_t *curr = free_list_head; curr != NULL; curr = curr->next)
        if (get_size(curr) >= size) return curr;
    return NULL;
}

bool mm_init(void) {
    void *padding = mem_sbrk(ALIGNMENT - sizeof(size_t));
    if (padding == (void *)-1) return false;
    mm_heap_first = NULL;
    mm_heap_last = NULL;
    free_list_head = NULL;
    return true;
}

void *mm_malloc(size_t size) {
    size = round_up(2 * sizeof(size_t) + size, ALIGNMENT);
    size_t min_size = round_up(2 * sizeof(size_t) + 2 * sizeof(block_t *), ALIGNMENT);
    if (size < min_size) size = min_size;
    block_t *block = find_fit(size);
    if (block != NULL) {
        list_remove(block);
        size_t old_size = get_size(block);
        size_t min_split = round_up(2 * sizeof(size_t) + 2 * sizeof(block_t *), ALIGNMENT);
        if (old_size >= size + min_split) {
            set_header(block, size, true);
            block_t *remainder = next_block(block);
            set_header(remainder, old_size - size, false);
            if (block == mm_heap_last) mm_heap_last = remainder;
            list_add(remainder);
        } else {
            set_header(block, old_size, true);
        }
        return block->payload;
    }
    block = mem_sbrk(size);
    if (block == (void *)-1) return NULL;
    if (mm_heap_first == NULL) mm_heap_first = block;
    mm_heap_last = block;
    set_header(block, size, true);
    return block->payload;
}

void mm_free(void *ptr) {
    if (ptr == NULL) return;
    block_t *block = block_from_payload(ptr);
    set_header(block, get_size(block), false);
    if (block != mm_heap_last) {
        block_t *next = next_block(block);
        if (next <= mm_heap_last && !is_allocated(next)) {
            list_remove(next);
            size_t new_size = get_size(block) + get_size(next);
            if (next == mm_heap_last) mm_heap_last = block;
            set_header(block, new_size, false);
        }
    }
    if (block != mm_heap_first) {
        block_t *prev = get_prev_block(block);
        if (!is_allocated(prev)) {
            list_remove(prev);
            size_t new_size = get_size(prev) + get_size(block);
            if (block == mm_heap_last) mm_heap_last = prev;
            set_header(prev, new_size, false);
            block = prev;
        }
    }
    list_add(block);
}

void *mm_realloc(void *old_ptr, size_t size) {
    if (old_ptr == NULL) return mm_malloc(size);
    if (size == 0) { mm_free(old_ptr); return NULL; }
    void *new_ptr = mm_malloc(size);
    if (new_ptr == NULL) return NULL;
    block_t *old_block = block_from_payload(old_ptr);
    size_t old_payload_size = get_size(old_block) - 2 * sizeof(size_t);
    size_t copy_size = old_payload_size < size ? old_payload_size : size;
    memcpy(new_ptr, old_ptr, copy_size);
    mm_free(old_ptr);
    return new_ptr;
}

void *mm_calloc(size_t nmemb, size_t size) {
    size_t total = nmemb * size;
    void *ptr = mm_malloc(total);
    if (ptr != NULL) memset(ptr, 0, total);
    return ptr;
}

void mm_checkheap(void) {}
