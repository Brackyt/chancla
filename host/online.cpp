#include "online.h"

#include <pthread.h>
#include <unistd.h>

#include "place.h"

extern "C" const unsigned char chanclaRoots[], chanclaRootsEnd[]; // the list of who is trusted on the internet

namespace chancla {

static constexpr uint16_t managerPort = 8084, loaderPort = 9021;

// All of this has a thread of its own, so that nothing ever waits for it. Both sides hold the job: whoever is done first may go.
struct Online::Job {
    std::function<Fetched(Progress&)> what;
    Progress progress;
    Fetched result;
    std::atomic<bool> isOver{false};
    bool isTaken = false;
};

void Online::start(std::function<Fetched(Progress&)> what) {
    constexpr size_t room = 1 << 20;
    stopJob(0);
    job_ = std::make_shared<Job>();
    job_->what = std::move(what);
    auto* const held = new std::shared_ptr<Job>(job_);
    const auto run = +[](void* given) -> void* {
        const std::unique_ptr<std::shared_ptr<Job>> mine(static_cast<std::shared_ptr<Job>*>(given));
        Job& j = **mine;
        j.result = j.what(j.progress);
        j.isOver = true;
        return nullptr;
    };
    pthread_attr_t how;
    pthread_t thread;
    pthread_attr_init(&how);
    pthread_attr_setstacksize(&how, room);
    const int error = pthread_create(&thread, &how, run, held);
    pthread_attr_destroy(&how);
    if (error == 0) return void(pthread_detach(thread));
    delete held;
    job_->result = {Trouble::NoNetwork, "no thread, error " + std::to_string(error), {}, {}};
    job_->isOver = true;
}
void Online::stopJob(int patience) {
    if (!job_) return;
    job_->progress.stop = true;
    for (int waited = 0; waited < patience && !job_->isOver; waited += 20) sleep(20);
}

#ifdef CHANCLA_PRETENDED
// Chancla-update-test.elf has the newer one in itself, so that an update can be tried before there is a release.
extern "C" const uint8_t chanclaList[], chanclaListEnd[], chanclaNewer[], chanclaNewerEnd[];
void Online::startFetching(const Wanted& wanted) {
    start([wanted](Progress& p) {
        const bool isList = wanted.url.ends_with(".json");
        for (int i = 0; i < 40 && !isList; i++) usleep(100000), p.percent = i * 100 / 40;
        return Fetched{Trouble::None, "pretended", isList ? std::vector<uint8_t>(chanclaList, chanclaListEnd) : std::vector<uint8_t>(chanclaNewer, chanclaNewerEnd)};
    });
}
#else
void Online::startFetching(const Wanted& wanted) {
    start([wanted](Progress& p) { return fetch(wanted, {chanclaRoots, static_cast<size_t>(chanclaRootsEnd - chanclaRoots)}, p); });
}
#endif
void Online::startGiving(std::vector<uint8_t> file) {
    start([file = std::move(file)](Progress& p) { return giveToLoader(file, loaderPort, p); });
}
void Online::startSearching(const Source& from, const std::string& version, uint32_t done) {
    start([=](Progress& p) { return search(from, version, done, managerPort, p); });
}
void Online::startStoring(const Source& source, const std::string& version, std::vector<uint8_t> file) {
    start([source, version, file = std::move(file)](Progress& p) { return store(source, version, file, managerPort, p); });
}
// What starts files on a console gives them the line on which they came in as their output. The manager notes what it started
// right after it did.
Source Online::startedFrom() {
    constexpr int output = 1;
    if (isFromDevice(output)) return {Origin::Device, {}};
    Progress progress;
    sleep(300);
    const std::string path = startedByManager(managerPort, progress);
    if (path.empty()) return {};
    return {entryOf(path) ? Origin::Manager : Origin::Folder, {path}};
}
std::optional<Fetched> Online::fetched() {
    if (!job_ || !job_->isOver || job_->isTaken) return std::nullopt;
    job_->isTaken = true;
    return std::move(job_->result);
}
int Online::fetchedPart() { return job_ ? job_->progress.percent.load() : 0; }

}
