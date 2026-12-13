/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PP_TEST_TAGGED_ALLOC_H
#define PP_TEST_TAGGED_ALLOC_H

#include <assert.h>
#include <stddef.h>
#include <stdlib.h>

/* Like the engine's zone, keep tagged blocks on a list so FreeTags can release them. */
typedef struct tag_block {
    struct tag_block *next;
    int tag;
    _Alignas(max_align_t) unsigned char data[];
} tag_block_t;
static tag_block_t *tag_blocks;
static void *allocate(int bytes, int tag)
{
    tag_block_t *block = calloc(1, sizeof(*block) + bytes);
    assert(block);
    block->tag = tag;
    block->next = tag_blocks;
    tag_blocks = block;
    return block->data;
}
static void free_tags(int tag)
{
    for (tag_block_t **link = &tag_blocks; *link;)
    {
        tag_block_t *block = *link;
        if (block->tag == tag) { *link = block->next; free(block); }
        else link = &block->next;
    }
}

#endif
