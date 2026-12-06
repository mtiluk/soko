import ssl
import time
import gc
import socketpool
import adafruit_requests
import wifi

from soko import system

HEADERS = {
    "User-Agent": "soko/0.1 (+https://github.com/mtiluk/soko)",
    "Accept": "application/json",
}

REQUEST_TIMEOUT = 10
# After this many failed requests in a row, give up and let code.py reset the
# board. At a 15s poll this is roughly five minutes of no network.
MAX_FAILURES = 20


class NetworkDown(Exception):
    pass


class Net:
    def __init__(self, ssid, password):
        self.ssid = ssid
        self.password = password
        self.pool = None
        self.session = None
        self.failures = 0

    @property
    def online(self):
        return self.failures == 0

    def connect(self, attempts=None):
        """Join Wi-Fi, backing off between tries. With attempts=None, keep
        trying forever. Returns True once connected."""
        tries = 0
        while not wifi.radio.connected:
            system.feed()
            try:
                wifi.radio.connect(self.ssid, self.password)
            except Exception as err:
                tries += 1
                print("net: connect failed ({}): {}".format(tries, err))
                if attempts is not None and tries >= attempts:
                    return False
                time.sleep(min(2 ** tries, 30))
        if self.session is None:
            self._build_session()
            print("net: connected as", wifi.radio.ipv4_address)
        return True

    def _build_session(self):
        self.pool = socketpool.SocketPool(wifi.radio)
        self.session = adafruit_requests.Session(self.pool, ssl.create_default_context())

    def _failed(self):
        self.failures += 1
        if self.failures >= MAX_FAILURES:
            raise NetworkDown("{} failed requests in a row".format(self.failures))

    def get_json(self, url):
        system.feed()
        if not wifi.radio.connected:
            print("net: wifi lost, reconnecting")
            self.session = None
            if not self.connect(attempts=1):
                self._failed()
                return None, 0

        gc.collect()
        response = None
        try:
            response = self.session.get(url, timeout=REQUEST_TIMEOUT, headers=HEADERS)
            code = response.status_code
            data = response.json() if code == 200 else None
            self.failures = 0
            return data, code
        except MemoryError:
            print("net: out of memory reading", url, "- try a smaller RADAR_NM")
            self._failed()
            return None, 0
        except Exception as err:
            print("net: GET failed:", err)
            self._build_session()
            self._failed()
            return None, 0
        finally:
            if response is not None:
                try:
                    response.close()
                except Exception:
                    pass
            system.feed()
