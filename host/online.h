// The console together with the internet. Only Chancla.elf itself has it, the small tools do not.
#pragma once
#include <functional>
#include <memory>

#include "ps5.h"

namespace chancla {

class Online final : public Ps5 {
public:
    using Ps5::Ps5;
    ~Online() override { stopJob(3000); }

    void startFetching(const Wanted& wanted) override;
    void startGiving(std::vector<uint8_t> file) override;
    Source startedFrom() override;
    void startSearching(const Source& from, const std::string& version, uint32_t done) override;
    void startStoring(const Source& source, const std::string& version, std::vector<uint8_t> file) override;
    std::optional<Fetched> fetched() override;
    int fetchedPart() override;

private:
    struct Job;
    void start(std::function<Fetched(Progress&)> what);
    void stopJob(int patience);
    std::shared_ptr<Job> job_;
};

}
