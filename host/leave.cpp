// Asks the loader that is at work to take everything out of the game.
#include "ps5.h"

int main() {
    chancla::Ps5 console("leave");
    if (console.takeLock()) console.notify("Nothing of ours is in the game.");
    else console.askLeave();
    return 0;
}
