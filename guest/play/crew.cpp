// Friends at one's side: people who join the crew, and animals that run along.
#include "cast.h"
#include "menu.h"
#include "parts.h"

namespace chancla {

int cast::dance;

namespace {

constexpr uint32_t danceName = joaat("ambient@scenarios@stand@dance@techno@high@male_a@average@base"), clipName = joaat("base");

struct Friend {
    Handle who;
    bool isHuman, isInCrew;
    uint64_t next;
    Vec ordered;
};
constinit Friend friends[24] = {};
int count;
bool wasDancing;

bool isOn() { return count > 0; }

void drop(int i) {
    if (exists(friends[i].who)) {
        if (friends[i].isInCrew) native(Fact::CrewLeave, friends[i].who);
        remove(friends[i].who);
    }
    friends[i] = friends[--count];
}

void playDance(Handle who) {
    alignas(16) static uint8_t p[0xa0];
    __builtin_memset(p, 0, sizeof p);
    const auto put = [](uint32_t place, auto v) { __builtin_memcpy(p + place, &v, sizeof v); };
    put(0x08, danceName), put(0x0c, clipName), put(0x14, 1.0f), put(0x18, 1.0f), put(0x20, 0.4f), put(0x24, 0.4f), put(0x28, -1), put(0x38, uint64_t{1}), put(0x50, 0.4f);
    native(Fact::ClipPlay, who, &p[0]);
}

void frame(const Now& n) {
    const bool startsDance = cast::dance && !wasDancing, endsDance = !cast::dance && wasDancing;
    if (cast::dance && !native<bool>(Fact::ClipLoaded, danceName)) native(Fact::ClipAsk, danceName);
    else wasDancing = cast::dance;
    int orders = 0;
    for (int i = 0; i < count; i++) {
        Friend& f = friends[i];
        if (!exists(f.who) || native<bool>(Fact::IsDead, f.who, true)) {
            friends[i--] = friends[--count];
            continue;
        }
        if (f.isHuman && wasDancing && startsDance) playDance(f.who);
        if (f.isHuman && endsDance) native(Fact::TasksStop, f.who, 0, 0, 1, 1, 0);
        // The crew follows by itself. Everybody else is told where to go, now and then.
        if (f.isInCrew || cast::dance || n.ms < f.next || orders >= 3) continue;
        const Vec at = placeOf(f.who);
        const float far = (at - n.place).size();
        f.next = n.ms + 700;
        if (far > 90) {
            setPlace(f.who, n.place - ahead(n.heading) * 6 + Vec{0, 0, 1});
        } else if (far > 4 && (f.ordered - n.place).size() > 1.5f) {
            native(Fact::GoTo, f.who, n.place - ahead(n.heading) * 2 + beside(n.heading) * (static_cast<float>(i % 5) - 2), far > 9 ? 3.0f : 2.0f, 0);
            f.ordered = n.place, orders++;
        }
    }
}

bool stop() {
    cast::dance = 0;
    if (count) drop(count - 1);
    return count == 0;
}

}

const Power crewPower = {"Friends", isOn, frame, stop};

void cast::welcome(Handle h, uint64_t) {
    if (count == size(friends)) return remove(h), say("Friends", "no room for more");
    keep(h);
    const bool isHuman = thingOf(h).isHuman();
    constexpr int mostInCrew = 7;
    int inCrew = 0;
    for (int i = 0; i < count; i++) inCrew += friends[i].isInCrew;
    Friend f = {h, isHuman, false, 0, {}};
    if (isHuman && inCrew < mostInCrew) {
        const Handle crew = native<Handle>(Fact::Crew, powers::now().player);
        if (crew.low || crew.high) native(Fact::CrewJoin, h, crew), f.isInCrew = true;
    } else {
        native(Fact::CalmPerson, h, true);
    }
    friends[count++] = f;
    say("Friends", count, " at your side");
}

void cast::sendAway() {
    say("Friends", "good bye");
    while (count) drop(count - 1);
}

}
