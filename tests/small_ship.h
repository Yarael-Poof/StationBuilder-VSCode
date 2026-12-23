#pragma once
// a small ship, the first starter: a cabin with a collar on its nose, a tank, an engine and thrusters on frames behind it.
// for suites and renders that need to know where its parts are: w.newShip(smallShip::layout)
#include <iostream>
#include "decks.h"
#include "station.h"

namespace smallShip
{
    inline void layout(station& _ship)
    {
        _ship.appendNewIsoLevel(24.f, 24.f, 64.f);
        isometricLevel& deck = *_ship.getIsoLevel(0.f);
        decks::setArea(deck, decks::shapeTiles(decks::shape::rectangle, sf::Vector2i(16, 10), sf::Vector2i(13, 11)));
        auto put = [&](int _x, int _y, const char* _key, const std::string& _settings = "") {
            if (!deck.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings))
                std::cout << "(the small ship couldn't place " << _key << " at " << _x << "," << _y << ")" << std::endl;
        };
        //the cabin: x 8-13, y 9-13, walled
        for (int y = 9; y <= 13; y++)
            for (int x = 8; x <= 13; x++)
                put(x, y, "floor");
        for (int x = 8; x <= 13; x++)
        {
            put(x, 9, "wallUR");
            put(x, 13, "wallLL");
        }
        for (int y = 9; y <= 13; y++)
        {
            put(8, y, y == 11 ? "doorUL" : "wallUL");   //a door onto the docking collar on its nose
            put(13, y, "wallLR");
        }
        //a cable down its middle: the flight console, the generator, the gyroscope and a light on it
        for (int x = 9; x <= 13; x++)
            put(x, 11, "cable");
        put(9, 11, "flightConsole");
        put(10, 11, "generator");
        put(11, 11, "gyroscope");
        put(12, 11, "light");
        //frames behind the cabin (x 14-18): the cable on to the engine, and the fuel pipes
        for (int y = 9; y <= 13; y++)
            for (int x = 14; x <= 18; x++)
                put(x, y, "frame");
        for (int x = 14; x <= 16; x++)
            put(x, 11, "cable");
        for (const sf::Vector2i at : { sf::Vector2i(14, 12), sf::Vector2i(14, 11), sf::Vector2i(14, 10), sf::Vector2i(15, 10),
            sf::Vector2i(16, 10), sf::Vector2i(16, 9), sf::Vector2i(17, 9) })
            put(at.x, at.y, "pipe");
        //on the frames (a 2 x 2 machine is placed by its upper tile): the tank, its port facing the pipe at 14,12; the
        //engine, its fuel port facing 16,10 and its power port 16,11; the thrusters, their port facing 17,9
        put(15, 12, "propellantTank");
        put(17, 10, "mainEngine");
        put(18, 9, "thrusters");
        //the nose: a docking collar facing forwards (turned twice: its ring to the upper left), its ports facing 8,11,
        //where a tube joins it to a crate and a pipe runs along the cabin to the fuel line
        put(8, 11, "tube");
        put(8, 12, "crate");
        for (int x = 8; x <= 13; x++)
            put(x, 10, "pipe");
        put(8, 11, "pipe");
        put(7, 11, "dockingCollar", "r=2");
        _ship.setCurrentLevel(0);
    }
}
