#!/bin/sh
# Run against the installed CLI and verovio.pc in a fresh directory.
set -eu

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

cat > score.mei <<'MEI'
<mei xmlns="http://www.music-encoding.org/ns/mei" meiversion="5.1">
  <meiHead><fileDesc><titleStmt><title>Install test</title></titleStmt>
    <pubStmt/></fileDesc></meiHead>
  <music><body><mdiv><score>
    <scoreDef meter.count="4" meter.unit="4">
      <staffGrp><staffDef n="1" lines="5" clef.shape="G" clef.line="2"/></staffGrp>
    </scoreDef>
    <section><measure n="1"><staff n="1"><layer n="1">
      <note xml:id="test-note" pname="c" oct="4" dur="4"/>
    </layer></staff></measure></section>
  </score></mdiv></body></music>
</mei>
MEI

cat > consumer.cpp <<'CPP'
#include <toolkit.h>
#include <iostream>

int main()
{
    vrv::Toolkit toolkit;
    if (!toolkit.LoadFile("score.mei")) return 1;
    std::cout << toolkit.RenderToSVG();
}
CPP

# Deliberately use only the published compiler and linker flags.
flags=$(pkg-config ${PKG_CONFIG_FLAGS:-} --cflags --libs verovio)
${CXX:-c++} -std=c++20 consumer.cpp -o consumer $flags
./consumer > consumer.svg
verovio -o cli.svg score.mei
for file in cli.svg consumer.svg; do
    grep -q '<svg' "$file"
    grep -q 'id="test-note"' "$file"
done
