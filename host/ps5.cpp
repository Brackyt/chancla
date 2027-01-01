// The real console.
#include "ps5.h"

#include <algorithm>
#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <time.h>
#include <unistd.h>

#include <ps5/kernel.h>
#include <ps5/klog.h>
#include <ps5/mdbg.h>

#include "fact_tables.h"
#include "pages.h"

extern "C" {
int sceKernelGetAppInfo(int pid, void* info);
int sceKernelSendNotificationRequest(int device, void* request, size_t size, int blocking);
extern const unsigned long KERNEL_ADDRESS_DMAP_BASE; // of the SDK, which does not declare it
}

namespace chancla {

namespace {

// A list that the system keeps, of processes or of memory. How long it is changes all the time, so this gives plenty of
// room and more when that was not enough.
class SystemList {
public:
    SystemList(int kind, int which) {
        int name[] = {CTL_KERN, KERN_PROC, kind, which};
        for (size_t room = kind == KERN_PROC_PID ? 0x2000 : 0x40000; room <= 0x1000000; room *= 4) {
            bytes_.resize(room);
            size_t used = room;
            const bool isGood = sysctl(name, 4, bytes_.data(), &used, nullptr, 0) == 0;
            if (isGood) length_ = used;
            if (isGood || errno != ENOMEM) return;
        }
    }

    // Each entry begins with its own length. `least` is how much of it has to be there.
    template <class Entry, class Look> void each(size_t least, Look look) const {
        size_t at = 0;
        while (at + least <= length_) {
            const int own = *reinterpret_cast<const int*>(&bytes_[at]);
            if (own < static_cast<int>(least) || at + static_cast<size_t>(own) > length_) break;
            Entry entry = {};
            std::memcpy(&entry, &bytes_[at], std::min(sizeof entry, static_cast<size_t>(own)));
            look(entry);
            at += static_cast<size_t>(own);
        }
    }

private:
    std::vector<uint8_t> bytes_;
    size_t length_ = 0;
};

constexpr size_t leastProcess = 512, leastMemory = 64; // all fields that are used are in there

class Kernel final : public KernelMemory {
public:
    bool read(uint64_t at, void* to, size_t size) override { return kernel_copyout(static_cast<intptr_t>(at), to, size) == 0; }
    bool write(uint64_t at, const void* from, size_t size) override { return kernel_copyin(from, static_cast<intptr_t>(at), size) == 0; }
    // Where the first table of a process is. 0: not where it should be, so the places are not right for this firmware.
    uint64_t tableOf(int pid) {
        constexpr uint64_t inMap = 0x20;
        uint64_t space = 0, table[2] = {}; // as the kernel sees it, and its physical address
        const auto process = static_cast<uint64_t>(kernel_get_proc(pid));
        if (!process || !read(process + static_cast<uint64_t>(KERNEL_OFFSET_PROC_P_VMSPACE), &space, sizeof space) || !space) return 0;
        if (!read(space + static_cast<uint64_t>(KERNEL_OFFSET_VMSPACE_VM_PMAP) + inMap, table, sizeof table)) return 0;
        return table[1] && table[0] - table[1] == KERNEL_ADDRESS_DMAP_BASE ? table[1] : 0;
    }
};

#ifdef CHANCLA_ACT_HIDDEN
constexpr bool actsHidden = true; // to try the way for hidden code on a copy that shows it
#else
constexpr bool actsHidden = false;
#endif

Answer systemCall(uint64_t number, uint64_t a, uint64_t b, uint64_t c) {
    register uint64_t r10 __asm__("r10") = 0;
    register uint64_t r8 __asm__("r8") = 0;
    register uint64_t r9 __asm__("r9") = 0;
    bool failed;
    __asm__ volatile("syscall" : "+a"(number), "=@ccc"(failed), "+D"(a), "+S"(b), "+d"(c), "+r"(r10), "+r"(r8), "+r"(r9) : : "rcx", "r11", "memory");
    return {!failed, number};
}

}

Ps5::Ps5(const char* logName) : logName_(logName) {
    signal(SIGPIPE, SIG_IGN);
    if (!logName_.empty()) mkdir(folder, 0777);
}

Ps5::~Ps5() {
    if (log_ >= 0) close(log_);
}

std::optional<Running> Ps5::findGame() {
    std::optional<Running> found;
    SystemList(KERN_PROC_PROC, 0).each<kinfo_proc>(leastProcess, [&](const kinfo_proc& p) {
        if (found || strcmp(p.ki_comm, "eboot.bin") != 0) return;
        char info[256] = {};
        if (sceKernelGetAppInfo(p.ki_pid, info) != 0) return;
        const std::string_view text(info, sizeof info);
        for (const Version& v : versions)
            for (const char* title : v.titles)
                if (!found && title && text.find(title) != std::string_view::npos) found = {p.ki_pid, title};
    });
    return found && isAlive(found->pid) ? found : std::nullopt;
}

bool Ps5::isAlive(int pid) {
    bool alive = false;
    SystemList(KERN_PROC_PID, pid).each<kinfo_proc>(leastProcess, [&](const kinfo_proc& p) { alive = p.ki_pid == pid && p.ki_stat != SZOMB && !(p.ki_flag & P_WEXIT); });
    return alive;
}

uint64_t Ps5::base(int pid) { return static_cast<uint64_t>(kernel_dynlib_mapbase_addr(pid, 0)); }

std::vector<Range> Ps5::map(int pid) {
    std::vector<Range> ranges;
    SystemList(KERN_PROC_VMMAP, pid).each<kinfo_vmentry>(leastMemory, [&](const kinfo_vmentry& e) { ranges.push_back({e.kve_start, e.kve_end, e.kve_protection & 7}); });
    return ranges;
}

// Page by page, so that one that cannot be read does not spoil the others.
bool Ps5::read(int pid, uint64_t from, void* to, size_t size) {
    constexpr uint64_t page = 0x1000;
    auto* out = static_cast<uint8_t*>(to);
    if (actsHidden) {
        static int whose;
        static Range code;
        if (whose != pid) {
            code = {base(pid), base(pid), 0};
            for (const Range& r : map(pid))
                if (r.start == code.end && (r.protection & PROT_EXEC)) code.end = r.end;
            if (code.end > code.start) whose = pid;
        }
        if (from < code.end && from + size > code.start) return std::memset(to, 0, size), true;
    }
    if (mdbg_copyout(pid, static_cast<intptr_t>(from), out, size) == 0) return true;
    while (size) {
        const size_t part = std::min<uint64_t>(size, page - from % page);
        if (mdbg_copyout(pid, static_cast<intptr_t>(from), out, part) != 0) return false;
        from += part, out += part, size -= part;
    }
    return true;
}

// The slots are in pages that the game itself may only read. The first way respects that or not, depending on the
// firmware. The second goes around it. It must never be used on a copy that hides its code: that has a way of its own.
bool Ps5::write(int pid, uint64_t to, uint64_t value) {
    if (hidden_ == pid) return writeHidden(pid, to, value);
    const auto isThere = [&] { return this->value<uint64_t>(pid, to) == value; };
    if (mdbg_copyin(pid, &value, static_cast<intptr_t>(to), sizeof value) == 0 && isThere()) {
        log("write: by the debugger's call");
        return true;
    }
    if (kernel_proc_copyin(pid, &value, static_cast<intptr_t>(to), sizeof value) == 0 && isThere()) {
        log("write: through the kernel");
        return true;
    }
    return false;
}

// kstuff lets the game open the page for writing and hold it in memory, which gives it a page of its own. Then the eight bytes
// are written where the kernel sees them, after its tables said that they are data.
bool Ps5::writeHidden(int pid, uint64_t to, uint64_t value) {
    constexpr uint64_t page = 0x4000;
    const auto before = this->value<uint64_t>(pid, to);
    if (!before) return false;
    if (*before == value) return true;
    int protection = 0;
    for (const Range& r : map(pid))
        if (to >= r.start && to < r.end) protection = r.protection;
    if (!(protection & PROT_READ) || protection & PROT_EXEC) return log("write: " + hex(to) + " is not data"), false;
    const uint64_t start = to & ~(page - 1);
    const bool isClosed = !(protection & PROT_WRITE);
    if (isClosed && !remote(pid, Remote::Protect, {start, page, PROT_READ | PROT_WRITE, 0, 0, 0}).isGood) return log("write: the page does not open"), false;
    const char* why = "the page is not held";
    if (remote(pid, Remote::Lock, {start, page, 0, 0, 0, 0}).isGood) {
        Kernel kernel;
        const uint64_t own = kernel.tableOf(getpid()), other = kernel.tableOf(pid);
        why = own && other ? PageWriter(kernel, KERNEL_ADDRESS_DMAP_BASE, own, other).write(to, *before, value) : "the tables are not where they should be";
    }
    if (isClosed && !remote(pid, Remote::Protect, {start, page, static_cast<uint64_t>(protection), 0, 0, 0}).isGood) log("write: the page at " + hex(start) + " stays open");
    log(std::string("write: by the tables: ") + (why ? why : "good"));
    return !why && this->value<uint64_t>(pid, to) == value;
}

// The third way opens the protection of the code for a moment.
bool Ps5::writeCode(int pid, uint64_t to, const void* from, size_t size) {
    constexpr uint64_t page = 0x1000;
    if (hidden_ == pid || size == 0 || to % page + size > page) return false;
    const auto isThere = [&] {
        std::vector<uint8_t> now(size);
        return readSurely(pid, to, now.data(), size) && std::memcmp(now.data(), from, size) == 0;
    };
    const auto at = static_cast<intptr_t>(to);
    const auto tryBoth = [&](const char* how) {
        if (mdbg_copyin(pid, from, at, size) == 0 && isThere()) return log(std::string("code: by the debugger's call") + how), true;
        if (kernel_proc_copyin(pid, from, at, size) == 0 && isThere()) return log(std::string("code: through the kernel") + how), true;
        return false;
    };
    if (tryBoth("")) return true;
    if (!isAlive(pid)) return false;
    const auto start = static_cast<intptr_t>(to & ~(page - 1));
    const int before = kernel_get_vmem_protection(pid, start, 1);
    if (before < 0 || kernel_set_vmem_protection(pid, start, page, before | PROT_READ | PROT_WRITE) != 0) return log("code: its protection cannot be changed"), false;
    const bool isGood = tryBoth(", opened for it");
    kernel_set_vmem_protection(pid, start, page, before);
    return isGood;
}

uint64_t Ps5::systemFunction(int pid, const char* name) {
    static constexpr const char* libraries[] = {"libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx"};
    for (const char* library : libraries) {
        uint32_t handle = 0;
        if (kernel_dynlib_handle(pid, library, &handle) != 0) continue;
        if (const intptr_t at = kernel_dynlib_dlsym(pid, handle, name)) return static_cast<uint64_t>(at);
    }
    return 0;
}

bool Ps5::hasKstuff() {
    // Without kstuff the system sees only the lower half, which asks for the parent's number. That is never 0.
    const Answer answer = systemCall(0xffffffff00000027, 0, 0, 0);
    return answer.isGood && answer.value == 0;
}

Answer Ps5::remote(int pid, Remote call, const uint64_t (&arguments)[6]) {
    constexpr uint64_t inAnotherProcess = 0x500000027;
    const uint64_t list = reinterpret_cast<uint64_t>(&arguments[0]), number = static_cast<uint32_t>(call);
    return systemCall(inAnotherProcess, static_cast<uint64_t>(pid), number, list);
}

Shared Ps5::share(size_t size) {
    Shared memory = {nullptr, "/ch" + std::to_string(getpid() % 10000)};
    shm_unlink(memory.name.c_str());
    // The game is another user, and has to be able to run what is in there.
    const mode_t mask = umask(0);
    const int file = shm_open(memory.name.c_str(), O_CREAT | O_EXCL | O_RDWR, 0777);
    umask(mask);
    if (file < 0) return memory;
    const off_t length = size;
    void* here = MAP_FAILED;
    if (ftruncate(file, length) == 0) here = mmap(nullptr, size, PROT_WRITE | PROT_READ, MAP_SHARED, file, 0);
    close(file);
    if (here == MAP_FAILED) unname(memory);
    else memory.here = static_cast<uint8_t*>(here);
    return memory;
}

void Ps5::unname(const Shared& memory) { shm_unlink(memory.name.c_str()); }

bool Ps5::allowRunning(int pid, uint64_t start, size_t size) {
    for (int tries = 0; tries < 20; tries++, sleep(50)) {
        if (kernel_mprotect(pid, static_cast<intptr_t>(start), size, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) continue;
        for (const Range& r : map(pid))
            if (r.start <= start && r.end >= start + size && r.protection == 7) return true;
    }
    return false;
}

// The system does not let memory run that was written before, so its own record is changed. That is for a whole mapping, and
// taking away the right to write first gives these pages one of their own.
bool Ps5::allowRunningOnly(int pid, uint64_t start, size_t code) {
    const auto isAlone = [&](int protection) {
        for (const Range& r : map(pid))
            if (r.start == start && r.end == start + code) return r.protection == protection;
        return false;
    };
    if (!remote(pid, Remote::Protect, {start, code, PROT_READ, 0, 0, 0}).isGood || !isAlone(PROT_READ)) return log("place: the code has no mapping of its own"), false;
    for (int tries = 0; tries < 20; tries++, sleep(50))
        if (kernel_mprotect(pid, static_cast<intptr_t>(start), code, PROT_READ | PROT_EXEC) == 0 && isAlone(PROT_READ | PROT_EXEC)) return true;
    return false;
}

bool Ps5::takeLock() {
    if (lock_ < 0) lock_ = open(path("lock").c_str(), O_CREAT | O_RDWR, 0666);
    // It stays open: the lock ends with this process, however that ends.
    return lock_ >= 0 && flock(lock_, LOCK_EX | LOCK_NB) == 0;
}

bool Ps5::wantsLeave() { return access(path("leave").c_str(), F_OK) == 0; }
void Ps5::forgetLeave() { unlink(path("leave").c_str()); }
void Ps5::askLeave() {
    const int file = open(path("leave").c_str(), O_CREAT | O_WRONLY, 0666);
    if (file >= 0) close(file);
}

// Builds until 13 wrote saved.bin, and throw away what is longer than they know. So it stays theirs, and is only read once.
static constexpr char savedName[] = "settings.bin", oldSavedName[] = "saved.bin";

size_t Ps5::readSaved(void* to, size_t size) {
    int file = open(path(savedName).c_str(), O_RDONLY);
    if (file < 0) file = open(path(oldSavedName).c_str(), O_RDONLY);
    if (file < 0) return 0;
    const ssize_t got = ::read(file, to, size);
    close(file);
    return got > 0 ? static_cast<size_t>(got) : 0;
}

// Into a new file first, so that there is always a whole one.
static bool writeWhole(const std::string& next, const std::string& name, const void* from, size_t size) {
    const int file = open(next.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0666);
    if (file < 0) return false;
    bool isWhole = true;
    for (size_t at = 0; isWhole && at < size;) {
        const ssize_t n = ::write(file, static_cast<const char*>(from) + at, size - at);
        n > 0 ? void(at += static_cast<size_t>(n)) : void(isWhole = false);
    }
    isWhole = fsync(file) == 0 && isWhole;
    close(file);
    if (isWhole && rename(next.c_str(), name.c_str()) == 0) return true;
    unlink(next.c_str());
    return false;
}
bool Ps5::writeSaved(const void* from, size_t size) { return writeWhole(path("settings.new"), path(savedName), from, size); }
bool Ps5::writeFile(const char* name, const void* from, size_t size) { return writeWhole(path(name) + ".new", path(name), from, size); }
void Ps5::removeFile(const char* name) { unlink(path(name).c_str()); }
std::vector<uint8_t> Ps5::readFile(const char* name, size_t most) {
    std::vector<uint8_t> all;
    const int file = open(path(name).c_str(), O_RDONLY);
    if (file < 0) return all;
    static uint8_t piece[1 << 16];
    for (ssize_t got; all.size() < most && (got = ::read(file, piece, std::min(sizeof piece, most - all.size()))) > 0;) all.insert(all.end(), piece, piece + got);
    close(file);
    return all;
}

void Ps5::putSavedAside() {
    if (rename(path(savedName).c_str(), path("settings.old.bin").c_str()) == 0) log("saved: kept as settings.old.bin");
}

uint64_t Ps5::nowMs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1000 + static_cast<uint64_t>(t.tv_nsec) / 1000000;
}

void Ps5::sleep(int ms) { usleep(static_cast<useconds_t>(ms) * 1000); }

uint64_t Ps5::cyclesPerMs() {
    const uint64_t start = nowMs(), cycles = __builtin_ia32_rdtsc();
    sleep(200);
    const uint64_t took = nowMs() - start;
    const uint64_t rate = (__builtin_ia32_rdtsc() - cycles) / (took ? took : 200);
    return rate ? rate : 1;
}

// The last line has to be there when the console goes down, so each one is brought to the disk at once.
void Ps5::log(const std::string& line) {
    klog_printf("chancla: %s\n", line.substr(0, 480).c_str());
    if (logName_.empty()) return;
    if (log_ < 0) {
        const std::string name = path(logName_ + ".log");
        rename(name.c_str(), path(logName_ + ".old.log").c_str());
        log_ = open(name.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0666);
        char first[80];
        const int size = snprintf(first, sizeof first, "firmware %08x\n", kernel_get_fw_version());
        if (log_ >= 0) (void)!::write(log_, first, static_cast<size_t>(size));
    }
    if (log_ < 0) return;
    char time[24];
    static const uint64_t start = nowMs();
    snprintf(time, sizeof time, "%7.2f  ", static_cast<double>(nowMs() - start) / 1000);
    const std::string whole = time + line + "\n";
    (void)!::write(log_, whole.data(), whole.size());
    fsync(log_);
}

void Ps5::notify(const std::string& text) {
    constexpr size_t textAt = 45, size = 3120;
    std::vector<char> request(size, 0);
    std::memcpy(&request[textAt], text.data(), std::min(text.size(), size - textAt - 1));
    sceKernelSendNotificationRequest(0, request.data(), size, 0);
}

}
