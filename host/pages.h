// Writes eight bytes of data into another process when the system's own ways do not. The processor finds memory by tables in
// four levels; this goes the same way, and then writes where the kernel sees all memory in one piece.
//
// A page of code that can only be run must never be touched there, not even to read it: the whole console goes down. So
// nothing is looked at before the tables say that it is data. It needs no console, so the tests can run it.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <optional>

namespace chancla {

class KernelMemory {
public:
    virtual ~KernelMemory() = default;
    virtual bool read(uint64_t at, void* to, size_t size) = 0;
    virtual bool write(uint64_t at, const void* from, size_t size) = 0;
};

class PageWriter {
public:
    // direct: where the kernel sees physical address 0 and all others behind it. own, other: where the first tables are, of
    // a process whose part for the kernel is used, and of the one that is written to.
    PageWriter(KernelMemory& memory, uint64_t direct, uint64_t own, uint64_t other) : memory_(memory), direct_(direct), own_(own), other_(other) {}
    // Only when `before` is there now. nullptr: done. Otherwise why not, and nothing was written, or what was is told as "not kept".
    const char* write(uint64_t at, uint64_t before, uint64_t after) const;

private:
    struct Page {
        uint64_t all = ~uint64_t{0}, any = 0; // the marks that every level has, and those that at least one has
        uint64_t physical = 0, rest = 0;      // rest: bytes until its end
    };
    template <class Read> static std::optional<Page> find(uint64_t table, uint64_t at, Read entryAt);
    std::optional<Page> forKernel(uint64_t physical) const;
    std::optional<uint64_t> entry(uint64_t physical) const;

    KernelMemory& memory_;
    uint64_t direct_, own_, other_;
};

}
