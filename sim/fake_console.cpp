// A console for tools/receive.py: takes the dump tool at a port as an ELF loader does, looks up where it is to send to, and
// sends the pretended game there with the real code.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "dumper.h"
#include "sendlog.h"
#include "target.h"
#include "world.h"

int main(int argc, char** argv) {
    const std::string way = argc > 2 ? argv[2] : "";
    const int door = socket(AF_INET, SOCK_STREAM, 0), yes = 1;
    setsockopt(door, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    sockaddr_in at = {};
    at.sin_family = AF_INET, at.sin_addr.s_addr = htonl(INADDR_LOOPBACK), at.sin_port = htons(static_cast<uint16_t>(atoi(argv[1])));
    if (bind(door, reinterpret_cast<sockaddr*>(&at), sizeof at) != 0 || listen(door, 1) != 0) return perror("fake console"), 1;
    puts("ready"), fflush(stdout);
    const int loader = accept(door, nullptr, nullptr);
    std::vector<char> elf(4 << 20);
    size_t size = 0;
    for (ssize_t got; (got = read(loader, &elf[size], elf.size() - size)) > 0;) size += static_cast<size_t>(got);
    const auto* const place = static_cast<const char*>(memmem(elf.data(), size, chancla::Target::goodMark, 16));
    if (!place) return puts("no target in the file"), 1;
    chancla::Target target;
    std::memcpy(&target, place, sizeof target);
    sim::world().reset();
    sim::SimConsole console;
    console.codeSize = sim::world().version.codeSize;
    console.isHidden = way == "hidden";
    const int line = chancla::connectTo(target);
    if (line < 0) return puts("nobody listens"), 1;
    if (way == "log") {
        const bool isSent = chancla::sendLogs(line, target.token, argv[3]);
        return close(line), puts(isSent ? "fake console: done" : "fake console: not sent"), 0;
    }
    size_t sent = 0;
    const std::string why = chancla::Dumper(console).run(target.token, [&](const void* bytes, size_t n) {
        if (way == "breaks" && (sent += n) > (20u << 20)) return false;
        if (way == "wrong" && (sent += n) > (20u << 20)) {
            std::vector<char> other(static_cast<const char*>(bytes), static_cast<const char*>(bytes) + n);
            other[0] = static_cast<char>(other[0] + 1), sent = 0;
            return chancla::sendAll(line, other.data(), n);
        }
        return chancla::sendAll(line, bytes, n);
    });
    close(line);
    printf("fake console: %s\n", why.empty() ? "done" : why.c_str());
    return 0;
}
