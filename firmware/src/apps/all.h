// Factories for each app type. Each lives in its own file in this folder.
#pragma once
#include <memory>

#include "../app.h"

std::unique_ptr<App> makeFlightsApp();
std::unique_ptr<App> makeClockApp();
std::unique_ptr<App> makeTextApp();
std::unique_ptr<App> makeWeatherApp();
std::unique_ptr<App> makeSpotifyApp();
std::unique_ptr<App> makeImageApp();
std::unique_ptr<App> makeCustomApp();
