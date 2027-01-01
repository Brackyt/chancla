#include "copies.h"

#include <dirent.h>
#include <fcntl.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>

namespace chancla {

namespace {

constexpr off_t least = 1 << 20, most = 32 << 20; // of our file

struct Found {
    std::vector<std::string> folders, files;
};
// What is in a folder. Links are left out: what they lead to may be anything.
Found listOf(const std::string& folder) {
    Found found;
    DIR* const open = opendir(folder.c_str());
    if (!open) return found;
    while (const dirent* const e = readdir(open)) {
        const std::string name = e->d_name;
        struct stat s;
        // Payload Manager asks to leave its own folders and that of the autoloader alone. For the first there is manager.h.
        if (name[0] == '.' || name == "pldmgr" || name.compare(0, 14, "ps5_autoloader") == 0 || lstat((folder + "/" + name).c_str(), &s) != 0) continue;
        if (S_ISDIR(s.st_mode)) found.folders.push_back(name);
        const size_t dot = name.rfind('.');
        const bool isProgram = dot != std::string::npos && (strcasecmp(&name[dot], ".elf") == 0 || strcasecmp(&name[dot], ".bin") == 0);
        if (S_ISREG(s.st_mode) && isProgram && s.st_size >= least && s.st_size <= most) found.files.push_back(name);
    }
    closedir(open);
    std::ranges::sort(found.folders), std::ranges::sort(found.files);
    return found;
}

class Search {
public:
    Search(const std::string& mark, const Progress& progress) : mark_(mark), progress_(progress) {}
    void in(const std::string& folder, int deeper) {
        const Found here = listOf(folder);
        for (const std::string& name : here.files) {
            if (looked_ >= mostLooked || progress_.stop) return;
            looked_++;
            if (hasMark(folder + "/" + name, mark_)) copies.push_back(folder + "/" + name);
        }
        if (deeper)
            for (const std::string& name : here.folders) in(folder + "/" + name, deeper - 1);
    }
    std::vector<std::string> copies;

private:
    static constexpr int mostLooked = 400;
    const std::string& mark_;
    const Progress& progress_;
    int looked_ = 0;
};

}

bool hasMark(const std::string& path, const std::string& mark) {
    const int file = open(path.c_str(), O_RDONLY | O_NOFOLLOW);
    if (file < 0) return false;
    // In pieces. The end of each one stays for the next, as the mark can lie across both.
    std::vector<char> piece(1 << 18);
    size_t kept = 0;
    bool has = false;
    for (ssize_t got; !has && (got = read(file, &piece[kept], piece.size() - kept)) > 0;) {
        const size_t all = kept + static_cast<size_t>(got);
        const auto end = piece.begin() + static_cast<ptrdiff_t>(all);
        has = std::search(piece.begin(), end, mark.begin(), mark.end()) != end;
        kept = std::min(all, mark.size() - 1);
        std::memmove(piece.data(), &piece[all - kept], kept);
    }
    close(file);
    return has;
}

std::vector<std::string> findCopies(const std::string& mark, const Progress& progress, const std::string& root) {
    std::vector<std::string> drives;
    for (const char* const kind : {"/mnt/usb", "/mnt/ext"})
        for (char i = '0'; i < '8'; i++) drives.push_back(root + kind + i);
    Search search(mark, progress);
    // The HENs and launchers: each has a folder with this name, and looks into those of the others.
    search.in(root + "/data/payloads", 2);
    for (const std::string& name : listOf(root + "/data").folders) search.in(root + "/data/" + name + "/payloads", 2);
    search.in(root + "/data/homebrew", 2);
    for (const std::string& drive : drives) search.in(drive + "/payloads", 2), search.in(drive + "/homebrew", 2);
    if (!search.copies.empty()) return search.copies;
    search.in(root + "/data", 0);
    for (const std::string& drive : drives) search.in(drive, 0), search.in(drive + "/pldmgr", 1);
    return search.copies;
}

std::string replaceFile(const std::string& path, const std::vector<uint8_t>& file) {
    const auto why = [](const char* what) { return std::string(what) + ", error " + std::to_string(errno); };
    const std::string next = path.substr(0, path.rfind('/') + 1) + ".chancla-new"; // no program shows it or starts it
    struct stat before;
    if (lstat(path.c_str(), &before) != 0 || !S_ISREG(before.st_mode)) return why("it is gone");
    const int to = open(next.c_str(), O_CREAT | O_TRUNC | O_WRONLY | O_NOFOLLOW, 0777);
    if (to < 0) return why("its folder cannot be written to");
    size_t at = 0;
    for (ssize_t n; at < file.size() && (n = write(to, &file[at], file.size() - at)) > 0;) at += static_cast<size_t>(n);
    const bool isWhole = at == file.size() && fsync(to) == 0;
    std::string problem = isWhole ? "" : why("not enough room");
    fchmod(to, before.st_mode & 07777); // drives have no such thing
    if (close(to) != 0 && problem.empty()) problem = why("it was not written");
    if (problem.empty() && rename(next.c_str(), path.c_str()) != 0) problem = why("it cannot be replaced");
    if (!problem.empty()) unlink(next.c_str());
    return problem;
}

}
