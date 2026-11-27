#include "Tracker.h"
#include <new>
#include <cstdlib>

static unsigned long long made = 0;
static unsigned long long freed = 0;

static void* allocate(std::size_t size) {
    //Asking malloc for 0 bytes may give nullptr, so every request gets at least one byte
    if (size == 0)
        size = 1;
    void* memory = std::malloc(size);
    if (memory == nullptr)
        throw std::bad_alloc();
    made++;
    return memory;
}

static void* allocateNoThrow(std::size_t size) noexcept {
    if (size == 0)
        size = 1;
    void* memory = std::malloc(size);
    if (memory != nullptr)
        made++;
    return memory;
}

static void release(void* memory) noexcept {
    if (memory == nullptr)
        return;
    freed++;
    std::free(memory);
}

void* operator new(std::size_t size) {
    return allocate(size);
}

void* operator new[](std::size_t size) {
    return allocate(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    return allocateNoThrow(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    return allocateNoThrow(size);
}

void operator delete(void* memory) noexcept {
    release(memory);
}

void operator delete[](void* memory) noexcept {
    release(memory);
}

void operator delete(void* memory, std::size_t) noexcept {
    release(memory);
}

void operator delete[](void* memory, std::size_t) noexcept {
    release(memory);
}

void operator delete(void* memory, const std::nothrow_t&) noexcept {
    release(memory);
}

void operator delete[](void* memory, const std::nothrow_t&) noexcept {
    release(memory);
}

bool printAllocationReport(std::ostream& out) {
    unsigned long long live = made - freed;
    out << "allocations: " << made << " made, " << freed << " freed, " << live << " live\n";
    if (live == 1)
        out << "LEAK: 1 live allocation\n";
    else if (live > 1)
        out << "LEAK: " << live << " live allocations\n";
    return live == 0;
}
