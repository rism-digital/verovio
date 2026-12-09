import argparse
import difflib
import filecmp
import json
import os
from pathlib import Path
from urllib.parse import quote

import lxml.etree as etree
import PIL.Image as Image
import PIL.ImageChops as ImageChops
import PIL.ImageOps as ImageOps
import py_midicsv as pm
from diffimg import diff as pngdiff
from jsondiff import similarity as jsondiff
from xmldiff.main import diff_trees as xmldiff

ns = {'svg': 'http://www.w3.org/2000/svg'}

linkToTestSuiteCat = 'https://www.verovio.org/test-suite.xhtml?cat='
linkToTestInEditor = 'https://editor.verovio.org/?file='
testSuiteRepo = 'rism-digital/verovio-test-suite'
w3cMusicXmlRepo = 'w3c-cg/musicxmlTestSuite'


def start_webpage():
    html = etree.Element('html')
    head = etree.Element('head')
    html.append(head)
    title = etree.SubElement(head, 'title')
    title.text = 'Verovio test suite for Pull Request'

    etree.SubElement(head, 'link', attrib={
                     'rel': 'stylesheet', 'href': 'https://www.verovio.org/css/bootstrap/css/bootstrap.min.css', 'type': 'text/css'})
    etree.SubElement(head, 'link', attrib={
                     'rel': 'stylesheet', 'href': 'https://www.verovio.org/css/bootstrap/css/bootstrap-theme.min.css', 'type': 'text/css'})
    etree.SubElement(head, 'link', attrib={
                     'rel': 'stylesheet', 'href': 'https://www.verovio.org/css/verovio.css', 'type': ' text/css'})

    etree.SubElement(head, 'script', attrib={
                     'src': 'https://www.verovio.org/javascript/jquery.min.js', 'type': 'text/javascript'})
    etree.SubElement(head, 'script', attrib={
                     'src': 'https://www.verovio.org/javascript/bootstrap.min.js', 'type': 'text/javascript'})

    body = etree.Element('body')

    html.append(body)
    return html, body


def end_webpage(html, body, htmlOutFile):
    js = """
    $(document).ready(function(){
        $(".nav-tabs a").click(function(e){
            e.preventDefault();
            $(this).tab('show');
        });
        $("a.before-after").click(function(e){
            e.preventDefault();
            $(this).parent().next('.img-before-after').toggle();
        });
    });
    """
    script = etree.SubElement(body, 'script', attrib={
                              'type': 'text/javascript'})
    script.text = js

    docType = '<!DOCTYPE html>'
    tree = etree.ElementTree(html)
    tree.write(htmlFileOut, xml_declaration=False,
               doctype=docType, method='html', pretty_print=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description='Examine differences in renderings of MEI scores')
    parser.add_argument('input_dir1')
    parser.add_argument('input_dir2')
    parser.add_argument('output_dir')
    parser.add_argument('--test-suite-dir', type=Path, help='Test suite checkout for links to the input files')
    parser.add_argument('--w3c-musicxml-dir', type=Path, help='W3C MusicXML test suite checkout for input links')
    parser.add_argument('-t', '--threshold', required=False, type=float,
                        default=0.001, help='Threshold for visual difference in percent')
    args = parser.parse_args()

    html, body = start_webpage()
    div = etree.Element('div', attrib={'class': 'container'})
    body.append(div)
    text1 = etree.SubElement(div, 'h3')
    text2 = etree.SubElement(div, 'p')
    ulTablist = etree.SubElement(
        div, 'ul', attrib={'class': 'nav nav-pills', 'role': 'tablist'})
    divTabcontent = etree.SubElement(
        div, 'div', attrib={'class': 'tab-content'})

    totalChanges = 0
    categoryChanges = 0
    log = []
    log_midi = []

    path_in1 = args.input_dir1
    path_in2 = args.input_dir2
    path_out = args.output_dir
    for category in sorted(Path(path_in1).iterdir()):
        item1 = category.name
        if item1.startswith('.') or not category.is_dir():
            continue
        # create the output directory if necessary
        if not(os.path.isdir(os.path.join(path_out, item1))):
            os.mkdir(os.path.join(path_out, item1))

        repo, suite_dir = (w3cMusicXmlRepo, args.w3c_musicxml_dir) if item1 == 'xmlFiles' else (
            testSuiteRepo, args.test_suite_dir)
        source_names = {}
        if suite_dir and (suite_dir / item1).is_dir():
            source_names = {source.stem: source.name for source in sorted((suite_dir / item1).iterdir())
                            if source.is_file() and not source.name.startswith('.')}
        category_link = linkToTestSuiteCat + quote(item1)
        if item1.startswith('_') or repo == w3cMusicXmlRepo:
            category_link = f'https://github.com/{repo}/tree/main/{quote(item1)}'

        divTab = etree.SubElement(divTabcontent, 'div', attrib={
                                  'id': item1, 'class': 'tab-pane', 'role': 'tabpanel'})
        etree.SubElement(divTab, 'hr')
        h4 = etree.SubElement(divTab, 'h4')
        a = etree.SubElement(
            h4, 'a', attrib={'href': category_link, 'target': '_blank'})
        a.text = 'Open the test suite for this category'
        table = etree.SubElement(divTab, 'table', attrib={
                                 'class': 'table table-bordered'})

        nbChanges = 0

        dir2 = sorted(os.listdir(os.path.join(path_in1, item1)))
        for item2 in dir2:
            # skip directories
            if not(os.path.isfile(os.path.join(path_in1, item1, item2))):
                continue
            # skip hidden files and not SVG files
            if item2.startswith('.') or not(item2.endswith('.svg')):
                continue

            svgFile1 = os.path.join(path_in1, item1, item2)
            svgFile2 = os.path.join(path_in2, item1, item2)
            if not os.path.isfile(svgFile2):
                parser.error(f'Missing baseline for {item1}/{item2}. Regenerate the reference output with the current test suite.')

            # filenames (input SVG and output PNG)
            name, ext = os.path.splitext(item2)
            pngFile1 = os.path.join(path_in1, item1, name + '.png')
            pngFile2 = os.path.join(path_in2, item1, name + '.png')
            jsonFile1 = os.path.join(path_in1, item1, name + '.json')
            jsonFile2 = os.path.join(path_in2, item1, name + '.json')
            midiFile1 = os.path.join(path_in1, item1, name + '.mid')
            midiFile2 = os.path.join(path_in2, item1, name + '.mid')
            pngFileOut = os.path.join(path_out, item1, name + '.png')
            pngFile1Out = os.path.join(path_out, item1, name + '.after.png')
            pngFile2Out = os.path.join(path_out, item1, name + '.before.png')
            print(f'Comparing {name}')

            timeMap1 = json.load(open(jsonFile1, 'r'))
            timeMap2 = json.load(open(jsonFile2, 'r'))
            if jsondiff(timeMap1, timeMap2) != 1:
                print(f'::warning title=changes in time map detected::{name} produced a different time map')

            if not filecmp.cmp(midiFile1, midiFile2, shallow=False):
                print(f'::warning title=changes in MIDI detected::{name} produced a different MIDI file')
                csv1 = pm.midi_to_csv(midiFile1)
                csv2 = pm.midi_to_csv(midiFile2)
                diff = difflib.unified_diff(csv1, csv2, fromfile=midiFile1, tofile=midiFile2, n=0)
                diff_str = ''.join(diff)
                log_midi.append(f'****** {item1}:\n{diff_str}')

            diffValue = pngdiff(pngFile1, pngFile2, delete_diff_file=True)
            if (diffValue > (args.threshold / 100.0)):
                print(f'::warning title=changes in rendering detected::{name} produced a different rendering')
                row = etree.SubElement(table, 'tr')
                col = etree.SubElement(row, 'td')
                p = etree.SubElement(col, 'p')
                p.text = name + ' (diff:' + str(diffValue) + ') - '
                source_name = source_names.get(name)
                if suite_dir is None and repo == testSuiteRepo and item1 not in (
                    '_midi', '_musicxml'
                ):
                    source_name = name + '.mei'
                if source_name:
                    source_path = quote(f'{item1}/{source_name}')
                    source_url = f'https://raw.githubusercontent.com/{repo}/main/{source_path}'
                    if source_name.endswith('.mxl'):
                        a = etree.SubElement(p, 'a', attrib={'href': source_url, 'target': '_blank'})
                        a.text = 'Download this MusicXML test'
                    else:
                        a = etree.SubElement(p, 'a', attrib={'href': linkToTestInEditor + source_url, 'target': '_blank'})
                        a.text = 'Open this test in the Verovio Editor'
                etree.SubElement(col, 'img', attrib={
                                 'src': item1 + '/' + name + '.png', 'class': 'img-responsive'})
                # link to show before - after
                p = etree.SubElement(col, 'p')
                a = etree.SubElement(
                    p, 'a', attrib={'href': '#', 'class': 'before-after'})
                a.text = 'Show before / after'
                divBeforeAfter = etree.SubElement(
                    col, 'div', attrib={'class': 'img-before-after', 'style': 'display: none'})
                etree.SubElement(divBeforeAfter, 'img', attrib={
                                 'src': item1 + '/' + name + '.before.png', 'class': 'img-responsive'})
                etree.SubElement(divBeforeAfter, 'img', attrib={
                                 'src': item1 + '/' + name + '.after.png', 'class': 'img-responsive'})

                nbChanges += 1

                im1 = Image.open(pngFile1)
                im1.save(pngFile1Out)
                im2 = Image.open(pngFile2)
                im2.save(pngFile2Out)
                difference = ImageChops.difference(im1, im2)

                diffIm1 = ImageOps.fit(im2, difference.size)
                R, G, B, A = difference.split()
                mask = Image.new('L', diffIm1.size, 255)
                diffIm2 = Image.merge('RGBA', (mask, G, B, A))
                diffIm2.paste(diffIm1, (0, 0), diffIm1)
                diffIm2.save(pngFileOut)

            tree1 = etree.parse(svgFile1)
            root1 = tree1.getroot()

            tree2 = etree.parse(svgFile2)
            root2 = tree2.getroot()

            # remove all attributes
            for node in root1.xpath('//*[@*]'):
                node.attrib.clear()

            for e in root1.findall('./svg:desc', namespaces=ns):
                root1.remove(e)

            # remove //svg/desc (version will be different)
            for node in root2.xpath('//*[@*]'):
                node.attrib.clear()

            for e in root2.findall('./svg:desc', namespaces=ns):
                root2.remove(e)

            # unused for now
            diff = xmldiff(root1, root2)
            if (len(diff) > 0):
                print(f'Node diff: {len(diff)}')

        if (nbChanges > 0):
            li = etree.SubElement(ulTablist, 'li', attrib={
                                  'role': 'presentation'})
            link = etree.SubElement(li, 'a', attrib={
                                    'data-toggle': 'tab', 'role': 'tab', 'aria-controls': item1, 'href': '#' + item1})
            link.text = item1.capitalize() + ' '
            span = etree.SubElement(link, 'span', attrib={'class': 'badge'})
            span.text = str(nbChanges)

            log.append("****** {}: {} ******".format(item1, nbChanges))
            categoryChanges += 1
            totalChanges += nbChanges

    text1.text = 'Test suite visual regression test for PR'
    text2.text = '{} change(s) detected in {} test category(ies)'.format(
        totalChanges, categoryChanges)

    htmlFileOut = os.path.join(path_out, 'index.html')
    end_webpage(html, body, htmlFileOut)

    if (totalChanges > 0):
        logFileOut = os.path.join(path_out, 'log.md')
        with open(logFileOut, 'w') as f:
            f.write("\n%s\n" % text2.text)
            for item in log:
                f.write("%s\n" % item)

    if log_midi:
        logMidiFileOut = os.path.join(path_out, 'log_midi.md')
        with open(logMidiFileOut, 'w') as f:
            for item in log_midi:
                f.write("%s\n" % item)
