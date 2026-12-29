#include "cars.h"
#include "menu.h"
#include "toys.h"
#include "travel.h"
#include "world.h"

namespace chancla {

namespace {

int going = -1;

// The place is reached: now the rest of the moment.
void there() {
    if (going < 0) return;
    const Moment& m = saved().moment[going];
    const Now& n = powers::now();
    world::setClock(m.hour, m.minute);
    if (m.weather) native(Fact::WeatherSet, m.weather, true, false, true, 1.0f, true, false);
    if (m.stars > 0) native(Fact::WantedSet, n.player, static_cast<int>(m.stars));
    if (m.car.model && !n.car) {
        int& inside = option::of(option::spawnInside);
        const int before = inside;
        inside = 1;
        cars::bring(m.car.model, &m.car, cars::nameOf(m.car.model));
        inside = before;
    } else if (n.car && m.speed > 3) {
        setVelocity(n.car, ahead(m.place.heading) * m.speed);
    }
    going = -1;
}

}

const Power momentsPower = {"Moments", [] { return false; }, [](const Now&) {}, [] { return going = -1, true; }};

void toys::keepMoment(int slot) {
    const Now& n = powers::now();
    const Saving saving;
    Moment m = {};
    const Vec p = n.moverThing().place();
    m.isUsed = 1;
    m.place = {p.x, p.y, p.z, n.heading};
    m.stars = static_cast<uint32_t>(most(0, native<int>(Fact::WantedLevel, n.player)));
    int h, minute;
    world::readClock(h, minute);
    m.hour = h, m.minute = minute;
    m.weather = world::weatherKey();
    m.speed = n.velocity.size();
    if (n.car) cars::copyCar(n.car, m.car);
    saved().moment[slot] = m;
    say("Moment kept", n.car ? cars::nameOf(m.car.model) : "on foot");
}

void toys::relive(int slot) {
    const Moment& m = saved().moment[slot];
    if (!m.isUsed) return keepMoment(slot);
    if (travel::isBusy()) return say("Moment", "still on the way");
    going = slot;
    if (!travel::go("Moment", {m.place.x, m.place.y, m.place.z}, m.place.heading, travel::How::Exact, there)) going = -1;
}

void toys::tellMoment(int slot, Text& out) {
    const Moment& m = saved().moment[slot];
    if (!m.isUsed) return void(out << "Free: keep this one");
    out << (m.car.model ? cars::nameOf(m.car.model) : "On foot") << ", " << m.hour << ':' << m.minute / 10 << m.minute % 10;
}

}
