#pragma once
#include "console.h"

namespace chancla {

inline constexpr char folder[] = "/data/chancla";

class Ps5 : public Console {
public:
    explicit Ps5(const char* logName);
    ~Ps5() override;

    std::optional<Running> findGame() override;
    bool isAlive(int pid) override;
    uint64_t base(int pid) override;
    std::vector<Range> map(int pid) override;
    bool read(int pid, uint64_t from, void* to, size_t size) override;
    bool write(int pid, uint64_t to, uint64_t value) override;
    void codeIsHidden(int pid) override { hidden_ = pid; }
    bool writeCode(int pid, uint64_t to, const void* from, size_t size) override;
    uint64_t systemFunction(int pid, const char* name) override;
    bool hasKstuff() override;
    Answer remote(int pid, Remote call, const uint64_t (&arguments)[6]) override;
    Shared share(size_t size) override;
    void unname(const Shared& memory) override;
    bool allowRunning(int pid, uint64_t start, size_t size) override;
    bool allowRunningOnly(int pid, uint64_t start, size_t code) override;
    bool takeLock() override;
    void askLeave() override;
    size_t readSaved(void* to, size_t size) override;
    bool writeSaved(const void* from, size_t size) override;
    void putSavedAside() override;
    std::vector<uint8_t> readFile(const char* name, size_t most) override;
    bool writeFile(const char* name, const void* from, size_t size) override;
    void removeFile(const char* name) override;
    bool wantsLeave() override;
    void forgetLeave() override;
    uint64_t nowMs() override;
    void sleep(int ms) override;
    uint64_t cyclesPerMs() override;
    void log(const std::string& line) override;
    void notify(const std::string& text) override;

private:
    static std::string path(const std::string& name) { return folder + ("/" + name); }
    bool writeHidden(int pid, uint64_t to, uint64_t value);
    std::string logName_;
    int hidden_ = 0; // the process whose code must not be touched
    int log_ = -1, lock_ = -1;
};

}
