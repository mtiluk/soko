from adafruit_display_text import label

from .. import theme
from .base import Screen


class Message(Screen):
    """A title and two lines of text, for errors the user has to fix."""

    def build(self):
        self._title = self._line(theme.ROW_1, theme.BRIGHT)
        self._line1 = self._line(theme.ROW_3, theme.MID)
        self._line2 = self._line(theme.ROW_5, theme.DIM)

    def _line(self, y, colour):
        lbl = label.Label(theme.FONT, text="", color=colour, x=theme.MARGIN_L, y=y)
        self.group.append(lbl)
        return lbl

    def update(self, title, line1="", line2=""):
        self._title.text = title
        self._line1.text = line1
        self._line2.text = line2
