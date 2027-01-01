#include "place.h"

#include "copies.h"

namespace chancla {

Fetched search(const Source& from, const std::string& version, uint32_t done, uint16_t managerPort, Progress& progress, const std::string& root) {
    const auto is = [](Origin origin, std::vector<std::string> files, const std::string& detail) { return Fetched{Trouble::None, detail, {}, {origin, std::move(files)}}; };
    const auto isLeft = [&](Origin origin) { return !(done & bitOf(origin)); };
    const std::string mark = CHANCLA_MARK + version + ";";
    if (from.origin == Origin::Manager && isLeft(from.origin)) return is(from.origin, from.files, "Payload Manager started it: " + from.files[0]);
    // The manager can also start files from a drive.
    if (from.origin == Origin::Folder && hasMark(root + from.files[0], mark)) return is(from.origin, {root + from.files[0]}, "Payload Manager started it from " + from.files[0]);
    std::vector<std::string> copies = findCopies(mark, progress, root);
    const std::string many = std::to_string(copies.size()) + " files on this console";
    // Somebody who sends it from a computer can have it here too, but the one that counts is there.
    if (from.origin == Origin::Device) return is(from.origin, std::move(copies), "sent from another device, and " + many);
    if (!copies.empty()) return is(Origin::Folder, copies, many + ", the first is " + copies[0]);
    const std::string only = isLeft(Origin::Manager) ? onlyOneOfManager(managerPort, progress) : "";
    if (!only.empty()) return is(Origin::Manager, {only}, "the only one that Payload Manager has: " + only);
    return is(Origin::Unknown, {}, "not found");
}

Fetched store(const Source& source, const std::string& version, const std::vector<uint8_t>& file, uint16_t managerPort, Progress& progress) {
    if (source.files.empty()) return {Trouble::NotStored, "nothing to replace", {}, {}};
    if (source.origin == Origin::Manager) return storeInManager(source.files[0], version, file, managerPort, progress);
    std::string good, bad;
    for (const std::string& path : source.files) {
        const std::string why = replaceFile(path, file);
        std::string& list = why.empty() ? good : bad;
        list += (list.empty() ? "" : ", ") + path + (why.empty() ? "" : ": " + why);
    }
    return bad.empty() ? Fetched{Trouble::None, good, {}, {}} : Fetched{Trouble::NotStored, bad, {}, {}};
}

}
