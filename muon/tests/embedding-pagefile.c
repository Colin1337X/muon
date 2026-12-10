/* Compile for wasm32 with one 64 KiB page as both the initial and maximum heap.
   This fixture uses synthetic float32 embeddings to test storage, not inference quality. */
#include <stdint.h>

#define IMPORT(name) __attribute__((import_module("muon"), import_name(#name)))
IMPORT(emit) void emit(const char *text, uint32_t length);
IMPORT(page_read) int32_t page_read(uint32_t offset, void *ptr, uint32_t length);
IMPORT(page_write) int32_t page_write(uint32_t offset, const void *ptr, uint32_t length);

enum { DIMENSIONS = 256, ROWS = 8192, ROWS_PER_PAGE = 16, ROW_BYTES = DIMENSIONS * sizeof(float) };
static float page[ROWS_PER_PAGE][DIMENSIONS];
static unsigned char request[8192];
static int initialized;

void *muon_alloc(uint32_t length) { return length <= sizeof request ? request : 0; }
void muon_free(void *ptr, uint32_t length) {}

static float value(int row, int dimension) { return (float)(row % 127 + dimension) / 16; }

static int spill(void)
{
    for (int row = 0; row < ROWS; row += ROWS_PER_PAGE) {
        for (int i = 0; i < ROWS_PER_PAGE; ++i)
            for (int j = 0; j < DIMENSIONS; ++j)
                page[i][j] = value(row + i, j);
        if (page_write(row * ROW_BYTES, page, sizeof page) != sizeof page) return 0;
    }
    return 1;
}

static int check_embedding(int row)
{
    if (page_read(row * ROW_BYTES, page[0], ROW_BYTES) != ROW_BYTES) return 0;
    float actual = 0;
    float expected = 0;
    for (int i = 0; i < DIMENSIONS; ++i) {
        float query = (float)((i % 11) - 5) / 16;
        actual += page[0][i] * query;
        expected += value(row, i) * query;
    }
    return actual == expected;
}

int32_t muon_infer(const void *ptr, uint32_t length)
{
    if (!initialized) {
        if (__builtin_wasm_memory_grow(0, ROWS * ROW_BYTES / 65536) != (unsigned long)-1 || !spill())
            return 1;
    }
    if (!check_embedding(0) || !check_embedding(ROWS / 2 + 7) || !check_embedding(ROWS - 1) ||
        page_read(ROWS * ROW_BYTES - 4, page, 8) != 4 ||
        page_write(ROWS * ROW_BYTES + 1, page, 4) != -1 ||
        page_read(0, (void *)65535, 4) != -1) return 2;

    if (initialized) {
        static const char text[] = "Read existing OPFS embeddings on the next turn.";
        emit(text, sizeof text - 1);
    } else {
        static const char text[] = "WASM growth failed. Paged 8192 embeddings from OPFS and verified their scores.";
        initialized = 1;
        emit(text, sizeof text - 1);
    }
    return 0;
}
