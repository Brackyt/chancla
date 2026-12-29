// Everything that is in the menu, in order. What a row does is in the file of its feature.
#include "cars.h"
#include "cast.h"
#include "catalog.h"
#include "look.h"
#include "player.h"
#include "toys.h"
#include "travel.h"
#include "world.h"

namespace chancla {

namespace {

constexpr int& opt(int which) { return chancla_link.saved.option[which]; }
template <Fact... f> constexpr bool (*with)() = [] { return have<f...>(); };
bool inCar() { return static_cast<bool>(powers::now().car); }
template <Fact... f> constexpr bool (*inCarWith)() = [] { return inCar() && have<f...>(); };
void saveNow() { option::save(); }
void microseconds(Text& out, uint64_t cycles) { out.tenths(static_cast<float>(cycles) / static_cast<float>(link().cyclesPerMs)) << " ms"; }

// ---------------------------------------------------------------- toys
using namespace toys;

constexpr Row rampRows[] = {
    flip("Ramp car", Icon::Ramp, ramp, "Unfolds in front of any vehicle. Drive into the traffic").then(rampChanged).needs(with<Fact::ThingMake, Fact::Attach, Fact::Collision>),
    pick("Where", Icon::Car, rampSide, rampSides, "At the back it lifts whoever drives into you, or whom you reverse into").then(rampChanged),
    pick("Ramp physics", Icon::Wrench, rampWay, rampWays, "2 works best. The one at the back always takes 2"),
    pick("Angle", Icon::Up, rampAngle, rampAngles, "How steep they go up"),
    dial("Extra push", Icon::Bolt, rampForce, 0, 200, 20, " %", "0 is the pure physics of the game. More helps them up").needs(with<Fact::SetVelocity>),
    pick("Slow motion", Icon::Clock, rampSlow, rampSlows, "Slows down for the good hits"),
    flip("Hit camera", Icon::Camera, rampCamera, "Shows the good hits from the side of the road"),
    flip("Turn it around", Icon::Rewind, rampTurned, "Only if the high end is not at your bonnet. It looks by itself first").then(rampChanged),
    fact("Farthest flight", Icon::Flag, tellRamp, bestFlight, "Your record"),
    fact("Highest", Icon::Up, tellRamp, bestHeight, "Your record"),
    fact("Longest in the air", Icon::Clock, tellRamp, bestAir, "Your record"),
};
constexpr Page rampPage("Ramp car", Icon::Ramp, rampRows);

constexpr Row momentRows[] = {
    slot("Moment 1", Icon::Pin, relive, tellMoment, 0, "Place, vehicle, time, weather and stars. Free: keeps it. Kept: takes you there"),
    slot("Moment 2", Icon::Pin, relive, tellMoment, 1, "Place, vehicle, time, weather and stars. Free: keeps it. Kept: takes you there"),
    slot("Moment 3", Icon::Pin, relive, tellMoment, 2, "Place, vehicle, time, weather and stars. Free: keeps it. Kept: takes you there"),
    slot("Moment 4", Icon::Pin, relive, tellMoment, 3, "Place, vehicle, time, weather and stars. Free: keeps it. Kept: takes you there"),
    slot("Moment 5", Icon::Pin, relive, tellMoment, 4, "Place, vehicle, time, weather and stars. Free: keeps it. Kept: takes you there"),
    slot("Moment 6", Icon::Pin, relive, tellMoment, 5, "Place, vehicle, time, weather and stars. Free: keeps it. Kept: takes you there"),
    slot("Moment 7", Icon::Pin, relive, tellMoment, 6, "Place, vehicle, time, weather and stars. Free: keeps it. Kept: takes you there"),
    slot("Moment 8", Icon::Pin, relive, tellMoment, 7, "Place, vehicle, time, weather and stars. Free: keeps it. Kept: takes you there"),
    slot("Replace 1", Icon::Plus, keepMoment, tellMoment, 0, "Keeps this very moment over the old one"),
    slot("Replace 2", Icon::Plus, keepMoment, tellMoment, 1, "Keeps this very moment over the old one"),
    slot("Replace 3", Icon::Plus, keepMoment, tellMoment, 2, "Keeps this very moment over the old one"),
    slot("Replace 4", Icon::Plus, keepMoment, tellMoment, 3, "Keeps this very moment over the old one"),
};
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
    act("Clear", Icon::Box, echoClear, "Takes all copies away"),
};
constexpr Page echoPage("Echo", Icon::Ghost, echoRows);

constexpr Row dominoRows[] = {
    act("Build", Icon::Car, buildDominoes, "Stands vehicles on their tails in a line ahead of you"),
    act("Tip the first", Icon::Play, tipDominoes, "And watch"),
    dial("How many", Icon::Plus, dominoes, 6, 24, 2, "", "More takes longer to build"),
    act("Clear", Icon::Box, clearDominoes, "Takes them away"),
};
constexpr Page dominoPage("Dominoes", Icon::Dice, dominoRows);

constexpr Row hugeRows[] = {
    act("Put it in front of me", Icon::Ramp, hugeRamp, "Again: it moves to where you look now. Hold the button to have it without the menu"),
    pick("Size", Icon::Up, hugeSize, hugeSizes, "For the next one. Bigger is steeper at the end"),
    dial("Speed on it", Icon::Bolt, hugeSpeed, 0, 400, 50, " km/h", "It pulls you up to this. 0: only what you bring").needs(with<Fact::SetVelocity>),
    act("Take it away", Icon::Box, hugeAway, ""),
    fact("Longest jump", Icon::Flag, tellRamp, bestJump, "Your record"),
};
constexpr Page hugePage("Huge ramp", Icon::Ramp, hugeRows);

constexpr Row loopRows[] = {
    act("Put it in front of me", Icon::Rewind, looping, "Drive into its left half. Again: it moves to where you look now"),
    pick("Size", Icon::Up, loopSize, loopSizes, "For the next one"),
    dial("Speed in it", Icon::Bolt, loopSpeed, 60, 300, 10, " km/h", "It pulls you up to this").needs(with<Fact::SetVelocity>),
    flip("Lead me through", Icon::Chain, loopLeads, "Off: only your speed and the physics of the game"),
    flip("Film it", Icon::Camera, loopFilm, "From the side, until you are out"),
    act("Take it away", Icon::Box, loopAway, ""),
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
    pick("Goes", Icon::Pin, tornadoGoes, tornadoWays, "Farther than 220 m it comes back to you"),
    dial("Force", Icon::Bolt, tornadoForce, 40, 250, 10, " %", ""),
    flip("Takes me too", Icon::Car, tornadoMe, "When you drive into it. Better with God mode"),
    flip("Thunderstorm", Icon::Drop, tornadoSky, "With it, unless you chose another weather").needs(with<Fact::WeatherSet, Fact::WeatherFree>),
};
constexpr Page stormPage("Tornado", Icon::Wave, stormRows);

constexpr Row bowlRows[] = {
    act("Set up the pins", Icon::Dice, bowl, "Ten cars in front of you. Drive into them, or throw one with the gravity gun"),
    act("Take them away", Icon::Box, bowlAway, ""),
    fact("Best game", Icon::Flag, tellRamp, bestBowling, "Ten rounds of two throws, 300 is the most"),
};
constexpr Page bowlPage("Car bowling", Icon::Dice, bowlRows);

constexpr Row flyRows[] = {
    flip("Flying car", Icon::Up, flying, "Left stick back: up. R2 gas, L2 brakes. Land gently and it drives again").needs(with<Fact::SetVelocity, Fact::SetSpin, Fact::HeightAbove>),
    dial("Top speed", Icon::Bolt, flySpeed, 50, 450, 25, " km/h", ""),
    flip("Stick the other way", Icon::UpDown, flyInverted, "Forward goes up"),
};
constexpr Page flyPage("Flying car", Icon::Up, flyRows);

constexpr Row ufoRows[] = {
    flip("UFO", Icon::Globe, ufo, "Your vehicle turns into one. Flies like the flying car").needs(with<Fact::ThingMake, Fact::Attach, Fact::Alpha, Fact::SetVelocity, Fact::SetSpin>),
    flip("Beam", Icon::Down, ufoBeam, "Hold L3 above somebody or something").needs(with<Fact::SetVelocity, Fact::LightNow>),
};
constexpr Page ufoPage("UFO", Icon::Globe, ufoRows);

constexpr Row meteorRows[] = {
    flip("Meteor cars", Icon::Fire, meteors, "Burning cars fall from the sky").needs(with<Fact::CarMake, Fact::Burn, Fact::Explode>),
    pick("How often", Icon::Clock, meteorOften, meteorOftens, ""),
    pick("Where", Icon::Pin, meteorAim, meteorAims, "At you: God mode first"),
};
constexpr Page meteorPage("Meteor cars", Icon::Fire, meteorRows);

constexpr Row gameRows[] = {
    slot("Checkpoint race", Icon::Flag, [](int) { race(); }, tellRace, 0, "Gates on the roads ahead, against the clock").needs(with<Fact::RoadNear, Fact::Freeze>),
    dial("Gates", Icon::Plus, raceLength, 5, 30, 5, "", ""),
    slot("Survival", Icon::Gun, [](int) { world::survival(); }, world::tellSurvival, 0, "Wave after wave, each one bigger. You get your health back in between").needs(with<Fact::PersonMake, Fact::Attack, Fact::WeaponGive>),
    flip("Drift points", Icon::Wheel, driftPoints, "Longer slides count more"),
    flip("Stunt points", Icon::Up, stuntPoints, "Air, height, flips and spins. Land on your wheels"),
    flip("Top speed", Icon::Bolt, speedTop, "Now, and the most of this ride"),
    fact("Best race", Icon::Flag, tellRamp, bestRace, "Average speed"),
    fact("Best survival", Icon::Flag, tellRamp, bestWave),
    fact("Best drift", Icon::Flag, tellRamp, bestDrift),
    fact("Best stunt", Icon::Flag, tellRamp, bestStunt),
    fact("Fastest", Icon::Flag, tellRamp, bestSpeed),
};
constexpr Page gamePage("Games", Icon::Flag, gameRows);

constexpr Row toyRows[] = {
    folder("Ramp car", Icon::Ramp, rampPage, "Your vehicle grows a ramp and the traffic flies"),
    folder("Huge ramp", Icon::Ramp, hugePage, "In front of you, for the longest jump").needs(with<Fact::ThingMake, Fact::ThingQueue, Fact::SetRotation>),
    folder("Looping", Icon::Rewind, loopPage, "In front of you, to drive through").needs(with<Fact::ThingMake, Fact::ThingQueue, Fact::SetRotation>),
    folder("Flying car", Icon::Up, flyPage, "Yours, with the sticks"),
    folder("UFO", Icon::Globe, ufoPage, "Fly one, and lift cars with its beam"),
    folder("Gravity gun", Icon::Gun, grabPage, "Lift it, throw it"),
    folder("Tornado", Icon::Wave, stormPage, "Follows you and takes everything with it"),
    folder("Meteor cars", Icon::Fire, meteorPage, "Look up"),
    folder("Car bowling", Icon::Dice, bowlPage, "Ten cars are the pins, you are the ball").needs(with<Fact::CarMake, Fact::Freeze, Fact::SetRotation>),
    folder("Games", Icon::Flag, gamePage, "Race, survival, drift and stunt points"),
    folder("Moments", Icon::Pin, momentPage, "Keep this very moment and come back to it"),
    folder("Rewind", Icon::Rewind, rewindPage, "Take back the last 20 seconds"),
    flip("Time stop", Icon::Clock, timeStop, "The world stands still. Hit things, they glow. Switch it off and it all lands at once").needs(with<Fact::Freeze, Fact::SetVelocity>),
    flip("Snake", Icon::Chain, tail, "Every vehicle you touch follows on exactly your way. Do not bite your tail").needs(with<Fact::SetVelocity, Fact::SetRotation>),
    folder("Echo", Icon::Ghost, echoPage, "Drive beside solid copies of yourself"),
    folder("Dominoes", Icon::Dice, dominoPage, "With cars"),
    flip("Red Sea", Icon::Split, parting, "The traffic ahead slides out of your way").needs(with<Fact::SetVelocity>),
    flip("Skipping stone", Icon::Stone, stone, "Drive fast onto the water, and count").needs(with<Fact::WaterHeight, Fact::SetVelocity>),
    flip("Parade", Icon::Crowd, parade, "Whoever you walk past marches behind you. Stand still and they dance").needs(with<Fact::GoTo, Fact::ClipPlay>),
    act("Clear all records", Icon::Flag, clearRecords, "Of all toys and games"),
};
constexpr Page toyPage("Toys", Icon::Bolt, toyRows);

// ---------------------------------------------------------------- the player
using namespace player;
constexpr const char* const unseenNames[] = {"No", "Like a ghost", "Completely"};

constexpr auto canMove = with<Fact::SetPlace, Fact::SetVelocity, Fact::CameraAhead>;
constexpr Row heroRows[] = {
    flip("No clip", Icon::Ghost, noClip, "Through walls, also with your vehicle. R2 up, L2 down, L3 faster").needs(with<Fact::SetPlace, Fact::Freeze, Fact::CameraAhead>),
    dial("No clip speed", Icon::Bolt, clipSpeed, 5, 150, 5, " m/s", ""),
    flip("Fly", Icon::Up, flight, "Hold jump to take off. You go where you look, R2 is fast, Circle goes down").needs(canMove),
    dial("Flying speed", Icon::Bolt, flightSpeed, 10, 100, 5, " m/s", "R2 triples it"),
    pick("Flying pose", Icon::Person, flightPose, poseNames, "How your body looks up there").needs(with<Fact::SkyDive, Fact::TasksStop>),
    flip("Jetpack", Icon::Fire, jetpack, "Hold jump to go up, the left stick steers").needs(canMove),
    flip("Wingsuit", Icon::Wave, glide, "Jump from something high. Look down to go faster").needs(canMove),
    flip("Run up walls", Icon::Ramp, wallRun, "Jump at a wall and keep the stick forward").needs(canMove),
    dial("Super punch", Icon::Bolt, punch, 0, 80, 5, " m/s", "Whoever you hit flies away").needs(with<Fact::Health, Fact::SetVelocity>),
    flip("Heat vision", Icon::Eye, heat, "On foot, hold L2: what you look at burns").needs(with<Fact::Burn, Fact::Ray, Fact::CameraAhead>),
    act("Shout", Icon::Wave, shout, "Everything in front of you flies away. Good on a quick button").needs(with<Fact::SetVelocity, Fact::CameraAhead>),
};
constexpr Page heroPage("Superpowers", Icon::Bolt, heroRows);

constexpr Row meRows[] = {
    flip("God mode", Icon::Shield, godMode, "Nothing hurts you").needs(with<Fact::SetInvincible, Fact::GetProofs, Fact::SetProofs, Fact::DamageScale>),
    flip("Never wanted", Icon::Star, neverWanted, "Stars that are there go at once, and none come back").needs(with<Fact::WantedLevel, Fact::WantedClear, Fact::CrimesForget, Fact::ChaseEnd, Fact::WantedLimit>),
    dial("Stars", Icon::Star, stars, 0, 6, 1, "", "Police need 20 to 40 s. At 6 the game sends none, so take 5 for a chase").then(starsChanged).needs(with<Fact::WantedSet, Fact::WantedMost, Fact::WantedLimit, Fact::PoliceSaw>),
    flip("Keep the stars", Icon::Star, holdStars, "The police do not give up").needs(with<Fact::WantedSet>),
    act("Heal", Icon::Heart, heal, "Health, stamina and focus").needs(with<Fact::SetHealth, Fact::MostHealth>),
    act("Fill the vest", Icon::Shield, armour, "All six plates, when you wear one").needs(with<Fact::PlateSet>),
    folder("Superpowers", Icon::Bolt, heroPage, "Fly, no clip, jetpack, super punch, heat vision"),
    dial("Super jump", Icon::Up, jump, 0, 30, 2, " m", "How high a jump goes").needs(with<Fact::IsJumping, Fact::SetVelocity>),
    dial("Jumps in the air", Icon::Plus, airJumps, 0, 5, 1, "", "Press jump again while you are up"),
    flip("Hammer landing", Icon::Bolt, slam, "Jump high, then Circle in the air: everything around you flies"),
    dial("Run", Icon::Person, run, 100, 1500, 50, " %", "How fast you run"),
    dial("Swim", Icon::Drop, swim, 100, 500, 25, " %", "How fast you swim"),
    flip("Endless stamina", Icon::Heart, stamina, "Never out of breath").needs(with<Fact::PersonFlag>),
    flip("Endless air", Icon::Drop, lungs, "Stay under water as long as you like").needs(with<Fact::Breath>),
    flip("Never falls over", Icon::Person, standing, "Nothing knocks you down").needs(with<Fact::MayFall>),
    flip("No fall damage", Icon::Down, noFallDamage, "Land from any height").needs(with<Fact::PersonFlag>),
    pick("Invisible", Icon::Eye, unseen, unseenNames, "People still notice you").needs(with<Fact::Alpha>),
    flip("Ignored by all", Icon::Crowd, ignoredByAll, "Nobody cares what you do").needs(with<Fact::Ignored>),
    flip("Drunk", Icon::Drop, drunk, "Without the drinks").needs(with<Fact::Drunk>),
    flip("Always clean", Icon::Drop, player::clean, "No blood, no dirt"),
    act("$10,000", Icon::Plus, cash, "In cash, up to $20,000 in the wallet. Saved with your game").needs(with<Fact::MoneyGive, Fact::Inventory, Fact::MoneyClass, Fact::MoneyCount>),
};
constexpr Page mePage("Me", Icon::Person, meRows);

// ---------------------------------------------------------------- vehicles
constexpr const char* const spawnColours[] = {"As it is", "Red", "Orange", "Yellow", "Lime", "Green", "Turquoise", "Cyan", "Sky blue", "Blue", "Purple", "Magenta", "Hot pink", "Black", "Dark grey",
                                              "Grey", "Silver", "White"};
constexpr Row bringRows[] = {
    flip("Sit inside", Icon::Person, opt(option::spawnInside), "Off: it comes in front of you").then(saveNow),
    flip("Replace the last", Icon::Rewind, opt(option::spawnReplace), "The one before goes away").then(saveNow),
    flip("Fully tuned", Icon::Wrench, opt(option::spawnMaxed), "Brakes, turbo, gearbox and nitro").then(saveNow),
    pick("Colour", Icon::Paint, opt(option::spawnColour), spawnColours, "What it is painted when it comes").then(saveNow),
    flip("Aircraft in the air", Icon::Up, opt(option::spawnAir), "Planes and helicopters come 100 m up").then(saveNow),
};
constexpr Page bringPage("How it comes", Icon::Gear, bringRows);

#define CAR_SLOT(n, i) slot(n, Icon::Key, cars::fetch, cars::tellStored, i, "Free: keeps the vehicle you are in. Kept: brings it back as it was")
constexpr Row storedRows[] = {CAR_SLOT("Car 1", 0),   CAR_SLOT("Car 2", 1),   CAR_SLOT("Car 3", 2),   CAR_SLOT("Car 4", 3),   CAR_SLOT("Car 5", 4),   CAR_SLOT("Car 6", 5),
                              CAR_SLOT("Car 7", 6),   CAR_SLOT("Car 8", 7),   CAR_SLOT("Car 9", 8),   CAR_SLOT("Car 10", 9),  CAR_SLOT("Car 11", 10), CAR_SLOT("Car 12", 11),
                              CAR_SLOT("Car 13", 12), CAR_SLOT("Car 14", 13), CAR_SLOT("Car 15", 14), CAR_SLOT("Car 16", 15)};
constexpr Page storedPage("My garage", Icon::Key, storedRows);
#define CAR_OVER(n, i) slot(n, Icon::Plus, cars::store, cars::tellStored, i, "Keeps the vehicle you are in over the old one")
constexpr Row overRows[] = {CAR_OVER("Car 1", 0), CAR_OVER("Car 2", 1), CAR_OVER("Car 3", 2), CAR_OVER("Car 4", 3), CAR_OVER("Car 5", 4), CAR_OVER("Car 6", 5), CAR_OVER("Car 7", 6), CAR_OVER("Car 8", 7)};
constexpr Page overPage("Replace one", Icon::Plus, overRows);

constexpr Row fleetRows[] = {
    spin("Which", Icon::Car, cars::spinCar, cars::tellCar, 0, "All, or one of those you brought. The chosen ones have a light above them"),
    act("The one I look at", Icon::Eye, cars::chooseCar, "Also one from the street: it is yours from now on").needs(with<Fact::CameraAhead, Fact::Ray>),
    act("Bring it here", Icon::Pin, cars::bringHere, "In front of you, from anywhere").needs(with<Fact::SetPlace, Fact::SetRotation>),
    act("Get in", Icon::Person, cars::getIn, "Wherever it is"),
    act("Repair", Icon::Wrench, cars::repairIt, "").needs(with<Fact::CarFix>),
    spin("Nothing hurts it", Icon::Shield, cars::spinStrong, cars::tellStrong, 0, "").needs(with<Fact::SetInvincible>),
    spin("Doors", Icon::Key, cars::spinDoors, cars::tellDoors, 0, "").needs(with<Fact::CarDoorOpen>),
    spin("Lock", Icon::Key, cars::spinLock, cars::tellLock, 0, "").needs(with<Fact::CarLock>),
    spin("Stands still", Icon::Pin, cars::spinStill, cars::tellStill, 0, "Nothing moves it").needs(with<Fact::Freeze>),
    act("Blow it up", Icon::Fire, cars::blowUp, "").needs(with<Fact::CarExplode>),
    act("Take it away", Icon::Box, cars::removeIt, "").needs(with<Fact::CarDelete>),
};
constexpr Page fleetPage("Your vehicles", Icon::Car, fleetRows);

constexpr Row convoyRows[] = {
    act("Call the convoy", Icon::Plus, cars::callConvoy, "They drive behind you, wherever you go").needs(with<Fact::CarMake, Fact::PersonMake, Fact::DriveTo, Fact::SeatIn>),
    pick("Which", Icon::Car, cars::convoyKind, cars::convoyNames, ""),
    dial("How many", Icon::Plus, cars::convoySize, 1, 6, 1, "", "Six is the most, with the police"),
    act("Police backup", Icon::Star, cars::callPolice, "Two police trucks with SWAT, on your side").needs(with<Fact::CarMake, Fact::PersonMake, Fact::DriveTo, Fact::SeatIn>),
    act("Send them away", Icon::Box, cars::endConvoy, ""),
};
constexpr Page convoyPage("Convoy", Icon::Chain, convoyRows);

constexpr auto carsReady = with<Fact::CarMake, Fact::ModelAsk>;
constexpr Row garageRows[] = {
    browse("By class", Icon::Folder, vehicles, wayGroups, "Super, muscle, boats, planes and more").needs(carsReady),
    browse("By make", Icon::Flag, vehicles, wayMakes, "Every maker in the game").needs(carsReady),
    browse("Search", Icon::Search, vehicles, waySearch, "Type a part of the name, the make or the class").needs(carsReady),
    browse("Favourites", Icon::Star, vehicles, wayFavourites, "Hold the button on a vehicle to add it").needs(carsReady),
    browse("Last used", Icon::Clock, vehicles, wayRecent, "The last 16").needs(carsReady),
    browse("All", Icon::Car, vehicles, wayAll, "325 vehicles").needs(carsReady),
    folder("My garage", Icon::Key, storedPage, "Vehicles kept with everything on them"),
    folder("Replace one", Icon::Plus, overPage, "In my garage"),
    folder("Your vehicles", Icon::Car, fleetPage, "Every one you brought: bring it here, repair it, blow it up"),
    folder("Convoy", Icon::Chain, convoyPage, "Vehicles with drivers that come along, police too"),
    folder("How it comes", Icon::Gear, bringPage, "Inside, in front, tuned, painted"),
    act("Into the last one", Icon::Person, cars::walkToLast, "Sit in your last vehicle, wherever it is"),
    act("Remove the last", Icon::Box, cars::removeLast, "The last one that you brought"),
    act("Remove this one", Icon::Box, cars::removeCurrent, "The one you sit in").needs(inCar),
};
constexpr Page garagePage("Vehicles", Icon::Car, garageRows);

constexpr Row paintRows[] = {
    pick("Main colour", Icon::Paint, cars::colour1, cars::colourNames, "28 colours").then(cars::colourChanged),
    pick("Second colour", Icon::Paint, cars::colour2, cars::colourNames, "Stripes, roof or trim, as the vehicle has it").then(cars::colourChanged),
    pick("Third colour", Icon::Paint, cars::colour3, cars::colourNames, "Not every vehicle has one").then(cars::colourChanged),
    pick("Finish", Icon::Drop, cars::finish, cars::finishNames, "Gloss, matte, chrome and more").then(cars::finishChanged),
    pick("Neon", Icon::Sun, cars::neon, cars::neonNames, "Under the vehicle").then(cars::neonChanged),
    flip("Rainbow", Icon::Sun, cars::rainbow, "The paint goes through all colours"),
    flip("Rainbow light", Icon::Sun, cars::glow, "Under the vehicle, without a step between the colours").needs(with<Fact::LightNow>),
    pick("How fast", Icon::Clock, cars::rainbowPace, cars::paceNames, "Both rainbows"),
};
constexpr Page paintPage("Paint and lights", Icon::Paint, paintRows);

constexpr Row stanceRows[] = {
    dial("Height", Icon::Up, cars::height, -30, 30, 1, "", "Lower to the left, higher to the right").then(cars::stanceChanged),
    dial("Wheel size", Icon::Wheel, cars::wheelSize, -8, 15, 1, "", "").then(cars::stanceChanged),
    dial("Rim size", Icon::Wheel, cars::rimSize, -15, 20, 1, "", "").then(cars::stanceChanged),
    dial("Camber", Icon::Wheel, cars::camber, -10, 10, 1, "", "How the wheels lean").then(cars::stanceChanged),
    dial("Track", Icon::Wheel, cars::width, -8, 30, 1, "", "How far apart the wheels are").then(cars::stanceChanged),
};
constexpr Page stancePage("Stance", Icon::Wheel, stanceRows);

#define PART(n, i) spin(n, Icon::Wrench, cars::spinPart, cars::tellPart, i, "What fits this vehicle, one after another")
constexpr Row partRows[] = {PART("Body kit", 0), PART("Front bumper", 1), PART("Rear bumper", 2), PART("Splitter", 3), PART("Skirts", 4), PART("Diffuser", 5), PART("Bonnet", 6), PART("Grill", 7),
                            PART("Wings", 8), PART("Mirrors", 9), PART("Roof", 10), PART("Roof extras", 11), PART("Spoiler", 12), PART("Boot", 13), PART("Exhaust", 14), PART("Rims", 15),
                            PART("Tyres", 16), PART("Brake discs", 17), PART("Calipers", 18), PART("Livery", 19), PART("Window tint", 20), PART("Headlights", 21), PART("Horn", 22), PART("Engine", 23),
                            PART("Suspension", 24), PART("Seats", 25), PART("Steering wheel", 26), PART("Roll cage", 27), PART("Bull bars", 28), PART("Handlebars", 29)};
constexpr Page partPage("Parts", Icon::Wrench, partRows);

constexpr auto doorsReady = inCarWith<Fact::CarDoorOpen, Fact::CarDoorShut>;
#define DOOR(n, i) spin(n, Icon::Key, cars::spinDoor, cars::tellDoor, i, "").needs(doorsReady)
constexpr Row controlRows[] = {
    flip("Engine off", Icon::Bolt, cars::engineOff, "It stays off").then(cars::controlChanged).needs(inCarWith<Fact::CarEngine>),
    flip("Locked", Icon::Key, cars::locked, "Nobody pulls you out").then(cars::controlChanged).needs(inCarWith<Fact::CarLock>),
    pick("Lights", Icon::Sun, cars::lights, cars::lightNames, "").then(cars::controlChanged).needs(inCarWith<Fact::CarLights>),
    pick("Indicators", Icon::LeftRight, cars::indicators, cars::indicatorNames, "").then(cars::controlChanged).needs(inCarWith<Fact::CarIndicator>),
    flip("Siren", Icon::Star, cars::siren, "On vehicles that have one").then(cars::controlChanged).needs(inCarWith<Fact::CarSiren>),
    flip("Alarm", Icon::Flag, cars::alarm, "").then(cars::controlChanged).needs(inCarWith<Fact::CarAlarm>),
    flip("Horn without end", Icon::Wave, cars::horn, "").then(cars::controlChanged).needs(inCarWith<Fact::CarHorn>),
    act("Next seat", Icon::Person, cars::nextSeat, "The next one that is free").needs(inCarWith<Fact::SeatIn, Fact::CarSeats, Fact::CarSeatFree>),
    DOOR("Front left", 0), DOOR("Front right", 1), DOOR("Rear left", 2), DOOR("Rear right", 3), DOOR("Bonnet", 4), DOOR("Boot", 5),
    act("All doors", Icon::Key, cars::allDoors, "All open, all shut").needs(inCar),
    act("Take the doors off", Icon::Box, cars::doorsOff, "").needs(inCarWith<Fact::CarDoorOff>),
    act("Windows", Icon::UpDown, cars::windows, "Down, up").needs(inCarWith<Fact::CarWindowsDown, Fact::CarWindowUp>),
    act("Flat tyres", Icon::Wheel, cars::popTyres, "All of them").needs(inCarWith<Fact::CarTyrePop>),
};
constexpr Page controlPage("Doors and switches", Icon::Key, controlRows);

constexpr Row driveRows[] = {
    act("Repair", Icon::Wrench, cars::repair, "Body, tyres, engine, and washed").needs(inCarWith<Fact::CarFix>),
    flip("Unbreakable", Icon::Shield, cars::safe, "No damage, no dents, no flat tyres").needs(with<Fact::SetInvincible>),
    act("Fully tuned", Icon::Bolt, cars::fullyTuned, "Brakes, turbo, gearbox and nitro").needs(inCarWith<Fact::CarPartOn>),
    folder("Paint and lights", Icon::Paint, paintPage, "Colours, finish, neon"),
    folder("Parts", Icon::Wrench, partPage, "30 kinds, only what fits"),
    folder("Stance", Icon::Wheel, stancePage, "Height and wheels"),
    folder("Doors and switches", Icon::Key, controlPage, "Doors, seats, lights, siren, alarm, engine"),
    dial("Engine", Icon::Bolt, cars::enginePower, 25, 500, 25, " %", "Pulling power").needs(with<Fact::Handling, Fact::EngineSection>),
    dial("Top speed", Icon::Flag, cars::topSpeed, 0, 100, 10, " % more", "").needs(with<Fact::CarTopSpeed>),
    dial("Grip", Icon::Wheel, cars::grip, 30, 300, 10, " %", "Low slides, high sticks").needs(with<Fact::Handling, Fact::WheelSection>),
    dial("Brakes", Icon::Down, cars::brakes, 25, 500, 25, " %", "").needs(with<Fact::Handling, Fact::WheelSection>),
    flip("Drift", Icon::Wheel, cars::drift, "The rear comes round").needs(with<Fact::Handling, Fact::WheelSection>),
    dial("Boost on L3", Icon::Fire, cars::boost, 0, 80, 10, "", "Hold the horn button and hold on").needs(with<Fact::SetVelocity>),
    dial("Hop on L3", Icon::Up, cars::hop, 0, 20, 2, " m/s", "Tap the horn button to jump").needs(with<Fact::SetVelocity>),
    flip("Drives on water", Icon::Wave, cars::onWater, "The sea is a road: gas, brakes and steering").needs(with<Fact::WaterHeight, Fact::SetVelocity, Fact::SetSpin>),
    pick("Under water", Icon::Drop, cars::underWater, cars::underNames, "The engine and you survive down there").needs(with<Fact::WaterHeight, Fact::SetVelocity, Fact::SetSpin>),
    flip("Glued to the road", Icon::Down, cars::glue, "No more flying over every bump").needs(with<Fact::HeightAbove>),
    pick("Gravity", Icon::Moon, cars::pull, cars::pullNames, "Only for your vehicle").needs(with<Fact::HeightAbove>),
    flip("Endless fuel", Icon::Drop, cars::fuel, "Always full").needs(with<Fact::CarFuel>),
    flip("Always clean", Icon::Drop, cars::clean, ""),
    act("To the waypoint", Icon::Pin, cars::driveToWaypoint, "It drives itself. Steer to take over").needs(inCarWith<Fact::DriveTo>),
    act("Just drive", Icon::Play, cars::driveAround, "It drives itself, anywhere").needs(inCarWith<Fact::DriveAround>),
    pick("Autopilot", Icon::Gear, cars::autopilot, cars::autopilotNames, "In a hurry the traffic makes way").then(cars::autopilotChanged),
    act("On its wheels", Icon::Rewind, cars::flip, "When it lies on its roof").needs(inCar),
    act("New plate", Icon::Flag, cars::newPlate, "A random one").needs(inCar),
};
constexpr Page drivePage("Tuning", Icon::Wrench, driveRows);

// ---------------------------------------------------------------- weapons
constexpr auto gunsReady = with<Fact::WeaponGive, Fact::Inventory, Fact::WeaponHas>;
#define GUNS(n, i) slot(n, Icon::Gun, useGuns, tellGuns, i, "Free: keeps the weapons you have now. Kept: brings them back")
#define GUNS_OVER(n, i) slot(n, Icon::Plus, keepGuns, tellGuns, i, "Keeps the weapons you have now over the old ones")
constexpr Row loadRows[] = {GUNS("Loadout 1", 0), GUNS("Loadout 2", 1), GUNS("Loadout 3", 2), GUNS("Loadout 4", 3), GUNS_OVER("Replace 1", 0), GUNS_OVER("Replace 2", 1), GUNS_OVER("Replace 3", 2), GUNS_OVER("Replace 4", 3)};
constexpr Page loadPage("Loadouts", Icon::Key, loadRows);

constexpr Row gunRows[] = {
    browse("By kind", Icon::Folder, weapons, wayGroups, "Pistols, rifles, melee and more").needs(gunsReady),
    browse("Search", Icon::Search, weapons, waySearch, "Type a part of the name").needs(gunsReady),
    browse("Favourites", Icon::Star, weapons, wayFavourites, "Hold the button on a weapon to add it").needs(gunsReady),
    browse("Last used", Icon::Clock, weapons, wayRecent, "").needs(gunsReady),
    act("Take all of them", Icon::Plus, allWeapons, "One by one, takes about half a minute").needs(gunsReady),
    folder("Loadouts", Icon::Key, loadPage, "Four sets of weapons"),
    flip("Endless ammo", Icon::Gun, endlessAmmo, "").needs(with<Fact::AmmoEndless>),
    flip("No reload", Icon::Rewind, noReload, "").needs(with<Fact::ClipEndless>),
    pick("Rounds", Icon::Fire, rounds, roundNames, "What happens where a shot lands").needs(with<Fact::IsShooting, Fact::Ray, Fact::Explode>),
    pick("Shots also", Icon::Bolt, special, specialNames, "To whatever you hit, or to where you hit").needs(with<Fact::IsShooting, Fact::Ray, Fact::SetVelocity>),
    pick("Aim help", Icon::Eye, homing, homingNames, "Hold L2: your aim goes to a head and stays on it").needs(with<Fact::IsShooting, Fact::Ray, Fact::Bullet, Fact::WeaponHeld>),
    pick("Shoots by itself", Icon::Gun, trigger, triggerNames, "While you aim with L2 at somebody").needs(with<Fact::Ray, Fact::WeaponHeld, Fact::InCombat>),
    dial("Push", Icon::Bolt, force, 0, 60, 5, " m/s", "Shots throw what they hit").needs(with<Fact::IsShooting, Fact::Ray, Fact::SetVelocity>),
    flip("No recoil", Icon::Down, noRecoil, "").needs(with<Fact::Recoil>),
};
constexpr Page gunPage("Weapons", Icon::Gun, gunRows);

// ---------------------------------------------------------------- people
constexpr auto bodiesReady = with<Fact::OutfitFind, Fact::OutfitLoad, Fact::Wear, Fact::ModelAsk>;
constexpr Row manageRows[] = {
    spin("Who", Icon::Crowd, cast::spinWho, cast::tellWho, 0, "Everybody, or one of them. The chosen ones have a light above them"),
    act("Who I look at", Icon::Eye, cast::chooseLooked, "One of yours: chosen. Somebody from the street: comes along from now on").needs(with<Fact::CameraAhead, Fact::Ray>),
    spin("Job", Icon::Gear, cast::spinJob, cast::tellJob, 0, "What they do for you"),
    browse("Weapon", Icon::Gun, cast::armoury, wayGroups, "Any of them. Their ammo never ends").needs(gunsReady),
    act("The weapon I hold", Icon::Gun, cast::armLikeMe, "The same one for them").needs(with<Fact::WeaponGive, Fact::Inventory, Fact::WeaponHeld>),
    act("Hands free", Icon::Down, cast::disarm, "They put it away").needs(with<Fact::WeaponEquipB>),
    act("Attack who I look at", Icon::Bolt, cast::attackLooked, "Whatever their job is").needs(with<Fact::Attack>),
    act("Stop fighting", Icon::Shield, cast::standDown, "Back to their job"),
    spin("Nothing hurts them", Icon::Shield, cast::spinSafe, cast::tellSafe, 0, "").needs(with<Fact::SetInvincible>),
    act("Heal, get up again", Icon::Heart, cast::getUp, "Also those who are dead").needs(with<Fact::Resurrect, Fact::SetHealth>),
    act("Come here", Icon::Pin, cast::comeHere, "At once, in front of you"),
    act("Into my vehicle", Icon::Car, cast::intoCar, "At once. Friends and bodyguards also get in by themselves").needs(with<Fact::SeatIn, Fact::CarSeatFree>),
    act("Out of the vehicle", Icon::Person, cast::outOfCar, "").needs(with<Fact::CarLeave>),
    spin("Clothes", Icon::Shirt, cast::spinClothes, cast::tellClothes, 0, "The next ones that fit. Many people have only their own").needs(bodiesReady),
    spin("They do", Icon::Play, cast::spinAct, cast::tellAct, 0, "Dance, cheer, hands up").needs(with<Fact::ClipPlay>),
    browse("Any animation", Icon::Play, cast::theirMoves, wayGroups, "235 of them.").needs(with<Fact::ClipPlay>),
    act("Copy them", Icon::Ghost, cast::copyThem, "One more of the same, with clothes and weapon").needs(with<Fact::PersonClone>),
    act("Let them go", Icon::Paw, cast::letGo, "They walk away and live on"),
    act("Take them away", Icon::Box, cast::takeAway, "Whoever is from the street only walks away"),
};
constexpr Page managePage("Your people", Icon::Crowd, manageRows);

constexpr Row guardRows[] = {
    act("Call them", Icon::Plus, cast::callGuards, "They come from behind you, with their weapon").needs(bodiesReady),
    dial("How many", Icon::Crowd, cast::guardCount, 1, 7, 1, "", "Call again for more, up to 24 people in all"),
    pick("Who", Icon::Person, cast::guardLook, cast::guardLooks, "Me: copies of you"),
    pick("Weapon", Icon::Gun, cast::guardGun, cast::guardGuns, "Any other one: under Your people"),
    pick("They fight", Icon::Bolt, cast::fights, cast::fightNames, "Aim: hold L2 on somebody").needs(with<Fact::Attack, Fact::InCombat>),
    flip("The police too", Icon::Star, cast::fightsPolice, "Off: they let the police be"),
    flip("Nothing hurts them", Icon::Shield, cast::guardSafe, "For the next ones that come"),
    pick("Where they walk", Icon::LeftRight, cast::guardForm, cast::formNames, ""),
};
constexpr Page guardPage("Bodyguards", Icon::Shield, guardRows);

#define LOOK_SLOT(n, i) slot(n, Icon::Shirt, cast::useLook, cast::tellLook, i, "Free: keeps what you put on with this menu. Kept: puts it on")
#define LOOK_OVER(n, i) slot(n, Icon::Plus, cast::keepLook, cast::tellLook, i, "Keeps what you wear over the old one")
constexpr Row lookSlotRows[] = {LOOK_SLOT("Outfit 1", 0), LOOK_SLOT("Outfit 2", 1), LOOK_SLOT("Outfit 3", 2), LOOK_SLOT("Outfit 4", 3), LOOK_SLOT("Outfit 5", 4), LOOK_SLOT("Outfit 6", 5),
                                LOOK_OVER("Replace 1", 0), LOOK_OVER("Replace 2", 1), LOOK_OVER("Replace 3", 2)};
constexpr Page lookSlotPage("Kept outfits", Icon::Shirt, lookSlotRows);

constexpr auto shopReady = with<Fact::DraftNew, Fact::DraftCopy, Fact::DraftAdd, Fact::DraftRemove, Fact::DraftFree, Fact::DraftLoad, Fact::Drafts, Fact::PieceSlot, Fact::PersonLook, Fact::Wear, Fact::OutfitLoad>;
#define WORN(n, icon, i) slot(n, icon, cast::takeOffSpot, cast::tellSpot, i, "Press to take it off").needs(shopReady)
constexpr Row wornRows[] = {WORN("Hat", Icon::Up, 0), WORN("Glasses", Icon::Eye, 1), WORN("Mask", Icon::Ghost, 2), WORN("Hair", Icon::Person, 3), WORN("Beard", Icon::Person, 4), WORN("Top", Icon::Shirt, 5), WORN("Jacket", Icon::Shirt, 6),
                            WORN("Trousers, shorts, skirt", Icon::Down, 7), WORN("Shoes", Icon::Slipper, 8), WORN("Tattoos", Icon::Paint, 9)};
constexpr Page wornPage("What I wear", Icon::Person, wornRows);
#define DRESS(n, i) slot(n, Icon::Shirt, cast::useDress, cast::tellDress, i, "Free: keeps everything you wear, piece by piece. Kept: puts it on").needs(shopReady)
#define DRESS_OVER(n, i) slot(n, Icon::Plus, cast::keepDress, cast::tellDress, i, "Keeps what you wear over the old one").needs(shopReady)
constexpr Row dressRows[] = {DRESS("My look 1", 0), DRESS("My look 2", 1), DRESS("My look 3", 2), DRESS("My look 4", 3), DRESS_OVER("Replace 1", 0), DRESS_OVER("Replace 2", 1), DRESS_OVER("Replace 3", 2), DRESS_OVER("Replace 4", 3)};
constexpr Page dressPage("My looks", Icon::Shirt, dressRows);
constexpr Row shopRows[] = {
    spin("Kind", Icon::Folder, cast::spinKind, cast::tellKind, 0, "Hats, hair, tops, shoes, tattoos and more").needs(shopReady),
    spin("Piece", Icon::Shirt, cast::spinGarment, cast::tellGarment, 0, "Left and right: the next one, at once on you").needs(shopReady),
    spin("Colour", Icon::Paint, cast::spinColour, cast::tellColour, 0, "Every colour the game has of it").needs(shopReady),
    act("Take it off", Icon::Down, cast::takeOffKind, "Everything of this kind").needs(shopReady),
    folder("What I wear", Icon::Person, wornPage, "Piece by piece, and off with it"),
    browse("By kind", Icon::Folder, garments, wayGroups, "Lists of all pieces. Once more takes it off").needs(shopReady),
    browse("Search", Icon::Search, garments, waySearch, "Type a name or a colour").needs(shopReady),
    browse("Favourites", Icon::Star, garments, wayFavourites, "Hold the button on a piece to add it").needs(shopReady),
    browse("Last used", Icon::Clock, garments, wayRecent, "").needs(shopReady),
    folder("My looks", Icon::Star, dressPage, "Four of them, with hair and tattoos"),
    act("As before", Icon::Rewind, cast::asBefore, "What you wore before the first change").needs(shopReady),
    pick("Camera", Icon::Camera, cast::shopCamera, cast::shopCameras, "Shows you while you choose"),
    flip("Keep my clothes on", Icon::Shield, cast::keepsClothes, "Puts your pieces on again when the story changed them").needs(shopReady),
};
constexpr Page shopPage("Clothes shop", Icon::Shirt, shopRows);

constexpr auto clipsReady = with<Fact::ClipPlay, Fact::ClipAsk, Fact::ClipLoaded>;
constexpr Row actRows[] = {
    browse("By kind", Icon::Folder, moves, wayGroups, "Dances, sport, sitting, working").needs(clipsReady),
    browse("Search", Icon::Search, moves, waySearch, "Among 235 animations").needs(clipsReady),
    browse("Favourites", Icon::Star, moves, wayFavourites, "Hold the button on one to add it").needs(clipsReady),
    browse("Last used", Icon::Clock, moves, wayRecent, "").needs(clipsReady),
    act("Stop", Icon::Box, cast::stopAct, "The left stick does it too"),
};
constexpr Page actPage("Animations", Icon::Play, actRows);

constexpr Row bodyRows[] = {
    act("Be who I look at", Icon::Eye, cast::becomeLooked, "Anybody on foot, animals too. Your own body waits").needs(with<Fact::Become, Fact::CameraAhead, Fact::Ray>),
    act("Attack who I look at", Icon::Paw, cast::biteLooked, "Your body does it by itself. Made for animals").needs(with<Fact::Attack, Fact::CameraAhead, Fact::Ray>),
    act("Leap", Icon::Up, player::leap, "Also for a body that cannot jump. As high as Super jump says, or 6 m").needs(with<Fact::SetPlace, Fact::SetVelocity>),
    act("Back to myself", Icon::Person, cast::backToMyself, "Jason or Lucia again").needs(bodiesReady),
};
constexpr Page bodyPage("Take over a body", Icon::Paw, bodyRows);

constexpr Row castRows[] = {
    pick("Choosing means", Icon::Gear, cast::asFriend, cast::asNames, "Turn into them, or have them at your side. All but the first are under Your people"),
    browse("By kind", Icon::Folder, people, wayGroups, "Story, beach, police, animals and more").needs(bodiesReady),
    browse("Search", Icon::Search, people, waySearch, "Among 2,474 people and animals").needs(bodiesReady),
    browse("Favourites", Icon::Star, people, wayFavourites, "Hold the button on somebody to add them").needs(bodiesReady),
    browse("Last used", Icon::Clock, people, wayRecent, "").needs(bodiesReady),
    folder("Your people", Icon::Crowd, managePage, "Everybody you brought: weapons, jobs, clothes, one by one or all"),
    folder("Bodyguards", Icon::Shield, guardPage, "They walk with you and fight for you"),
    act("Copy myself", Icon::Ghost, cast::cloneMe, "With your clothes and your weapon, as a bodyguard").needs(with<Fact::PersonClone>),
    act("Everybody goes home", Icon::Paw, cast::sendAway, "Takes all of your people away"),
    act("Back to myself", Icon::Person, cast::backToMyself, "Jason or Lucia again").needs(bodiesReady),
    spin("Clothes", Icon::Shirt, cast::spinOutfit, cast::tellOutfit, 0, "What the game has for you. The first change looks them up").needs(bodiesReady),
    folder("Clothes shop", Icon::Shirt, shopPage, "Single clothes, hair, beard, make-up, tattoos"),
    folder("Kept outfits", Icon::Shirt, lookSlotPage, "Six of them"),
    folder("Animations", Icon::Play, actPage, "Dance, sit, work, train: 235 things to do"),
    folder("Take over a body", Icon::Paw, bodyPage, "Be anybody on the street, or the dog"),
    act("Clean up", Icon::Drop, player::wash, "Blood, dirt and water off"),
};
constexpr Page castPage("People", Icon::Crowd, castRows);

constexpr auto thingsReady = with<Fact::ThingMake, Fact::ThingQueue, Fact::ModelAsk>;
constexpr Row buildRows[] = {
    pick("Bring it", Icon::Pin, cast::buildHere, cast::buildPlaces, "Where it was needs you to be near that place"),
    slot("Build 1", Icon::Box, cast::useBuild, cast::tellBuild, 0, "Free: keeps all your things. Kept: brings them back"),
    slot("Build 2", Icon::Box, cast::useBuild, cast::tellBuild, 1, "Free: keeps all your things. Kept: brings them back"),
    slot("Build 3", Icon::Box, cast::useBuild, cast::tellBuild, 2, "Free: keeps all your things. Kept: brings them back"),
    slot("Build 4", Icon::Box, cast::useBuild, cast::tellBuild, 3, "Free: keeps all your things. Kept: brings them back"),
    slot("Build 5", Icon::Box, cast::useBuild, cast::tellBuild, 4, "Free: keeps all your things. Kept: brings them back"),
    slot("Build 6", Icon::Box, cast::useBuild, cast::tellBuild, 5, "Free: keeps all your things. Kept: brings them back"),
    slot("Replace 1", Icon::Plus, cast::keepBuild, cast::tellBuild, 0, "Keeps what is there now over the old one"),
    slot("Replace 2", Icon::Plus, cast::keepBuild, cast::tellBuild, 1, "Keeps what is there now over the old one"),
    slot("Replace 3", Icon::Plus, cast::keepBuild, cast::tellBuild, 2, "Keeps what is there now over the old one"),
};
constexpr Page buildPage("Kept builds", Icon::Key, buildRows);

constexpr auto canTurn = with<Fact::SetRotation, Fact::SetPlace>;
constexpr Row editRows[] = {
    spin("Which", Icon::Box, cast::spinThing, cast::tellThing, 0, "The chosen one has a light above it"),
    act("The one I look at", Icon::Eye, cast::chooseThing, "Of yours").needs(with<Fact::CameraAhead, Fact::Ray>),
    flip("Carry it", Icon::Person, cast::carry, "It goes where you look. Off: it stays there").needs(with<Fact::CameraAhead, Fact::Ray, Fact::SetRotation>),
    pick("Step", Icon::LeftRight, cast::moveStep, cast::moveSteps, "How far one press moves it"),
    spin("Left, right", Icon::LeftRight, cast::moveThing, cast::tellMove, cast::leftRight, "As you see it").needs(canTurn),
    spin("Near, far", Icon::UpDown, cast::moveThing, cast::tellMove, cast::nearFar, "As you see it").needs(canTurn),
    spin("Down, up", Icon::Up, cast::moveThing, cast::tellMove, cast::downUp, "").needs(canTurn),
    pick("Turn by", Icon::Rewind, cast::turnStep, cast::turnSteps, "How far one press turns it"),
    spin("Turn", Icon::Rewind, cast::moveThing, cast::tellMove, cast::turnBy, "").needs(canTurn),
    spin("Tilt", Icon::Ramp, cast::moveThing, cast::tellMove, cast::tiltBy, "Forward and back").needs(canTurn),
    spin("Lean", Icon::Wheel, cast::moveThing, cast::tellMove, cast::leanBy, "To the sides").needs(canTurn),
    act("On the ground", Icon::Down, cast::onGround, "Straight down until it stands"),
    act("Straight", Icon::Up, cast::upright, "No tilt, no lean"),
    act("Copy it", Icon::Plus, cast::copyThing, "One more right beside it").needs(thingsReady),
    act("Copy what I look at", Icon::Eye, cast::copyLooked, "Any thing in the world, also one that is in no list").needs(thingsReady),
    spin("Stays put", Icon::Pin, cast::spinHeld, cast::tellHeld, 0, "Off: it rolls and falls"),
    spin("Solid", Icon::Shield, cast::spinSolid, cast::tellSolid, 0, "Off: you walk through it"),
    act("Take it away", Icon::Box, cast::removeThing, ""),
};
constexpr Page editPage("Move and copy", Icon::Wrench, editRows);

constexpr Row thingRows[] = {
    browse("By kind", Icon::Folder, objects, wayGroups, "77 ramps, and everything else").needs(thingsReady),
    browse("Search", Icon::Search, objects, waySearch, "Among 10,721 things").needs(thingsReady),
    browse("Favourites", Icon::Star, objects, wayFavourites, "").needs(thingsReady),
    browse("Last used", Icon::Clock, objects, wayRecent, "").needs(thingsReady),
    folder("Move and copy", Icon::Wrench, editPage, "Each thing you put down, one by one"),
    folder("Kept builds", Icon::Key, buildPage, "Everything you put down, for another day"),
    flip("They stay put", Icon::Pin, cast::objectsStay, "Off: they roll and fall. For the next ones"),
    act("Remove the last", Icon::Box, cast::removeLastObject, ""),
    act("Remove all", Icon::Box, cast::removeObjects, "Everything that you put down"),
};
constexpr Page thingPage("Objects", Icon::Box, thingRows);

// ---------------------------------------------------------------- places
constexpr Row travelRows[] = {
    act("To the waypoint", Icon::Pin, travel::toWaypoint, "Set one on the map first").needs(with<Fact::Waypoint, Fact::SetPlace>),
    browse("Places", Icon::Folder, places, wayGroups, "397 of them, by kind"),
    browse("Search", Icon::Search, places, waySearch, "Type a part of the name"),
    browse("Favourites", Icon::Star, places, wayFavourites, "Hold the button on a place to add it"),
    browse("Last used", Icon::Clock, places, wayRecent, ""),
    act("Back", Icon::Rewind, travel::back, "To where the last trip began"),
    act("Unstuck", Icon::Up, travel::up, "3 m up and ahead"),
    flip("Doors are no obstacle", Icon::Key, world::openDoors, "Walk and drive through doors and gates that are locked").needs(with<Fact::Collision, Fact::Alpha>),
    flip("Take the vehicle", Icon::Car, travel::withCar, "Off: you go alone"),
    folder("Moments", Icon::Clock, momentPage, "Your own places, with everything around them"),
};
constexpr Page travelPage("Travel", Icon::Pin, travelRows);

// ---------------------------------------------------------------- the world
constexpr Row skyRows[] = {
    pick("Weather", Icon::Sun, world::weather, world::weatherNames, "Sunny to hurricane").then(world::weatherChanged).needs(with<Fact::WeatherSet>),
    dial("Hour", Icon::Clock, world::hour, 0, 23, 1, " h", "").then(world::timeChanged).needs(with<Fact::ClockSet>),
    dial("Minute", Icon::Clock, world::minute, 0, 55, 5, " min", "").then(world::timeChanged).needs(with<Fact::ClockSet>),
    flip("Stop the clock", Icon::Clock, world::stopClock, "The light stays as it is").needs(with<Fact::ClockSpeed>),
    pick("Speed of the day", Icon::Moon, world::timeSpeed, world::timeSpeedNames, "Watch the shadows run").needs(with<Fact::ClockSpeed>),
    dial("Wind", Icon::Flag, world::windSpeed, 0, 60, 5, " m/s", "").then(world::windChanged).needs(with<Fact::Wind>),
    dial("Wet ground", Icon::Drop, world::wet, 0, 100, 10, " %", "And puddles").then(world::wetChanged).needs(with<Fact::Wetness>),
    dial("Sea level", Icon::Wave, world::water, -30, 60, 2, " m", "Low tide, or a flood").then(world::waterChanged).needs(with<Fact::WaterLevel>),
    flip("Blackout", Icon::Moon, world::blackout, "The lights of the city go out").needs(with<Fact::CityLightsOff>),
    act("Lightning", Icon::Bolt, world::lightning, "Right ahead of you").needs(with<Fact::Explode>),
};
constexpr Page skyPage("Sky and sea", Icon::Sun, skyRows);

constexpr Row streetRows[] = {
    dial("People", Icon::Crowd, world::people, 0, 300, 25, " %", "Above 100 the game may get slower").needs(with<Fact::PeopleNow>),
    dial("Traffic", Icon::Car, world::traffic, 0, 300, 25, " %", "Above 100 the game may get slower").needs(with<Fact::CarsNow>),
    fact("Around you now", Icon::Eye, world::tellStreet, 0, "People and vehicles of the street, 100 m around you"),
    flip("Calm city", Icon::Sun, world::calm, "Nobody gets upset").needs(with<Fact::NoAlarmNow>),
    flip("Everybody runs", Icon::Person, world::panic, "Everybody around you, drivers too. Not the police, nor your friends").needs(with<Fact::Flee>),
    flip("No patrols", Icon::Star, world::noPolice, "Fewer police on the road").needs(with<Fact::Patrols>),
    act("Make room", Icon::Box, world::clearStreet, "Takes the vehicles around you away").needs(with<Fact::CarDelete>),
    act("Fill the street", Icon::Plus, world::callCrowd, "People come at once").needs(with<Fact::PeopleFill>),
};
constexpr Page streetPage("Streets", Icon::Crowd, streetRows);

constexpr Row funRows[] = {
    act("Up they go", Icon::Up, world::launchAll, "All vehicles around you").needs(with<Fact::SetVelocity>),
    flip("Personal space", Icon::Shield, world::launchPad, "Vehicles that come too close go up").needs(with<Fact::SetVelocity>),
    flip("Fireworks", Icon::Fire, world::fireworks, "All around you").needs(with<Fact::Explode>),
    flip("Money rain", Icon::Plus, world::moneyRain, "Only to look at").needs(with<Fact::FxAt>),
    flip("Party lights", Icon::Sun, world::party, "Turning around you").needs(with<Fact::LightNow>),
    flip("Raining bicycles", Icon::Wheel, world::carRain, "Look up").needs(carsReady),
    act("Boom", Icon::Fire, world::strike, "25 m ahead").needs(with<Fact::Explode>),
};
constexpr Page funPage("Fun", Icon::Dice, funRows);

constexpr auto mobReady = with<Fact::Attack, Fact::CalmPerson, Fact::TasksStop>;
constexpr Row chaosRows[] = {
    flip("Zombies", Icon::Person, world::zombies, "Everybody on the street. They come for you, and for each other").needs(mobReady),
    flip("Riot", Icon::Fire, world::riot, "Everybody against everybody, with weapons").needs(mobReady),
    pick("Pulls everything in", Icon::Moon, world::hole, world::holeNames, "Off: it all flies apart. The magnet is your vehicle, or you").needs(with<Fact::SetVelocity, Fact::SetSpin>),
    flip("No gravity", Icon::Up, world::floating, "Vehicles and people float away").needs(with<Fact::SetVelocity, Fact::HeightAbove>),
    flip("Raining animals", Icon::Paw, world::animalRain, "Dogs, cats, flamingos, a tiger. They land well").needs(bodiesReady),
    act("Set it all on fire", Icon::Fire, world::burnAll, "Vehicles and people around you").needs(with<Fact::Burn>),
    act("Blow it all up", Icon::Fire, world::blowAll, "Every vehicle around you but yours").needs(with<Fact::CarExplode>),
    act("Everybody gone", Icon::Box, world::sweepAll, "Vehicles and people around you").needs(with<Fact::CarDelete, Fact::ThingDelete>),
    act("Put out the fires", Icon::Drop, world::stopFires, "80 m around you").needs(with<Fact::FireStop>),
};
constexpr Page chaosPage("Chaos", Icon::Fire, chaosRows);

constexpr Row enemyRows[] = {
    act("Send a squad", Icon::Gun, world::callSquad, "They come for you from all sides").needs(with<Fact::PersonMake, Fact::Attack, Fact::WeaponGive>),
    pick("Who", Icon::Person, world::squadKind, world::squadNames, ""),
    dial("How many", Icon::Crowd, world::squadSize, 1, 12, 1, "", ""),
    slot("Survival", Icon::Flag, [](int) { world::survival(); }, world::tellSurvival, 0, "Wave after wave").needs(with<Fact::PersonMake, Fact::Attack, Fact::WeaponGive>),
    act("Take them away", Icon::Box, world::endSquad, ""),
};
constexpr Page enemyPage("Enemies", Icon::Gun, enemyRows);

constexpr auto marksReady = with<Fact::BlipEntity, Fact::BlipExists, Fact::BlipRemove>;
constexpr Row worldRows[] = {
    folder("Sky and sea", Icon::Sun, skyPage, "Weather, time, wind, water"),
    folder("Streets", Icon::Crowd, streetPage, "People, traffic, police"),
    folder("Objects", Icon::Box, thingPage, "Put things down, ramps first"),
    folder("Chaos", Icon::Fire, chaosPage, "Zombies, riot, black hole, no gravity"),
    folder("Enemies", Icon::Gun, enemyPage, "Squads that come for you"),
    folder("Fun", Icon::Dice, funPage, "Small wonders"),
    flip("Police on the map", Icon::Star, world::markPolice, "350 m around you").needs(marksReady),
    flip("My people on the map", Icon::Crowd, world::markMine, "Friends, bodyguards, the convoy").needs(marksReady),
    dial("Slow motion", Icon::Clock, world::gameSpeed, 5, 100, 5, " %", "The menu stays fast").needs(with<Fact::GameSpeed>),
};
constexpr Page worldPage("World", Icon::Globe, worldRows);

// ---------------------------------------------------------------- the camera
constexpr Row lookRows[] = {
    pick("Effect", Icon::Eye, world::effect, world::effectNames, "Over the whole picture").then(world::effectChanged).needs(with<Fact::EffectOn>),
    dial("Its strength", Icon::Eye, world::effectStrength, 10, 100, 10, " %", "").then(world::effectChanged).needs(with<Fact::EffectStrength>),
    dial("Saturation", Icon::Paint, world::saturation, -100, 100, 10, "", "").then(world::lookChanged).needs(with<Fact::SliderStrength>),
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
    act("Take me to the camera", Icon::Pin, world::toCamera, "In free flight: you are where it is").needs(with<Fact::SetPlace>),
    dial("Distance", Icon::Search, world::distance, 3, 40, 1, " m", ""),
    dial("View angle", Icon::Eye, world::viewAngle, 20, 110, 5, " deg", "Small is a telescope, large is an action camera"),
    dial("Shaking hand", Icon::Person, world::shake, 0, 50, 5, "", "As if somebody was filming").needs(with<Fact::CamShake>),
    flip("First person", Icon::Eye, world::firstPerson, "Through your own eyes").then(world::firstPersonChanged).needs(with<Fact::CamFirst>),
    folder("Picture", Icon::Paint, lookPage_, "Colours, glow, effects"),
};
constexpr Page cameraPage("Camera", Icon::Camera, cameraRows);

// ---------------------------------------------------------------- settings
constexpr const char* const layoutNames[] = {"Deck", "List", "Classic"};
constexpr const char* const accentNames[] = {"Sunset", "Volt", "Lagoon", "Flamingo", "Midnight"};
constexpr const char* const sideNames[] = {"Left", "Right"};
constexpr const char* const languageNames[] = {"English", "Fran\xc3\xa7" "ais"};
constexpr const char* const openingNames[] = {"R1 + D-pad Down", "D-pad Down, twice", "L1 + D-pad Down"};

void allOff() {
    powers::stopAll();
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
constexpr Page beforePage("Before the last end", Icon::Rewind, beforeRows);
constexpr Row nowRows[] = {
    textRow(tellLog, 0), textRow(tellLog, 1), textRow(tellLog, 2), textRow(tellLog, 3), textRow(tellLog, 4), textRow(tellLog, 5), textRow(tellLog, 6), textRow(tellLog, 7), textRow(tellLog, 8), textRow(tellLog, 9),
    textRow(tellLog, 10), textRow(tellLog, 11), textRow(tellLog, 12), textRow(tellLog, 13), textRow(tellLog, 14), textRow(tellLog, 15),
};
constexpr Page nowPage("What it did now", Icon::Play, nowRows);

constexpr Row infoRows[] = {
    fact("Game", Icon::Flag, [](int, Text& out) { out << link().version << (link().isTried ? "" : ", untested"); }, 0, "Untested: nobody has run the menu on this version yet"),
    fact("Chancla", Icon::Slipper, [](int, Text& out) { out << link().build; }),
    fact("Longest turn", Icon::Clock, [](int, Text& out) { microseconds(out, link().worstTick); }, 0, "Our longest time in one frame of the game"),
    fact("Longest drawing", Icon::Clock, [](int, Text& out) { microseconds(out, link().worstRender); }),
    act("Take the menu out", Icon::Box, [] { post(link().askedLeave, 1u); }, "Undoes everything and leaves the game"),
};
constexpr Page infoPage("About", Icon::Gear, infoRows);

constexpr Row quickRows[] = {
    slot("R1 + D-pad Up", Icon::Up, clearQuick, tellQuick, 0, "Hold select on any switch or action to put it here. Select takes it off"),
    slot("R1 + D-pad Right", Icon::Right, clearQuick, tellQuick, 1, "Hold select on any switch or action to put it here. Select takes it off"),
    slot("R1 + D-pad Left", Icon::Left, clearQuick, tellQuick, 2, "Hold select on any switch or action to put it here. Select takes it off"),
    pick("D-pad Left, twice", Icon::Bolt, opt(option::quick), quickNames, "A toy without opening the menu").then(saveNow),
};
constexpr Page quickPage("Quick buttons", Icon::Bolt, quickRows);

constexpr Row settingRows[] = {
    pick("Look", Icon::Eye, opt(option::layout), layoutNames, "Deck: cards at the bottom. List: cards below each other. Classic: a plain panel").then(saveNow),
    pick("Language", Icon::Globe, opt(option::language), languageNames, "Langue").then(saveNow),
    pick("Colour", Icon::Paint, opt(option::accent), accentNames, "").then(saveNow),
    flip("D-pad only", Icon::UpDown, opt(option::padOnly), "Cross and Circle stay with the game too. The arrows do everything").then(saveNow),
    pick("Side", Icon::Right, opt(option::side), sideNames, "Where List and Classic stand. The game has its stars on the right").then(saveNow),
    pick("Opens with", Icon::Key, opt(option::opensWith), openingNames, "").then(saveNow),
    folder("Quick buttons", Icon::Bolt, quickPage, "What works while the menu is closed"),
    flip("Touch pad", Icon::Wave, opt(option::glide), "Slide a finger to run through long lists").then(saveNow),
    flip("Pictures", Icon::Camera, opt(option::pictures_), "Of vehicles and weapons").then(saveNow),
    flip("Counters", Icon::Flag, opt(option::scores), "Numbers of the toys on the screen").then(saveNow),
    flip("Keep my switches", Icon::Key, opt(option::keepOn), "What is on now is on again next time").then(saveNow),
    act("Everything off", Icon::Box, allOff, "Every switch, and all that was changed"),
    folder("Last problems", Icon::Flag, problemPage, "What did not work, with its code. The newest is on top"),
    folder("Before the last end", Icon::Rewind, beforePage, "The last lines before the menu or the game ended"),
    folder("What it did now", Icon::Play, nowPage, "The last lines of this time"),
    folder("About", Icon::Gear, infoPage, "Version, times, take the menu out"),
};
constexpr Page settingPage("Settings", Icon::Gear, settingRows);

constexpr Row tabRows[] = {
    folder("Toys", Icon::Bolt, toyPage),      folder("Me", Icon::Person, mePage),         folder("Vehicles", Icon::Car, garagePage), folder("Tuning", Icon::Wrench, drivePage),
    folder("Weapons", Icon::Gun, gunPage),    folder("People", Icon::Crowd, castPage),    folder("Travel", Icon::Pin, travelPage),   folder("World", Icon::Globe, worldPage),
    folder("Camera", Icon::Camera, cameraPage), folder("Settings", Icon::Gear, settingPage),
};

// What "Keep my switches" remembers: plain helpers only, nothing that changes a mission or throws things around.
constexpr int* kept[] = {&godMode, &neverWanted, &jump, &airJumps, &run, &swim, &stamina, &lungs, &standing, &noFallDamage, &ignoredByAll, &player::clean, &cars::safe, &cars::fuel, &cars::clean,
                         &cars::enginePower, &cars::topSpeed, &cars::grip, &cars::brakes, &cars::boost, &cars::hop, &endlessAmmo, &noReload, &noRecoil, &rampAngle, &rampForce, &rampSlow, &rampCamera,
                         &rampTurned, &rewindReady, &rewindSpeed, &rampWay, &rampSide};
static_assert(option::firstKept + size(kept) <= Saved::options);

}

constexpr Page tabs("Chancla", Icon::Slipper, tabRows);

constexpr const char* const toys::quickNames[] = {"Nothing", "Rewind", "Time stop", "Ramp car", "Up they go", "Keep in Moment 1", "Back to Moment 1", "Repair"};

void quickAction() {
    switch (opt(option::quick)) {
    case 1: return rewindByTap();
    case 2: return void(timeStop = !timeStop);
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
        for (int i = 0; i < size(kept); i++) of(firstKept + i) = *kept[i];
}

void option::setUp() {
    if (!of(isSetUp)) {
        const Saving saving;
        of(isSetUp) = 1, of(spawnInside) = of(spawnReplace) = of(glide) = of(pictures_) = of(scores) = of(quick) = 1;
        return;
    }
    if (of(keepOn))
        for (int i = 0; i < size(kept); i++) *kept[i] = of(firstKept + i);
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
