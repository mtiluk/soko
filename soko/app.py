import time
import displayio

from soko import config, system, theme
from soko.api import FlightAPI
from soko.hardware import setup_hardware
from soko.model import FlightState, RadarState
from soko.net import Net
from soko.screens.flight import FlightScreen
from soko.screens.loading import Loading
from soko.screens.message import Message
from soko.screens.radar import RadarScreen

POLL_SECONDS = 15
ROTATE_SECONDS = 10
RADAR_TRIES = 4
# No position for this long means the tracked flight is over. Long enough to
# ride out oceanic coverage gaps, short enough to be fresh for tomorrow's flight.
FLIGHT_RESET_SECONDS = 8 * 3600
WATCHDOG_SECONDS = 60


def run():
    display = setup_hardware()
    root = displayio.Group()
    display.root_group = root

    screens = {
        "loading": Loading(),
        "flight": FlightScreen(),
        "radar": RadarScreen(),
        "message": Message(),
    }
    for screen in screens.values():
        root.append(screen.group)

    current = None

    def show(name):
        nonlocal current
        if name == current:
            return
        if current is not None:
            screens[current].group.hidden = True
        current = name
        screens[name].enter()
        screens[name].group.hidden = False

    try:
        cfg = config.load()
    except config.ConfigError as err:
        print("config:", err)
        screens["message"].update("Settings error", str(err), "Fix settings.toml")
        show("message")
        while True:            # nothing useful to do until the file is fixed
            time.sleep(1)

    show("loading")
    system.start_watchdog(WATCHDOG_SECONDS)

    net = Net(cfg.ssid, cfg.password)
    net.connect()
    print("app: connected, mode =", cfg.mode)

    api = FlightAPI(net)
    state = FlightState(cfg.callsign)
    radar = RadarState(cfg.home, cfg.radar_nm, hold_seconds=ROTATE_SECONDS)
    radar_dirty = False

    def radar_advance():
        picked = None
        for _ in range(RADAR_TRIES):
            picked = radar.choose()
            if picked is None:
                break
            if not picked.route and not picked.route_missing:
                api.fetch_route(picked)
                radar.remember_route(picked)
            if picked.route:
                break
            radar.skip()
        if picked is not None and radar.current is None:
            radar.current = picked
            radar.since = system.ticks()
        screens["radar"].update(radar)

    last = system.ticks()
    last_poll = None

    while True:
        system.feed()
        now = system.ticks()
        dt, last = (now - last) / 1000, now

        if last_poll is None or (now - last_poll) / 1000 >= POLL_SECONDS:
            last_poll = now
            if cfg.mode == "radar":
                radar.update_list(api.fetch_nearby(cfg.home[0], cfg.home[1], cfg.radar_nm))
                radar_dirty = True
            else:
                if state.expired(FLIGHT_RESET_SECONDS):
                    print("app: flight over, resetting", state.callsign)
                    state.reset(cfg.callsign)
                api.fetch_position(state)
                state.note_movement()
                api.fetch_route(state)
                screens["flight"].update(state)

        if cfg.mode == "radar":
            # With an empty sky, due() is always true; only redraw after a poll.
            if radar.due() and (radar.aircraft or radar_dirty):
                radar_advance()
                radar_dirty = False
            show("radar" if radar.current or radar.polled else "loading")
        else:
            show("flight" if state.have_anything() else "loading")

        screens[current].tick(dt)
        time.sleep(theme.FRAME_SLEEP)
