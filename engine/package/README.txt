MELBOURNE
=========

Walk and fly through the middle of Melbourne, 3 km by 3 km, one block to the metre. You begin at the crossing before Flinders
Street Station.


Start
-----

Open a terminal in this folder and type:

    ./play.sh

Many file managers can also start play.sh with a right click, "Run as a program". Nothing is installed. To get rid of the game,
delete this folder.


Keys
----

    Mouse, or arrow keys    look round
    W A S D                 walk
    Space                   jump; up when flying or in water
    Left Ctrl               crouch; down when flying or in water
    Shift                   run, or fly four times as fast
    F                       fly, and back to walking
    F3                      numbers: pictures a second and more
    F4                      fewer pixels, if it is slow; press again for fewer still
    F11                     full screen and back
    Esc                     lets the mouse go; once more ends the game; a click goes on

A gamepad works too: left stick to walk, right stick to look, A to jump, B to crouch, Y to fly, left stick pressed to run.


What it needs
-------------

    Linux of 2026 or newer on a PC (glibc @GLIBC@ or newer)
    a processor with AVX2: Intel Core since 2013, AMD since 2015
    a graphics card with Vulkan, and its driver
    about 2 GB of free memory


If something is wrong
---------------------

    It is slow:                 press F4, or start with   ./play.sh --view 1000 --smooth 1
    There is no picture:        the Vulkan driver may be missing. On Fedora, Ubuntu and Debian it comes with the package
                                mesa-vulkan-drivers, for NVIDIA cards with NVIDIA's own driver.
    It says something else:     the sentence in the terminal helps whoever gave you this game.

There is a wall where the map ends. Doors do not open yet.

Who made the map and the libraries: see CREDITS.txt.
Version @VERSION@
