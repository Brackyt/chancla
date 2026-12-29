// The huge ramp: small ones put together into one that gets steeper and steeper.
#include "menu.h"
#include "slab.h"
#include "toys.h"

namespace chancla {

int toys::hugeSize = 1, toys::hugeSpeed = 200;
constexpr const char* const toys::hugeSizes[] = {"Big, 30 m", "Huge, 50 m", "Insane, 90 m"};

namespace {

using namespace toys;

constexpr int wide = 3, mostRows = Track::most / wide;
constexpr int rowsOf[] = {6, 10, 18};
constexpr float steepest[] = {0.49f, 0.56f, 0.61f}, flattest = 0.12f, overlap = 0.05f;

struct Edge { float along, up, slope; }; // of each row, at its lower end
Edge edge[mostRows + 1];

int rows = 6, size_;
Vec start;
float heading;
bool isFlying;
uint64_t leftAt;
Vec leftFrom;

void layOut() {
    float along = 0, up = -0.04f;
    for (int r = 0; r <= rows; r++) {
        const float slope = mix(flattest, steepest[size_], clamp(static_cast<float>(r) / static_cast<float>(rows - 1), 0, 1));
        edge[r] = {along, up, slope};
        along += cosine(slope) * (slab().length - overlap), up += sine(slope) * (slab().length - overlap);
    }
}

Plate plateOf(int i) {
    const Edge& e = edge[i / wide];
    const float lane = static_cast<float>(i % wide - wide / 2) * slab().width, s = sine(e.slope), c = cosine(e.slope);
    const Vec flat = ahead(heading), up = {0, 0, 1};
    return {start + flat * e.along + beside(heading) * lane + up * e.up, flat * c + up * s, up * c - flat * s};
}

void came(Handle h, int i);
constinit Track track = {"Huge ramp", layOut, plateOf, came};
void came(Handle h, int i) { track.add(h, i); }

// Fast enough on the ramp, and then how far it went.
void ride(const Now& n) {
    if (!n.car || n.isDead) return void(isFlying = false);
    const Vec from = n.carThing.place() - start;
    const float along = from.dot(ahead(heading)), side = from.dot(beside(heading)), end = edge[rows].along;
    int r = 0;
    while (r < rows - 1 && edge[r + 1].along < along) r++;
    const float above = from.z - edge[r].up - (along - edge[r].along) * sine(edge[r].slope) / cosine(edge[r].slope);
    const bool isUp = along > 0 && along < end && size(side) < slab().width * wide / 2 && above > -1 && above < 3.5f;
    const Vec forward = n.carThing.forward();
    const float speed = n.velocity.dot(forward), want = static_cast<float>(hugeSpeed) / 3.6f;
    if (isUp && n.isDriving && speed > 3 && speed < want && forward.dot(ahead(heading)) > 0.5f) setVelocity(n.car, n.velocity + forward * least(32 * n.gameSeconds, want - speed));
    if (isUp && along > end - 6 && speed > 5) isFlying = true, leftAt = n.ms, leftFrom = n.carThing.place();
    if (!isFlying || isUp) return;
    const float far = (n.carThing.place() - leftFrom).flat();
    if (n.ms - leftAt > 25000 || far > 3000) return void(isFlying = false);
    if (n.ms - leftAt < 400 || native<float>(Fact::HeightAbove, n.car, false) > 1.6f) return showScore("Jump", far, " m", true);
    isFlying = false;
    const bool isBest = isRecord(bestJump, far);
    celebrate(isBest ? "New record" : "Jump", far, " m");
}

}

const Power launchPower = {"Huge ramp", [] { return track.isOn(); }, [](const Now& n) {
                               track.frame(n);
                               track.isReady() ? ride(n) : void(isFlying = false);
                           },
                           [] { return isFlying = false, track.clear(); }};

// The second time the pieces are there already and only move, at once.
void toys::hugeRamp() {
    const Now& n = powers::now();
    if (!track.canBuild()) return;
    const bool isThere = track.isOn() && size_ == hugeSize;
    size_ = hugeSize, rows = rowsOf[size_], heading = n.heading, isFlying = false;
    const float speed = n.car ? n.velocity.size() : 0;
    start = n.place + ahead(heading) * (22 + speed * (isThere ? 1.5f : 3.0f));
    float ground;
    start.z = surfaceBelow(start + Vec{0, 0, 4}, ground) ? ground : n.place.z - 1;
    track.build(rows * wide);
    const Vec up = {0, 0, 1.5f}, top = start + ahead(heading) * edge[rows].along + Vec{0, 0, edge[rows].up};
    Vec hit;
    if (lineHits(start + up, top + up, 1, n.mover(), hit)) return say("Huge ramp", "something is in the way here");
    say("Huge ramp", isThere ? "in front of you" : "coming");
}
void toys::hugeAway() { track.away(), say("Huge ramp", "gone"); }

}
