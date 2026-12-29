// Small pictures, drawn by hand on a field of 24 x 24. Outlines follow each other, a hole is an outline inside another.
#pragma once
#include "sheet.h"

namespace chancla {

inline constexpr int8_t next = -1, end = -2; // another outline follows; that was all
const int8_t* outlineOf(Icon icon);

}
