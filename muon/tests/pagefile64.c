/* Compile for wasm32 with enough linear memory for the 8 MiB transfer buffer. */
#include <stdint.h>

#define IMPORT(name) __attribute__((import_module("muon"), import_name(#name)))
IMPORT(emit) void emit(const char *text, uint32_t length);
IMPORT(page_read64) int32_t page_read64(int64_t offset, void *ptr, uint32_t length);
IMPORT(page_write64) int32_t page_write64(int64_t offset, const void *ptr, uint32_t length);
IMPORT(page_size64) int64_t page_size64(void);
IMPORT(page_limit64) int64_t page_limit64(void);
IMPORT(page_resize64) int32_t page_resize64(int64_t size);
IMPORT(page_flush) int32_t page_flush(void);

enum { transfer = 8 * 1024 * 1024 };
static const int64_t offset = (INT64_C(4) << 30) + 64;
static uint8_t data[transfer];
static uint8_t request[8192];

void *muon_alloc(uint32_t length) { return length <= sizeof request ? request : 0; }
void muon_free(void *ptr, uint32_t length) {}

int32_t muon_infer(const void *ptr, uint32_t length)
{
    const int64_t limit = page_limit64();
    if (limit != (INT64_C(1) << 40) || page_resize64(limit + 1) != -1 ||
        page_write64(limit - 1, data, 2) != -1 || page_read64(-1, data, 1) != -1 ||
        page_read64(0, data, transfer + 1) != -1 || page_read64(0, (void *)0xfffffff0u, 32) != -1)
        return 1;

    if (page_size64() == 0) {
        for (uint32_t i = 0; i < sizeof data; ++i) data[i] = (uint8_t)(1 + i % 251);
        if (page_write64(offset, data, sizeof data) != sizeof data ||
            page_size64() != offset + sizeof data || page_flush() != 0) return 2;
        static const char message[] = "Wrote 8 MiB beyond the 4 GiB offset and flushed OPFS.";
        emit(message, sizeof message - 1);
    } else {
        if (page_size64() != offset + sizeof data) return 3;
        if (page_read64(offset - 8, data, 8) != 8) return 4;
        for (uint32_t i = 0; i < 8; ++i) if (data[i] != 0) return 5;
        if (page_read64(offset, data, sizeof data) != sizeof data) return 6;
        for (uint32_t i = 0; i < sizeof data; ++i) if (data[i] != (uint8_t)(1 + i % 251)) return 7;
        if (page_read64(offset + sizeof data - 1, data, 8) != 1 ||
            page_resize64(1024) != 0 || page_size64() != 1024 ||
            page_read64(1024, data, 8) != 0 ||
            page_resize64(2048) != 0 || page_size64() != 2048 ||
            page_read64(1024, data, 8) != 8 || page_resize64(0) != 0 || page_size64() != 0) return 8;
        for (uint32_t i = 0; i < 8; ++i) if (data[i] != 0) return 9;
        static const char message[] = "Read 8 MiB beyond 4 GiB, resized the pagefile, and cleared it.";
        emit(message, sizeof message - 1);
    }
    return 0;
}
