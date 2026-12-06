// The worker task (core 0): runs every app's update() on its own schedule so
// network requests never stall the display, and restarts the board if the
// network stays broken.
#pragma once

void workerStart();
