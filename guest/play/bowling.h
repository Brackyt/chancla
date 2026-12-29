// The rules of bowling and nothing else.
#pragma once

namespace chancla {

class Bowling {
public:
    // Pins that fell with one throw. True when new ones have to be set up.
    bool add(int pins) {
        if (isOver()) *this = {};
        roll_[rolls_++] = pins;
        left_ -= pins;
        const bool isLast = frame_ == 9;
        inFrame_++;
        isStrike_ = pins == 10 && left_ == 0 && isFresh_, isSpare_ = left_ == 0 && !isStrike_;
        const bool isEmpty = left_ == 0;
        if (!isLast) {
            if (!isEmpty && inFrame_ < 2) return isFresh_ = false, false;
            return frame_++, inFrame_ = 0, left_ = 10, isFresh_ = true;
        }
        // The last one has a third throw after a strike or a spare.
        if (isEmpty) hasMore_ = true;
        if (inFrame_ == 3 || (inFrame_ == 2 && !hasMore_)) return frame_ = 10, left_ = 10, isFresh_ = true;
        isFresh_ = isEmpty;
        if (isEmpty) left_ = 10;
        return isEmpty;
    }
    int total() const {
        int sum = 0;
        for (int f = 0, r = 0; f < 10 && r < rolls_; f++) {
            const auto at = [&](int i) { return i < rolls_ ? roll_[i] : 0; };
            const bool isStrike = at(r) == 10;
            const int two = at(r) + at(r + 1);
            sum += isStrike || two == 10 ? two + at(r + 2) : two;
            r += isStrike ? 1 : 2;
        }
        return sum;
    }
    int frame() const { return frame_ < 10 ? frame_ + 1 : 10; } // from 1
    bool isOver() const { return frame_ == 10; }
    bool isStrike() const { return isStrike_; } // the last throw
    bool isSpare() const { return isSpare_; }

private:
    int roll_[21] = {}, rolls_ = 0, frame_ = 0, inFrame_ = 0, left_ = 10;
    bool isFresh_ = true, hasMore_ = false, isStrike_ = false, isSpare_ = false;
};

}
