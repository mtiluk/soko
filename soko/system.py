"""Watchdog and timing helpers."""
import time

try:
    from microcontroller import watchdog as _watchdog
    from watchdog import WatchDogMode
except ImportError:
    _watchdog = None

_started = False


def ticks():
    """Milliseconds since boot, as an int.

    time.monotonic() returns a reduced-precision float on CircuitPython, which
    can no longer resolve short frame times after a few days of uptime. Integer
    milliseconds keep full precision indefinitely."""
    return time.monotonic_ns() // 1000000


def since(t):
    """Seconds elapsed since an earlier ticks() value, as a float."""
    return (ticks() - t) / 1000


def start_watchdog(timeout=60):
    """Reset the board if feed() isn't called for `timeout` seconds."""
    global _started
    if _watchdog is None:
        print("system: no watchdog on this board")
        return
    try:
        _watchdog.timeout = timeout
        _watchdog.mode = WatchDogMode.RESET
        _watchdog.feed()
        _started = True
    except Exception as err:   # unsupported timeout or mode on this port
        print("system: watchdog unavailable:", err)


def feed():
    if _started:
        _watchdog.feed()
