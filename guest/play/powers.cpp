#include "powers.h"

#include "menu.h"
#include "player.h"
#include "world.h"

namespace chancla {

namespace {

constexpr const Power* all[] = {&shieldPower, &pardonPower, &bodyPower, &movesPower, &spawnPower, &garagePower, &driverPower, &lookPower, &armsPower, &castPower,
                                &crewPower, &travelPower, &worldPower, &streetPower, &cameraPower, &funPower, &rampPower, &momentsPower, &rewindPower,
                                &tailPower, &timeStopPower, &echoPower, &dominoPower, &partingPower, &stonePower, &leadPower, &picturePower, &moneyPower, &launchPower,
                                &loopPower, &grabPower, &stormPower, &bowlPower, &flyPower, &meteorPower, &editorPower, &fleetPower, &heroPower, &actsPower, &controlsPower, &convoyPower, &ufoPower, &chaosPower, &wavesPower,
                                &marksPower, &passagePower, &gamesPower, &shopPower, &watcherPower, &gunsmithPower, &limitsPower,
                                &sizesPower, &portalsPower, &disastersPower, &mayhemPower, &heroSetsPower, &taxiPower, &profilePower, &dronePower, &getawayPower, &fitnessPower, &sensePower, &mapPower, &rapidPower,
                                &gadgetsPower, &carGunsPower, &revengePower, &wearPower};
constexpr int powerCount = size(all);
static_assert(powerCount <= 32 * 8);

constinit Now moment = {};
bool wasOn[powerCount];
bool isEnding[powerCount]; // it was told to stop, and could not do all of it at once
uint8_t slowTurns[powerCount];

void look() {
    const uint64_t ms = nowMs();
    Now n;
    n.seconds = clamp(static_cast<float>(ms - moment.ms) / 1000, 0, 0.1f);
    n.ms = ms;
    n.gameSeconds = known(Fact::FrameSeconds) ? clamp(native<float>(Fact::FrameSeconds), 0, 0.1f) : n.seconds;
    n.player = native<Handle>(Fact::PlayerHandle);
    n.body = thingOf(n.player);
    if (n.body) {
        n.car = native<Handle>(Fact::CarOf, n.player, false);
        n.carThing = thingOf(n.car);
        if (!n.carThing) n.car = {};
        n.isDriving = n.car && native<Handle>(Fact::CarSeat, n.car, -1) == n.player;
        n.place = n.body.place();
        n.velocity = velocityOf(n.mover());
        n.heading = headingOf(n.moverThing().forward());
        n.isDead = native<bool>(Fact::IsDead, n.player, true);
    }
    n.inMission = game<uint8_t>(Fact::Mission) != 0;
    n.inScene = native<bool>(Fact::InScene);
    moment = n;
}

// A power that takes too long, again and again, would make the game stutter. It is switched off instead.
void watchTime(int i, uint64_t took) {
    const uint64_t most = link().cyclesPerMs * 6;
    slowTurns[i] = took > most ? static_cast<uint8_t>(slowTurns[i] + 1) : static_cast<uint8_t>(slowTurns[i] - (slowTurns[i] > 0));
    if (slowTurns[i] < 20) return;
    slowTurns[i] = 0;
    isEnding[i] = !all[i]->stop();
    problem("T1", all[i]->name, "switched off, it took too long");
}

}

bool powers::isPlaying() { return game<uint64_t>(Fact::PlayerPointer) != 0 && game<int32_t>(Fact::Loading) == 0; }
const Now& powers::now() { return moment; }
int powers::count() { return powerCount; }
const Power& powers::at(int n) { return *all[n]; }

void powers::frame() {
    if (!isPlaying()) return;
    look();
    if (!moment.body) return;
    if (!isStory(moment)) return void(stopAll());
    removeWaiting();
    player::watchStars(moment), world::watchClock(moment);
    player::guardFocus(moment, "the game or loading");
    Link& l = link();
    for (int i = 0; i < powerCount; i++) {
        if (!isEnding[i] && !all[i]->isOn() && !wasOn[i]) continue;
        const uint64_t start = cycles();
        post(l.doing, static_cast<uint32_t>(i + 1));
        if (isEnding[i]) {
            isEnding[i] = !all[i]->stop();
        } else {
            wasOn[i] = all[i]->isOn();
            all[i]->frame(moment);
        }
        post(l.doing, 0u);
        player::guardFocus(moment, all[i]->name);
        watchTime(i, cycles() - start);
    }
}

bool powers::hasBody() { return isPlaying() && moment.body; }
void powers::switchOff() {
    for (int i = 0; i < powerCount; i++) isEnding[i] = !all[i]->stop();
}

bool powers::stopAll() {
    bool isDone = true;
    if (isPlaying()) look();
    for (const Power* p : all) isDone = p->stop() && isDone;
    return isDone;
}

}
