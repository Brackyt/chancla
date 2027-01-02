// Everything that is in the menu, in order. What a row does is in the file of its feature.
#include "cars.h"
#include "cast.h"
#include "catalog.h"
#include "look.h"
#include "moved.h"
#include "player.h"
#include "toys.h"
#include "travel.h"
#include "world.h"

namespace chancla {

namespace {

constexpr int& opt(int which) { return chancla_link.saved.option[which]; }
template <Fact... f> constexpr bool (*with)() = [] { return have<f...>(); };
bool inCar() { return static_cast<bool>(powers::now().car); }
void saveNow() { option::save(); }
// ---- slots: what pressing a kept one does
constexpr const char* const slotModes[] = {"Bring it back", "Replace it", "Empty it"};
template <void (*bring)(int), void (*keep)(int), auto& kept> void onSlot(int i) {
    const int mode = slotMode;
    const auto isKept = [&] {
        for (const uint8_t* p = reinterpret_cast<const uint8_t*>(&kept[i]); p < reinterpret_cast<const uint8_t*>(&kept[i] + 1); p++)
            if (*p) return true;
        return false;
    };
    if (!mode || !isKept()) return bring(i); // a free one keeps
    if (!sure(slotModes[mode], mode == 1 ? "press again, the old one is lost" : "press again, it is lost", i)) return;
    slotMode = 0;
    if (mode == 1) return keep(i);
    const Saving saving;
    __builtin_memset(&kept[i], 0, sizeof kept[i]);
    say("The slot", "is free again");
}
#define SLOT_MODE pick("Pressing a kept one", Icon::Gear, slotMode, slotModes, "Replace or empty it, once. After that it brings back again")

template <int& on> constexpr bool (*isOn_)() = [] { return on != 0; };
void microseconds(Text& out, uint64_t cycles) { out.tenths(static_cast<float>(cycles) / static_cast<float>(link().cyclesPerMs)) << " ms"; }

// ---------------------------------------------------------------- toys
using namespace toys;

constexpr Row flightRows[] = {
    fact("Farthest flight", Icon::Flag, tellRamp, bestFlight, "Your record"),
    fact("Highest", Icon::Up, tellRamp, bestHeight, "Your record"),
    fact("Longest in the air", Icon::Clock, tellRamp, bestAir, "Your record"),
};
constexpr Page flightPage("My records", Icon::Flag, flightRows);
constexpr Row rampRows[] = {
    flip("Ramp car", Icon::Ramp, ramp, "Unfolds in front of any vehicle. Drive into the traffic").then(rampChanged).needs(with<Fact::ThingMake, Fact::Attach, Fact::Collision>),
    pick("Where", Icon::Car, rampSide, rampSides, "At the back it lifts whoever drives into you, or whom you reverse into").then(rampChanged).under("Ramp"),
    pick("Angle", Icon::Up, rampAngle, rampAngles, "How steep they go up"),
    dial("Extra push", Icon::Bolt, rampForce, 0, 200, 20, " %", "0 is the pure physics of the game. More helps them up").needs(with<Fact::SetVelocity>),
    flip("Turned around", Icon::Rewind, rampTurned, "Only if the high end is not at your bonnet. It looks by itself first").then(rampChanged),
    pick("Physics", Icon::Wrench, rampWay, rampWays, "2 works best. The one at the back always takes 2"),
    pick("Slow motion", Icon::Clock, rampSlow, rampSlows, "Slows down for the good hits").under("When you hit something"),
    flip("Camera", Icon::Camera, rampCamera, "Shows the good hits from the side of the road"),
    folder("My records", Icon::Flag, flightPage, "Farthest, highest, longest in the air").under(""),
};
constexpr Page rampPage("Ramp car", Icon::Ramp, rampRows);

#define MOMENT(n, i) slot(n, Icon::Pin, onSlot<relive, keepMoment, chancla_link.saved.moment>, tellMoment, i, "Place, vehicle, time, weather, stars. Free: keeps it. Kept: takes you there")
constexpr Row momentRows[] = {SLOT_MODE, MOMENT("Moment 1", 0), MOMENT("Moment 2", 1), MOMENT("Moment 3", 2), MOMENT("Moment 4", 3), MOMENT("Moment 5", 4), MOMENT("Moment 6", 5), MOMENT("Moment 7", 6), MOMENT("Moment 8", 7)};
constexpr Page momentPage("Moments", Icon::Pin, momentRows);

constexpr Row rewindRows[] = {
    slot("Rewind now", Icon::Rewind, [](int) { rewindNow(); }, tellRewind, 0, "Press again to stop where you like. Works for you, your vehicle and the traffic"),
    dial("Speed", Icon::Bolt, rewindSpeed, 1, 6, 1, "x", "How fast it runs backwards"),
    flip("Remember", Icon::Clock, rewindReady, "Keeps the last 20 seconds. Off: costs nothing").then(rewindChanged),
};
constexpr Page rewindPage("Rewind", Icon::Rewind, rewindRows);

constexpr Row echoRows[] = {
    slot("Record, stop", Icon::Ghost, [](int) { echo(); }, tellEcho, 0, "Drive something. A solid copy repeats it for ever, and you do the next one beside it"),
    act("All together", Icon::Play, echoTogether, "Every copy starts from the beginning"),
    act("Delete", Icon::Box, echoClear, "All copies"),
};
constexpr Page echoPage("Echo", Icon::Ghost, echoRows);

constexpr Row dominoRows[] = {
    act("Build", Icon::Car, buildDominoes, "Stands vehicles on their tails in a line ahead of you"),
    act("Tip the first", Icon::Play, tipDominoes, "And watch"),
    dial("How many", Icon::Plus, dominoes, 6, 24, 2, "", "More takes longer to build"),
    act("Delete", Icon::Box, clearDominoes, ""),
};
constexpr Page dominoPage("Dominoes", Icon::Dice, dominoRows);

constexpr Row hugeRows[] = {
    act("Put it in front of me", Icon::Ramp, hugeRamp, "Again: it moves to where you look now"),
    pick("Size", Icon::Up, hugeSize, hugeSizes, "For the next one. Bigger is steeper at the end"),
    dial("Speed on it", Icon::Bolt, hugeSpeed, 0, 400, 50, " km/h", "It pulls you up to this. 0: only what you bring").needs(with<Fact::SetVelocity>),
    act("Delete", Icon::Box, hugeAway, ""),
    fact("Longest jump", Icon::Flag, tellRamp, bestJump, "Your record"),
};
constexpr Page hugePage("Huge ramp", Icon::Ramp, hugeRows);

constexpr Row loopRows[] = {
    act("Put it in front of me", Icon::Rewind, looping, "Drive into its left half. Again: it moves to where you look now"),
    pick("Size", Icon::Up, loopSize, loopSizes, "For the next one"),
    dial("Speed in it", Icon::Bolt, loopSpeed, 60, 300, 10, " km/h", "It pulls you up to this").needs(with<Fact::SetVelocity>),
    flip("Lead me through", Icon::Chain, loopLeads, "Off: only your speed and the physics of the game"),
    flip("Film it", Icon::Camera, loopFilm, "From the side, until you are out"),
    act("Delete", Icon::Box, loopAway, ""),
};
constexpr Page loopPage("Looping", Icon::Rewind, loopRows);

constexpr Row grabRows[] = {
    flip("Gravity gun", Icon::Gun, grab, "On foot: hold L2 to lift what you look at, R2 throws it, let go to put it down").needs(with<Fact::SetVelocity, Fact::Ray, Fact::CameraAhead>),
    dial("Throw", Icon::Bolt, grabThrow, 10, 120, 10, " m/s", "How hard"),
    dial("Distance", Icon::LeftRight, grabFar, 4, 30, 1, " m", "How far away it hangs"),
};
constexpr Page grabPage("Gravity gun", Icon::Gun, grabRows);

constexpr Row stormRows[] = {
    flip("Tornado", Icon::Wave, tornado, "Lifts vehicles and people, and throws them out at the top").needs(with<Fact::SetVelocity>),
    pick("Where it goes", Icon::Pin, tornadoGoes, tornadoWays, "Farther than 220 m it comes back to you"),
    dial("Force", Icon::Bolt, tornadoForce, 40, 250, 10, " %", "How hard it pulls"),
    flip("Takes me too", Icon::Car, tornadoMe, "When you drive into it. Better with God mode"),
    flip("Thunderstorm", Icon::Drop, tornadoSky, "With it, unless you chose another weather").needs(with<Fact::WeatherSet, Fact::WeatherFree>),
};
constexpr Page stormPage("Tornado", Icon::Wave, stormRows);

constexpr Row bowlRows[] = {
    act("Set up the pins", Icon::Dice, bowl, "Ten cars in front of you. Drive into them, or throw one with the gravity gun"),
    act("Delete", Icon::Box, bowlAway, ""),
    fact("Best game", Icon::Flag, tellRamp, bestBowling, "Ten rounds of two throws, 300 is the most"),
};
constexpr Page bowlPage("Car bowling", Icon::Dice, bowlRows);

constexpr Row portalRows[] = {
    slot("Pink portal here", Icon::Pin, portalHere, nullptr, 0, "Where you look, on a wall or the ground. Nothing there: in front of you"),
    slot("Blue portal here", Icon::Pin, portalHere, nullptr, 1, "The other end. Go in at one, come out of the other, as fast as before"),
    flip("Portal gun", Icon::Gun, portalGun, "Every shot opens one, pink and blue in turn").needs(with<Fact::IsShooting, Fact::Ray>),
    pick("Size", Icon::Up, portalSize, portalSizes, "For the next one"),
    act("Delete", Icon::Box, portalsAway, ""),
};
constexpr Page portalPage("Portals", Icon::Globe, portalRows);

constexpr Row sizeRows[] = {
    dial("Me", Icon::Person, sizeMe, 25, 400, 25, " %", "How large you look. Hits and doors stay as they are"),
    dial("My vehicle", Icon::Car, sizeCar, 25, 400, 25, " %", "How large it looks. Hits and roads stay as they are"),
    dial("Everybody else", Icon::Crowd, sizePeople, 25, 400, 25, " %", "Everybody within 130 m"),
    dial("Other vehicles", Icon::Car, sizeCars, 25, 400, 25, " %", "Every vehicle within 130 m"),
    flip("Feet on the ground", Icon::Down, sizeFeet, "Off: they grow and shrink around their middle"),
};
constexpr Page sizePage("Giant and tiny", Icon::UpDown, sizeRows);

constexpr Row flyRows[] = {
    flip("Flying car", Icon::Up, flying, "Left stick back: up. R2 gas, L2 brakes. Land gently and it drives again").needs(with<Fact::SetVelocity, Fact::SetSpin, Fact::HeightAbove>),
    dial("Top speed", Icon::Bolt, flySpeed, 50, 450, 25, " km/h", ""),
    flip("Stick the other way", Icon::UpDown, flyInverted, "Forward goes up"),
    flip("UFO", Icon::Globe, ufo, "Your vehicle turns into one, and flies like the flying car").needs(with<Fact::ThingMake, Fact::Attach, Fact::Alpha, Fact::SetVelocity, Fact::SetSpin>),
    flip("Beam", Icon::Down, ufoBeam, "Hold L3 above somebody or something").needs(with<Fact::SetVelocity, Fact::LightNow>).when(isOn_<ufo>, "Switch the UFO on first"),
};
constexpr Page flyPage("Flying car", Icon::Up, flyRows);

constexpr Row droneRows[] = {
    flip("Drone", Icon::Camera, drone, "Cross drops, Square grabs, Circle brings you back. You stand still meanwhile").needs(with<Fact::CamMake, Fact::CamPlace, Fact::CamTurn, Fact::CamShow, Fact::Freeze, Fact::SetPlace, Fact::Ray, Fact::Surface, Fact::LoadAround>),
    pick("View", Icon::Eye, droneView, droneViews, ""),
    dial("Speed", Icon::Bolt, droneSpeed, 20, 200, 10, " km/h", "Hold L3: twice as fast. R2 goes up, L2 down"),
    dial("Range", Icon::Pin, droneRange, 200, 1500, 100, " m", "How far it flies away from you"),
    pick("It drops", Icon::Down, droneDrops, droneLoads, "Hold Cross for more. The red light is where it lands").needs(with<Fact::Explode>).under("Bombs"),
    flip("Blow up in a crash", Icon::Fire, droneCrash, "Fly it into something. A new one comes at once").needs(with<Fact::Explode>),
    fact("Most at once", Icon::Flag, tellRamp, bestDrone, "People and vehicles with one bomb. Your record"),
};
constexpr Page dronePage("Drone", Icon::Camera, droneRows);

constexpr Row meteorRows[] = {
    flip("Meteor cars", Icon::Fire, meteors, "Burning cars fall from the sky").needs(with<Fact::CarMake, Fact::Burn, Fact::Explode>),
    pick("How often", Icon::Clock, meteorOften, meteorOftens, ""),
    pick("Where", Icon::Pin, meteorAim, meteorAims, "At you: God mode first"),
};
constexpr Page meteorPage("Meteor cars", Icon::Fire, meteorRows);

// ---------------------------------------------------------------- the player
using namespace player;
constexpr const char* const unseenNames[] = {"No", "Like a ghost", "Completely"};

constexpr auto canMove = with<Fact::SetPlace, Fact::SetVelocity, Fact::CameraAhead>;
#define HERO(n, icon, i, hint) slot(n, icon, beHero, tellHero, i, hint)
constexpr Row setRows[] = {
    HERO("The flying one", Icon::Up, 0, "God mode, flying, super punch, high jumps"),
    HERO("The fast one", Icon::Bolt, 1, "Runs at 1200 %, also up walls"),
    HERO("The wall climber", Icon::Ramp, 2, "Up walls, extra jumps, wingsuit"),
    HERO("The brute", Icon::Fire, 3, "Large, God mode, ground slam, the strongest punch"),
    HERO("The ghost", Icon::Ghost, 4, "Hardly to be seen, and nobody cares"),
    HERO("The rocket man", Icon::Fire, 5, "Jetpack, wingsuit, heat vision, God mode"),
    HERO("The flea", Icon::Paw, 6, "Tiny, and jumps 30 m"),
};
constexpr Page setPage("Hero sets", Icon::Star, setRows);

constexpr Row heroRows[] = {
    folder("Hero sets", Icon::Star, setPage, "Many powers at once. The same again: as before"),
    flip("Fly", Icon::Up, flight, "Hold Cross to take off. You go where you look, R2 is fast, Circle goes down").needs(canMove).told("close the menu, then hold Cross").under("In the air"),
    dial("Flying speed", Icon::Bolt, flightSpeed, 10, 100, 5, " m/s", "R2 triples it"),
    pick("Flying pose", Icon::Person, flightPose, poseNames, "How your body looks up there").needs(with<Fact::SkyDive, Fact::TasksStop>),
    flip("Jetpack", Icon::Fire, jetpack, "Hold Cross to go up, the left stick steers").needs(canMove).told("close the menu, then hold Cross"),
    flip("Wingsuit", Icon::Wave, glide, "Jump from something high. Look down to go faster").needs(canMove),
    flip("No clip", Icon::Ghost, noClip, "Through walls, also with your vehicle. R2 up, L2 down, L3 faster").needs(with<Fact::SetPlace, Fact::Freeze, Fact::CameraAhead>).under("Walls"),
    dial("No clip speed", Icon::Bolt, clipSpeed, 5, 150, 5, " m/s", ""),
    flip("Run up walls", Icon::Ramp, wallRun, "Jump at a wall and keep the stick forward").needs(canMove),
    dial("Super punch", Icon::Bolt, punch, 0, 80, 5, " m/s", "Whoever you hit flies away").needs(with<Fact::Health, Fact::SetVelocity>).under("Fighting"),
    flip("Heat vision", Icon::Eye, heat, "On foot, hold L2: what you look at burns").needs(with<Fact::Burn, Fact::Ray, Fact::CameraAhead>),
    pick("Revenge", Icon::Shield, revenge, revengeNames, "What happens to whoever attacks you").needs(with<Fact::InCombat, Fact::IsShooting, Fact::SetVelocity>),
    pick("Revenge when", Icon::Clock, revengeWhen, revengeWhens, "").when(isOn_<revenge>, "Choose a revenge first"),
    act("Shout", Icon::Wave, shout, "Everything in front of you flies away. Good on a quick button").needs(with<Fact::SetVelocity, Fact::CameraAhead>),
};
constexpr Page heroPage("Superpowers", Icon::Bolt, heroRows);

constexpr Row moveRows_[] = {
    dial("Super jump", Icon::Up, jump, 0, 30, 2, " m", "How high a jump goes").needs(with<Fact::IsJumping, Fact::SetVelocity>),
    dial("Extra jumps", Icon::Plus, airJumps, 0, 5, 1, "", "Press Cross again while you are up, with the menu closed"),
    flip("Ground slam", Icon::Bolt, slam, "Jump high, then Circle in the air: everything around you flies").told("close the menu, jump, then Circle"),
    flip("No fall damage", Icon::Down, noFallDamage, "Land from any height").needs(with<Fact::PersonFlag>),
    dial("Run speed", Icon::Person, run, 100, 1500, 50, " %", "How fast you run").under("Speed"),
    dial("Swim speed", Icon::Drop, swim, 100, 500, 25, " %", "How fast you swim"),
    flip("Unlimited stamina", Icon::Heart, stamina, "Never out of breath").needs(with<Fact::PersonFlag>).under("Body"),
    flip("Unlimited oxygen", Icon::Drop, lungs, "Stay under water as long as you like").needs(with<Fact::Breath>),
    flip("No ragdoll", Icon::Person, standing, "Nothing knocks you down").needs(with<Fact::MayFall>),
};
constexpr Page movePage_("Movement", Icon::Person, moveRows_);

// ---------------------------------------------------------------- vehicles
constexpr const char* const spawnColours[] = {"As it is", "Red", "Orange", "Yellow", "Lime", "Green", "Turquoise", "Cyan", "Sky blue", "Blue", "Purple", "Magenta", "Hot pink", "Black", "Dark grey",
                                              "Grey", "Silver", "White"};
constexpr Row bringRows[] = {
    flip("Spawn inside it", Icon::Person, opt(option::spawnInside), "Off: it comes in front of you").then(saveNow),
    flip("Delete the previous one", Icon::Rewind, opt(option::spawnReplace), "The one before goes away").then(saveNow),
    flip("Max upgrades", Icon::Wrench, opt(option::spawnMaxed), "Brakes, turbo, gearbox and nitro").then(saveNow),
    pick("Colour", Icon::Paint, opt(option::spawnColour), spawnColours, "What it is painted when it comes").then(saveNow),
    flip("Aircraft in the air", Icon::Up, opt(option::spawnAir), "Planes and helicopters come 100 m up").then(saveNow),
};
constexpr Page bringPage("Spawn options", Icon::Gear, bringRows);

#define CAR_SLOT(n, i) slot(n, Icon::Key, onSlot<cars::fetch, cars::store, chancla_link.saved.car>, cars::tellStored, i, "Free: keeps the vehicle you are in. Kept: brings it back as it was")
constexpr Row storedRows[] = {SLOT_MODE, CAR_SLOT("Car 1", 0),   CAR_SLOT("Car 2", 1),   CAR_SLOT("Car 3", 2),   CAR_SLOT("Car 4", 3),   CAR_SLOT("Car 5", 4),   CAR_SLOT("Car 6", 5),
                              CAR_SLOT("Car 7", 6),   CAR_SLOT("Car 8", 7),   CAR_SLOT("Car 9", 8),   CAR_SLOT("Car 10", 9),  CAR_SLOT("Car 11", 10), CAR_SLOT("Car 12", 11),
                              CAR_SLOT("Car 13", 12), CAR_SLOT("Car 14", 13), CAR_SLOT("Car 15", 14), CAR_SLOT("Car 16", 15)};
constexpr Page storedPage("My garage", Icon::Key, storedRows);
constexpr Row fleetRows[] = {
    spin("Which", Icon::Car, cars::spinCar, cars::tellCar, 0, "All, or one of those you brought. The chosen ones have a light above them"),
    act("The one I look at", Icon::Eye, cars::chooseCar, "Also one from the street: it is yours from now on").needs(with<Fact::CameraAhead, Fact::Ray>),
    act("Bring it here", Icon::Pin, cars::bringHere, "In front of you, from anywhere").needs(with<Fact::SetPlace, Fact::SetRotation>).under("Get to it"),
    act("Get in", Icon::Person, cars::getIn, "Wherever it is"),
    act("Into the last one", Icon::Person, cars::walkToLast, "Sit in your last vehicle, wherever it is"),
    act("Repair", Icon::Wrench, cars::repairIt, "").needs(with<Fact::CarFix>).under("Its state"),
    spin("Vehicle god mode", Icon::Shield, cars::spinStrong, cars::tellStrong, 0, "").needs(with<Fact::SetInvincible>),
    spin("Doors", Icon::Key, cars::spinDoors, cars::tellDoors, 0, "").needs(with<Fact::CarDoorOpen>),
    spin("Lock", Icon::Key, cars::spinLock, cars::tellLock, 0, "").needs(with<Fact::CarLock>),
    spin("Freeze", Icon::Pin, cars::spinStill, cars::tellStill, 0, "Nothing moves it").needs(with<Fact::Freeze>),
    act("Blow it up", Icon::Fire, cars::blowUp, "").needs(with<Fact::CarExplode>).under("Away with it"),
    act("Delete", Icon::Box, cars::removeIt, "The chosen one, or all").needs(with<Fact::CarDelete>),
    act("Delete the last one", Icon::Box, cars::removeLast, "The last one that you brought"),
    act("Delete this one", Icon::Box, cars::removeCurrent, "The one you sit in").when(inCar, "Sit in a vehicle first"),
};
constexpr Page fleetPage("Spawned vehicles", Icon::Car, fleetRows);

constexpr Row convoyRows[] = {
    act("Call the convoy", Icon::Plus, cars::callConvoy, "They drive behind you, wherever you go").needs(with<Fact::CarMake, Fact::PersonMake, Fact::DriveTo, Fact::SeatIn>),
    pick("Which", Icon::Car, cars::convoyKind, cars::convoyNames, ""),
    dial("How many", Icon::Plus, cars::convoySize, 1, 6, 1, "", "Six is the most, with the police"),
    act("Police backup", Icon::Star, cars::callPolice, "Two police trucks. The SWAT in them are under Your people").needs(with<Fact::CarMake, Fact::PersonMake, Fact::DriveTo, Fact::SeatIn>),
    act("Delete", Icon::Box, cars::endConvoy, "The convoy, and the police"),
};
constexpr Page convoyPage("Convoy", Icon::Chain, convoyRows);

constexpr auto carsReady = with<Fact::CarMake, Fact::ModelAsk>;
constexpr Row garageRows[] = {
    browse("By class", Icon::Folder, vehicles, wayGroups, "Super, muscle, boats, planes and more").needs(carsReady),
    browse("By make", Icon::Flag, vehicles, wayMakes, "Every maker in the game").needs(carsReady),
    browse("Search", Icon::Search, vehicles, waySearch, "Type a part of the name, the make or the class").needs(carsReady),
    browse("Favourites", Icon::Star, vehicles, wayFavourites, "Hold the button on a vehicle to add it").needs(carsReady),
    browse("Last used", Icon::Clock, vehicles, wayRecent, "The last 16").needs(carsReady),
    folder("My garage", Icon::Key, storedPage, "Vehicles kept with everything on them").under("Yours"),
    folder("Spawned vehicles", Icon::Car, fleetPage, "Every one you brought: bring it here, repair it, blow it up"),
    folder("Convoy", Icon::Chain, convoyPage, "Vehicles with drivers that come along, police too"),
    folder("Spawn options", Icon::Gear, bringPage, "Inside, in front, tuned, painted").under(""),
};
constexpr Page garagePage("Spawn a vehicle", Icon::Key, garageRows);

constexpr Row paintRows[] = {
    pick("Main colour", Icon::Paint, cars::colour1, cars::colourNames, "28 colours").then(cars::colourChanged).reads(cars::tellPaint, 0),
    pick("Second colour", Icon::Paint, cars::colour2, cars::colourNames, "Stripes, roof or trim, as the vehicle has it").then(cars::colourChanged).reads(cars::tellPaint, 1),
    pick("Third colour", Icon::Paint, cars::colour3, cars::colourNames, "Not every vehicle has one").then(cars::colourChanged).reads(cars::tellPaint, 2),
    pick("Finish", Icon::Drop, cars::finish, cars::finishNames, "Gloss, matte, chrome and more").then(cars::finishChanged).reads(cars::tellPaint, 3),
    act("New plate", Icon::Flag, cars::newPlate, "A random one").when(inCar, "Sit in a vehicle first"),
    pick("Neon", Icon::Sun, cars::neon, cars::neonNames, "Under the vehicle").then(cars::neonChanged).under("Lights and rainbow"),
    flip("Rainbow light", Icon::Sun, cars::glow, "Under the vehicle, without a step between the colours").needs(with<Fact::LightNow>),
    flip("Rainbow", Icon::Sun, cars::rainbow, "The paint goes through all colours"),
    pick("How fast", Icon::Clock, cars::rainbowPace, cars::paceNames, "Both rainbows").when([] { return cars::rainbow || cars::glow; }, "Switch a rainbow on first"),
};
constexpr Page paintPage("Paint and lights", Icon::Paint, paintRows);

constexpr Row stanceRows[] = {
    dial("Height", Icon::Up, cars::height, -30, 30, 1, "", "Lower to the left, higher to the right").then(cars::stanceChanged),
    dial("Wheel size", Icon::Wheel, cars::wheelSize, -8, 15, 1, "", "").then(cars::stanceChanged),
    dial("Rim size", Icon::Wheel, cars::rimSize, -15, 20, 1, "", "").then(cars::stanceChanged),
    dial("Camber", Icon::Wheel, cars::camber, -10, 10, 1, "", "How the wheels lean").then(cars::stanceChanged),
    dial("Wheel distance", Icon::Wheel, cars::width, -8, 30, 1, "", "How far apart the wheels are").then(cars::stanceChanged),
};
constexpr Page stancePage("Stance", Icon::Wheel, stanceRows);

constexpr Row workRows[] = {
    spin("Kind", Icon::Folder, cars::spinWork, cars::tellWork, 0, "Bumpers, bonnet, spoiler, rims and more. Only what this vehicle has").needs(with<Fact::CarPartOn>),
    spin("Part", Icon::Wrench, cars::spinWorkPart, cars::tellWorkPart, 0, "Left and right: the next one, at once on your vehicle").needs(with<Fact::CarPartOn>),
    act("Take it off", Icon::Down, cars::takeWorkOff, "Back to what it is without").needs(with<Fact::CarPartOff>),
    act("Max upgrades", Icon::Bolt, cars::fullyTuned, "Brakes, turbo, gearbox and nitro").needs(with<Fact::CarPartOn>),
    folder("Paint and lights", Icon::Paint, paintPage, "Colours, finish, neon, plate").under("Looks"),
    folder("Stance", Icon::Wheel, stancePage, "Height and wheels"),
    act("Undo all changes", Icon::Rewind, cars::undoWork, "Parts, paint and stance, as it was before the first change").needs(with<Fact::CarPartOff>).under(""),
    flip("Camera", Icon::Camera, cars::workCamera, "Shows the place of the part. Stand still for it"),
};
constexpr Page workPage("Car workshop", Icon::Wrench, workRows);

constexpr auto doorsReady = with<Fact::CarDoorOpen, Fact::CarDoorShut>;
#define DOOR(n, i) spin(n, Icon::Key, cars::spinDoor, cars::tellDoor, i, "").needs(doorsReady).when(inCar, "Sit in a vehicle first")
constexpr Row controlRows[] = {
    flip("Engine off", Icon::Bolt, cars::engineOff, "It stays off").then(cars::controlChanged).needs(with<Fact::CarEngine>).when(inCar, "Sit in a vehicle first"),
    flip("Locked", Icon::Key, cars::locked, "Nobody pulls you out").then(cars::controlChanged).needs(with<Fact::CarLock>).when(inCar, "Sit in a vehicle first"),
    pick("Lights", Icon::Sun, cars::lights, cars::lightNames, "").then(cars::controlChanged).needs(with<Fact::CarLights>).when(inCar, "Sit in a vehicle first"),
    pick("Indicators", Icon::LeftRight, cars::indicators, cars::indicatorNames, "").then(cars::controlChanged).needs(with<Fact::CarIndicator>).when(inCar, "Sit in a vehicle first"),
    flip("Siren", Icon::Star, cars::siren, "On vehicles that have one").then(cars::controlChanged).needs(with<Fact::CarSiren>).when(inCar, "Sit in a vehicle first"),
    flip("Alarm", Icon::Flag, cars::alarm, "").then(cars::controlChanged).needs(with<Fact::CarAlarm>).when(inCar, "Sit in a vehicle first"),
    flip("Horn stays on", Icon::Wave, cars::horn, "").then(cars::controlChanged).needs(with<Fact::CarHorn>).when(inCar, "Sit in a vehicle first"),
    act("Next seat", Icon::Person, cars::nextSeat, "The next one that is free").needs(with<Fact::SeatIn, Fact::CarSeats, Fact::CarSeatFree>).when(inCar, "Sit in a vehicle first"),
    DOOR("Front left", 0).under("Doors"), DOOR("Front right", 1), DOOR("Rear left", 2), DOOR("Rear right", 3), DOOR("Bonnet", 4), DOOR("Boot", 5),
    act("All doors", Icon::Key, cars::allDoors, "All open, all shut").when(inCar, "Sit in a vehicle first"),
    act("Take the doors off", Icon::Box, cars::doorsOff, "").needs(with<Fact::CarDoorOff>).when(inCar, "Sit in a vehicle first"),
    act("Windows", Icon::UpDown, cars::windows, "Down, up").needs(with<Fact::CarWindowsDown, Fact::CarWindowUp>).when(inCar, "Sit in a vehicle first").under("Windows and tyres"),
    act("Flat tyres", Icon::Wheel, cars::popTyres, "All of them").needs(with<Fact::CarTyrePop>).when(inCar, "Sit in a vehicle first"),
};
constexpr Page controlPage("Doors and switches", Icon::Key, controlRows);

namespace tune = cars::tune;
#define TUNE(which) chancla_link.saved.tuning.value[tune::which]
#define HABIT(name, icon, i, hint) flip(name, icon, chancla_link.saved.tuning.value[tune::firstHabit + i], hint).then(cars::tuningChanged).when(cars::hasHabits, "The getaway has its own habits")
constexpr Row habitRows[] = {
    HABIT("Stops for vehicles", Icon::Car, 0, "It waits behind them"),
    HABIT("Stops for people", Icon::Person, 1, ""),
    HABIT("Stops at red lights", Icon::Sun, 2, ""),
    HABIT("Around vehicles", Icon::Split, 3, "It overtakes. The most important one"),
    HABIT("Around parked ones", Icon::Split, 4, ""),
    HABIT("Around people", Icon::Crowd, 5, ""),
    HABIT("Around things", Icon::Box, 6, "Poles, bins, fences"),
    HABIT("Against the traffic", Icon::Fire, 7, "It may take the wrong side of the road"),
    HABIT("Changes lanes", Icon::UpDown, 8, "For what is in the way"),
    HABIT("Shortcuts", Icon::Bolt, 9, "Over parking lots and the like"),
    HABIT("Small roads", Icon::Pin, 10, "Those the traffic does not use"),
};
constexpr Page habitPage("Road habits", Icon::Car, habitRows);
#define TUNING(n, i) slot(n, Icon::Key, onSlot<cars::useTuning, cars::keepTuning, chancla_link.saved.keptTuning>, cars::tellTuning, i, "Free: keeps how Mine drives now. Kept: brings it back")
constexpr Row startRows[] = {
    slot("Reckless", Icon::Fire, cars::startTuning, nullptr, 0, "The getaway, racing, with brakes at 130 %"),
    slot("Race driver", Icon::Flag, cars::startTuning, nullptr, 1, "Reckless with bends at 150 %"),
    slot("The usual driver", Icon::Person, cars::startTuning, nullptr, 2, "In a hurry. This one has road habits to change"),
    slot("Around everything", Icon::Split, cars::startTuning, nullptr, 3, "The usual driver, around people and things too"),
    TUNING("My driving 1", 0), TUNING("My driving 2", 1), TUNING("My driving 3", 2),
    SLOT_MODE,
};
constexpr Page startPage("Start from", Icon::Rewind, startRows);
constexpr Row tuneRows[] = {
    folder("Start from", Icon::Rewind, startPage, "Ready-made ones, and three of your own"),
    pick("Who drives", Icon::Person, TUNE(who), cars::whoNames, "The getaway drives like your partner in a chase").then(cars::tuningChanged),
    dial("Highest speed", Icon::Bolt, TUNE(fastest), 60, 400, 10, " km/h", "The driver slows down for bends by itself").then(cars::tuningChanged).under("Speed and brakes"),
    dial("Speed in bends", Icon::Wheel, TUNE(bends), 50, 200, 5, " %", "How much grip the driver counts on. 100: as the game has it").then(cars::tuningChanged).needs(with<Fact::DriveCare>),
    dial("Trust in the brakes", Icon::Wheel, TUNE(brakes), 50, 200, 5, " %", "More: the driver brakes later before a bend").then(cars::tuningChanged).needs(with<Fact::DriveCare>),
    pick("Brakes for traffic", Icon::Shield, TUNE(brake), cars::brakeNames, "Our own brake, for who is right in front").then(cars::tuningChanged),
    dial("Pushy", Icon::Fire, TUNE(push), 0, 100, 10, " %", "How bold the driver is").then(cars::tuningChanged).under("Character"),
    dial("Race driver", Icon::Flag, TUNE(race), 0, 100, 10, " %", "What the game calls racing. Try it").then(cars::tuningChanged),
    flip("Backs up when stuck", Icon::Rewind, TUNE(backsUp), "And then around").then(cars::tuningChanged),
    folder("Road habits", Icon::Car, habitPage, "What it stops for and what it drives around. Try them one by one"),
    fact("This trip", Icon::Clock, cars::tellTrip, 0, "Drive the same way twice to compare").under("Compare"),
    fact("The trip before", Icon::Clock, cars::tellTrip, 1, "Drive the same way twice to compare"),
};
constexpr Page tunePage("Driving tuner", Icon::Gear, tuneRows);

constexpr Row pilotRows[] = {
    act("Drive me to the waypoint", Icon::Pin, cars::driveToWaypoint, "Set one on the map first. Steer or brake to take over").needs(with<Fact::DriveTo>).when(inCar, "Sit in a vehicle first"),
    act("Just drive", Icon::Play, cars::driveAround, "Anywhere. Steer or brake to take over").needs(with<Fact::DriveAround>).when(inCar, "Sit in a vehicle first"),
    act("Stop", Icon::Box, cars::stopAutopilot, "You drive again"),
    pick("How it drives", Icon::Gear, cars::autopilot, cars::autopilotNames, "Reckless: like your partner in a chase. Mine: from the tuner").then(cars::autopilotChanged).under("The driver"),
    folder("Driving tuner", Icon::Wrench, tunePage, "Make your own driver, also while it drives"),
};
constexpr Page pilotPage("Autopilot", Icon::Pin, pilotRows);

constexpr Row powerRows[] = {
    dial("Engine", Icon::Bolt, cars::enginePower, 25, 500, 25, " %", "Pulling power").needs(with<Fact::Handling, Fact::EngineSection>),
    dial("Top speed", Icon::Flag, cars::topSpeed, 0, 100, 10, " % more", "On top of what it can do by itself").needs(with<Fact::CarTopSpeed>),
    dial("Grip", Icon::Wheel, cars::grip, 30, 300, 10, " %", "Low slides, high sticks").needs(with<Fact::Handling, Fact::WheelSection>),
    dial("Brakes", Icon::Down, cars::brakes, 25, 500, 25, " %", "High stops sooner").needs(with<Fact::Handling, Fact::WheelSection>),
    flip("Drift", Icon::Wheel, cars::drift, "The rear comes round").needs(with<Fact::Handling, Fact::WheelSection>).under("On the road"),
    flip("Stick to the road", Icon::Down, cars::glue, "No more flying over every bump").needs(with<Fact::HeightAbove>),
    pick("Gravity", Icon::Moon, cars::pull, cars::pullNames, "Only for your vehicle").needs(with<Fact::HeightAbove>),
    dial("Boost on L3", Icon::Fire, cars::boost, 0, 80, 10, "", "Hold L3 and hold on").needs(with<Fact::SetVelocity>).under("With L3"),
    dial("Vehicle jump (L3)", Icon::Up, cars::hop, 0, 20, 2, " m/s", "Tap L3 to jump").needs(with<Fact::SetVelocity>),
};
constexpr Page powerPage("Handling", Icon::Bolt, powerRows);

constexpr const char* const seenNames[] = {"No", "Like a ghost", "Completely"};
constexpr Row gadgetRows[] = {
    pick("Invisible vehicle", Icon::Ghost, cars::hidden, seenNames, "Only you float along the road").needs(with<Fact::Alpha, Fact::AlphaEnd>),
    pick("No collisions", Icon::Split, cars::passing, cars::passNames, "You drive through them. Walls and the road stay solid").needs(with<Fact::PassThrough, Fact::PassEnd>),
    pick("Vehicle guns", Icon::Gun, cars::guns, cars::gunNames, "On any vehicle. Hold the button below to shoot").needs(with<Fact::Bullet, Fact::Explode, Fact::Ray>).under("Vehicle guns"),
    pick("Button", Icon::Key, cars::gunButton, cars::gunButtons, "L3 is the boost and the nitro too"),
    pick("Aim", Icon::Eye, cars::gunAim, cars::gunAims, ""),
};
constexpr Page gadgetPage("Gadgets", Icon::Bolt, gadgetRows);

constexpr Row driveRows[] = {
    act("Repair", Icon::Wrench, cars::repair, "Body, tyres, engine, and washed").needs(with<Fact::CarFix>).when(inCar, "Sit in a vehicle first"),
    act("Flip upright", Icon::Rewind, cars::flip, "When it lies on its roof").when(inCar, "Sit in a vehicle first"),
    flip("Vehicle god mode", Icon::Shield, cars::safe, "No damage, no dents, no flat tyres. For any vehicle you drive").needs(with<Fact::SetInvincible>).under("Always"),
    flip("Unlimited fuel", Icon::Drop, cars::fuel, "Always full").needs(with<Fact::CarFuel>),
    flip("Unlimited nitro", Icon::Fire, cars::nitro, "Always full. Vehicles without it get some").needs(with<Fact::NitroThere, Fact::NitroFill, Fact::CarPartOn>),
    flip("Always clean", Icon::Drop, cars::clean, "No dirt on it"),
    flip("Never falls off a bike", Icon::Person, onBike, "Whatever you crash into").needs(with<Fact::StaySeated>),
    flip("Speedometer", Icon::Clock, cars::speedometer, "At the lower right. In km/h or mph, as in the game's settings"),
    folder("Car workshop", Icon::Wrench, workPage, "Parts, paint and stance, with a camera on them").when(inCar, "Sit in a vehicle first").under("Change it"),
    folder("Handling", Icon::Bolt, powerPage, "Engine, top speed, brakes, drift, boost, hop"),
    folder("Doors and switches", Icon::Key, controlPage, "Doors, seats, lights, siren, alarm, engine").when(inCar, "Sit in a vehicle first"),
    folder("Gadgets", Icon::Bolt, gadgetPage, "Guns, invisible vehicle, no collisions"),
    folder("Autopilot", Icon::Pin, pilotPage, "It drives itself, calm or reckless").under("Where it drives"),
    flip("Drives on water", Icon::Wave, cars::onWater, "The sea is a road: gas, brakes and steering").needs(with<Fact::WaterHeight, Fact::SetVelocity, Fact::SetSpin>),
    pick("Under water", Icon::Drop, cars::underWater, cars::underNames, "The engine and you survive down there").needs(with<Fact::WaterHeight, Fact::SetVelocity, Fact::SetSpin>),
};
constexpr Page drivePage("My vehicle", Icon::Car, driveRows);

// ---------------------------------------------------------------- weapons
constexpr auto gunsReady = with<Fact::WeaponGive, Fact::Inventory, Fact::WeaponHas>;
#define GUNS(n, i) slot(n, Icon::Gun, onSlot<useGuns, keepGuns, chancla_link.saved.gun>, tellGuns, i, "Free: keeps the weapons you have now. Kept: brings them back")
constexpr Row loadRows[] = {SLOT_MODE, GUNS("Loadout 1", 0), GUNS("Loadout 2", 1), GUNS("Loadout 3", 2), GUNS("Loadout 4", 3)};
constexpr Page loadPage("Loadouts", Icon::Key, loadRows);

constexpr Row aimRows[] = {
    pick("Aimbot", Icon::Eye, homing, homingNames, "Hold L2: one person, until you let go or push the stick").needs(with<Fact::IsShooting, Fact::Ray, Fact::Bullet, Fact::WeaponHeld>),
    pick("Triggerbot", Icon::Gun, trigger, triggerNames, "While you aim with L2 at somebody").needs(with<Fact::Ray, Fact::WeaponHeld, Fact::InCombat>),
    flip("No recoil", Icon::Down, noRecoil, "Your aim does not climb. Whoever has the same weapon gets it too").needs(with<Fact::Recoil>),
    flip("No spread", Icon::Pin, noSpread, "Every bullet goes to the middle. Whoever has the same weapon gets it too").needs(with<Fact::WeaponSheet>),
    pick("Rapid fire", Icon::Bolt, rapid, rapidNames, "Hold R2, with pistols too. Whoever has the same class of gun gets it too").needs(with<Fact::PersonHands, Fact::HeldThings, Fact::ThingGun, Fact::MoveTime, Fact::IsShooting>),
    flip("People through walls", Icon::Crowd, world::seesPeople, "A frame around everybody within 150 m. Red: they fight you, blue: police, green: yours").needs(with<Fact::ScreenPlace, Fact::CameraAhead>),
};
constexpr Page aimPage("Aim", Icon::Eye, aimRows);
constexpr Row shotRows[] = {
    pick("Ammo type", Icon::Fire, rounds, roundNames, "What happens where a shot lands").needs(with<Fact::IsShooting, Fact::Ray, Fact::Explode>),
    pick("Each shot also", Icon::Bolt, special, specialNames, "To whatever you hit, or to where you hit").needs(with<Fact::IsShooting, Fact::Ray, Fact::SetVelocity>),
    dial("Push", Icon::Bolt, force, 0, 60, 5, " m/s", "Shots throw what they hit").needs(with<Fact::IsShooting, Fact::Ray, Fact::SetVelocity>),
};
constexpr Page shotPage("Special ammo", Icon::Fire, shotRows);
constexpr auto smithReady = with<Fact::GunBegin, Fact::GunAdd, Fact::GunCommit, Fact::GunUse, Fact::ItemCatalog, Fact::Inventory, Fact::GiveFailed, Fact::WeaponHeld>;
constexpr Row smithRows[] = {
    spin("Kind", Icon::Folder, spinGunKind, tellGunKind, 0, "Sight, muzzle, magazine, camo, colours. Only what this gun has").needs(smithReady),
    spin("Part", Icon::Wrench, spinGunPart, tellGunPart, 0, "Left and right: the next one, at once on your gun. The game saves it").needs(smithReady),
    act("Take it off", Icon::Down, takeGunPartOff, "Where a gun can do without").needs(smithReady),
    act("Undo all changes", Icon::Rewind, undoGun, "This gun, as it was before the first change").needs(smithReady),
    flip("Camera", Icon::Camera, gunCamera, "Shows the gun. Stand still for it"),
};
constexpr Page smithPage("Gun workshop", Icon::Wrench, smithRows);
constexpr Row gunRows[] = {
    browse("Categories", Icon::Folder, weapons, wayGroups, "Pistols, rifles, melee and more").needs(gunsReady),
    browse("Search", Icon::Search, weapons, waySearch, "Type a part of the name").needs(gunsReady),
    browse("Favourites", Icon::Star, weapons, wayFavourites, "Hold the button on a weapon to add it").needs(gunsReady),
    browse("Last used", Icon::Clock, weapons, wayRecent, "").needs(gunsReady),
    act("Give all weapons", Icon::Plus, allWeapons, "One by one, takes about half a minute").needs(gunsReady),
    folder("Loadouts", Icon::Key, loadPage, "Four sets of weapons"),
    flip("Unlimited ammo", Icon::Gun, endlessAmmo, "").needs(with<Fact::AmmoEndless>).under("Ammo"),
    flip("No reload", Icon::Rewind, noReload, "").needs(with<Fact::ClipEndless>),
    folder("Gun workshop", Icon::Wrench, smithPage, "Sights, muzzles, magazines, camos and colours for the gun in your hands").under("The gun in your hands"),
    folder("Aim", Icon::Eye, aimPage, "Aimbot, triggerbot, no recoil, no spread"),
    folder("Special ammo", Icon::Fire, shotPage, "What a shot does where it lands, and to whom"),
};
constexpr Page gunPage("Weapons", Icon::Gun, gunRows);

// ---------------------------------------------------------------- people
constexpr auto bodiesReady = with<Fact::OutfitFind, Fact::OutfitLoad, Fact::Wear, Fact::ModelAsk>;
void allHome() {
    if (!sure("Everybody", "press again, and all of them go")) return;
    cars::endConvoy(), cast::sendAway();
    say("Everybody", "gone");
}
constexpr Row manageRows[] = {
    spin("Who", Icon::Crowd, cast::spinWho, cast::tellWho, 0, "Everybody, or one of them. The chosen ones have a light above them"),
    act("Who I look at", Icon::Eye, cast::chooseLooked, "One of yours: chosen. Somebody from the street: comes along from now on").needs(with<Fact::CameraAhead, Fact::Ray>),
    spin("Job", Icon::Gear, cast::spinJob, cast::tellJob, 0, "What they do for you"),
    browse("Weapon", Icon::Gun, cast::armoury, wayGroups, "Any of them. Their ammo never ends").needs(gunsReady).under("Weapons"),
    act("The weapon I hold", Icon::Gun, cast::armLikeMe, "The same one for them").needs(with<Fact::WeaponGive, Fact::Inventory, Fact::WeaponHeld>),
    act("Holster weapons", Icon::Down, cast::disarm, "They put it away").needs(with<Fact::WeaponEquipB>),
    act("Attack who I look at", Icon::Bolt, cast::attackLooked, "Whatever their job is").needs(with<Fact::Attack>),
    act("Stop fighting", Icon::Shield, cast::standDown, "Back to their job"),
    spin("God mode", Icon::Shield, cast::spinSafe, cast::tellSafe, 0, "").needs(with<Fact::SetInvincible>).under("Health"),
    act("Heal, get up again", Icon::Heart, cast::getUp, "Also those who are dead").needs(with<Fact::Resurrect, Fact::SetHealth>),
    act("Come here", Icon::Pin, cast::comeHere, "At once, in front of you").under("Where they are"),
    act("Into my vehicle", Icon::Car, cast::intoCar, "At once. Friends and bodyguards also get in by themselves").needs(with<Fact::SeatIn, Fact::CarSeatFree>),
    act("Out of the vehicle", Icon::Person, cast::outOfCar, "").needs(with<Fact::CarLeave>),
    spin("Clothes", Icon::Shirt, cast::spinClothes, cast::tellClothes, 0, "The next ones that fit. Many people have only their own").needs(bodiesReady).under("Looks"),
    spin("They do", Icon::Play, cast::spinAct, cast::tellAct, 0, "Dance, cheer, hands up").needs(with<Fact::ClipPlay>),
    browse("Any animation", Icon::Play, cast::theirMoves, wayGroups, "235 of them.").needs(with<Fact::ClipPlay>),
    act("Copy them", Icon::Ghost, cast::copyThem, "One more of the same, with clothes and weapon").needs(with<Fact::PersonClone>),
    act("Let them go", Icon::Paw, cast::letGo, "They walk away and live on").under("Away with them"),
    act("Remove", Icon::Box, cast::takeAway, "Whoever is from the street only walks away"),
    act("Remove everybody", Icon::Box, allHome, "Friends, bodyguards, and the convoy too"),
};
constexpr Page managePage("Your people", Icon::Crowd, manageRows);

constexpr Row guardRows[] = {
    act("Call them", Icon::Plus, cast::callGuards, "They come from behind you, with their weapon").needs(bodiesReady),
    dial("How many", Icon::Crowd, cast::guardCount, 1, 7, 1, "", "Call again for more, up to 24 people in all"),
    pick("Who", Icon::Person, cast::guardLook, cast::guardLooks, "Me: copies of you"),
    pick("Weapon", Icon::Gun, cast::guardGun, cast::guardGuns, "Any other one: under Your people"),
    act("Copy myself", Icon::Ghost, cast::cloneMe, "With your clothes and your weapon, as a bodyguard").needs(with<Fact::PersonClone>),
    pick("They fight", Icon::Bolt, cast::fights, cast::fightNames, "Aim: hold L2 on somebody").needs(with<Fact::Attack, Fact::InCombat>).under("Fighting"),
    flip("The police too", Icon::Star, cast::fightsPolice, "Off: they let the police be").when(isOn_<cast::fights>, "They fight nobody right now"),
    flip("God mode", Icon::Shield, cast::guardSafe, "For the next ones that come"),
    pick("Where they walk", Icon::LeftRight, cast::guardForm, cast::formNames, "Around you, behind you, in front, side by side").under(""),
};
constexpr Page guardPage("Bodyguards", Icon::Shield, guardRows);

constexpr auto shopReady = with<Fact::DraftNew, Fact::DraftCopy, Fact::DraftAdd, Fact::DraftRemove, Fact::DraftFree, Fact::DraftLoad, Fact::Drafts, Fact::PieceSlot, Fact::PersonLook, Fact::Wear, Fact::OutfitLoad>;
#define WORN(n, icon, i) slot(n, icon, cast::takeOffSpot, cast::tellSpot, i, "Press to take it off").needs(shopReady)
constexpr Row wornRows[] = {WORN("Hat", Icon::Up, 0), WORN("Glasses", Icon::Eye, 1), WORN("Mask", Icon::Ghost, 2), WORN("Hair", Icon::Person, 3), WORN("Beard", Icon::Person, 4), WORN("Top", Icon::Shirt, 5), WORN("Jacket", Icon::Shirt, 6),
                            WORN("Trousers, shorts, skirt", Icon::Down, 7), WORN("Shoes", Icon::Slipper, 8), WORN("Tattoos", Icon::Paint, 9)};
constexpr Page wornPage("What I wear", Icon::Person, wornRows);
#define DRESS(n, i) slot(n, Icon::Shirt, onSlot<cast::useDress, cast::keepDress, chancla_link.saved.dress>, cast::tellDress, i, "Free: keeps everything you wear, with hair and tattoos. Kept: puts it on").needs(shopReady)
constexpr Row dressRows[] = {SLOT_MODE, DRESS("My look 1", 0), DRESS("My look 2", 1), DRESS("My look 3", 2), DRESS("My look 4", 3), DRESS("My look 5", 4), DRESS("My look 6", 5), DRESS("My look 7", 6), DRESS("My look 8", 7), DRESS("My look 9", 8),
                             DRESS("My look 10", 9), DRESS("My look 11", 10), DRESS("My look 12", 11)};
constexpr Page dressPage("My looks", Icon::Shirt, dressRows);
constexpr Row shopRows[] = {
    spin("Kind", Icon::Folder, cast::spinKind, cast::tellKind, 0, "Hats, hair, tops, shoes, tattoos and more").needs(shopReady),
    spin("Piece", Icon::Shirt, cast::spinGarment, cast::tellGarment, 0, "Left and right: the next one, at once on you").needs(shopReady),
    spin("Colour", Icon::Paint, cast::spinColour, cast::tellColour, 0, "Every colour the game has of it").needs(shopReady),
    act("Take it off", Icon::Down, cast::takeOffKind, "Everything of this kind").needs(shopReady),
    pick("Camera", Icon::Camera, cast::shopCamera, cast::shopCameras, "Shows you while you choose"),
    browse("Categories", Icon::Folder, garments, wayGroups, "Lists of all pieces. Once more takes it off").needs(shopReady).under("Lists"),
    browse("Search", Icon::Search, garments, waySearch, "Type a name or a colour").needs(shopReady),
    browse("Favourites", Icon::Star, garments, wayFavourites, "Hold the button on a piece to add it").needs(shopReady),
    browse("Last used", Icon::Clock, garments, wayRecent, "").needs(shopReady),
};
constexpr Page shopPage("Clothes shop", Icon::Shirt, shopRows);
constexpr auto canWear = with<Fact::ThingMake, Fact::ThingQueue, Fact::ModelAsk, Fact::Attach, Fact::Detach>;
#define READY(n, icon, i) slot(n, icon, cast::wearReady, cast::tellReady, i, "Once more takes it off").needs(canWear)
constexpr Row readyRows[] = {READY("Traffic cone", Icon::Up, 0), READY("Pumpkin head", Icon::Person, 1), READY("Watermelon head", Icon::Person, 2), READY("TV head", Icon::Person, 3), READY("Bucket over the head", Icon::Person, 4),
                             READY("Diving helmet", Icon::Person, 5), READY("Rubber duck", Icon::Up, 6), READY("Toilet", Icon::Up, 7), READY("Surfboard", Icon::Wave, 8), READY("Electric guitar", Icon::Bolt, 9), READY("Axe", Icon::Fire, 10),
                             READY("Stuffed alligator", Icon::Paw, 11), READY("Flamingo float", Icon::Paw, 12), READY("Balloons", Icon::Up, 13), READY("Boombox", Icon::Box, 14)};
constexpr Page readyPage("Ready-made", Icon::Star, readyRows);
constexpr Row wearRows[] = {
    folder("Ready-made", Icon::Star, readyPage, "Traffic cone, pumpkin head, surfboard and more"),
    browse("Categories", Icon::Folder, cast::wearables, wayGroups, "10,721 things. Any of them").needs(canWear),
    browse("Search", Icon::Search, cast::wearables, waySearch, "Type a part of the name").needs(canWear),
    act("What I look at", Icon::Eye, cast::wearLooked, "The same as any thing in the world").needs(canWear),
    pick("Where", Icon::Person, cast::wearSpot, cast::spotNames, "For the next one, and for the one chosen below").then(cast::wearSpotChanged),
    spin("Which", Icon::Box, cast::spinWorn, cast::tellWorn, 0, "Of what you wear").under("What you wear"),
    spin("Down, up", Icon::Up, cast::moveWorn, cast::tellWornMove, cast::downUp, ""),
    spin("Back, ahead", Icon::UpDown, cast::moveWorn, cast::tellWornMove, cast::nearFar, ""),
    spin("Left, right", Icon::LeftRight, cast::moveWorn, cast::tellWornMove, cast::leftRight, ""),
    spin("Turn", Icon::Rewind, cast::moveWorn, cast::tellWornMove, cast::turnBy, ""),
    spin("Tilt", Icon::Ramp, cast::moveWorn, cast::tellWornMove, cast::tiltBy, "Forward and back"),
    spin("Lean", Icon::Wheel, cast::moveWorn, cast::tellWornMove, cast::leanBy, "To the sides"),
    act("Take it off", Icon::Down, cast::takeWornOff, ""),
    act("Take everything off", Icon::Box, cast::takeAllOff, ""),
};
constexpr Page wearPage("Wear anything", Icon::Box, wearRows);
constexpr Row clothesRows[] = {
    folder("Single clothes", Icon::Shirt, shopPage, "Hats, tops, shoes, hair, beard, make-up, tattoos, one by one"),
    spin("Whole outfits", Icon::Shirt, cast::spinOutfit, cast::tellOutfit, 0, "Left and right: the next one the game has for you").needs(bodiesReady),
    folder("My looks", Icon::Star, dressPage, "Twelve of them, with hair and tattoos"),
    folder("What I wear", Icon::Person, wornPage, "Piece by piece, and off with it"),
    folder("Wear anything", Icon::Box, wearPage, "A traffic cone on your head, a surfboard on your back"),
    flip("Keep my clothes on", Icon::Shield, cast::keepsClothes, "Puts your pieces on again when the story changed them").needs(shopReady).under(""),
    act("Clean up", Icon::Drop, player::wash, "Blood, dirt and water off, once"),
    act("Undo all changes", Icon::Rewind, cast::asBefore, "What you wore before the first single piece").needs(shopReady),
};
constexpr Page clothesPage("Clothes", Icon::Shirt, clothesRows);

constexpr auto clipsReady = with<Fact::ClipPlay, Fact::ClipAsk, Fact::ClipLoaded>;
constexpr Row actRows[] = {
    browse("Categories", Icon::Folder, moves, wayGroups, "Dances, sport, sitting, working").needs(clipsReady),
    browse("Search", Icon::Search, moves, waySearch, "Among 235 animations").needs(clipsReady),
    browse("Favourites", Icon::Star, moves, wayFavourites, "Hold the button on one to add it").needs(clipsReady),
    browse("Last used", Icon::Clock, moves, wayRecent, "").needs(clipsReady),
    act("Stop", Icon::Box, cast::stopAct, "The left stick does it too"),
};
constexpr Page actPage("Animations", Icon::Play, actRows);

constexpr Row bodyRows[] = {
    act("Possess who I look at", Icon::Eye, cast::becomeLooked, "Anybody on foot, animals too. Your own body waits").needs(with<Fact::Become, Fact::CameraAhead, Fact::Ray>),
    act("Attack who I look at", Icon::Paw, cast::biteLooked, "Your body does it by itself. Made for animals").needs(with<Fact::Attack, Fact::CameraAhead, Fact::Ray>),
    act("Leap", Icon::Up, player::leap, "Also for a body that cannot jump. As high as Super jump says, or 6 m").needs(with<Fact::SetPlace, Fact::SetVelocity>),
};
constexpr Page bodyPage("Possess someone", Icon::Paw, bodyRows);

constexpr auto thingsReady = with<Fact::ThingMake, Fact::ThingQueue, Fact::ModelAsk>;
#define BUILD(n, i) slot(n, Icon::Box, onSlot<cast::useBuild, cast::keepBuild, chancla_link.saved.build>, cast::tellBuild, i, "Free: keeps all your things. Kept: brings them back")
constexpr Row buildRows[] = {
    SLOT_MODE,
    pick("Bring it", Icon::Pin, cast::buildHere, cast::buildPlaces, "Where it was needs you to be near that place"),
    BUILD("Build 1", 0), BUILD("Build 2", 1), BUILD("Build 3", 2), BUILD("Build 4", 3), BUILD("Build 5", 4), BUILD("Build 6", 5),
};
constexpr Page buildPage("Saved builds", Icon::Key, buildRows);

constexpr auto canTurn = with<Fact::SetRotation, Fact::SetPlace>;
constexpr Row editRows[] = {
    spin("Which", Icon::Box, cast::spinThing, cast::tellThing, 0, "The chosen one has a light above it"),
    act("The one I look at", Icon::Eye, cast::chooseThing, "Of yours").needs(with<Fact::CameraAhead, Fact::Ray>),
    flip("Carry it", Icon::Person, cast::carry, "It goes where you look. Off: it stays there").needs(with<Fact::CameraAhead, Fact::Ray, Fact::SetRotation>),
    pick("Step", Icon::LeftRight, cast::moveStep, cast::moveSteps, "How far one press moves it").under("Move"),
    spin("Left, right", Icon::LeftRight, cast::moveThing, cast::tellMove, cast::leftRight, "As you see it").needs(canTurn),
    spin("Near, far", Icon::UpDown, cast::moveThing, cast::tellMove, cast::nearFar, "As you see it").needs(canTurn),
    spin("Down, up", Icon::Up, cast::moveThing, cast::tellMove, cast::downUp, "").needs(canTurn),
    act("On the ground", Icon::Down, cast::onGround, "Straight down until it stands"),
    pick("Turn by", Icon::Rewind, cast::turnStep, cast::turnSteps, "How far one press turns it").under("Turn"),
    spin("Turn", Icon::Rewind, cast::moveThing, cast::tellMove, cast::turnBy, "").needs(canTurn),
    spin("Tilt", Icon::Ramp, cast::moveThing, cast::tellMove, cast::tiltBy, "Forward and back").needs(canTurn),
    spin("Lean", Icon::Wheel, cast::moveThing, cast::tellMove, cast::leanBy, "To the sides").needs(canTurn),
    act("Straight", Icon::Up, cast::upright, "No tilt, no lean"),
    act("Copy it", Icon::Plus, cast::copyThing, "One more right beside it").needs(thingsReady).under("The thing"),
    act("Copy what I look at", Icon::Eye, cast::copyLooked, "Any thing in the world, also one that is in no list").needs(thingsReady),
    spin("Freeze", Icon::Pin, cast::spinHeld, cast::tellHeld, 0, "Off: it rolls and falls"),
    spin("Solid", Icon::Shield, cast::spinSolid, cast::tellSolid, 0, "Off: you walk through it"),
    act("Delete", Icon::Box, cast::removeThing, ""),
};
constexpr Page editPage("Move and copy", Icon::Wrench, editRows);

constexpr Row thingRows[] = {
    browse("Categories", Icon::Folder, objects, wayGroups, "77 ramps, and everything else").needs(thingsReady),
    browse("Search", Icon::Search, objects, waySearch, "Among 10,721 things").needs(thingsReady),
    browse("Favourites", Icon::Star, objects, wayFavourites, "").needs(thingsReady),
    browse("Last used", Icon::Clock, objects, wayRecent, "").needs(thingsReady),
    folder("Move and copy", Icon::Wrench, editPage, "Each thing you put down, one by one").under("What you put down"),
    folder("Saved builds", Icon::Key, buildPage, "Everything you put down, for another day"),
    flip("Freeze new objects", Icon::Pin, cast::objectsStay, "Off: they roll and fall. For the next ones"),
    act("Delete the last one", Icon::Box, cast::removeLastObject, ""),
    act("Delete all", Icon::Box, [] { if (sure("Objects", "press again, and all of them go")) cast::removeObjects(); }, "Everything that you put down"),
};
constexpr Page thingPage("Build", Icon::Box, thingRows);

// ---------------------------------------------------------------- places
constexpr Row travelRows[] = {
    act("Teleport to the waypoint", Icon::Pin, travel::toWaypoint, "Set one on the map first").needs(with<Fact::Waypoint, Fact::SetPlace>),
    flip("Teleport with my vehicle", Icon::Car, travel::withCar, "Off: you go alone"),
    act("Go back", Icon::Rewind, travel::back, "To where the last trip began"),
    act("Unstuck", Icon::Up, travel::up, "3 m up and ahead"),
    browse("Places", Icon::Folder, places, wayGroups, "397 of them, by kind").under("Places"),
    browse("Search", Icon::Search, places, waySearch, "Type a part of the name"),
    browse("Favourites", Icon::Star, places, wayFavourites, "Hold the button on a place to add it"),
    browse("Last used", Icon::Clock, places, wayRecent, ""),
    folder("Moments", Icon::Clock, momentPage, "Your own places, with everything around them"),
    flip("Walk through doors", Icon::Key, world::openDoors, "And drive through gates, also when they are locked").then(world::openDoorsChanged).needs(with<Fact::Collision, Fact::Alpha>).under("Doors and areas"),
    act("Open a door or gate", Icon::Key, world::openDoor, "The nearest one that is shut, within 15 m. Unlocks it first").needs(with<Fact::DoorPart, Fact::DoorOf, Fact::DoorOpen, Fact::DoorLock, Fact::DoorClosed>),
    act("Open the bank vault", Icon::Key, world::openVault, "The nearest one within 25 m. It is unlocked, and swings open").needs(with<Fact::DoorOf, Fact::DoorOpen, Fact::DoorLock, Fact::DoorClosed>),
    flip("No restricted areas", Icon::Shield, world::noLimits, "Weapons and car theft also where the game forbids them").needs(with<Fact::LimitsOff>),
};
constexpr Page travelPage("Travel", Icon::Pin, travelRows);

// ---------------------------------------------------------------- the world
constexpr Row skyRows[] = {
    pick("Weather", Icon::Sun, world::weather, world::weatherNames, "Sunny to hurricane").then(world::weatherChanged).needs(with<Fact::WeatherSet>),
    dial("Wind", Icon::Flag, world::windSpeed, 0, 60, 5, " m/s", "").then(world::windChanged).needs(with<Fact::Wind>),
    dial("Wet ground", Icon::Drop, world::wet, 0, 100, 10, " %", "And puddles").then(world::wetChanged).needs(with<Fact::Wetness>),
    act("Lightning", Icon::Bolt, world::lightning, "Right ahead of you").needs(with<Fact::Explode>),
    dial("Hour", Icon::Clock, world::hour, 0, 23, 1, " h", "").then(world::timeChanged).needs(with<Fact::ClockSet>).under("Time of day"),
    dial("Minute", Icon::Clock, world::minute, 0, 59, 5, " min", "").then(world::timeChanged).needs(with<Fact::ClockSet>),
    flip("Freeze time", Icon::Clock, world::stopClock, "The light stays as it is").needs(with<Fact::ClockSpeed>),
    pick("Time speed", Icon::Moon, world::timeSpeed, world::timeSpeedNames, "Watch the shadows run").needs(with<Fact::ClockSpeed>).when([] { return !world::stopClock; }, "The clock is stopped"),
    dial("Sea level", Icon::Wave, world::water, -30, 60, 2, " m", "Low tide, or a flood").then(world::waterChanged).needs(with<Fact::WaterLevel>).under("Sea and city"),
    flip("Blackout", Icon::Moon, world::blackout, "The lights of the city go out").needs(with<Fact::CityLightsOff>),
};
constexpr Page skyPage("Sky and sea", Icon::Sun, skyRows);

constexpr Row streetRows[] = {
    dial("People", Icon::Crowd, world::people, 0, 300, 25, " %", "Above 100 the game may get slower").needs(with<Fact::PeopleNow>),
    dial("Traffic", Icon::Car, world::traffic, 0, 300, 25, " %", "Above 100 the game may get slower").needs(with<Fact::CarsNow>),
    fact("Around you now", Icon::Eye, world::tellStreet, 0, "People and vehicles of the street, 100 m around you"),
    flip("Calm city", Icon::Sun, world::calm, "Nobody gets upset").needs(with<Fact::NoAlarmNow>).under("How they behave"),
    flip("Everybody runs", Icon::Person, world::panic, "Everybody around you, drivers too. Not the police, nor your friends").needs(with<Fact::Flee>),
    flip("No police patrols", Icon::Star, world::noPolice, "Fewer police on the road").needs(with<Fact::Patrols>),
    act("Clear the road", Icon::Box, world::clearStreet, "Takes the vehicles around you away").needs(with<Fact::CarDelete>).under("At once"),
    act("Fill the street", Icon::Plus, world::callCrowd, "People come at once").needs(with<Fact::PeopleFill>),
};
constexpr Page streetPage("Streets", Icon::Crowd, streetRows);

constexpr auto mobReady = with<Fact::Attack, Fact::CalmPerson, Fact::TasksStop>;
constexpr Row onceRows[] = {
    act("Launch all cars", Icon::Up, world::launchAll, "Every vehicle around you goes up").needs(with<Fact::SetVelocity>),
    act("Explosion ahead", Icon::Fire, world::strike, "25 m in front of you").needs(with<Fact::Explode>),
    act("Set it all on fire", Icon::Fire, world::burnAll, "Vehicles and people around you").needs(with<Fact::Burn>),
    act("Blow it all up", Icon::Fire, world::blowAll, "Every vehicle around you but yours").needs(with<Fact::CarExplode>),
    act("Clear the street", Icon::Box, world::sweepAll, "Takes the vehicles and people around you away").needs(with<Fact::CarDelete, Fact::ThingDelete>),
    act("Put out the fires", Icon::Drop, world::stopFires, "80 m around you").needs(with<Fact::FireStop>),
};
constexpr Page oncePage("All at once", Icon::Fire, onceRows);

constexpr Row funRows[] = {
    flip("Fireworks", Icon::Fire, world::fireworks, "All around you").needs(with<Fact::Explode>),
    flip("Money rain", Icon::Plus, world::moneyRain, "Only to look at").needs(with<Fact::FxAt>),
    flip("Party lights", Icon::Sun, world::party, "Turning around you").needs(with<Fact::LightNow>),
    flip("Parade", Icon::Crowd, parade, "Whoever you walk past marches behind you. Stand still and they dance").needs(with<Fact::GoTo, Fact::ClipPlay>),
    flip("Raining bicycles", Icon::Wheel, world::carRain, "Look up").needs(carsReady),
    flip("Raining animals", Icon::Paw, world::animalRain, "Dogs, cats, flamingos, a tiger. They land well").needs(bodiesReady),
    flip("Vehicle force field", Icon::Shield, world::launchPad, "Cars that come too close fly up").needs(with<Fact::SetVelocity>),
    flip("Drunk", Icon::Drop, drunk, "Without the drinks").needs(with<Fact::Drunk>),
};
constexpr Page funPage("Fun", Icon::Dice, funRows);

constexpr Row chaosRows[] = {
    flip("Chaos mode", Icon::Dice, world::mayhem, "Every few seconds something else happens. Better with God mode"),
    pick("How often", Icon::Clock, world::mayhemPace, world::mayhemPaces, "Of the chaos mode"),
    flip("Zombies", Icon::Person, world::zombies, "The ones from Street Trash, and everybody on the street. They come for you").needs(mobReady).under("Everybody"),
    flip("Riot", Icon::Fire, world::riot, "Everybody against everybody, with weapons").needs(mobReady),
    flip("Purge night", Icon::Moon, world::purge, "Night, no light, no police, everybody armed, and somebody comes for you").needs(mobReady),
    pick("Earthquake", Icon::Wave, world::quake, world::quakeNames, "Vehicles jump, people fall, the lights flicker").needs(with<Fact::SetVelocity, Fact::CamShake>).under("Disasters"),
    flip("Hurricane", Icon::Drop, world::hurricane, "The wind takes vehicles and people along").needs(with<Fact::WeatherSet, Fact::Wind, Fact::SetVelocity>),
    flip("No gravity", Icon::Up, world::floating, "Vehicles and people float away").needs(with<Fact::SetVelocity, Fact::HeightAbove>),
    pick("Black hole / magnet", Icon::Moon, world::hole, world::holeNames, "Off: it all flies apart. The magnet is your vehicle, or you").needs(with<Fact::SetVelocity, Fact::SetSpin>),
    folder("All at once", Icon::Bolt, oncePage, "Launch, burn or blow up whatever is around you").under("More"),
    folder("Fun", Icon::Dice, funPage, "Fireworks, money rain, parade, party lights, raining animals"),
};
constexpr Page chaosPage("Chaos", Icon::Fire, chaosRows);

constexpr Row enemyRows[] = {
    act("Send a squad", Icon::Gun, world::callSquad, "They come for you from all sides").needs(with<Fact::PersonMake, Fact::Attack, Fact::WeaponGive>),
    pick("Who", Icon::Person, world::squadKind, world::squadNames, ""),
    dial("How many", Icon::Crowd, world::squadSize, 1, 12, 1, "", ""),
    act("Remove", Icon::Box, world::endSquad, ""),
};
constexpr Page enemyPage("Enemies", Icon::Gun, enemyRows);

constexpr auto marksReady = with<Fact::BlipEntity, Fact::BlipExists, Fact::BlipRemove>;
constexpr Row worldRows[] = {
    folder("Sky and sea", Icon::Sun, skyPage, "Weather, time, wind, water"),
    folder("Streets", Icon::Crowd, streetPage, "How many people and cars, police patrols"),
    folder("Build", Icon::Box, thingPage, "10,721 objects to put down, move and keep. Ramps first"),
    folder("Rewind", Icon::Rewind, rewindPage, "Take back the last 20 seconds").under("Time"),
    flip("Time stop", Icon::Clock, timeStop, "Everything stands still. Hit things, they glow. Off: it all lands at once").needs(with<Fact::Freeze, Fact::SetVelocity>),
    dial("Slow motion", Icon::Clock, world::gameSpeed, 5, 100, 5, " %", "Speed of the game. The menu stays fast").needs(with<Fact::GameSpeed>),
    folder("Moments", Icon::Pin, momentPage, "Keep this very moment and come back to it"),
    flip("Police on the map", Icon::Star, world::markPolice, "350 m around you").needs(marksReady).under("On the map"),
    flip("My people on the map", Icon::Crowd, world::markMine, "Friends, bodyguards, the convoy").needs(marksReady),
    act("Reveal the whole map", Icon::Globe, world::uncoverMap, "As if you had been everywhere. Takes about half a minute").needs(with<Fact::MapUncover, Fact::MapRedraw>),
};
constexpr Page worldPage("World and time", Icon::Globe, worldRows);

// ---------------------------------------------------------------- the pages of the first level that take in all others
constexpr Row castRows[] = {
    pick("Spawn as", Icon::Gear, cast::asFriend, cast::asNames, "Me: you turn into them. All others are under Your people afterwards"),
    browse("Categories", Icon::Folder, people, wayGroups, "Story, beach, police, animals and more").needs(bodiesReady),
    browse("Search", Icon::Search, people, waySearch, "Among 2,474 people and animals").needs(bodiesReady),
    browse("Favourites", Icon::Star, people, wayFavourites, "Hold the button on somebody to add them").needs(bodiesReady),
    browse("Last used", Icon::Clock, people, wayRecent, "").needs(bodiesReady),
    folder("Your people", Icon::Crowd, managePage, "Everybody you brought: weapons, jobs, one by one or all").under("With you"),
    folder("Bodyguards", Icon::Shield, guardPage, "They walk with you and fight for you"),
    folder("Enemies", Icon::Gun, enemyPage, "Squads that come for you").under("Against you"),
    folder("Possess someone", Icon::Paw, bodyPage, "Be anybody on the street, or the dog").under("Be somebody else"),
    act("Back to myself", Icon::Person, cast::backToMyself, "Jason or Lucia again").needs(bodiesReady),
};
constexpr Page castPage("People", Icon::Crowd, castRows);

constexpr auto profileReady = with<Fact::ProfileOfNow, Fact::ProfileSet, Fact::ProfileNumber, Fact::ProfileLevel, Fact::ProfileStage, Fact::ProfileToStage>;
constexpr Row profileRows[] = {
    spin("Profile", Icon::Person, spinProfile, tellProfile, 0, "Of whom you play now").needs(profileReady),
    flip("It never gets worse", Icon::Shield, keepProfile, "Whatever you do").needs(profileReady),
};
constexpr Page profilePage("Criminal profile", Icon::Person, profileRows);

constexpr auto canTrain = with<Fact::FitnessMemory, Fact::FitnessTold, Fact::CharacterNow, Fact::CharacterId, Fact::CharacterRank, Fact::CharacterRankSet, Fact::BodyRank, Fact::BodyRankSet>;
constexpr Row trainRows[] = {
    pick("Who", Icon::Person, fitWho, fitNames, ""),
    spin("Strength", Icon::Fire, spinSkill, tellSkill, 0, "Muscles, and ten more health with each level. Lucia has a fifth: steroids").needs(canTrain).under("Training"),
    spin("Cardio", Icon::Heart, spinSkill, tellSkill, 1, "Ten more stamina with each level").needs(canTrain),
    spin("Focus", Icon::Eye, spinSkill, tellSkill, 2, "A longer bar with each level").needs(canTrain),
    act("Everything to the top", Icon::Up, trainAll, "All three, for the one chosen above").needs(canTrain),
    flip("Training never fades", Icon::Clock, staysFit, "Strength and cardio stay without the gym. For both").needs(with<Fact::FitnessMemory, Fact::FitnessRules>),
    spin("Weight", Icon::Stone, spinWeight, tellWeight, 0, "").needs(canTrain).under("Body"),
    act("Show my new body", Icon::Rewind, showBody, "After a new strength or weight. The camera leaves for a moment").needs(with<Fact::FitnessMemory, Fact::SwitchStart, Fact::SwitchGoes, Fact::SwitchStage>),
    spin("Most health", Icon::Heart, spinMost, tellMost, 0, "How much fits in. Heal fills it").needs(canTrain),
    spin("Most stamina", Icon::Wave, spinMost, tellMost, 1, "").needs(canTrain),
    spin("Most focus", Icon::Eye, spinMost, tellMost, 2, "How long the bar is").needs(canTrain),
    flip("Never hungry", Icon::Dice, staysFed, "As if they had just eaten. For both").needs(with<Fact::FitnessMemory>),
};
constexpr Page trainPage("Training", Icon::Fire, trainRows);

constexpr Row meRows[] = {
    flip("God mode", Icon::Shield, godMode, "Nothing hurts you").needs(with<Fact::SetInvincible, Fact::GetProofs, Fact::SetProofs, Fact::DamageScale>),
    flip("Unlimited focus", Icon::Eye, endlessFocus, "The bar never runs out").needs(with<Fact::FocusAmount, Fact::FocusMeter>),
    act("Heal", Icon::Heart, heal, "Health, stamina and focus").needs(with<Fact::SetHealth, Fact::MostHealth>),
    act("Armour", Icon::Shield, armour, "Puts a vest on you if you have none, and fills it").needs(with<Fact::PlateSet>),
    act("Get $10,000", Icon::Plus, cash, "In cash, up to $20,000 in the wallet").needs(with<Fact::MoneyGive, Fact::Inventory, Fact::MoneyClass, Fact::MoneyCount>),
    flip("Never wanted", Icon::Star, neverWanted, "Stars that are there go at once, and none come back").needs(with<Fact::WantedLevel, Fact::WantedClear, Fact::CrimesForget, Fact::ChaseEnd, Fact::WantedLimit>).under("Police"),
    dial("Wanted level", Icon::Star, stars, 0, 6, 1, "", "The police need 20 to 40 s").then(starsChanged).needs(with<Fact::WantedSet, Fact::WantedMost, Fact::WantedLimit, Fact::PoliceSaw>),
    flip("Lock wanted level", Icon::Star, holdStars, "The police do not give up").needs(with<Fact::WantedSet>),
    folder("Criminal profile", Icon::Person, profilePage, "Professional to Irredeemable, for Jason and for Lucia"),
    folder("Superpowers", Icon::Bolt, heroPage, "Fly, no clip, jetpack, super punch, heat vision").under("Powers"),
    folder("Movement", Icon::Person, movePage_, "Super jump, fast run, ground slam, no fall damage"),
    folder("Training", Icon::Fire, trainPage, "Strength, cardio, focus, weight, never hungry"),
    pick("Invisible", Icon::Eye, unseen, unseenNames, "People still notice you").needs(with<Fact::Alpha>),
    flip("Everyone ignores you", Icon::Crowd, ignoredByAll, "Nobody cares what you do").needs(with<Fact::Ignored>),
    folder("Clothes", Icon::Shirt, clothesPage, "Single pieces, whole outfits, hair, tattoos, your looks").under("Looks"),
    folder("Animations", Icon::Play, actPage, "Dance, sit, work, train: 235 things to do"),
    flip("Always clean", Icon::Drop, player::clean, "No blood, no dirt"),
};
constexpr Page mePage("Me", Icon::Person, meRows);

constexpr Row taxiRows[] = {
    slot("Taxi job", Icon::Car, [](int) { taxi(); }, tellTaxi, 0, "People on the street want a ride. Any vehicle with a free seat will do").needs(with<Fact::RoadNear, Fact::WaypointSet, Fact::WaypointOff, Fact::PersonFree, Fact::CarEnter, Fact::CarLeave, Fact::CarSeats>),
    act("Another customer", Icon::Person, anotherCustomer, "This one can walk").when(isTaxi, "Start the job first"),
    act("Bring me a taxi", Icon::Key, bringTaxi, "Another company each time. The job works without it").needs(with<Fact::CarMake>),
    fact("Best shift", Icon::Flag, tellRamp, bestTaxi, "All you earned until you stopped"),
};
constexpr Page taxiPage("Taxi", Icon::Car, taxiRows);

constexpr Row getawayRows[] = {
    slot("Getaway job", Icon::Car, [](int) { getaway(); }, tellGetaway, 0, "Pick up the robbers, lose the police, bring them to the hideout").needs(with<Fact::RoadNear, Fact::WaypointSet, Fact::WaypointOff, Fact::PersonMake, Fact::PersonFree, Fact::CarEnter, Fact::CarLeave, Fact::CarSeats, Fact::WantedLevel, Fact::WantedSet>),
    act("Another job", Icon::Person, anotherGetaway, "These robbers can walk").when(isGetaway, "Start the job first"),
    pick("Police", Icon::Star, getawayHeat, getawayHeats, "More stars, more money"),
    act("Bring me a getaway car", Icon::Key, bringGetawayCar, "Fast, with four doors. Any other vehicle will do too").needs(with<Fact::CarMake>),
    fact("Best haul", Icon::Flag, tellRamp, bestHaul, "All you earned until you stopped"),
};
constexpr Page getawayPage("Getaway driver", Icon::Car, getawayRows);

constexpr Row recordRows[] = {
    fact("Best race", Icon::Flag, tellRamp, bestRace, "Average speed"),
    fact("Best survival", Icon::Flag, tellRamp, bestWave),
    fact("Best drift", Icon::Flag, tellRamp, bestDrift),
    fact("Best stunt", Icon::Flag, tellRamp, bestStunt),
    fact("Fastest", Icon::Flag, tellRamp, bestSpeed),
    act("Clear all records", Icon::Box, [] { if (sure("Records", "press again, and all of them go")) clearRecords(); }, "Of all toys and games").under(""),
};
constexpr Page recordPage("My records", Icon::Flag, recordRows);

constexpr Row gameRows[] = {
    slot("Checkpoint race", Icon::Flag, [](int) { race(); }, tellRace, 0, "Gates on the roads ahead, against the clock").needs(with<Fact::RoadNear, Fact::Freeze>),
    dial("Gates", Icon::Plus, raceLength, 5, 30, 5, "", "Of the race"),
    slot("Survival", Icon::Gun, [](int) { world::survival(); }, world::tellSurvival, 0, "Wave after wave, each one bigger. You heal in between").needs(with<Fact::PersonMake, Fact::Attack, Fact::WeaponGive>),
    folder("Car bowling", Icon::Dice, bowlPage, "Ten cars are the pins, you are the ball").needs(with<Fact::CarMake, Fact::Freeze, Fact::SetRotation>),
    folder("Taxi", Icon::Car, taxiPage, "Drive people around for money. Each one wants another kind of ride").needs(with<Fact::RoadNear, Fact::WaypointSet>).under("Jobs"),
    folder("Getaway driver", Icon::Bolt, getawayPage, "Robbers need somebody who can drive. Hotter and better paid each time").needs(with<Fact::RoadNear, Fact::WaypointSet, Fact::PersonMake>),
    flip("Skipping stone", Icon::Stone, stone, "Drive fast onto the water, and count").needs(with<Fact::WaterHeight, Fact::SetVelocity>).under("Points while you drive"),
    flip("Drift points", Icon::Wheel, driftPoints, "Longer slides count more"),
    flip("Stunt points", Icon::Up, stuntPoints, "Air, height, flips and spins. Land on your wheels"),
    flip("Top speed", Icon::Bolt, speedTop, "Now, and the most of this ride"),
    folder("My records", Icon::Flag, recordPage, "Your best of each, and clear them").under(""),
};
constexpr Page gamePage("Games and jobs", Icon::Flag, gameRows);

constexpr Row toyRows[] = {
    folder("Ramp car", Icon::Ramp, rampPage, "Your vehicle grows a ramp and the traffic flies"),
    folder("Huge ramp", Icon::Ramp, hugePage, "In front of you, for the longest jump").needs(with<Fact::ThingMake, Fact::ThingQueue, Fact::SetRotation>),
    folder("Looping", Icon::Rewind, loopPage, "In front of you, to drive through").needs(with<Fact::ThingMake, Fact::ThingQueue, Fact::SetRotation>),
    folder("Flying car", Icon::Up, flyPage, "Yours, with the sticks. The UFO is in here too"),
    folder("Drone", Icon::Camera, dronePage, "Fly it, drop bombs, lift people"),
    folder("Echo", Icon::Ghost, echoPage, "Drive beside solid copies of yourself"),
    flip("Snake", Icon::Chain, tail, "Every vehicle you touch follows on your way. Do not bite your tail").needs(with<Fact::SetVelocity, Fact::SetRotation>),
    flip("Part the traffic", Icon::Split, parting, "The cars ahead slide out of your way, like the Red Sea").needs(with<Fact::SetVelocity>),
    folder("Gravity gun", Icon::Gun, grabPage, "Lift it, throw it").under("For you"),
    folder("Portals", Icon::Globe, portalPage, "In at one, out at the other. With a gun for them"),
    folder("Giant and tiny", Icon::UpDown, sizePage, "You, your vehicle, everybody"),
    folder("Tornado", Icon::Wave, stormPage, "Follows you and takes everything with it").under("Around you"),
    folder("Meteor cars", Icon::Fire, meteorPage, "Burning cars from the sky"),
    folder("Dominoes", Icon::Dice, dominoPage, "With cars"),
};
constexpr Page toyPage("Toys", Icon::Bolt, toyRows);

// ---------------------------------------------------------------- the camera
constexpr Row lookRows[] = {
    pick("Effect", Icon::Eye, world::effect, world::effectNames, "Over the whole picture").then(world::effectChanged).needs(with<Fact::EffectOn>),
    dial("Its strength", Icon::Eye, world::effectStrength, 10, 100, 10, " %", "").then(world::effectChanged).needs(with<Fact::EffectStrength>).when(isOn_<world::effect>, "Choose an effect first"),
    dial("Saturation", Icon::Paint, world::saturation, -100, 100, 10, "", "").then(world::lookChanged).needs(with<Fact::SliderStrength>).under("Colours"),
    dial("Contrast", Icon::Moon, world::contrast, -100, 100, 10, "", "").then(world::lookChanged).needs(with<Fact::SliderStrength>),
    dial("Brightness", Icon::Sun, world::exposure, -100, 100, 10, "", "").then(world::lookChanged).needs(with<Fact::SliderStrength>),
    dial("Warmth", Icon::Fire, world::warmth, -100, 100, 10, "", "").then(world::lookChanged).needs(with<Fact::SliderStrength>),
    dial("Glow", Icon::Star, world::bloom, -100, 100, 10, "", "").then(world::lookChanged).needs(with<Fact::SliderStrength>),
    dial("Film grain", Icon::Camera, world::grain, 0, 100, 10, "", "").then(world::lookChanged).needs(with<Fact::SliderStrength>),
};
constexpr Page lookPage_("Picture", Icon::Eye, lookRows);

constexpr auto cameraReady = with<Fact::CamMake, Fact::CamPlace, Fact::CamTurn, Fact::CamShow, Fact::CamDestroy>;
constexpr Row cameraRows[] = {
    pick("Camera", Icon::Camera, world::camera, world::cameraNames, "Seven of our own. You go on playing under all but the last").needs(cameraReady),
    act("Teleport to the camera", Icon::Pin, world::toCamera, "You are where it is").needs(with<Fact::SetPlace>).when([] { return world::camera == size(world::cameraNames) - 1; }, "Only in Free flight, the last camera"),
    dial("Distance", Icon::Search, world::distance, 3, 40, 1, " m", "Of our cameras").when(isOn_<world::camera>, "Choose one of our cameras first"),
    dial("Field of view", Icon::Eye, world::viewAngle, 20, 110, 5, " deg", "Small is a telescope, large is an action camera").when(isOn_<world::camera>, "Choose one of our cameras first"),
    dial("Camera shake", Icon::Person, world::shake, 0, 50, 5, "", "As if somebody was filming").needs(with<Fact::CamShake>),
    flip("First person", Icon::Eye, world::firstPerson, "Through your own eyes").then(world::firstPersonChanged).needs(with<Fact::CamFirst>).under(""),
    folder("Picture", Icon::Paint, lookPage_, "Colours, glow, effects"),
};
constexpr Page cameraPage("Camera", Icon::Camera, cameraRows);

// ---------------------------------------------------------------- settings
constexpr const char* const layoutNames[] = {"Deck", "List", "Panel"};
constexpr const char* const accentNames[] = {"Sunset", "Volt", "Lagoon", "Flamingo", "Midnight"};
constexpr const char* const sideNames[] = {"Left", "Right"};
constexpr const char* const languageNames[] = {"English", "Fran\xc3\xa7" "ais"};
constexpr const char* const openingNames[] = {"R1 + D-pad Down", "D-pad Down, twice", "L1 + D-pad Down"};

void allOff() {
    if (!sure("Turn everything off", "press again, people and things go too")) return;
    powers::switchOff();
    say("Everything", "off");
}

constexpr Row problemRows[] = {
    textRow(tellProblem, 0), textRow(tellProblem, 1), textRow(tellProblem, 2), textRow(tellProblem, 3), textRow(tellProblem, 4), textRow(tellProblem, 5), textRow(tellProblem, 6), textRow(tellProblem, 7), textRow(tellProblem, 8),
    textRow(tellProblem, 9),
};
constexpr Page problemPage("Last problems", Icon::Flag, problemRows);
constexpr Row beforeRows[] = {
    textRow(tellLastLog, 9), textRow(tellLastLog, 8), textRow(tellLastLog, 7), textRow(tellLastLog, 6), textRow(tellLastLog, 5), textRow(tellLastLog, 4), textRow(tellLastLog, 3), textRow(tellLastLog, 2), textRow(tellLastLog, 1), textRow(tellLastLog, 0),
};
constexpr Page beforePage("Log of last time", Icon::Rewind, beforeRows);
constexpr Row nowRows[] = {
    textRow(tellLog, 0), textRow(tellLog, 1), textRow(tellLog, 2), textRow(tellLog, 3), textRow(tellLog, 4), textRow(tellLog, 5), textRow(tellLog, 6), textRow(tellLog, 7), textRow(tellLog, 8), textRow(tellLog, 9),
    textRow(tellLog, 10), textRow(tellLog, 11), textRow(tellLog, 12), textRow(tellLog, 13), textRow(tellLog, 14), textRow(tellLog, 15),
};
constexpr Page nowPage("Log of now", Icon::Play, nowRows);

constexpr Row infoRows[] = {
    fact("Game", Icon::Flag, [](int, Text& out) { out << link().version << (link().isTried ? "" : ", untested"); }, 0, "Untested: nobody has run the menu on this version yet"),
    fact("Chancla", Icon::Slipper, [](int, Text& out) { out << link().build; }),
    fact("Time per frame, menu", Icon::Clock, [](int, Text& out) { microseconds(out, link().worstTick); }, 0, "Our longest time in one frame of the game"),
    fact("Time per frame, drawing", Icon::Clock, [](int, Text& out) { microseconds(out, link().worstRender); }, 0, "The same for what you see"),
    act("Unload the menu", Icon::Box, [] { if (sure("Chancla", "press again, and it leaves the game")) post(link().askedLeave, 1u); }, "Undoes everything and leaves the game"),
};
constexpr Page infoPage("About", Icon::Gear, infoRows);

constexpr Row quickRows[] = {
    slot("R1 + D-pad Up", Icon::Up, clearQuick, tellQuick, 0, "Hold select on any switch or action to put it here. Select takes it off"),
    slot("R1 + D-pad Right", Icon::Right, clearQuick, tellQuick, 1, "Hold select on any switch or action to put it here. Select takes it off"),
    slot("R1 + D-pad Left", Icon::Left, clearQuick, tellQuick, 2, "Hold select on any switch or action to put it here. Select takes it off"),
    pick("D-pad Left, twice", Icon::Bolt, opt(option::quick), quickNames, "A toy without opening the menu").then(saveNow),
};
constexpr Page quickPage("Quick buttons", Icon::Bolt, quickRows);

#define WHEEL(n, icon, i) slot(n, icon, clearWheel, tellWheel, i, "Hold select on any switch or action to put it on the wheel. Select takes it off")
constexpr Row wheelRows[] = {
    flip("Quick wheel", Icon::Wheel, wheelIsOn, "Hold what opens the menu, right stick, let go. Off: the menu opens at once").then(wheelChanged),
    WHEEL("Top", Icon::Up, 0), WHEEL("Top right", Icon::Right, 1), WHEEL("Right", Icon::Right, 2), WHEEL("Bottom right", Icon::Right, 3),
    WHEEL("Bottom", Icon::Down, 4), WHEEL("Bottom left", Icon::Left, 5), WHEEL("Left", Icon::Left, 6), WHEEL("Top left", Icon::Left, 7),
};
constexpr Page wheelPage("Quick wheel", Icon::Wheel, wheelRows);

constexpr Row buttonRows[] = {
    pick("Menu button", Icon::Key, opt(option::opensWith), openingNames, "The menu opens and closes with it").then(saveNow),
    folder("Quick buttons", Icon::Bolt, quickPage, "What works while the menu is closed"),
    folder("Quick wheel", Icon::Wheel, wheelPage, "Eight things around the right stick"),
    flip("D-pad only", Icon::UpDown, opt(option::padOnly), "Cross and Circle stay with the game too. The arrows do everything").then(saveNow),
    flip("Touch pad", Icon::Wave, opt(option::glide), "Slide a finger to run through long lists").then(saveNow),
};
constexpr Page buttonPage("Buttons", Icon::Key, buttonRows);

void tellHow(int which, Text& out) {
    static constexpr const char* lines[] = {"Cross chooses, Circle goes back. Hold Circle to close", "Some rows have a value: the other two arrows change it", "Hold an arrow to go faster", "Hold Cross on a switch: it works with R1 + an arrow",
                                            "Hold Cross in a list: it is a favourite", "A grey row says what it needs when you press it", "Main menu, up from the first row: search everything",
                                            "Hold what opens the menu, then the right stick: quick wheel"};
    out << tr(lines[which]);
}
constexpr Row howRows[] = {textRow(tellHow, 0), textRow(tellHow, 1), textRow(tellHow, 2), textRow(tellHow, 3), textRow(tellHow, 4), textRow(tellHow, 5), textRow(tellHow, 6), textRow(tellHow, 7)};
constexpr Page howPage("How to use it", Icon::Eye, howRows);
constexpr Row helpRows[] = {
    folder("How to use it", Icon::Eye, howPage, "The buttons, in eight lines"),
    folder("Last problems", Icon::Flag, problemPage, "What did not work, with its code. The newest is on top"),
    folder("Log of last time", Icon::Rewind, beforePage, "The last lines before the menu or the game ended"),
    folder("Log of now", Icon::Play, nowPage, "The last lines of this time"),
    folder("About", Icon::Gear, infoPage, "Version, times, unload the menu"),
};
constexpr Page helpPage("Help and problems", Icon::Flag, helpRows);

int looksForUpdates = 1; // the file keeps that it is off, so that it is on for everybody at first
void updateChanged() {
    const Saving saving;
    saved().isUpdateLookOff = !looksForUpdates;
}
constexpr Row updateRows[] = {
    act("Update now", Icon::Down, update::get, "Gets it from GitHub, checks it and changes over. The game goes on").reads(update::tellPart).when(update::isThere, "There is nothing newer that we know of. Look for it first"),
    act("Look for an update", Icon::Search, update::look, "Asks GitHub which version is the newest"),
    fact("Newest version", Icon::Star, update::tellNewest),
    fact("Your version", Icon::Slipper, [](int, Text& out) { out << link().build; }),
    fact("You started it from", Icon::Folder, update::tellOrigin, 0, "An update replaces your file. Only one on another device you replace yourself"),
    flip("Look at every start", Icon::Globe, looksForUpdates, "Asks GitHub once, a few seconds after the menu is ready").then(updateChanged),
};
constexpr Page updatePage("Updates", Icon::Down, updateRows);

constexpr Row settingRows[] = {
    pick("Look", Icon::Eye, opt(option::layout), layoutNames, "Panel: calm. List: cards below each other. Deck: cards at the bottom").then(saveNow),
    pick("Colour", Icon::Paint, opt(option::accent), accentNames, "Of the menu").then(saveNow),
    pick("Side", Icon::Right, opt(option::side), sideNames, "Where Panel and List stand").then(saveNow),
    pick("Language", Icon::Globe, opt(option::language), languageNames, "Langue").then(saveNow),
    flip("Pictures", Icon::Camera, opt(option::pictures_), "Of vehicles and weapons").then(saveNow),
    flip("Counters", Icon::Flag, opt(option::scores), "Numbers of the toys on the screen").then(saveNow),
    folder("Buttons", Icon::Key, buttonPage, "How it opens, quick buttons, D-pad only, touch pad").under("Controls"),
    flip("Save my settings", Icon::Key, opt(option::keepOn), "God mode, wanted level, movement, car power, ammo, ramp, rewind").then(saveNow),
    act("Turn everything off", Icon::Box, allOff, "Every switch. Your people and your things go too"),
    folder("Updates", Icon::Down, updatePage, "Whether there is a newer version, and how to get it").reads(update::tell).under("Chancla"),
    folder("Help and problems", Icon::Flag, helpPage, "The buttons explained, what went wrong, version"),
};
constexpr Page settingPage("Settings", Icon::Gear, settingRows);

constexpr Row tabRows[] = {
    folder("Toys", Icon::Bolt, toyPage, "Ramp car, flying car, portals, gravity gun"),
    folder("Chaos", Icon::Fire, chaosPage, "Zombies, riot, earthquake, purge night, fireworks"),
    folder("Games and jobs", Icon::Flag, gamePage, "Race, survival, taxi, getaway, bowling, drift and stunt points"),
    folder("Me", Icon::Person, mePage, "God mode, police, superpowers, clothes, money").under(""),
    folder("Spawn a vehicle", Icon::Key, garagePage, "All of them, your garage, a convoy"),
    folder("My vehicle", Icon::Car, drivePage, "The one you drive: repair, workshop, power, autopilot"),
    folder("Weapons", Icon::Gun, gunPage, "All of them, ammo, aim, gun workshop"),
    folder("People", Icon::Crowd, castPage, "Friends, bodyguards, enemies, be somebody else"),
    folder("Travel", Icon::Pin, travelPage, "Waypoint, places, doors and gates").under(""),
    folder("World and time", Icon::Globe, worldPage, "Weather, streets, build, rewind, time stop"),
    folder("Camera", Icon::Camera, cameraPage, "Our own cameras, first person, colours"),
    folder("Settings", Icon::Gear, settingPage, "Look, language, buttons, updates, help"),
};

// What "Save my settings" remembers: plain helpers only, nothing that changes a mission or throws things around.
constexpr int* kept[] = {&godMode, &neverWanted, &jump, &airJumps, &run, &swim, &stamina, &lungs, &standing, &noFallDamage, &ignoredByAll, &player::clean, &cars::safe, &cars::fuel, &cars::clean,
                         &cars::enginePower, &cars::topSpeed, &cars::grip, &cars::brakes, &cars::boost, &cars::hop, &endlessAmmo, &noReload, &noRecoil, &rampAngle, &rampForce, &rampSlow, &rampCamera,
                         &rampTurned, &rewindReady, &rewindSpeed, &rampWay, &rampSide, &noSpread, &endlessFocus, &onBike, &cars::nitro, &cars::speedometer, &staysFit, &staysFed, &rapid, &world::seesPeople};
constexpr int firstPlaces = Saved::options - option::firstKept; // the rest has a room of its own
static_assert(size(kept) <= firstPlaces + Saved::moreKeptPlaces);
int& keptPlace(int i) { return i < firstPlaces ? opt(option::firstKept + i) : saved().moreKept[i - firstPlaces]; }

}

constexpr Page tabs("Chancla", Icon::Slipper, tabRows);

int slotMode;

constexpr const char* const toys::quickNames[] = {"Nothing", "Rewind", "Time stop", "Ramp car", "Launch all cars", "Keep in Moment 1", "Back to Moment 1", "Repair"};

void quickAction() {
    switch (opt(option::quick)) {
    case 1: return rewindByTap();
    case 2: return timeStop = !timeStop, say("Time stop", timeStop ? "on" : "off");
    case 3: return ramp = !ramp, rampChanged(), say("Ramp car", ramp ? "on" : "off");
    case 4: return world::launchAll();
    case 5: return keepMoment(0);
    case 6: return relive(0);
    case 7: return cars::repair();
    default: return;
    }
}

void option::save() {
    const Saving saving;
    if (of(keepOn))
        for (int i = 0; i < size(kept); i++) keptPlace(i) = *kept[i];
}

// What is on the wheel at first, from the top and to the right.
static void setUpWheel() {
    static constexpr int first[] = {quickNumber("Me", "God mode"), quickNumber("Superpowers", "Fly"), quickNumber("World and time", "Time stop"), quickNumber("Toys", "Snake"), quickNumber("Me", "Never wanted"),
                                    quickNumber("All at once", "Launch all cars"), quickNumber("My vehicle", "Repair"), quickNumber("Travel", "Teleport to the waypoint")};
    static_assert(size(first) == Saved::wheelPlaces);
    Saved& s = saved();
    wheelIsOn = !s.isWheelOff;
    if (!s.isWheelSet) {
        const Saving saving;
        s.isWheelSet = 1;
        for (int i = 0; i < size(first); i++) s.wheel[i] = first[i];
    }
    for (int32_t& number : s.wheel) {
        if (!number || isQuickThere(number)) continue;
        const Saving saving;
        for (const Moved& m : movedRows)
            if (m.from == number) number = m.to;
        if (!isQuickThere(number)) number = 0;
    }
}

void option::setUp() {
    looksForUpdates = !saved().isUpdateLookOff;
    cars::setUpTuning();
    setUpWheel();
    static constexpr int quickOptions[] = {quickUp, quickRight, quickLeft};
    if (!of(isSetUp)) {
        const Saving saving;
        of(isSetUp) = saved().isPanelKnown = 1, of(layout) = panel, of(spawnInside) = of(spawnReplace) = of(glide) = of(pictures_) = of(scores) = 1;
        return;
    }
    if (!saved().isPanelKnown) { // the list came first until 1.2.0, so nobody had to choose it
        const Saving saving;
        saved().isPanelKnown = 1;
        if (of(layout) == list) of(layout) = panel, sayLonger("New look", "the old one: Settings, Look, List");
    }
    for (const int which : quickOptions) {
        const int before = of(which);
        int now = before;
        for (const Moved& m : movedRows)
            if (m.from == before) now = m.to;
        if (now && !isQuickThere(now)) now = 0; // a row that is gone leaves its button free
        if (now == before) continue;
        const Saving saving;
        of(which) = now;
    }
    cast::takeOverLooks();
    if (of(keepOn))
        for (int i = 0; i < size(kept); i++)
            if ((*kept[i] = keptPlace(i)) != 0) report("kept switch ", "", i);
    // The loader noted what was at work when the game closed by itself. That one starts switched off.
    for (int i = 0; i < powers::count(); i++) {
        uint32_t& bits = saved().blocked[i / 32];
        if (!(bits >> i % 32 & 1)) continue;
        const Saving saving;
        bits &= ~(1u << i % 32);
        powers::at(i).stop();
        report("left off, the game closed during it: ", powers::at(i).name);
        sayLonger(powers::at(i).name, "left off: the game closed during it");
    }
}

}
