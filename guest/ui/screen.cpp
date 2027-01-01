// The render thread: finds the HUD's movie, puts our objects into it once, and shows the newest sheet in every render.
#include "eye.h"
#include "icons.h"
#include "maths.h"
#include "movie.h"
#include "parts.h"
#include "pictures.h"

namespace chancla {

namespace {

constexpr float scale = 2; // the movie is 3840 x 2160

struct Hud {
    uint64_t holder = 0, movie = 0, context = 0;
    bool operator==(const Hud&) const = default;
};

// The movies carry the numbers of their files in their path. Several have that of the HUD; the one on screen is full.
bool isHud(uint64_t movie) {
    constexpr const char* mark = ",824569,";
    constexpr int longest = 128, fewestChildren = 10;
    const uint64_t path = follow(movie, 0x48, 0x68);
    const uint64_t root = follow(movie, 0x58, 0xd8, 0);
    if (path < 0x10000 || path >= 0x800000000000 || !isPointer(root) || at<uint32_t>(root + 0xe0) < fewestChildren) return false;
    int fits = 0;
    for (int i = 0; i < longest && mark[fits]; i++) {
        const char c = at<char>(path + static_cast<uint64_t>(i));
        if (!c) break;
        fits = c == mark[fits] ? fits + 1 : c == mark[0] ? 1 : 0;
    }
    return !mark[fits];
}

// Fills an outline with a colour, or with one that turns into another. The second needs objects of the engine that are
// made once and used again for each figure. Without them there is one colour.
class Pen {
public:
    static constexpr int steps = 4;

    void forget() {
        colors_.forget(), alphas_.forget(), ratios_.forget(), matrix_.forget();
        isWhole_ = false;
    }
    bool build(const Movie& movie, int step) {
        constexpr const char* names[] = {"Array", "Array", "Array", "flash.geom.Matrix"};
        Item* const items[] = {&colors_, &alphas_, &ratios_, &matrix_};
        if (!movie.make(names[step], *items[step])) return false;
        if (step < 3) movie.call(*items[step], "push", 0, step == 2 ? 255 : 1);
        isWhole_ = step == 3;
        return true;
    }
    void draw(const Movie& movie, const Item& graphics, const Figure& f) const {
        if (f.isBlend && isWhole_) {
            movie.call(colors_, "splice", 0, 2, f.color.rgb, f.to.rgb);
            movie.call(alphas_, "splice", 0, 2, f.color.alpha, f.to.alpha);
            movie.call(matrix_, "createGradientBox", f.w * scale, f.h * scale, 0, f.x * scale, f.y * scale);
            Item list[5] = {Item("linear"), colors_, alphas_, ratios_, matrix_};
            movie.callWith(graphics, "beginGradientFill", list, 5);
        } else {
            movie.call(graphics, "beginFill", f.color.rgb, f.color.alpha);
        }
        outline(movie, graphics, f);
        movie.call(graphics, "endFill");
    }

private:
    static void outline(const Movie& movie, const Item& on, const Figure& f) {
        const auto go = [&](const char* how, float x, float y) { movie.call(on, how, x * scale, y * scale); };
        const auto shape = [&](const float (*points)[2], int count) {
            for (int i = 0; i <= count; i++) go(i ? "lineTo" : "moveTo", points[i % count][0], points[i % count][1]);
        };
        switch (f.shape) {
        case Shape::Box: movie.call(on, "drawRoundRect", f.x * scale, f.y * scale, f.w * scale, f.h * scale, f.a * 2 * scale, f.a * 2 * scale); break;
        case Shape::Dot: movie.call(on, "drawEllipse", f.x * scale, f.y * scale, f.w * scale, f.h * scale); break;
        case Shape::Slab: {
            const float k = f.a * f.h, l = f.x - k / 2, r = l + f.w, t = f.y, b = f.y + f.h, c = f.b, s = f.a * c;
            const float whole[][2] = {{l + k, t}, {r + k, t}, {r, b}, {l, b}};
            const float cut[][2] = {{l + k, t}, {r + k - c, t}, {r + k - s, t + c}, {r, b}, {l + c, b}, {l + s, b - c}};
            c > 0 ? shape(cut, 6) : shape(whole, 4);
            break;
        }
        case Shape::Arc: {
            constexpr float step = 1 / 48.0f;
            const int parts = most(1, static_cast<int>((f.b - f.a) / step + 0.99f));
            const auto point = [&](int i, float radius) {
                const float angle = (f.a + (f.b - f.a) * static_cast<float>(i) / static_cast<float>(parts)) * 2 * pi;
                go(i == 0 && radius == f.w ? "moveTo" : "lineTo", f.x + sine(angle) * radius, f.y - cosine(angle) * radius);
            };
            for (int i = 0; i <= parts; i++) point(i, f.w);
            for (int i = parts; i >= 0; i--) point(i, f.w - f.h);
            break;
        }
        case Shape::Icon: {
            const int8_t* p = outlineOf(static_cast<Icon>(static_cast<int>(f.a)));
            const float one = f.w / (*p == fine ? 120 : 24);
            if (*p == fine) p++;
            bool isNew = true;
            float startX = 0, startY = 0;
            for (;; p++) {
                if (*p < 0) {
                    go("lineTo", startX, startY);
                    if (*p == end) break;
                    isNew = true;
                    continue;
                }
                const float x = f.x + one * static_cast<float>(p[0]), y = f.y + one * static_cast<float>(p[1]);
                p++;
                go(isNew ? "moveTo" : "lineTo", x, y);
                if (isNew) startX = x, startY = y;
                isNew = false;
            }
            break;
        }
        }
    }

    Item colors_, alphas_, ratios_, matrix_;
    bool isWhole_ = false;
};

// Our objects. They stay where they are for as long as the game runs.
struct Layer {
    Item sprite, shape, pen, text[Sheet::mostWords];
    int lit = 0; // texts that are visible
};

class Screen {
public:
    void render(uint64_t holder) {
        const uint64_t movie = isPointer(holder) ? at<uint64_t>(holder + 0xc0) : 0;
        const Hud seen = {holder, movie, isPointer(movie) ? at<uint64_t>(movie + 0x18) : 0};
        if (hud_.holder == holder && seen != hud_) lose();
        if (!hud_.holder) return look(seen);
        if (seen != hud_) {
            // Ours is not drawn any more, but another one is, for a while: the game has made a new one.
            constexpr uint64_t gone = 2000;
            if (nowMs() - lastSeen_ > gone) look(seen);
            return;
        }
        lastSeen_ = nowMs();
        if (wish_ == Wish::Leave) return takeOut();
        if (step_ < steps) return build();
        show(sheets.newest());
        __atomic_fetch_add(&link().renders, 1, __ATOMIC_RELAXED);
    }

    // True when nothing of ours is on the screen any more.
    bool leave(uint64_t holder) {
        wish_ = Wish::Leave;
        render(holder);
        return !hud_.holder || isOut_;
    }

private:
    static constexpr int rendersToSettle = 60, retryAfter = 60, stepsAtOnce = 8, mostTries = 3;
    static constexpr int firstExtra = 2, firstLayer = firstExtra + Pen::steps + 2, stepsPerLayer = 3 + Sheet::mostWords,
                         steps = firstLayer + Sheet::layers * stepsPerLayer;

    void lose() {
        report("hud: gone");
        link().hudLost++;
        hud_ = candidate_ = {};
        settled_ = step_ = wait_ = tries_ = 0;
        shown_ = false;
        root_.forget(), ours_.forget(), shadow_.forget(), shadows_.forget(), pen_.forget();
        for (Layer& l : layer_) {
            l.sprite.forget(), l.shape.forget(), l.pen.forget();
            for (Item& t : l.text) t.forget();
            l.lit = 0;
        }
    }

    // A movie that has just come may still be loading, so it has to stay the same for a while.
    void look(const Hud& seen) {
        if (candidate_.holder && candidate_.holder != seen.holder) {
            if (nowMs() - candidateSeen_ < 1000) return;
            candidate_ = {};
        }
        if (!isPointer(seen.context) || !isHud(seen.movie)) {
            if (candidate_.holder == seen.holder) candidate_ = {};
            return;
        }
        candidateSeen_ = nowMs();
        if (candidate_ != seen) candidate_ = seen, settled_ = 0;
        if (++settled_ < rendersToSettle) return;
        if (hud_.holder) lose();
        hud_ = seen, lastSeen_ = nowMs();
        movie_ = Movie(seen.context);
        link().hudFound++;
        report("hud: found");
    }

    // A few objects in each render. One that the game refuses is asked for again later, and nothing is made twice.
    void build() {
        if (wait_ > 0) {
            wait_--;
            return;
        }
        for (int i = 0; i < stepsAtOnce && step_ < steps; i++) {
            // The menu also works without blended colours and shadows.
            const bool isExtra = step_ >= firstExtra && step_ < firstLayer;
            if (!buildStep(step_) && !(isExtra && ++tries_ >= mostTries)) {
                report("hud: refused object ", "", step_);
                wait_ = retryAfter;
                return;
            }
            if (++step_ == steps) {
                link().built++;
                report("hud: our objects are in");
            }
        }
    }

    bool buildStep(int step) {
        if (step == 0) return movie_.variable("root", root_);
        if (step == 1) {
            if (!movie_.make("flash.display.Sprite", ours_)) return false;
            movie_.set(ours_, "visible", false);
            movie_.add(root_, ours_);
            return true;
        }
        if (step < firstExtra + Pen::steps) return pen_.build(movie_, step - firstExtra);
        if (step == firstLayer - 2) {
            const Item list[] = {Item(3.0), Item(45.0), Item(0.0), Item(0.75), Item(7.0), Item(7.0), Item(1.2), Item(2.0), Item(0.0), Item(0.0), Item(0.0)};
            return movie_.make("flash.filters.DropShadowFilter", shadow_, list, 11);
        }
        if (step == firstLayer - 1) {
            if (!shadow_.isObject() || !movie_.make("Array", shadows_)) return false;
            movie_.give(shadows_, "push", shadow_);
            return true;
        }
        Layer& l = layer_[(step - firstLayer) / stepsPerLayer];
        const int part = (step - firstLayer) % stepsPerLayer;
        if (part == 0) {
            if (!movie_.make("flash.display.Sprite", l.sprite)) return false;
            movie_.add(ours_, l.sprite);
            return true;
        }
        if (part == 1) {
            if (!movie_.make("flash.display.Shape", l.shape)) return false;
            movie_.add(l.sprite, l.shape);
            return true;
        }
        if (part == 2) return movie_.read(l.shape, "graphics", l.pen);
        Item& text = l.text[part - 3];
        if (!movie_.make("flash.text.TextField", text)) return false;
        movie_.set(text, "embedFonts", true);
        static constexpr const char* switchedOff[] = {"selectable", "mouseEnabled", "wordWrap", "multiline", "visible"};
        for (const char* off : switchedOff) movie_.set(text, off, false);
        movie_.add(l.sprite, text);
        if (shadows_.isObject()) movie_.set(text, "filters", Item(shadows_));
        return true;
    }

    // Out of the game's HUD, so that a newer build finds it as it was.
    void takeOut() {
        hide();
        if (!isOut_ && ours_.isObject()) movie_.give(root_, "removeChild", ours_);
        isOut_ = true;
    }

    void hide() {
        if (!shown_) return;
        movie_.set(ours_, "visible", false);
        for (Layer& l : layer_) movie_.call(l.pen, "clear");
        shown_ = false;
    }

    // Everything is set again in each render: one source says that the game forgets it otherwise.
    void show(const Sheet& sheet) {
        if (sheet.empty() || isPaused()) return hide();
        for (int n = 0; n < Sheet::layers; n++) {
            Layer& to = layer_[n];
            const Sheet::Layer& from = sheet.layer[n];
            movie_.call(to.pen, "clear");
            if (n == 0 && sheet.sticks) drawSticks(sheet, to.pen);
            for (int i = 0; i < from.figures; i++) pen_.draw(movie_, to.pen, from.figure[i]);
            for (int i = 0; i < from.texts; i++) write(to.text[i], from.words[i]);
            for (int i = from.texts; i < to.lit; i++) movie_.set(to.text[i], "visible", false);
            to.lit = from.texts;
        }
        movie_.set(ours_, "visible", true);
        shown_ = true;
    }

    void drawSticks(const Sheet& sheet, const Item& pen) {
        const Eye eye = eyeAhead(sheet.picturesAhead);
        Figure both[2];
        for (int i = 0; eye.isGood && i < sheet.sticks; i++)
            for (int k = 0, count = drawStick(sheet, sheet.stick[i], eye, both); k < count; k++) pen_.draw(movie_, pen, both[k]);
    }

    void write(const Item& field, const Words& w) {
        static constexpr const char* sides[] = {"left", "center", "right"};
        static char markup[100 * 5 + 120]; // not on the stack: this thread has a small one
        Text text(markup);
        text << "<p align=\"" << sides[static_cast<int>(w.side)] << "\"><font face=\"$font" << static_cast<int>(w.font) << "\" size=\""
             << static_cast<int>(w.size * scale) << "\" color=\"#";
        text.hex(w.color.rgb, 6) << "\">";
        for (const char* c = w.text; *c; c++) {
            if (*c == '&') text << "&amp;";
            else if (*c == '<') text << "&lt;";
            else if (*c == '>') text << "&gt;";
            else text << *c;
        }
        text << "</font></p>";
        movie_.set(field, "x", w.x * scale);
        movie_.set(field, "y", w.y * scale);
        movie_.set(field, "width", w.w * scale);
        movie_.set(field, "height", w.size * 1.5f * scale);
        movie_.set(field, "alpha", w.color.alpha);
        movie_.set(field, "htmlText", static_cast<const char*>(markup));
        movie_.set(field, "visible", true);
    }

    Hud hud_, candidate_;
    Movie movie_;
    Item root_, ours_, shadow_, shadows_;
    Pen pen_;
    Layer layer_[Sheet::layers];
    int settled_ = 0, step_ = 0, wait_ = 0, tries_ = 0;
    uint64_t lastSeen_ = 0, candidateSeen_ = 0;
    bool shown_ = false, isOut_ = false;
    Wish wish_ = Wish::Run;
};

constinit Screen screen = {};
constinit Door door = {};

}

// Our own calls can lead the game back into this routine, on the same thread. The door sends those away.
extern "C" void chancla_after_render(uint64_t holder) {
    Link& l = link();
    const Wish wish = chancla::wish();
    if (wish == Wish::Sleep || !door.enter()) return;
    const uint64_t start = cycles();
    if (wish == Wish::Run) pictures::refill();
    if (wish == Wish::Run) screen.render(holder);
    else if (!(peek(l.left) >> hookRender & 1) && screen.leave(holder)) __atomic_fetch_or(&l.left, 1u << hookRender, __ATOMIC_ACQ_REL);
    const uint64_t took = cycles() - start;
    if (took > l.worstRender) l.worstRender = took;
    door.leave();
}

}
