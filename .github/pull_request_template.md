## What changed

<!-- Summarize the change and link the issue if there is one. -->

## Affected stage

- [ ] Verovio rendering (SVG, MIDI, timemap, etc.)
- [ ] MusicXML import
- [ ] Other (specify)

<!-- Classify by the stage that changes. Verovio rendering changes output from correctly encoded MEI. MusicXML import changes the MEI produced from MusicXML. Show separate evidence if both stages change. -->

## Minimal example

<!-- Attach the smallest complete input for each behavior shown, ideally one or two measures. Use MEI for a rendering change and the original MusicXML
for an import change. Format MEI with Verovio's MEI output using --output-indent 3
--remove-ids. Keep the original if formatting changes the reproduction. -->

## Before and after

<!-- Use the same input and options on the base revision and this PR. For Verovio rendering, attach the affected output, such as SVG or images, MIDI or a MIDI event excerpt, or timemap JSON.
For MusicXML import, attach both MEI outputs. An image is optional. If import fails on one revision, include the error and exit status for that revision.
For other changes, show the relevant result. A behavior-preserving change can show matching outputs, and a documentation
change can use a before-and-after excerpt. Point to the exact page, measure, or event when applicable. -->

- **Before**
- **After**

## Verification and test suite

<!-- Include the base and PR revisions, commands or steps, options, and checks you ran.
When possible, add the minimal input to https://github.com/rism-digital/verovio-test-suite and link the fixture or companion PR.
Use the appropriate MEI element directory for engraving cases, _midi/ for MIDI, _musicxml/ for MusicXML import,
and _musicxml-export/ for MusicXML export. -->

## CLA

If you are a first-time contributor, make sure to fill and send the [CLA](https://rism.digital/resources/verovio-cla.pdf). Thank you for your contribution!
