// What is to be seen, as a list. The script thread writes a whole one for each frame, the render thread shows the
// newest. Places and sizes are for a screen of 1920 x 1080, whatever the console sends to the TV.
#pragma once
#include "base.h"
#include "maths.h"

namespace chancla {

struct Color {
    uint32_t rgb = 0xffffff;
    float alpha = 1;
    Color fade(float part) const { return {rgb, alpha * part}; }
};
uint32_t blend(uint32_t a, uint32_t b, float part);

enum class Side : uint8_t { Left, Middle, Right };
enum class Font : uint8_t { Menu = 30, Heavy = 16, Plain = 15, Bold = 14, Script = 26, Logo = 25 }; // the game's numbers

enum class Shape : uint8_t {
    Box,  // a: radius of the corners
    Slab, // leans to the right: a: by how much of its height. b: how much of two corners is cut off
    Dot,
    Arc,  // w: radius, h: thickness, a and b: from and to, in turns, 0 is at the top
    Icon, // a: its number
};

struct Figure {
    Shape shape = Shape::Box;
    bool isBlend = false; // from `color` at the left to `to` at the right
    float x = 0, y = 0, w = 0, h = 0, a = 0, b = 0;
    Color color, to;
};

struct Words {
    float x = 0, y = 0, w = 0; // the text stands at one side of this width; y is the top
    float size = 0;
    Color color;
    Side side = Side::Left;
    Font font = Font::Menu;
    char text[100] = {};
};

enum class Icon : uint8_t {
    Shield, Star, Heart, Person, Car, Gun, Pin, Globe, Camera, Gear, Bolt, Ramp, Flag, Rewind, Clock, Ghost, Wave, Drop, Wheel, Paint, Search, Folder,
    Play, Plus, Fire, Crowd, Paw, Sun, Eye, Dice, Key, Chain, Stone, Split, Moon, Shirt, Wrench, Box, Up, Down, Left, Right, Cross, Circle, UpDown, LeftRight, Slipper, count
};

// Where the camera is and how it looks. Not good while the game has none.
struct Eye {
    Vec place, ahead, up;
    bool isGood = false;
};
Eye eyeNow(); // eye.cpp. Only reads, on any thread

// A frame around something that stands in the world. Its place on the screen is worked out when the picture is made: the
// camera has moved on since the sheet was written.
struct Stick {
    Vec top, bottom;
    Color color;
};

// Everything in the upper layer covers everything in the lower one. In a layer, texts are over figures.
class Sheet {
public:
    static constexpr int layers = 2, mostFigures = 120, mostWords = 56;

    struct Layer {
        Figure figure[mostFigures];
        Words words[mostWords];
        int figures = 0, texts = 0;
    };

    void clear() {
        for (Layer& l : layer) l.figures = l.texts = 0;
        upper_ = sticks = 0;
    }
    void useLayer(int n) { upper_ = n; }
    void box(float x, float y, float w, float h, Color color, float round = 0) { add({Shape::Box, false, x, y, w, h, round, 0, color, {}}); }
    void slab(float x, float y, float w, float h, float lean, Color color, float cut = 0) { add({Shape::Slab, false, x, y, w, h, lean, cut, color, {}}); }
    void slab(float x, float y, float w, float h, float lean, Color from, Color to, float cut = 0) { add({Shape::Slab, true, x, y, w, h, lean, cut, from, to}); }
    void boxBlend(float x, float y, float w, float h, Color from, Color to, float round = 0) { add({Shape::Box, true, x, y, w, h, round, 0, from, to}); }
    void dot(float x, float y, float radius, Color color) { add({Shape::Dot, false, x - radius, y - radius, 2 * radius, 2 * radius, 0, 0, color, {}}); }
    void arc(float x, float y, float radius, float thick, float from, float to, Color color) { add({Shape::Arc, false, x, y, radius, thick, from, to, color, {}}); }
    void icon(Icon icon, float x, float y, float size, Color color) { add({Shape::Icon, false, x, y, size, size, static_cast<float>(icon), 0, color, {}}); }
    void words(const char* text, float x, float y, float w, float size, Color color, Side side = Side::Left, Font font = Font::Menu);
    // The same, and made smaller until it fits into the width.
    void fit(const char* text, float x, float y, float w, float size, Color color, Side side = Side::Left, Font font = Font::Menu);
    // On two lines when it does not fit on one.
    void lines(const char* text, float x, float y, float w, float size, Color color);
    bool empty() const { return layer[0].figures + layer[0].texts + layer[1].figures + layer[1].texts + sticks == 0; }

    Layer layer[layers];
    static constexpr int mostSticks = 24;
    Stick stick[mostSticks];
    int sticks = 0, picturesAhead = 0;
    float across = 0, upright = 0; // how much of the screen something takes that is as big as it is far away

private:
    void add(const Figure& f);
    int upper_ = 0;
};

int linesOf(const char* text, float w, float size); // 1 or 2
// About how wide a text is. The game's letters are narrow; this is on the safe side.
float widthOf(const char* text, float size);
const char* tr(const char* text); // speak.cpp: in the language of the menu. Whatever is in it already stays

// Three sheets go round: one is written, one is shown, one is on the way. No side ever waits for the other.
class SheetRing {
public:
    Sheet& blank() {
        sheets_[mine_].clear();
        return sheets_[mine_];
    }
    void hand() { mine_ = __atomic_exchange_n(&between_, mine_ | fresh, __ATOMIC_ACQ_REL) & 3; }
    const Sheet& newest() {
        if (peek(between_) & fresh) shown_ = __atomic_exchange_n(&between_, shown_, __ATOMIC_ACQ_REL) & 3;
        return sheets_[shown_];
    }

private:
    static constexpr uint32_t fresh = 4;
    Sheet sheets_[3] = {};
    uint32_t mine_ = 0, between_ = 1, shown_ = 2;
};

extern SheetRing sheets;

}
