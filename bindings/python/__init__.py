try:
    from importlib.resources import files
except ImportError:
    from importlib_resources import files

from .verovio import *

# A system libverovio already knows where its resources are installed.
_data = files("verovio") / "data"
if _data.is_dir():
    verovio.setDefaultResourcePath(str(_data))
