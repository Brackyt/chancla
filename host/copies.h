// The file that was started, when it lies in a folder of this console or on a drive. Many programs start files from there, and none
// of them tells which one it was. So it is looked for by what is in it: a mark with its version.
#pragma once
#include <string>
#include <vector>

#include "fetch.h"

#define CHANCLA_MARK "CHANCLA-MENU-FILE:" // the version comes behind it, and a semicolon

namespace chancla {

// Every file with this mark in the folders that such programs use. In the top folder of a drive only when there is none in those.
// `root` is for tests: the folder that stands for the whole console.
std::vector<std::string> findCopies(const std::string& mark, const Progress& progress, const std::string& root = "");
bool hasMark(const std::string& path, const std::string& mark);

// The new file takes the place and the name of the old one: programs remember it by that. There is a whole one at any time. Empty: it
// worked, else why not.
std::string replaceFile(const std::string& path, const std::vector<uint8_t>& file);

}
