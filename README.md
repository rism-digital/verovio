[![License: LGPL v3](https://img.shields.io/badge/License-LGPL%20v3-blue.svg)](https://www.gnu.org/licenses/lgpl-3.0)
[![PyPI](https://img.shields.io/pypi/v/verovio)](https://pypi.org/project/verovio/)
[![PyPI - Wheel](https://img.shields.io/pypi/wheel/verovio)](https://pypi.org/project/verovio/)
[![AppVeyor status](https://ci.appveyor.com/api/projects/status/121cxhmtwurxffh0?svg=true)](https://ci.appveyor.com/project/LaurentPugin/verovio-r1t6l)
[![GH Actions status](https://github.com/rism-digital/verovio/workflows/Verovio%20CI%20Build/badge.svg)](https://github.com/rism-digital/verovio/actions?query=workflow%3A%22Verovio+CI+Build%22)
[![PyPI - Downlaods](https://img.shields.io/pypi/dm/verovio?label=PyPI%20downloads)](https://pypi.org/project/verovio/)
[![NPM - Downlaods](https://img.shields.io/npm/dm/verovio?label=NPM%20-%20downloads)](https://www.npmjs.com/package/verovio)
[![DOI](https://zenodo.org/badge/15762693.svg)](https://zenodo.org/doi/10.5281/zenodo.10544792)
[![Ask DeepWiki](https://deepwiki.com/badge.svg)](https://deepwiki.com/rism-digital/verovio)

Verovio is a fast, portable and lightweight library for engraving [Music Encoding Initiative (MEI)](http://www.music-encoding.org) digital scores into SVG images. Verovio also contains on-the-fly converters to render [Plaine & Easie Code](https://www.iaml.info/plaine-easie-code), [Humdrum](https://www.humdrum.org), [Musedata](https://musedata.org), [MusicXML](https://www.musicxml.com), [EsAC](http://esac-data.org), and [ABC](https://en.wikipedia.org/wiki/ABC_notation) digital scores. 

Verovio is written in standard C++20 and is available in several bindings (JavaScript, Python, Java, Swift, Go). It
can be compiled as a standalone command-line tool or as a music-rendering library for applications.  Check out the JavaScript toolkit version of Verovio running in the [Verovio Online Editor / Viewer](http://editor.verovio.org), or the [tutorials](https://book.verovio.org/first-steps/) to know more about web integration and user interaction.

![Choice interaction](https://raw.githubusercontent.com/rism-digital/verovio.org/gh-pages/movies/reflow.gif)

### Minimal sample applications

| C++ with Qt | Java binding on Android | Swift binding on iOS |
| --- | --- | --- |
| [Code repository](https://github.com/rism-digital/verovio-qt-demo) | [Code repository](https://github.com/rism-digital/verovio-android-demo) - [GooglePlay](https://play.google.com/store/apps/details?id=org.verovio.android.demo) | [AppStore](https://apps.apple.com/app/verovio-mei-viewer/id6747756332) |
| ![iPad](https://raw.githubusercontent.com/rism-digital/verovio.org/gh-pages/images/qt.png)| ![iPad](https://raw.githubusercontent.com/rism-digital/verovio.org/gh-pages/images/android.png) | ![iPad](https://raw.githubusercontent.com/rism-digital/verovio.org/gh-pages/images/ios.png) |

Verovio uses the [Standard Music Font Layout (SMuFL)](http://www.smufl.org) specification and the font can be changed for personalizing the output.

### License

Verovio is available under the LGPL license (see [COPYING](https://github.com/rism-digital/verovio/blob/develop/COPYING) and [COPYING.LESSER](https://github.com/rism-digital/verovio/blob/develop/COPYING.LESSER)).

## Building and use instructions by environment

See the [Reference book](https://book.verovio.org/installing-or-building-from-sources/command-line.html)

### Native library and command-line tool

The default build produces the standalone command-line tool. For a shared
library and CLI that use the same engine and fonts, run these commands from
the repository root.

```sh
cmake -S cmake -B build/native -DBUILD_AS_LIBRARY=ON -DBUILD_CLI=ON \
    -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build/native
cmake --install build/native
```

Omit `BUILD_CLI` for a library alone. Add `-DBUILD_SHARED_LIBS=OFF` for a
static library. Native installs honor GNUInstallDirs, including absolute
paths for separately packaged headers, libraries, executables and data.
Configure the final data directory before building so that the library
can locate its fonts. Use `DESTDIR` to stage an install.

The following options select installed dependencies via pkg-config.
They default to OFF. Installed humlib also selects installed pugixml.

| CMake option | Required pkg-config module |
| --- | --- |
| USE_SYSTEM_HARFBUZZ | harfbuzz >= 11.2 |
| USE_SYSTEM_HUMLIB | humlib and pugixml when Humdrum support is enabled |
| USE_SYSTEM_ZLIB | zlib >= 1.2.9 for XML ID checksums |
| USE_SYSTEM_WOFF2 | libwoff2dec, which supplies its own Brotli dependency |
| USE_SYSTEM_PUGIXML | pugixml |
| USE_SYSTEM_TUNING_LIBRARY | tuning-library |
| USE_SYSTEM_JSON | nlohmann_json |
| USE_SYSTEM_MIDIFILE | midifile |
| USE_SYSTEM_MINIZ_CPP | miniz-cpp, including its miniz dependency |

For locale-independent number parsing, use a pugixml build with
`PUGIXML_CHARCONV_FLOAT` where the standard library supports it.
Verovio's installed headers use pugixml, nlohmann/json, midifile,
tuning-library and, with Humdrum enabled, humlib. Keep the corresponding
development packages available to consumers when using system copies.

To check the installation, put the installed executable on `PATH`, make
`verovio.pc` visible to pkg-config and make the library visible to the
dynamic loader. Run `sh doc/installed-library-test.sh` to render a score
with both the CLI and an external C++20 program. Set
`PKG_CONFIG_FLAGS=--static` to test a static library.

### Python bindings with an installed Verovio library

By default, the Python wheel builds Verovio from source and bundles its fonts.
To reuse a shared library built with `-DBUILD_AS_LIBRARY=ON`, install the matching version
and make its `verovio.pc` visible to `pkg-config`.
From the repository root, run

```sh
python -m pip wheel . --config-settings=cmake.define.USE_SYSTEM_VEROVIO=ON
```

The resulting wheel requires the shared library and its resources at runtime.
For a custom prefix, set `PKG_CONFIG_PATH` when building and ensure the dynamic loader can find
`libverovio` when importing the module.
For a direct CMake build, set both `-DBUILD_AS_PYTHON=ON` and `-DUSE_SYSTEM_VEROVIO=ON`.

## Libraries

### LibMEI

The code for the attribute classes of Verovio are generated from the MEI schema using a modified version of LibMEI available [here](https://github.com/rism-digital/libmei). The code generated is included in the Verovio repository and the LibMEI repository does not need to be cloned for building Verovio.

### Embedded libraries

The following libraries are embedded in Verovio:

| library | purpose |
| ------- | ------- |
| [brotli](https://github.com/google/brotli) | compression library |
| [harfbuzz](https://github.com/harfbuzz/harfbuzz) | text shaping engine |
| [humlib](https://github.com/craigsapp/humlib) | Humdrum file import/export |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON parsing and serialization |
| [MidiFile](https://github.com/craigsapp/midifile) | Standard MIDI file export |
| [pugixml](https://pugixml.org/) | XML data parser |
| [MINIZ-CPP](https://github.com/kkzi/miniz-cpp) | ZIP files reading/writing |
| [tuning-library](https://github.com/surge-synthesizer/tuning-library) | Surge Synth Team Tuning Library |

## Contributing

See the [Reference book](https://book.verovio.org/contributing/guidelines.html)
