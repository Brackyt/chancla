#include "pages.h"

namespace chancla {

namespace {
constexpr uint64_t isThere = 1, canWrite = 2, forGames = 4, isLarge = 1 << 7, onlyRuns = 1ull << 58, neverRuns = 1ull << 63, place = 0x000ffffffffff000;
}

template <class Read> std::optional<PageWriter::Page> PageWriter::find(uint64_t table, uint64_t at, Read entryAt) {
    constexpr int highest = 39, lowest = 12, step = 9;
    Page page;
    for (int level = highest; level >= lowest; level -= step) {
        const std::optional<uint64_t> e = entryAt((table & place) + (at >> level & 511) * 8);
        if (!e || !(*e & isThere)) return std::nullopt;
        page.all &= *e, page.any |= *e;
        if (level == lowest || (level != highest && *e & isLarge)) {
            const uint64_t size = 1ull << level;
            page.physical = (*e & place & ~(size - 1)) + at % size, page.rest = size - at % size;
            return page;
        }
        table = *e;
    }
    return std::nullopt;
}

std::optional<uint64_t> PageWriter::entry(uint64_t physical) const {
    uint64_t e;
    return memory_.read(direct_ + physical, &e, sizeof e) ? std::optional(e) : std::nullopt;
}

std::optional<PageWriter::Page> PageWriter::forKernel(uint64_t physical) const {
    const auto page = find(own_, direct_ + physical, [this](uint64_t at) { return entry(at); }); // the kernel's own tables can always be read
    return page && page->physical == physical && page->rest >= 8 && !(page->any & onlyRuns) ? page : std::nullopt;
}

const char* PageWriter::write(uint64_t at, uint64_t before, uint64_t after) const {
    if (at % 8) return "not a multiple of 8";
    const auto page = find(other_, at, [this](uint64_t physical) { return forKernel(physical) ? entry(physical) : std::nullopt; });
    if (!page) return "nothing there";
    constexpr uint64_t data = isThere | canWrite | forGames;
    if ((page->all & data) != data || !(page->any & neverRuns) || page->any & onlyRuns) return "not data";
    const auto kernels = forKernel(page->physical);
    if (!kernels || !(kernels->all & canWrite)) return "the kernel cannot write there";
    if (entry(page->physical) != before) return "something else is there";
    return memory_.write(direct_ + page->physical, &after, sizeof after) && entry(page->physical) == after ? nullptr : "not kept";
}

}
