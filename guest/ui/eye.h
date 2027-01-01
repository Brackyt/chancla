// The camera at the moment a picture is made, and what stands in the world seen through it.
#pragma once
#include "sheet.h"

namespace chancla {

bool see(const Eye& eye, float across, float upright, const Vec& place, float& x, float& y); // on a screen of 1920 x 1080. false: behind it
Eye eyeAhead(int pictures); // where the camera will be so many pictures from now, if it goes on turning like this
int drawStick(const Sheet& sheet, const Stick& stick, const Eye& eye, Figure* out); // how many figures, at most 2

}
