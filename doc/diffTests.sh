#!/bin/bash

# Pass true to rebuild the develop reference and refresh its cached results.
set -e
docdir=$(cd -- "$(dirname -- "$0")" && pwd)

# The path to the directory of the verovio-test-suite repository
testdir="${VEROVIO_TEST_SUITE_DIR:-/Users/laurent/Documents/verovio/gh-pages/_tests}"
# The path to the separate W3C MusicXML test suite checkout
testmusicxmldir="${VEROVIO_W3C_MUSICXML_DIR:-/Users/laurent/Documents/verovio/gh-pages/musicxmlTestSuite}"
testdir=$(cd -- "$testdir" && pwd)
testmusicxmldir=$(cd -- "$testmusicxmldir" && pwd)
# The path to the directory for the output of the develop (reference) branch
indir1="/Users/laurent/tmp/test-output-dev"
# The path to the directory for the output of the branch with the changes (PR)
indir2="/Users/laurent/tmp/test-output-pr"
# The path to the directory where the diff results will be written
outdir="/Users/laurent/tmp/test-output-diff"
# The path to the directory containing the develop branch - used only for rebuilding
devdir="/Users/laurent/projects/verovio_lpugin"
# The path to the file containing the shortlist - file can be empty but must be there
shortlist="/Users/laurent/tmp/shortlist.txt"

# The version of python we want to use (we can be more specific here, e.g., python3.8)
PYTHON=${PYTHON:-python3}
build_dev=${1:-}

mkdir -p "$indir1" "$indir2" "$outdir"

# Reuse the cached baseline unless the reference is being rebuilt.
read -p "Clear the generated files for this run? [y/N] " -n 1 -r || true
echo    # move to a new line
if [[ $REPLY == [yY] ]]
then
    echo "Emptying directories ..."
    if [ -n "$build_dev" ]; then
        rm -f "$indir1"/*/*.{png,svg,json,mid}
    fi
    rm -f "$indir2"/*/*.{png,svg,json,mid}
    rm -f "$outdir"/*/*.png "$outdir/index.html"
fi

# Check if we need to rebuild the develop (reference) branch and tests
if [ -n "$build_dev" ]; then
    cd "$devdir"
    git pull
    cd bindings/python
    cmake ../../cmake  -DBUILD_AS_PYTHON=ON -DNO_HUMDRUM_SUPPORT=ON -DVRV_DYNAMIC_CAST=ON
    make -j8

    base_resources=${VEROVIO_RESOURCE_PATH:-$devdir/data}
    VEROVIO_RESOURCE_PATH="$base_resources" "$PYTHON" "$docdir/test-suite.py" "$testdir" "$indir1"
    VEROVIO_RESOURCE_PATH="$base_resources" "$PYTHON" "$docdir/test-suite.py" "$testmusicxmldir" "$indir1"
fi

cd "$docdir/../bindings/python"
cmake ../../cmake -DBUILD_AS_PYTHON=ON -DNO_HUMDRUM_SUPPORT=ON -DVRV_DYNAMIC_CAST=ON
make -j8

"$PYTHON" "$docdir/test-suite.py" "$testdir" "$indir2" --shortlist "$shortlist"
"$PYTHON" "$docdir/test-suite.py" "$testmusicxmldir" "$indir2"

"$PYTHON" "$docdir/test-suite-diff.py" "$indir2" "$indir1" "$outdir" \
    --test-suite-dir "$testdir" --w3c-musicxml-dir "$testmusicxmldir"

"$PYTHON" "$docdir/test-suite-roundtrip.py" "$testdir" "$outdir" --shortlist "$shortlist"

open "$outdir/index.html"
