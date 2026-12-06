import time
import microcontroller

RESTART_DELAY = 10   # seconds, so the error can be read on the serial console

try:
    from soko.app import run
    run()
except Exception as err:   # KeyboardInterrupt isn't an Exception, so Ctrl-C still works
    import traceback
    traceback.print_exception(err)
    print("soko: crashed, resetting in {}s".format(RESTART_DELAY))
    time.sleep(RESTART_DELAY)
    microcontroller.reset()
