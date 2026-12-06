import os

MODES = ("flight", "radar")
MAX_RADAR_NM = 250   # adsb.lol caps the point query at 250nm


class ConfigError(Exception):
    """A problem with settings.toml. Messages are kept short (<= 23 chars)
    so they fit on one line of the panel."""


class Config:
    def __init__(self):
        self.ssid = ""
        self.password = ""
        self.mode = "radar"
        self.callsign = ""
        self.home = (0.0, 0.0)
        self.radar_nm = 25


def _str(name):
    value = os.getenv(name)
    return "" if value is None else str(value).strip()


def _coord(name, limit):
    raw = os.getenv(name)
    if raw is None or raw == "":
        # An unquoted float isn't valid CircuitPython TOML, so it reads as missing.
        raise ConfigError("{} missing".format(name))
    try:
        value = float(raw)
    except (TypeError, ValueError):
        raise ConfigError("{} not a number".format(name))
    if not -limit <= value <= limit:
        raise ConfigError("{} out of range".format(name))
    return value


def load():
    """Read and check settings.toml. Raises ConfigError on anything unusable."""
    cfg = Config()

    cfg.ssid = _str("WIFI_SSID")
    cfg.password = _str("WIFI_PASSWORD")
    if not cfg.ssid:
        raise ConfigError("WIFI_SSID missing")

    cfg.callsign = _str("CALLSIGN").upper().replace(" ", "")
    mode = _str("MODE").lower() or ("flight" if cfg.callsign else "radar")
    if mode not in MODES:
        raise ConfigError("MODE: flight or radar")
    cfg.mode = mode

    if mode == "flight":
        if not cfg.callsign:
            raise ConfigError("CALLSIGN missing")
        if len(cfg.callsign) > 8 or not cfg.callsign.isalnum():
            raise ConfigError("CALLSIGN invalid")
        return cfg

    cfg.home = (_coord("HOME_LAT", 90), _coord("HOME_LON", 180))
    if cfg.home == (0.0, 0.0):
        raise ConfigError("HOME_LAT/LON not set")

    raw_nm = os.getenv("RADAR_NM")
    try:
        nm = int(raw_nm) if raw_nm not in (None, "") else 25
    except (TypeError, ValueError):
        raise ConfigError("RADAR_NM not a number")
    if nm < 1:
        raise ConfigError("RADAR_NM must be > 0")
    if nm > MAX_RADAR_NM:
        print("config: RADAR_NM capped at", MAX_RADAR_NM)
        nm = MAX_RADAR_NM
    cfg.radar_nm = nm
    return cfg
