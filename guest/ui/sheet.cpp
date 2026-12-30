#include "sheet.h"

namespace chancla {

constinit SheetRing sheets = {};

uint32_t blend(uint32_t a, uint32_t b, float part) {
    uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const auto x = static_cast<float>(a >> shift & 255), y = static_cast<float>(b >> shift & 255);
        out |= static_cast<uint32_t>(x + (y - x) * part + 0.5f) << shift;
    }
    return out;
}

void Sheet::add(const Figure& f) {
    Layer& l = layer[upper_];
    const bool isSeen = f.color.alpha > 0.004f || (f.isBlend && f.to.alpha > 0.004f);
    if (l.figures < mostFigures && f.w > 0 && f.h > 0 && isSeen) l.figure[l.figures++] = f;
}

void Sheet::words(const char* text, float x, float y, float w, float size, Color color, Side side, Font font) {
    Layer& l = layer[upper_];
    text = tr(text);
    if (l.texts == mostWords || !*text || color.alpha <= 0.01f || size < 1) return;
    Words& it = l.words[l.texts++];
    it.x = x, it.y = y, it.w = w, it.size = size, it.color = color, it.side = side, it.font = font;
    Text(it.text) << text;
}

float widthOf(const char* text, float size) {
    float w = 0;
    for (text = tr(text); *text; text++) {
        const char c = *text;
        if ((c & 0xc0) == 0x80) continue; // the second half of a letter with an accent
        w += c == ' ' || c == '.' || c == ',' || c == '\'' || c == 'i' || c == 'l' || c == 'I' || c == '1' ? 0.27f
             : c == 'M' || c == 'W' || c == 'm' || c == 'w' ? 0.68f
             : c >= 'a' && c <= 'z' ? 0.43f : 0.49f;
    }
    return w * size;
}

void Sheet::fit(const char* text, float x, float y, float w, float size, Color color, Side side, Font font) {
    text = tr(text);
    const float wide = widthOf(text, size), smaller = wide > w ? size * w / wide : size;
    // Smaller letters stand on the same line as larger ones would.
    words(text, x, y + (size - smaller) * 0.95f, w, smaller, color, side, font);
}

int linesOf(const char* text, float w, float size) { return widthOf(text, size) > w ? 2 : 1; }

void Sheet::lines(const char* text, float x, float y, float w, float size, Color color) {
    text = tr(text);
    if (linesOf(text, w, size) == 1) return words(text, x, y, w, size, color);
    // The last space before the first line is full.
    static char first[132];
    int end = 0;
    for (int i = 0; text[i] && i < static_cast<int>(sizeof first) - 1; i++) {
        first[i] = text[i];
        if (text[i] != ' ') continue;
        first[i] = 0;
        if (widthOf(first, size) > w) break;
        end = i, first[i] = ' ';
    }
    if (!end) return fit(text, x, y, w, size, color);
    first[end] = 0;
    words(first, x, y, w, size, color);
    fit(text + end + 1, x, y + size * 1.2f, w, size, color);
}

}
