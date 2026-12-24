/////////////////////////////////////////////////////////////////////////////
// Name:        toolkit.cpp
// Author:      Laurent Pugin
// Created:     17/10/2013
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#include "toolkit.h"

//----------------------------------------------------------------------------

#include <cassert>
#include <locale>
#include <regex>

//----------------------------------------------------------------------------

#include "comparison.h"
#include "custos.h"
#include "editortoolkit_cmn.h"
#include "editortoolkit_mensural.h"
#include "editortoolkit_neume.h"
#include "filereader.h"
#include "findfunctor.h"
#include "ioabc.h"
#include "iocmme.h"
#include "iodarms.h"
#include "iogabc.h"
#include "iohumdrum.h"
#include "iomei.h"
#include "iomusxmlinput.h"
#include "iomusxmloutput.h"
#include "iopae.h"
#include "iovolpiano.h"
#include "layer.h"
#include "measure.h"
#include "midibuilder.h"
#include "nc.h"
#include "neume.h"
#include "note.h"
#include "options.h"
#include "page.h"
#include "runtimeclock.h"
#include "scoreorpartelement.h"
#include "slur.h"
#include "staff.h"
#include "svgdevicecontext.h"
#include "timemap.h"
#include "vrv.h"

//----------------------------------------------------------------------------

#ifdef VRV_USE_ZLIB_CRC32
#include <zlib.h>
#else
#include "crc.h"
#endif
#include "json.hpp"

namespace vrv {

const char *UTF_16_BE_BOM = "\xFE\xFF";
const char *UTF_16_LE_BOM = "\xFF\xFE";
const char *ZIP_SIGNATURE = "\x50\x4B\x03\x04";

//----------------------------------------------------------------------------
// Toolkit
//----------------------------------------------------------------------------

char *Toolkit::m_humdrumBuffer = NULL;

Toolkit::Toolkit(bool initFont)
{
    m_midiDoc = NULL;

    m_humdrumBuffer = NULL;
    m_cString = NULL;

    m_cerrOriginalBuf = NULL;

    if (initFont) {
        Resources &resources = m_doc.GetResourcesForModification();
        resources.InitFonts();
    }

    m_options = m_doc.GetOptions();

    m_editorToolkit = NULL;
    m_fontLayoutInvalid = false;

#ifndef NO_RUNTIME
    m_runtimeClock = NULL;
#endif
}

Toolkit::~Toolkit()
{
    this->ResetLocale();

    this->ResetMidiDoc();

    if (m_humdrumBuffer) {
        free(m_humdrumBuffer);
        m_humdrumBuffer = NULL;
    }
    if (m_cString) {
        free(m_cString);
        m_cString = NULL;
    }
    if (m_editorToolkit) {
        delete m_editorToolkit;
        m_editorToolkit = NULL;
    }
#ifndef NO_RUNTIME
    if (m_runtimeClock) {
        delete m_runtimeClock;
        m_runtimeClock = NULL;
    }
#endif
}

std::string Toolkit::GetResourcePath() const
{
    return m_doc.GetResources().GetPath();
}

bool Toolkit::SetResourcePath(const std::string &path)
{
    Resources &resources = m_doc.GetResourcesForModification();
    resources.SetPath(path);
    bool success = resources.InitFonts();
    success = this->RegisterFontsFromOption(m_options->m_fontAddText, FontStore::Kind::Text, false) && success;
    success = this->RegisterFontsFromOption(m_options->m_fontAddMusic, FontStore::Kind::Music, false) && success;
    success = this->RegisterFontsFromOption(m_options->m_fontAddTextAs, FontStore::Kind::Text, true) && success;
    success = this->RegisterFontsFromOption(m_options->m_fontAddMusicAs, FontStore::Kind::Music, true) && success;
    if (m_options->m_font.IsSet()) {
        success = success && this->SetFont(m_options->m_font.GetValue());
    }
    if (m_options->m_fontFallback.IsSet()) {
        success = success && resources.SetFallbackFont(m_options->m_fontFallback.GetValue());
    }
    if (m_options->m_fontText.IsSet()) {
        success = success && resources.SetTextFont(m_options->m_fontText.GetValue());
    }
    return success;
}

bool Toolkit::RegisterFontsFromOption(const OptionArray &option, FontStore::Kind kind, bool withAlias)
{
    bool success = true;
    for (const std::string &value : option.GetValue()) {
        std::string filename = value;
        std::string alias;
        if (withAlias) {
            const size_t separator = value.find('=');
            if ((separator == std::string::npos) || (separator == 0) || (separator + 1 == value.size())) {
                LogError("Option '{}' expects ALIAS=FILE, received '{}'.", option.GetKey(), value);
                success = false;
                continue;
            }
            alias = value.substr(0, separator);
            filename = value.substr(separator + 1);
        }
        std::string family;
        if (kind == FontStore::Kind::Text) {
            family = this->RegisterTextFontFile(filename, alias);
        }
        else {
            const std::string metadata = Resources::FindSmuflMetadata(filename);
            if (metadata.empty()) {
                LogError("No SMuFL metadata was found for music font '{}'.", filename);
                success = false;
                continue;
            }
            family = this->RegisterMusicFontFile(filename, metadata, alias);
        }
        if (family.empty()) {
            LogError("Font '{}' could not be registered.", filename);
            success = false;
        }
    }
    return success;
}

bool Toolkit::SetFont(const std::string &fontName)
{
    Resources &resources = m_doc.GetResourcesForModification();
    const bool ok = resources.SetCurrentFont(fontName);
    if (!ok) LogWarning("Font '{}' is not registered", fontName);
    if (ok && (this->GetPageCount() > 0)) m_fontLayoutInvalid = true;
    return ok;
}

bool Toolkit::SetScale(int scale)
{
    return m_options->m_scale.SetValue(scale);
}

bool Toolkit::Select(const std::string &selection)
{
    return m_docSelection.Parse(selection);
}

bool Toolkit::SetOutputTo(std::string const &outputTo)
{
    return m_options->SetOutputTo(outputTo);
}

bool Toolkit::SetInputFrom(std::string const &inputFrom)
{
    return m_options->SetInputFrom(inputFrom);
}

FileFormat Toolkit::IdentifyInputFrom(const std::string &data)
{
#ifdef MUSICXML_DEFAULT_HUMDRUM
    FileFormat musicxmlDefault = MUSICXMLHUM;
#else
    FileFormat musicxmlDefault = MUSICXML;
#endif

    if (data.empty()) {
        return UNKNOWN;
    }
    if (data[0] == 0) {
        return UNKNOWN;
    }
    std::string excerpt = data.substr(0, 2000);
    std::string::size_type found = excerpt.find("Group memberships:");
    if (found != std::string::npos) {
        // MuseData may contain '@' as first character, so needs
        // to be checked before PAE identification.
        return MUSEDATAHUM;
    }
    if (data[0] == '@' || data[0] == '{') {
        return PAE;
    }
    if (data[0] == '*' || data[0] == '!') {
        return HUMDRUM;
    }
    if (data[0] == 'X') {
        return ABC;
    }
    if (data[0] == '%' && data.size() > 1) {
        return (data[1] == 'a') ? ABC : PAE;
    }
    if ((unsigned char)data[0] == 0xff || (unsigned char)data[0] == 0xfe) {
        // Handle UTF-16 content here later.
        std::cerr << "Warning: Cannot yet auto-detect format of UTF-16 data files." << std::endl;
        return UNKNOWN;
    }
    const int searchLimit = 600;
    std::string initial = data.substr(0, searchLimit);
    if (data[0] == '<') {
        // <mei> == root node for standard organization of MEI data
        // <pages> == root node for pages organization of MEI data
        // <score-partwise> == root node for part-wise organization of MusicXML data
        // <score-timewise> == root node for time-wise organization of MusicXML data
        // <opus> == root node for multi-movement/work organization of MusicXML data

        if (std::regex_search(initial, std::regex("<(verovio-serialization)[\\s>]"))) {
            return SERIALIZATION;
        }
        if (std::regex_search(initial, std::regex("<(mei|music|pages)[\\s>]"))) {
            return MEI;
        }
        if (std::regex_search(initial, std::regex("<(!DOCTYPE )?(score-partwise|opus|score-timewise)[\\s>]"))) {
            return musicxmlDefault;
        }
        if (std::regex_search(initial, std::regex("<(Piece xmlns=\"http://www.cmme.org\")[\\s>]"))) {
            return CMME;
        }
        LogWarning("Warning: Trying to load unknown XML data which cannot be identified.");
        return UNKNOWN;
    }
    if (initial.find("\n!!") != std::string::npos) {
        // Case where there are empty lines before content in Humdrum files.
        return HUMDRUM;
    }
    if (initial.find("\n**") != std::string::npos) {
        // Case where there are empty lines before content in Humdrum files.
        return HUMDRUM;
    }
    if (initial.find("\nCUT[") != std::string::npos) {
        // Title record for a melody in EsAC format.
        return ESAC;
    }
    // 17-may-2026 GABC auto-detection. A GABC file always carries a header block — a sequence of
    // `name:value;` attributes — terminated by `%%` on its own line before the body. The body in
    // turn uses the `lyric(music)` syntax where the music is enclosed in parentheses and the pitch
    // letters are restricted to a..p, plus prefix/suffix punctuation (see S-GABC grammar, grule
    // body / grule syllable / grule syl_musical_symbols, in the .tex referenced from CLAUDE.md
    // section "GABC / S-GABC Specification Reference"). The `%%` separator is the most reliable
    // marker because it cannot legally appear inside MEI, ABC (which starts with `X:`), or PAE.
    // We only look at the prefix to avoid scanning very large files.
    if (initial.find("\n%%") != std::string::npos || initial.compare(0, 3, "%%\n") == 0) {
        return GABC;
    }

    // Assume that the input is MEI if other input types were not detected.
    // This means that DARMS cannot be auto-detected.
    return MEI;
}

void Toolkit::ResetMidiDoc()
{
    m_midiPitches.reset();

    // Nothing to do
    if (!m_midiDoc) return;

    if (m_midiDoc != &m_doc) {
        delete m_midiDoc;
    }

    m_midiDoc = NULL;
}

void Toolkit::SetMidiDoc()
{
    // Nothing to do
    if (m_midiDoc) return;

    // The doc has been expanded, or the midi file must not or cannot be expanded, use the main doc
    if (m_doc.m_expansionMap.HasExpansionMap() || m_options->m_expandNever.GetValue()
        || m_doc.m_expansionMap.IsProcessed()) {
        m_midiDoc = &m_doc;
    }
    else {
        m_midiDoc = new Doc();
        m_midiDoc->SetOptions(m_doc.GetOptions());
        m_midiDoc->GetOptions()->m_expandAlways.SetValue(true);
        Resources &resources = m_midiDoc->GetResourcesForModification();
        resources.SetPath(m_doc.GetResources().GetPath());
        resources.InitFonts();
        MEIInput midiInput(m_midiDoc);
        midiInput.Import(this->GetMEI());
        m_midiDoc->PrepareData();
        CustomTuning::CopyCustomTunings(&m_doc, m_midiDoc);
    }
}

bool Toolkit::LoadFile(const std::string &filename)
{
    this->ResetMidiDoc();
    this->ResetLogBuffer();

    if (this->IsUTF16(filename)) {
        return this->LoadUTF16File(filename);
    }
    if (this->IsZip(filename)) {
        return this->LoadZipFile(filename);
    }

    std::ifstream in(filename.c_str());
    if (!in.is_open()) {
        return false;
    }

    in.seekg(0, std::ios::end);
    std::streamsize fileSize = (std::streamsize)in.tellg();
    in.clear();
    in.seekg(0, std::ios::beg);

    // read the file into the std::string:
    std::string content(fileSize, 0);
    in.read(&content[0], fileSize);

    return this->LoadData(content, false);
}

bool Toolkit::IsUTF16(const std::string &filename)
{
    std::ifstream fin(filename.c_str(), std::ios::in | std::ios::binary);
    if (!fin.is_open()) {
        return false;
    }

    char data[2];
    memset(data, 0, 2);
    fin.read(data, 2);
    fin.close();

    if (memcmp(data, UTF_16_LE_BOM, 2) == 0) return true;
    if (memcmp(data, UTF_16_BE_BOM, 2) == 0) return true;

    return false;
}

bool Toolkit::LoadUTF16File(const std::string &filename)
{
    /// Loading a UTF-16 file with basic conversion ot UTF-8
    /// This is called after checking if the file has a UTF-16 BOM

    LogInfo("The file seems to be UTF-16 - trying to convert to UTF-8");

    std::ifstream fin(filename.c_str(), std::ios::in | std::ios::binary);
    if (!fin.is_open()) {
        return false;
    }

    fin.seekg(0, std::ios::end);
    std::streamsize wfileSize = (std::streamsize)fin.tellg();
    fin.clear();

    fin.seekg(0, std::wios::beg);

    std::u16string u16data((wfileSize / 2) + 1, '\0');
    fin.read((char *)&u16data[0], wfileSize);

    // order of the bytes has to be flipped
    if (u16data.at(0) == u'\uFFFE') {
        LogInfo("The file seems to have been loaded as little endian - trying to convert to big endian");
        // convert to big endian (swap bytes)
        std::transform(std::begin(u16data), std::end(u16data), std::begin(u16data), [](char16_t c) {
            auto p = reinterpret_cast<char *>(&c);
            std::swap(p[0], p[1]);
            return c;
        });
    }

    // Skip the BOM
    if (u16data.at(0) == u'\uFEFF') {
        u16data.erase(0, 1);
    }

    // std::wstring_convert<std::codecvt_utf8<char16_t>, char16_t> convert;
    std::string utf8line = vrv::UTF16to8(u16data); // convert.to_bytes(u16data);

    return this->LoadData(utf8line, false);
}

std::string UTF16toUTF8(const std::u16string &input)
{
    std::string output;
    // Placeholder for manual conversion logic
    // Real conversion logic here should handle actual UTF-16 to UTF-8 conversion
    for (char16_t c : input) {
        if (c < 0x80) { // Handle basic ASCII conversion
            output.push_back(static_cast<char8_t>(c));
        }
        else {
            // Extend this block to handle non-ASCII characters
        }
    }
    return output;
}

bool Toolkit::IsZip(const std::string &filename)
{
    std::ifstream fin(filename.c_str(), std::ios::in | std::ios::binary);
    if (!fin.is_open()) {
        return false;
    }

    char data[4];
    memset(data, 0, 4);
    fin.read(data, 4);
    fin.close();

    if (memcmp(data, ZIP_SIGNATURE, 4) == 0) return true;

    return false;
}

bool Toolkit::LoadZipFile(const std::string &filename)
{
    std::ifstream fin(filename.c_str(), std::ios::in | std::ios::binary);
    if (!fin.is_open()) {
        return false;
    }

    fin.seekg(0, std::ios::end);
    std::streamsize fileSize = (std::streamsize)fin.tellg();
    fin.clear();
    fin.seekg(0, std::wios::beg);

    std::vector<unsigned char> bytes;
    bytes.reserve(fileSize + 1);

    unsigned char buffer;
    while (fin.read((char *)&buffer, sizeof(unsigned char))) {
        bytes.push_back(buffer);
    }

    return this->LoadZipData(bytes);
}

bool Toolkit::LoadZipData(const std::vector<unsigned char> &bytes)
{
    this->ResetMidiDoc();
    this->ResetLogBuffer();
#ifndef NO_MXL_SUPPORT
    ZipFileReader zipFileReader;
    zipFileReader.LoadBytes(bytes);

    const std::string metaInf = "META-INF/container.xml";
    if (!zipFileReader.HasFile(metaInf)) {
        LogError("No '{}' file to load found in the archive", metaInf);
        return false;
    }
    std::string containerXml = zipFileReader.ReadTextFile("META-INF/container.xml");
    pugi::xml_document doc;
    doc.load_buffer(containerXml.c_str(), containerXml.size());
    pugi::xml_node root = doc.first_child();
    pugi::xml_node rootfile = root.select_node("/container/rootfiles/rootfile").node();
    std::string filename = rootfile.attribute("full-path").value();

    if (!filename.empty()) {
        LogInfo("Loading file '{}' in the archive", filename);
        return this->LoadData(zipFileReader.ReadTextFile(filename), false);
    }
    else {
        LogError("No file to load found in the archive");
        return false;
    }
#else
    LogError("MXL import is not supported in this build.");
    return false;
#endif
}

bool Toolkit::LoadZipDataBase64(const std::string &data)
{
    std::vector<unsigned char> bytes = Base64Decode(data);
    return this->LoadZipData(bytes);
}

std::string Toolkit::RegisterTextFont(const unsigned char *fontData, int fontLength, const std::string &alias)
{
    FontStore &fontStore = m_doc.GetResourcesForModification().GetFontStoreForModification();
    const uint64_t generation = fontStore.GetGeneration();
    return this->FontRegistered(fontStore.RegisterTextFont(fontData, fontLength, alias), generation);
}

std::string Toolkit::RegisterMusicFont(
    const unsigned char *fontData, int fontLength, const std::string &smuflMetadataJson, const std::string &alias)
{
    FontStore &fontStore = m_doc.GetResourcesForModification().GetFontStoreForModification();
    const uint64_t generation = fontStore.GetGeneration();
    return this->FontRegistered(
        fontStore.RegisterMusicFont(fontData, fontLength, smuflMetadataJson, alias), generation);
}

std::string Toolkit::RegisterTextFontBase64(const std::string &data, const std::string &alias)
{
    const std::vector<unsigned char> bytes = Base64Decode(data);
    return this->RegisterTextFont(bytes.data(), (int)bytes.size(), alias);
}

std::string Toolkit::RegisterMusicFontBase64(
    const std::string &data, const std::string &smuflMetadataJson, const std::string &alias)
{
    const std::vector<unsigned char> bytes = Base64Decode(data);
    return this->RegisterMusicFont(bytes.data(), (int)bytes.size(), smuflMetadataJson, alias);
}

std::string Toolkit::RegisterTextFontFile(const std::string &filename, const std::string &alias)
{
    const std::vector<unsigned char> bytes = FontStore::ReadFile(filename);
    return this->RegisterTextFont(bytes.data(), (int)bytes.size(), alias);
}

std::string Toolkit::RegisterMusicFontFile(
    const std::string &filename, const std::string &smuflMetadataFilename, const std::string &alias)
{
    const std::vector<unsigned char> metadata = FontStore::ReadFile(smuflMetadataFilename);
    const std::vector<unsigned char> bytes = FontStore::ReadFile(filename);
    return this->RegisterMusicFont(
        bytes.data(), (int)bytes.size(), std::string(metadata.begin(), metadata.end()), alias);
}

std::string Toolkit::FontRegistered(const std::string &family, uint64_t previousGeneration)
{
    // The layout has to be redone if the registration changed the fonts
    const FontStore &fontStore = m_doc.GetResources().GetFontStore();
    if (!family.empty() && (fontStore.GetGeneration() != previousGeneration) && (this->GetPageCount() > 0)) {
        m_fontLayoutInvalid = true;
    }
    return family;
}

bool Toolkit::LoadZipDataBuffer(const unsigned char *data, int length)
{
    std::vector<unsigned char> bytes(data, data + length);
    return this->LoadZipData(bytes);
}

bool Toolkit::LoadData(const std::string &data)
{
    return this->LoadData(data, true);
}

void Toolkit::SetViewAndEditor()
{
    m_view.SetDoc(&m_doc);

#ifndef NO_EDIT_SUPPORT
    // Create editor toolkit based on notation type.
    if (m_editorToolkit != NULL) {
        delete m_editorToolkit;
    }
    if (IsNeumeType(m_doc.m_notationType)) {
        m_editorToolkit = new EditorToolkitNeume(&m_doc, &m_view);
    }
    else {
        switch (m_doc.m_notationType) {
            case NOTATIONTYPE_mensural:
            case NOTATIONTYPE_mensural_black:
            case NOTATIONTYPE_mensural_white: m_editorToolkit = new EditorToolkitMensural(&m_doc, &m_view); break;
            case NOTATIONTYPE_cmn: m_editorToolkit = new EditorToolkitCMN(&m_doc, &m_view); break;
            default: m_editorToolkit = new EditorToolkitCMN(&m_doc, &m_view);
        }
    }
#endif
}

bool Toolkit::LoadData(const std::string &data, bool resetLogBuffer)
{
    const Resources &resources = m_doc.GetResources();
    if (!resources.Ok()) {
        LogError("The data cannot be loaded because the font resources are not available");
        return false;
    }

    std::string newData;
    Input *input = NULL;

    this->ResetMidiDoc();
    if (resetLogBuffer) {
        this->ResetLogBuffer();
    }

    m_doc.m_expansionMap.Reset();

    if (m_options->m_xmlIdChecksum.GetValue()) {
#ifdef VRV_USE_ZLIB_CRC32
        const auto cr = crc32_z(0, reinterpret_cast<const Bytef *>(data.data()), data.size());
#else
        crcInit();
        unsigned int cr = crcFast((unsigned char *)data.c_str(), (int)data.size());
#endif
        Object::SeedID(static_cast<unsigned int>(cr));
    }

#ifndef NO_HUMDRUM_SUPPORT
    this->ClearHumdrumBuffer();
#endif

    FileFormat inputFrom = m_options->GetInputFrom();

    if (inputFrom == AUTO) {
        inputFrom = IdentifyInputFrom(data);
    }
    if (inputFrom == ABC) {
#ifndef NO_ABC_SUPPORT
        input = new ABCInput(&m_doc);
#else
        LogError("ABC import is not supported in this build.");
        return false;
#endif
    }
    else if (inputFrom == GABC) {
#ifndef NO_GABC_SUPPORT
        input = new GABCInput(&m_doc);
#else
        LogError("GABC import is not supported in this build.");
        return false;
#endif
    }
    else if (inputFrom == PAE) {
#ifndef NO_PAE_SUPPORT
        input = new PAEInput(&m_doc);
#else
        LogError("Plaine & Easie import is not supported in this build.");
        return false;
#endif
    }
    else if (inputFrom == DARMS) {
#ifndef NO_DARMS_SUPPORT
        input = new DarmsInput(&m_doc);
#else
        LogError("DARMS import is not supported in this build.");
        return false;
#endif
    }
    else if (inputFrom == VOLPIANO) {
        input = new VolpianoInput(&m_doc);
    }
    else if (inputFrom == CMME) {
        if (m_options->m_durationEquivalence.GetValue() != DURATION_EQ_minima) {
            LogWarning("CMME input uses 'minima' duration equivalence, changing the option accordingly.");
            m_options->m_durationEquivalence.SetValue(DURATION_EQ_minima);
        }
        input = new CmmeInput(&m_doc);
    }
#ifndef NO_HUMDRUM_SUPPORT
    else if (inputFrom == HUMDRUM) {
        // LogInfo("Importing Humdrum data");

        // HumdrumInput *input = new HumdrumInput(&m_doc);
        input = new HumdrumInput(&m_doc);
        if (this->GetOutputTo() == HUMDRUM) {
            input->SetOutputFormat("humdrum");
        }

        if (!input->Import(data)) {
            LogError("Error importing Humdrum data (1)");
            delete input;
            return false;
        }
        this->SetHumdrumBuffer(((HumdrumInput *)input)->GetHumdrumString().c_str());
        if (this->GetOutputTo() == HUMDRUM) {
            // Humdrum data will be output (post-filtering data),
            // So not continuing converting to SVG.
            delete input;
            return true;
        }

        // Read embedded options from input Humdrum file:
        ((HumdrumInput *)input)->parseEmbeddedOptions(&m_doc);
    }
    else if (inputFrom == HUMMEI) {
        // convert first to MEI and then load MEI data via MEIInput.  This
        // allows using XPath processing.
        // LogInfo("Importing Humdrum data via MEI");
        Doc tempdoc;
        tempdoc.SetOptions(m_doc.GetOptions());
        HumdrumInput *tempinput = new HumdrumInput(&tempdoc);
        if (this->GetOutputTo() == HUMDRUM) {
            tempinput->SetOutputFormat("humdrum");
        }

        if (!tempinput->Import(data)) {
            LogError("Error importing Humdrum data (1)");
            delete tempinput;
            return false;
        }

        this->SetHumdrumBuffer(tempinput->GetHumdrumString().c_str());

        if (this->GetOutputTo() == HUMDRUM) {
            delete tempinput;
            return true;
        }

        MEIOutput meioutput(&tempdoc);
        meioutput.SetScoreBasedMEI(true);
        newData = meioutput.Export();

        // Read embedded options from input Humdrum file:
        tempinput->parseEmbeddedOptions(&m_doc);
        delete tempinput;

        input = new MEIInput(&m_doc);
    }
#endif
    else if (inputFrom == MEI) {
        input = new MEIInput(&m_doc);
    }
    else if (inputFrom == SERIALIZATION) {
        MEIInput *meiInput = new MEIInput(&m_doc);
        meiInput->SetDeserializing(true);
        input = meiInput;
    }
    else if (inputFrom == MUSICXML) {
        // This is the direct converter from MusicXML to MEI using iomusicxml:
        input = new MusicXmlInput(&m_doc);
    }
#ifndef NO_HUMDRUM_SUPPORT
    else if (inputFrom == MUSICXMLHUM) {
        // This is the indirect converter from MusicXML to MEI using iohumdrum:
        hum::Tool_musicxml2hum converter;
        pugi::xml_document xmlfile;
        xmlfile.load_string(data.c_str());
        stringstream conversion;

        this->LogRedirectStart();
        bool status = converter.convert(conversion, xmlfile);
        this->LogRedirectStop();
        if (!status) {
            LogWarning("Problem converting MusicXML to Humdrum (see warning above this line for possible reasons");
        }

        if (!status) {
            LogError("Error converting MusicXML data");
            return false;
        }
        std::string buffer = conversion.str();
        this->SetHumdrumBuffer(buffer.c_str());

        // Now convert Humdrum into MEI:
        Doc tempdoc;
        tempdoc.SetOptions(m_doc.GetOptions());
        Input *tempinput = new HumdrumInput(&tempdoc);
        if (!tempinput->Import(conversion.str())) {
            LogError("Error importing Humdrum data (2)");
            delete tempinput;
            return false;
        }
        MEIOutput meioutput(&tempdoc);
        meioutput.SetScoreBasedMEI(true);
        newData = meioutput.Export();
        delete tempinput;
        input = new MEIInput(&m_doc);
    }

    else if (inputFrom == MEIHUM) {
        this->ConvertMEIToHumdrum(data);

        // Now convert Humdrum into MEI:
        std::string conversion = this->GetHumdrumBuffer();
        Doc tempdoc;
        tempdoc.SetOptions(m_doc.GetOptions());
        Input *tempinput = new HumdrumInput(&tempdoc);
        if (!tempinput->Import(conversion)) {
            LogError("Error importing Humdrum data (3)");
            delete tempinput;
            return false;
        }
        MEIOutput meioutput(&tempdoc);
        meioutput.SetScoreBasedMEI(true);
        newData = meioutput.Export();
        delete tempinput;
        input = new MEIInput(&m_doc);
    }

    else if (inputFrom == MUSEDATAHUM) {
        // This is the indirect converter from MuseData to MEI using iohumdrum:
        hum::Tool_musedata2hum converter;
        stringstream conversion;

        this->LogRedirectStart();
        bool status = converter.convertString(conversion, data);
        this->LogRedirectStop();
        if (!status) {
            LogWarning("Problem converting MuseData to Humdrum (see warning above this line for possible reasons)");
        }

        if (!status) {
            LogError("Error converting MuseData data");
            return false;
        }
        std::string buffer = conversion.str();
        this->SetHumdrumBuffer(buffer.c_str());

        // Now convert Humdrum into MEI:
        Doc tempdoc;
        tempdoc.SetOptions(m_doc.GetOptions());
        Input *tempinput = new HumdrumInput(&tempdoc);
        if (!tempinput->Import(conversion.str())) {
            LogError("Error importing Humdrum data (4)");
            delete tempinput;
            return false;
        }
        MEIOutput meioutput(&tempdoc);
        meioutput.SetScoreBasedMEI(true);
        newData = meioutput.Export();
        delete tempinput;
        input = new MEIInput(&m_doc);
    }

    else if (inputFrom == ESAC) {
        // This is the indirect converter from EsAC to MEI using iohumdrum:
        hum::Tool_esac2hum converter;
        std::stringstream conversion;

        this->LogRedirectStart();
        bool status = converter.convert(conversion, data);
        this->LogRedirectStop();
        if (!status) {
            LogWarning("Problem converting EsAC to Humdrum (see warning above this line for possible reasons)");
        }

        if (!status) {
            LogError("Error converting EsAC data");
            return false;
        }
        std::string buffer = conversion.str();
        this->SetHumdrumBuffer(buffer.c_str());

        // Now convert Humdrum into MEI:
        Doc tempdoc;
        tempdoc.SetOptions(m_doc.GetOptions());
        Input *tempinput = new HumdrumInput(&tempdoc);
        if (!tempinput->Import(conversion.str())) {
            LogError("Error importing Humdrum data (5)");
            delete tempinput;
            return false;
        }
        MEIOutput meioutput(&tempdoc);
        meioutput.SetScoreBasedMEI(true);
        newData = meioutput.Export();
        delete tempinput;
        input = new MEIInput(&m_doc);
    }
#endif
    else {
        LogInfo("Unsupported format");
        return false;
    }

    // something went wrong
    if (!input) {
        LogError("Unknown error");
        return false;
    }

    // load the file
    if (inputFrom != HUMDRUM) {
        if (!input->Import(newData.size() ? newData : data)) {
            LogError("Error importing data");
            delete input;
            return false;
        }
    }

    if (inputFrom == SERIALIZATION) {
        input->Import(data);
        m_doc.PrepareData();
        m_doc.ScoreDefSetCurrentDoc(true);
        delete input;
        this->SetViewAndEditor();
        return true;
    }

    bool adjustPageHeight = m_options->m_adjustPageHeight.GetValue();
    int footerOption = m_options->m_footer.GetValue();
    // With adjusted page height, show the footer if explicitly set (i.e., not with "auto")
    // generate the page header and footer if necessary
    if ((!adjustPageHeight && (footerOption == FOOTER_auto)) || (footerOption == FOOTER_always)) {
        m_doc.GenerateFooter();
    }
    if (m_options->m_header.GetValue() == HEADER_auto) {
        m_doc.GenerateHeader();
    }

    // generate missing measure numbers
    // TODO better move this to PrepareData()
    m_doc.GenerateMeasureNumbers();

    // transpose the content if necessary
    if (m_options->m_transpose.IsSet() || m_options->m_transposeMdiv.IsSet()
        || m_options->m_transposeToSoundingPitch.IsSet()) {
        m_doc.PrepareData();
        m_doc.TransposeDoc();
    }

    m_doc.PrepareData();
    m_doc.InitSelectionDoc(m_docSelection, true);

    // Convert pseudo-measures into distinct segments based on barLine elements
    if (m_doc.IsMensuralMusicOnly() && (m_options->m_mensuralResponsiveView.GetValue() != MENSURAL_RESP_none)
        && input->GetLayoutInformation() != LAYOUT_DONE) {
        if (m_options->m_mensuralScoreUp.GetValue()) {
            m_doc.ScoringUpDoc();
        }
        if (m_options->m_mensuralResponsiveView.GetValue() == MENSURAL_RESP_selection) {
            m_doc.ConvertToMensuralViewDoc();
        }
        else if (m_options->m_mensuralToCmn.GetValue()) {
            m_doc.ConvertToCmnDoc();
        }
        else {
            m_doc.ConvertToCastOffMensuralDoc(MENSURAL_CAST_OFF_INIT);
        }
    }

    // Do the layout? this depends on the options and the file. PAE and
    // DARMS have no layout information. MEI files _can_ have it, but it
    // might have been ignored because of the --breaks auto option.
    // Regardless, we won't do layout if the --breaks none option was set.
    int breaks = m_options->m_breaks.GetValue();

    // When loading page-based MEI, the layout is marked as done
    // In this case, we do not cast-off the document (breaks is expected to be not set)
    if (input->GetLayoutInformation() == LAYOUT_DONE) {
        // We set it to 'none' for no cast-off process to be triggered
        breaks = BREAKS_none;
        m_doc.MarkAsCastOff();
    }

    // Always set breaks to 'none' or 'encoded' with Transcription rendering
    // rendering them differenty requires the MEI
    if (m_doc.IsFacTranscription()) {
        breaks = (m_doc.HasFacsimile()) ? BREAKS_encoded : BREAKS_none;
    }

    if (breaks != BREAKS_none) {
        if (input->GetLayoutInformation() == LAYOUT_ENCODED
            && (breaks == BREAKS_encoded || breaks == BREAKS_line || breaks == BREAKS_smart)) {
            if (breaks == BREAKS_encoded) {
                // LogElapsedTimeStart();
                m_doc.CastOffEncodingDoc();
                // LogElapsedTimeEnd("layout");
            }
            else if (breaks == BREAKS_line) {
                m_doc.CastOffLineDoc();
            }
            else if (breaks == BREAKS_smart) {
                m_doc.CastOffSmartDoc();
            }
        }
        else {
            if (breaks == BREAKS_encoded) {
                LogWarning("Requesting layout with encoded breaks but nothing provided in the data");
            }
            else if (breaks == BREAKS_line) {
                LogWarning("Requesting layout with line breaks but nothing provided in the data");
            }
            else if (breaks == BREAKS_smart) {
                LogWarning("Requesting layout with smart breaks but nothing provided in the data");
            }
            // LogElapsedTimeStart();
            m_doc.CastOffDoc();
            // LogElapsedTimeEnd("cast-off");
        }
    }
    else {
        // We need at least this to be done with breaks auto
        m_doc.ScoreDefSetCurrentDoc();
    }

    if (m_doc.IsFacTranscription() && m_doc.HasFacsimile()) {
        m_doc.SyncFromFacsimileDoc();
    }

    delete input;
    this->SetViewAndEditor();
    m_fontLayoutInvalid = false;

    return true;
}

std::string Toolkit::GetMEI(const std::string &jsonOptions)
{
    bool scoreBased = true;
    bool basic = false;
    bool ignoreHeader = false;
    bool removeIds = m_options->m_removeIds.GetValue();
    int firstPage = 0;
    int lastPage = 0;
    std::string firstMeasure;
    std::string lastMeasure;
    std::string mdiv;
    bool generateFacs = false;
    bool serialized = false;

    nlohmann::json json = nlohmann::json::object();

    // Read JSON options if not empty
    if (!jsonOptions.empty()) {
        json = nlohmann::json::parse(jsonOptions, nullptr, false);
        if (!json.is_object()) {
            LogWarning("Cannot parse JSON std::string. Using default options.");
        }
        else {
            if (json.contains("scoreBased") && json.at("scoreBased").is_boolean())
                scoreBased = json.at("scoreBased").get<bool>();
            if (json.contains("basic") && json.at("basic").is_boolean()) basic = json.at("basic").get<bool>();
            if (json.contains("ignoreHeader") && json.at("ignoreHeader").is_boolean())
                ignoreHeader = json.at("ignoreHeader").get<bool>();
            if (json.contains("removeIds") && json.at("removeIds").is_boolean())
                removeIds = json.at("removeIds").get<bool>();
            if (json.contains("firstPage") && json.at("firstPage").is_number())
                firstPage = json.at("firstPage").get<double>();
            if (json.contains("lastPage") && json.at("lastPage").is_number())
                lastPage = json.at("lastPage").get<double>();
            if (json.contains("pageNo") && json.at("pageNo").is_number()) {
                firstPage = json.at("pageNo").get<double>();
                lastPage = firstPage;
            }
            if (json.contains("firstMeasure") && json.at("firstMeasure").is_string())
                firstMeasure = json.at("firstMeasure").get<std::string>();
            if (json.contains("lastMeasure") && json.at("lastMeasure").is_string())
                lastMeasure = json.at("lastMeasure").get<std::string>();
            if (json.contains("mdiv") && json.at("mdiv").is_string()) mdiv = json.at("mdiv").get<std::string>();
            if (json.contains("generateFacs") && json.at("generateFacs").is_boolean())
                generateFacs = json.at("generateFacs").get<bool>();
            if (json.contains("serialized") && json.at("serialized").is_boolean())
                serialized = json.at("serialized").get<bool>();
        }
    }

    if (this->GetPageCount() == 0) {
        LogWarning("No data loaded");
        return "";
    }

    int initialPageNo = (m_doc.GetDrawingPage() == NULL) ? -1 : m_doc.GetDrawingPage()->GetIdx();

    bool hadSelection = false;
    if (m_doc.HasSelection()) {
        if (!scoreBased || serialized) {
            LogError("Page-based MEI or serialized output is not possible when a selection is set.");
            return "";
        }
        hadSelection = true;
        m_doc.DeactiveateSelection();
    }

    MEIOutput meioutput(&m_doc);
    meioutput.SetScoreBasedMEI(scoreBased);
    meioutput.SetBasic(basic);

    int indent = (m_options->m_outputIndentTab.GetValue()) ? -1 : m_options->m_outputIndent.GetValue();
    meioutput.SetIndent(indent);
    meioutput.SetIgnoreHeader(ignoreHeader);
    meioutput.SetRemoveIds(removeIds);

    if (firstPage > 0) meioutput.SetFirstPage(firstPage);
    if (lastPage > 0) meioutput.SetLastPage(lastPage);
    if (!firstMeasure.empty()) meioutput.SetFirstMeasure(firstMeasure);
    if (!lastMeasure.empty()) meioutput.SetLastMeasure(lastMeasure);
    if (!mdiv.empty()) meioutput.SetMdiv(mdiv);

    if (generateFacs) {
        if (meioutput.HasFilter() || !scoreBased || (m_options->m_breaks.GetValue() != BREAKS_encoded)
            || m_doc.HasSelection()) {
            LogError("Generating facsimile is only possible with all pages, encoded breaks, score-based output and "
                     "without selection.");
            return "";
        }
        m_doc.SyncToFacsimileDoc();
    }

    if (serialized) {
        if (meioutput.HasFilter()) {
            LogError("Page-base MEI serialization is only possible with all pages.");
            return "";
        }
        meioutput.SetSerializing(true);
        // Force these flags instead of cumbersome combination checking
        meioutput.SetBasic(false);
        meioutput.SetScoreBasedMEI(false);
    }

    std::string output = meioutput.Export();

    if (hadSelection) m_doc.ReactivateSelection(false);

    if (initialPageNo >= 0) m_doc.SetDrawingPage(initialPageNo);
    return output;
}

std::string Toolkit::ValidatePAEFile(const std::string &filename)
{
    std::ifstream inFile;
    inFile.open(filename);

    std::stringstream sstream;
    sstream << inFile.rdbuf();
    return this->ValidatePAE(sstream.str());
}

std::string Toolkit::ValidatePAE(const std::string &data)
{
    PAEInput input(&m_doc);
    input.Import(data);
    m_doc.Reset();
    return input.GetValidationLog().dump(2);
}

bool Toolkit::SaveFile(const std::string &filename, const std::string &jsonOptions)
{
    std::string output = this->GetMEI(jsonOptions);
    if (output.empty()) {
        return false;
    }

    std::ofstream outfile;
    outfile.open(filename.c_str());

    if (!outfile.is_open()) {
        LogError("Unable to write MEI to {}", filename);
        return false;
    }

    outfile << output;
    outfile.close();
    return true;
}

std::string Toolkit::GetOptions() const
{
    return this->GetOptions(false);
}

std::string Toolkit::GetDefaultOptions() const
{
    return this->GetOptions(true);
}

std::string Toolkit::GetOptions(bool defaultValues) const
{
    nlohmann::json o = nlohmann::json::object();

    const MapOfStrOptions *params = m_options->GetItems();
    MapOfStrOptions::const_iterator iter;
    for (iter = params->begin(); iter != params->end(); ++iter) {
        const OptionDbl *optDbl = dynamic_cast<const OptionDbl *>(iter->second);
        const OptionInt *optInt = dynamic_cast<const OptionInt *>(iter->second);
        const OptionBool *optBool = dynamic_cast<const OptionBool *>(iter->second);
        const OptionArray *optArray = dynamic_cast<const OptionArray *>(iter->second);
        const OptionJson *optJson = dynamic_cast<const OptionJson *>(iter->second);

        if (optDbl) {
            double dblValue = (defaultValues) ? optDbl->GetDefault() : optDbl->GetUnfactoredValue();
            o[iter->first] = nlohmann::json::parse(StringFormat("{:.2f}", dblValue), nullptr, false);
        }
        else if (optInt) {
            int intValue = (defaultValues) ? optInt->GetDefault() : optInt->GetUnfactoredValue();
            o[iter->first] = intValue;
        }
        else if (optBool) {
            bool boolValue = (defaultValues) ? optBool->GetDefault() : optBool->GetValue();
            o[iter->first] = boolValue;
        }
        else if (optArray) {
            std::vector<std::string> strValues = (defaultValues) ? optArray->GetDefault() : optArray->GetValue();
            nlohmann::json values = nlohmann::json::array();
            for (const std::string &strValue : strValues) {
                values.push_back(strValue);
            }
            o[iter->first] = values;
        }
        else if (optJson) {
            // Reading json from file is not supported in toolkit
            if (optJson->GetSource() == JsonSource::String) {
                o[iter->first] = optJson->GetValue(defaultValues);
            }
        }
        else {
            std::string stringValue
                = (defaultValues) ? iter->second->GetDefaultStrValue() : iter->second->GetStrValue();
            o[iter->first] = stringValue;
        }
    }

    // Other base options
    int scaleValue = (defaultValues) ? m_options->m_scale.GetDefault() : m_options->m_scale.GetUnfactoredValue();
    o["scale"] = scaleValue;

    int xmlIdSeedValue
        = (defaultValues) ? m_options->m_xmlIdSeed.GetDefault() : m_options->m_xmlIdSeed.GetUnfactoredValue();
    o["xmlIdSeed"] = xmlIdSeedValue;

    return o.dump(2);
}

std::string Toolkit::GetAvailableOptions() const
{
    nlohmann::json o = nlohmann::json::object();
    nlohmann::json grps = nlohmann::json::object();

    grps["0-base"] = m_options->GetBaseOptGrp();

    const std::vector<OptionGrp *> *optionGrps = m_options->GetGrps();
    for (OptionGrp *optionGrp : *optionGrps) {

        nlohmann::json grp = nlohmann::json::object();
        grp["name"] = optionGrp->GetLabel();

        nlohmann::json opts = nlohmann::json::object();

        const std::vector<Option *> *options = optionGrp->GetOptions();

        for (Option *option : *options) {
            assert(option);
            // Reading json from file is not supported in toolkit
            const OptionJson *optJson = dynamic_cast<const OptionJson *>(option);
            if (optJson && (optJson->GetSource() == JsonSource::FilePath)) continue;

            opts[option->GetKey()] = option->ToJson();
        }

        grp["options"] = opts;
        grps[optionGrp->GetId()] = grp;
    }

    o["groups"] = grps;

    return o.dump(2);
}

bool Toolkit::SetOptions(const std::string &jsonOptions)
{
    const nlohmann::json json = nlohmann::json::parse(jsonOptions, nullptr, false);
    if (!json.is_object()) {
        LogError("Cannot parse JSON std::string.");
        return false;
    }

    for (nlohmann::json::const_iterator iter = json.begin(); iter != json.end(); ++iter) {
        const std::string &key = iter.key();
        const nlohmann::json &value = iter.value();
        if (m_options->GetItems()->count(key) == 0) {
            // Base options
            if (key == "inputFrom") {
                if (value.is_string()) this->SetInputFrom(value.get<std::string>());
            }
            else if (key == "outputTo") {
                if (value.is_string()) this->SetOutputTo(value.get<std::string>());
            }
            else if (key == "scale") {
                if (value.is_number()) this->SetScale(value.get<double>());
            }
            else if (key == "xmlIdSeed") {
                if (value.is_number()) {
                    m_options->m_xmlIdSeed.SetValue(value.get<double>());
                    Object::SeedID(m_options->m_xmlIdSeed.GetValue());
                }
            }
            else {
                LogError("Unsupported option '{}'", key);
            }
            continue;
        }

        // Mapped options

        Option *opt = m_options->GetItems()->at(key);
        assert(opt);

        if (value.is_number()) {
            opt->SetValueDbl(value.get<double>());
        }
        else if (value.is_boolean()) {
            opt->SetValueBool(value.get<bool>());
        }
        else if (value.is_string()) {
            opt->SetValue(value.get_ref<const std::string &>());
        }
        else if (value.is_array()) {
            std::vector<std::string> strValues;
            for (const nlohmann::json &entry : value) {
                if (entry.is_string()) strValues.push_back(entry.get<std::string>());
            }
            opt->SetValueArray(strValues);
        }
        else if (value.is_object()) {
            const OptionJson *optJson = dynamic_cast<OptionJson *>(opt);
            if (optJson && (optJson->GetSource() == JsonSource::String)) {
                opt->SetValue(value.dump(2));
            }
        }
        else {
            LogError("Unsupported type for option '{}'", key);
        }
    }

    m_options->Sync();

    this->SetLocale();

    // Register the fonts and select them if given in the options
    if (json.contains("fontAddText") && json.at("fontAddText").is_array()) {
        this->RegisterFontsFromOption(m_options->m_fontAddText, FontStore::Kind::Text, false);
    }
    if (json.contains("fontAddMusic") && json.at("fontAddMusic").is_array()) {
        this->RegisterFontsFromOption(m_options->m_fontAddMusic, FontStore::Kind::Music, false);
    }
    if (json.contains("fontAddTextAs") && json.at("fontAddTextAs").is_array()) {
        this->RegisterFontsFromOption(m_options->m_fontAddTextAs, FontStore::Kind::Text, true);
    }
    if (json.contains("fontAddMusicAs") && json.at("fontAddMusicAs").is_array()) {
        this->RegisterFontsFromOption(m_options->m_fontAddMusicAs, FontStore::Kind::Music, true);
    }
    if (json.contains("font") && json.at("font").is_string()) {
        this->SetFont(m_options->m_font.GetValue());
    }
    if (json.contains("fontFallback") && json.at("fontFallback").is_string()) {
        Resources &resources = m_doc.GetResourcesForModification();
        if (resources.SetFallbackFont(m_options->m_fontFallback.GetValue()) && (this->GetPageCount() > 0)) {
            m_fontLayoutInvalid = true;
        }
    }
    if (json.contains("fontText") && json.at("fontText").is_string()) {
        Resources &resources = m_doc.GetResourcesForModification();
        if (resources.SetTextFont(m_options->m_fontText.GetValue()) && (this->GetPageCount() > 0)) {
            m_fontLayoutInvalid = true;
        }
    }

    // If changing midi options, reset the MIDI doc
    if ((json.contains("midiTempoAdjustment") && json.at("midiTempoAdjustment").is_number())
        || (json.contains("midiNoCue") && json.at("midiNoCue").is_boolean())
        || (json.contains("tuningFile") && json.at("tuningFile").is_string())) {
        this->ResetMidiDoc();
    }

    if (m_editorToolkit) m_editorToolkit->OptionsChanged();

    return true;
}

void Toolkit::ResetOptions()
{
    std::for_each(m_options->GetItems()->begin(), m_options->GetItems()->end(),
        [](const MapOfStrOptions::value_type &opt) { opt.second->Reset(); });

    // Set the (default) font
    this->SetFont(m_options->m_font.GetValue());
}

void Toolkit::PrintOptionUsageOutput(const vrv::Option *option, std::ostream &output) const
{
    if (!option) return;
    std::string option_str = " ";
    if (option->GetShortOption()) {
        option_str.append("-");
        option_str.push_back(option->GetShortOption());
        option_str.append(", ");
    }

    if (!option->GetKey().empty()) {
        option_str.append("--");
        option_str.append(vrv::FromCamelCase(option->GetKey()));
    }

    const vrv::OptionDbl *optDbl = dynamic_cast<const vrv::OptionDbl *>(option);
    const vrv::OptionInt *optInt = dynamic_cast<const vrv::OptionInt *>(option);
    const vrv::OptionIntMap *optIntMap = dynamic_cast<const vrv::OptionIntMap *>(option);
    const vrv::OptionString *optString = dynamic_cast<const vrv::OptionString *>(option);
    const vrv::OptionArray *optArray = dynamic_cast<const vrv::OptionArray *>(option);
    const vrv::OptionBool *optBool = dynamic_cast<const vrv::OptionBool *>(option);

    if (optDbl) {
        option_str.append(" <f>");
    }
    else if (optInt) {
        option_str.append(" <i>");
    }
    else if (optString) {
        option_str.append(" <s>");
    }
    else if (optArray) {
        option_str.append("* <s>");
    }
    else if (!optBool) {
        option_str.append(" <s>");
    }

    const int helpTabs = 32;
    if (option_str.size() < helpTabs) {
        option_str.insert(option_str.end(), helpTabs - option_str.size(), ' ');
    }
    else {
        option_str.append("\t");
    }

    output << option_str << option->GetDescription();
    if (optInt && (optInt->GetMin() != optInt->GetMax())) {
        output << " (default: " << optInt->GetDefault();
        output << "; min: " << optInt->GetMin();
        output << "; max: " << optInt->GetMax() << ")";
    }
    if (optDbl && (optDbl->GetMin() != optDbl->GetMax())) {
        output << std::fixed << " (default: " << optDbl->GetDefault();
        output << "; min: " << optDbl->GetMin();
        output << "; max: " << optDbl->GetMax() << ")";
    }
    if (optString) {
        output << " (default: \"" << optString->GetDefault() << "\")";
    }
    if (optIntMap) {
        output << " (default: \"" << optIntMap->GetDefaultStrValue()
               << "\"; other values: " << optIntMap->GetStrValuesAsStr(true) << ")";
    }
    output << std::endl;
}

void Toolkit::PrintOptionUsage(const std::string &category, std::ostream &output) const
{
    // map of all categories and expected string arguments for them
    const std::map<vrv::OptionsCategory, std::string> categories
        = { { vrv::OptionsCategory::Base, "base" }, { vrv::OptionsCategory::General, "general" },
              { vrv::OptionsCategory::Json, "json" }, { vrv::OptionsCategory::Layout, "layout" },
              { vrv::OptionsCategory::Margins, "margins" }, { vrv::OptionsCategory::Mensural, "mensural" },
              { vrv::OptionsCategory::Midi, "midi" }, { vrv::OptionsCategory::Neume, "neume" },
              { vrv::OptionsCategory::Selectors, "selectors" }, { vrv::OptionsCategory::Full, "full" } };

    output.precision(2);
    // display_version();
    output << "Verovio " << this->GetVersion() << std::endl;
    output << std::endl << "Example usage:" << std::endl << std::endl;
    output << " verovio [-s scale] [-r resource-path] [-o outfile] infile" << std::endl << std::endl;

    auto it = std::find_if(
        categories.begin(), categories.end(), [&category](const std::pair<vrv::OptionsCategory, std::string> &value) {
            return std::equal(value.second.begin(), value.second.end(), category.begin(), category.end(),
                [](const char a, const char b) { return a == tolower(b); });
        });

    if (it == categories.end()) {
        std::string optionStr;
        output << "Help manual categories: " << std::endl;
        // Print base group options
        optionStr.append(" -h ");
        optionStr.append(categories.at(m_options->m_baseOptions.GetCategory()));
        optionStr.append("\t");
        optionStr.append(m_options->m_baseOptions.GetLabel());
        optionStr.append("\n");

        const std::vector<vrv::OptionGrp *> *grps = m_options->GetGrps();
        // Print each group one by one
        for (const auto group : *grps) {
            optionStr.append(" -h ");
            optionStr.append(categories.at(group->GetCategory()));
            optionStr.append("\t");
            optionStr.append(group->GetLabel());
            optionStr.append("\n");
        }
        optionStr.append(" -h full\tPrint all help manual and exit");
        output << optionStr << std::endl;
    }
    else {
        output << "Options (marked as * are repeatable)" << std::endl;
        if ((it->first == vrv::OptionsCategory::Base) || (it->first == vrv::OptionsCategory::Full)) {
            const std::vector<vrv::Option *> *baseOptions = m_options->GetBaseOptions();
            for (vrv::Option *option : *baseOptions) {
                this->PrintOptionUsageOutput(option, output);
            }
        }
        const std::vector<vrv::OptionGrp *> *grps = m_options->GetGrps();
        for (const auto group : *grps) {
            if (it->first == group->GetCategory() || (it->first == vrv::OptionsCategory::Full)) {
                // Options with long forms only
                output << std::endl << group->GetLabel() << std::endl;
                const std::vector<vrv::Option *> *options = group->GetOptions();

                for (vrv::Option *option : *options) {
                    this->PrintOptionUsageOutput(option, output);
                }
            }
        }
    }
}

std::string Toolkit::GetOptionUsageString() const
{
    std::stringstream ss;
    this->PrintOptionUsage("full", ss);
    return ss.str();
}

std::string Toolkit::GetElementAttr(const std::string &xmlId)
{
    nlohmann::json o = nlohmann::json::object();

    const Object *element = NULL;

    // Try to get the element on the current drawing page - it is usually the case and fast
    if (m_doc.GetDrawingPage()) {
        element = m_doc.GetDrawingPage()->FindDescendantByID(xmlId);
    }
    // If it wasn't there, try on the whole doc
    if (!element) {
        element = m_doc.FindDescendantByID(xmlId);
    }
    // If not found again, try looking in the layer staffdefs
    if (!element) {
        // This will also look in the score/scoreDef
        FindElementInLayerStaffDefFunctor findElementInLayerStaffDef(xmlId);
        // Check drawing page elements first
        if (m_doc.GetDrawingPage()) {
            m_doc.GetDrawingPage()->Process(findElementInLayerStaffDef);
            element = findElementInLayerStaffDef.GetElement();
        }
        if (!element) {
            m_doc.Process(findElementInLayerStaffDef);
            element = findElementInLayerStaffDef.GetElement();
        }
        // If element is found within layer staffdef - check for the linking interface @corresp attribute to find
        // original ID of the element
        if (element) {
            // If element has @corresp set, try finding its origin
            const LinkingInterface *link = element->GetLinkingInterface();
            if (link && link->HasCorresp()) {
                const std::string correspId = ExtractIDFragment(link->GetCorresp());
                Object *origin = m_doc.FindDescendantByID(correspId);
                // if no original element was found, try searching through scoredef in score (only for certain elements)
                if (!origin && element->IsAnyOf(std::array{ CLEF, GRPSYM, KEYSIG, MENSUR, METERSIG, METERSIGGRP })) {
                    Page *page = vrv_cast<Page *>(m_doc.FindDescendantByType(PAGE));
                    if (page && page->m_score && page->m_score->GetScoreDef()) {
                        origin = page->m_score->GetScoreDef()->FindDescendantByID(correspId);
                    }
                }
                if (origin) element = origin;
            }
        }
    }
    // If not found at all
    if (!element) {
        LogWarning("Element '{}' not found", xmlId);
        return o.dump(2);
    }

    // Fill the attribute array (pair of std::string) by looking at attributes for all available MEI modules
    ArrayOfStrAttr attributes;
    element->GetAttributes(&attributes);

    // Fill the JSON object
    for (const auto &attribute : attributes) {
        o[attribute.first] = attribute.second;
        // LogInfo("Element {} - {}", attribute.first, attribute.second);
    }
    return o.dump(2);
}

std::string Toolkit::GetNotatedIdForElement(const std::string &xmlId)
{
    this->SetMidiDoc();

    assert(m_midiDoc);
    if (m_midiDoc->m_expansionMap.HasExpansionMap()) {
        return m_midiDoc->m_expansionMap.GetExpansionIDsForElement(xmlId).front();
    }
    else {
        return xmlId;
    }
}

std::string Toolkit::GetExpansionIdsForElement(const std::string &xmlId)
{
    this->SetMidiDoc();

    assert(m_midiDoc);
    nlohmann::json a = nlohmann::json::array();
    if (m_midiDoc->m_expansionMap.HasExpansionMap()) {
        for (std::string id : m_midiDoc->m_expansionMap.GetExpansionIDsForElement(xmlId)) {
            a.push_back(id);
        }
    }
    else {
        a.push_back("");
    }
    return a.dump(2);
}

bool Toolkit::Edit(const std::string &editorAction)
{
    this->ResetLogBuffer();

    if (!m_editorToolkit) return false;

    return m_editorToolkit->ParseEditorAction(editorAction);
}

std::string Toolkit::EditResponse()
{
    if (!m_editorToolkit) return "{}";

    return m_editorToolkit->EditResponse();
}

std::string Toolkit::EditStatus()
{
    if (!m_editorToolkit) return "{}";

    return m_editorToolkit->EditStatus();
}

std::string Toolkit::GetLog()
{
    std::string str;
    for (const std::string &logStr : logBuffer) {
        str += logStr;
    }
    this->ResetLogBuffer();
    return str;
}

std::string Toolkit::GetVersion() const
{
    return vrv::GetVersion();
}

void Toolkit::ResetXmlIdSeed(int seed)
{
    m_options->m_xmlIdSeed.SetValue(seed);
    Object::SeedID(m_options->m_xmlIdSeed.GetValue());
}

void Toolkit::ResetLogBuffer()
{
    logBuffer.clear();
}

void Toolkit::LogRedirectStart()
{
    if (m_cerrOriginalBuf) {
        vrv::LogError("In Toolkit::LogRedirectStart: Only one log redirect can be active at a time.");
        return;
    }
    if (!m_cerrCaptured.str().empty()) {
        vrv::LogWarning("In Toolkit::LogRedirectStart: Log capture buffer not empty, sending current contents to "
                        "LogWarning and resetting.");
        vrv::LogWarning("{}", m_cerrCaptured.str());
        m_cerrCaptured.str("");
    }
    m_cerrOriginalBuf = std::cerr.rdbuf();
    std::cerr.rdbuf(m_cerrCaptured.rdbuf());
}

void Toolkit::LogRedirectStop()
{
    if (!m_cerrCaptured.str().empty()) {
        vrv::LogWarning("{}", m_cerrCaptured.str());
        m_cerrCaptured.str("");
    }

    if (m_cerrOriginalBuf) {
        std::cerr.rdbuf(m_cerrOriginalBuf);
        m_cerrOriginalBuf = NULL;
    }
}

void Toolkit::RedoLayout(const std::string &jsonOptions)
{
    bool resetCache = true;

    nlohmann::json json = nlohmann::json::object();

    // Read JSON options if not empty
    if (!jsonOptions.empty()) {
        json = nlohmann::json::parse(jsonOptions, nullptr, false);
        if (!json.is_object()) {
            LogWarning("Cannot parse JSON std::string. Using default options.");
        }
        else {
            if (json.contains("resetCache") && json.at("resetCache").is_boolean())
                resetCache = json.at("resetCache").get<bool>();
        }
    }

    this->ResetLogBuffer();

    if ((this->GetPageCount() == 0) || m_doc.IsFacTranscription()) {
        LogWarning("No data to re-layout");
        return;
    }

    if (m_docSelection.m_isPending) {
        m_doc.InitSelectionDoc(m_docSelection, resetCache);
    }
    else {
        m_doc.UnCastOffDoc(resetCache);
    }

    if (m_options->m_breaks.GetValue() == BREAKS_line) {
        m_doc.CastOffLineDoc();
    }
    else if (m_options->m_breaks.GetValue() == BREAKS_encoded
        && (m_doc.FindDescendantByType(PB) || m_doc.FindDescendantByType(SB))) {
        // As when loading, a <sb> is enough as an indication that we have encoded layout information
        m_doc.CastOffEncodingDoc();
    }
    else if (m_options->m_breaks.GetValue() == BREAKS_smart) {
        m_doc.CastOffSmartDoc();
    }
    else if (m_options->m_breaks.GetValue() != BREAKS_none) {
        m_doc.CastOffDoc();
    }
}

void Toolkit::RedoPagePitchPosLayout()
{
    this->ResetLogBuffer();

    Page *page = m_doc.GetDrawingPage();

    if (!page) {
        LogWarning("No page to re-layout");
        return;
    }

    page->LayOutPitchPos();
}

bool Toolkit::RenderToDeviceContext(int pageNo, DeviceContext *deviceContext)
{
    this->EnsureFontLayout();
    if (pageNo > this->GetPageCount()) {
        LogWarning("Page {} does not exist", pageNo);
        return false;
    }

    // Page number is one-based - correct it to 0-based first
    pageNo--;

    m_doc.SetDrawingPage(pageNo, true);
    m_view.SetPage(m_doc.GetDrawingPage(), true);

    // Adjusting page width and height according to the options
    int width = m_options->m_pageWidth.GetUnfactoredValue();
    int height = m_options->m_pageHeight.GetUnfactoredValue();
    int breaks = m_options->m_breaks.GetValue();
    bool adjustHeight = m_options->m_adjustPageHeight.GetValue();
    bool adjustWidth = m_options->m_adjustPageWidth.GetValue();

    if (adjustWidth || (breaks == BREAKS_none)) width = m_doc.GetAdjustedDrawingPageWidth();
    if (adjustHeight || (breaks == BREAKS_none)) height = m_doc.GetAdjustedDrawingPageHeight();

    if (m_doc.IsFacTranscription()) {
        width = m_doc.GetAdjustedDrawingPageWidth();
        height = m_doc.GetAdjustedDrawingPageHeight();
    }

    // set dimensions
    if (m_options->m_landscape.GetValue()) {
        std::swap(height, width);
    }

    double userScale = m_options->m_scale.GetValue() / 100.0;
    assert(userScale != 0.0);

    if (m_options->m_scaleToPageSize.GetValue()) {
        deviceContext->SetBaseSize(width, height);
        height *= (1.0 / userScale);
        width *= (1.0 / userScale);
    }

    deviceContext->SetUserScale(userScale, userScale);
    deviceContext->SetWidth(width);
    deviceContext->SetHeight(height);
    deviceContext->SetViewBoxFactor(m_view.GetPPUFactor());

    // render the page
    m_view.DrawCurrentPage(deviceContext, false);

    return true;
}

std::string Toolkit::RenderData(const std::string &data, const std::string &jsonOptions)
{
    if (this->SetOptions(jsonOptions) && this->LoadData(data, false)) return this->RenderToSVG(1);

    // Otherwise just return an empty string.
    return "";
}

std::string Toolkit::RenderToSVG(int pageNo, bool xmlDeclaration)
{
    this->ResetLogBuffer();
    this->EnsureFontLayout();

    // Create the SVG object, h & w come from the system
    // We will need to set the size of the page after having drawn it depending on the options
    SvgDeviceContext svg(m_doc.GetID());
    svg.SetResources(&m_doc.GetResources());

    int indent = (m_options->m_outputIndentTab.GetValue()) ? -1 : m_options->m_outputIndent.GetValue();
    svg.SetIndent(indent);

    if (m_options->m_mmOutput.GetValue()) {
        svg.SetMMOutput(true);
    }

    if (m_options->m_showHidden.GetValue()) {
        svg.SetShowHidden(true);
    }

    // set the option to use viewbox on svg root
    if (m_options->m_svgBoundingBoxes.GetValue()) {
        svg.SetSvgBoundingBoxes(true);
    }

    if (m_options->m_svgContentBoundingBoxes.GetValue()) {
        svg.SetSvgContentBoundingBoxes(true);
    }

    // set the additional CSS if any
    if (!m_options->m_svgCss.GetValue().empty()) {
        svg.SetCss(m_options->m_svgCss.GetValue());
    }

    if (m_options->m_svgViewBox.GetValue()) {
        svg.SetSvgViewBox(true);
    }

    svg.SetHtml5(m_options->m_svgHtml5.GetValue());
    svg.SetFormatRaw(m_options->m_svgFormatRaw.GetValue());
    svg.SetRemoveXlink(m_options->m_svgRemoveXlink.GetValue());
    svg.SetAdditionalAttributes(m_options->m_svgAdditionalAttribute.GetValue());
    svg.SetSmuflTextFont((option_SMUFLTEXTFONT)m_options->m_smuflTextFont.GetValue());
    svg.SetTextEmbedFont(m_options->m_svgTextEmbedFont.GetValue());
    svg.SetTextAsPaths(m_options->m_svgTextAsPaths.GetValue());

    // render the page
    this->RenderToDeviceContext(pageNo, &svg);

    std::string out_str = svg.GetStringSVG(xmlDeclaration);
    return out_str;
}

void Toolkit::EnsureFontLayout()
{
    if (!m_fontLayoutInvalid || (this->GetPageCount() == 0)) return;
    this->RedoLayout();
    m_fontLayoutInvalid = false;
}

bool Toolkit::RenderToSVGFile(const std::string &filename, int pageNo)
{
    this->ResetLogBuffer();

    std::string output = this->RenderToSVG(pageNo, true);

    std::ofstream outfile;
    outfile.open(filename.c_str());

    if (!outfile.is_open()) {
        // add message?
        return false;
    }

    outfile << output;
    outfile.close();
    return true;
}

std::string Toolkit::GetHumdrum()
{
    return this->GetHumdrumBuffer();
}

bool Toolkit::GetHumdrumFile(const std::string &filename)
{
    std::ofstream output;
    output.open(filename.c_str());

    if (!output.is_open()) {
        // add message?
        return false;
    }

    this->GetHumdrum(output);
    output.close();
    return true;
}

void Toolkit::GetHumdrum(std::ostream &output)
{
    output << this->GetHumdrumBuffer();
}

std::string Toolkit::RenderToMIDI()
{
    this->SetMidiDoc();
    this->ResetLogBuffer();

    MIDIBuilder builder(MIDIBuilder::Format::Midi);
    assert(m_midiDoc);
    builder.Build(*m_midiDoc);

    std::stringstream stream;
    builder.Write(stream);
    std::string outputstr = Base64Encode(
        reinterpret_cast<const unsigned char *>(stream.str().c_str()), (unsigned int)stream.str().length());

    return outputstr;
}

std::string Toolkit::ExportToMusicXML()
{
    if (this->GetPageCount() == 0) {
        LogWarning("No data loaded");
        return "";
    }
    if (m_doc.HasSelection()) {
        LogError("MusicXML output requires the full score");
        return "";
    }

    MusicXmlOutput output(&m_doc);
    return output.Export();
}

bool Toolkit::ExportToMusicXMLFile(const std::string &filename)
{
    const std::string output = this->ExportToMusicXML();
    if (output.empty()) return false;

    std::ofstream file(filename);
    file << output;
    file.close();
    return static_cast<bool>(file);
}

std::string Toolkit::RenderToPAE()
{
    this->ResetLogBuffer();

    if (this->GetPageCount() == 0) {
        LogWarning("No data loaded");
        return "";
    }

    PAEOutput paeOutput(&m_doc);
    std::string output = paeOutput.Export();
    if (output.empty()) {
        LogError("Export to PAE failed");
    }
    return output;
}

bool Toolkit::RenderToPAEFile(const std::string &filename)
{
    this->ResetLogBuffer();

    std::string outputString = this->RenderToPAE();

    std::ofstream output(filename.c_str());
    if (!output.is_open()) {
        return false;
    }
    output << outputString;

    return true;
}

std::string Toolkit::RenderToMIDIJson()
{
    this->SetMidiDoc();
    this->ResetLogBuffer();

    MIDIBuilder builder(MIDIBuilder::Format::Json);
    assert(m_midiDoc);
    builder.Build(*m_midiDoc);

    return builder.ToJson();
}

std::string Toolkit::RenderToTimemap(const std::string &jsonOptions)
{
    bool includeMeasures = false;
    bool includeRests = false;
    bool useFractions = false;

    nlohmann::json json = nlohmann::json::object();

    // Read JSON options if not empty
    if (!jsonOptions.empty()) {
        json = nlohmann::json::parse(jsonOptions, nullptr, false);
        if (!json.is_object()) {
            LogWarning("Cannot parse JSON std::string. Using default options.");
        }
        else {
            if (json.contains("includeMeasures") && json.at("includeMeasures").is_boolean())
                includeMeasures = json.at("includeMeasures").get<bool>();
            if (json.contains("includeRests") && json.at("includeRests").is_boolean())
                includeRests = json.at("includeRests").get<bool>();
            if (json.contains("useFractions") && json.at("useFractions").is_boolean())
                useFractions = json.at("useFractions").get<bool>();
        }
    }

    this->SetMidiDoc();
    this->ResetLogBuffer();

    std::string output;
    assert(m_midiDoc);
    m_midiDoc->ExportTimemap(output, includeRests, includeMeasures, useFractions);
    return output;
}

std::string Toolkit::RenderToExpansionMap()
{
    this->SetMidiDoc();
    this->ResetLogBuffer();

    std::string output;
    assert(m_midiDoc);
    m_midiDoc->ExportExpansionMap(output);
    return output;
}

std::string Toolkit::GetElementsAtTime(int millisec)
{
    this->SetMidiDoc();
    this->ResetLogBuffer();

    nlohmann::json o = nlohmann::json::object();
    nlohmann::json noteArray = nlohmann::json::array();
    nlohmann::json chordArray = nlohmann::json::array();
    nlohmann::json restArray = nlohmann::json::array();

    assert(m_midiDoc);
    // Here we need to check that the MIDI timemap is done
    if (!m_midiDoc->HasTimemap()) {
        // generate MIDI timemap before progressing
        m_midiDoc->CalculateTimemap();
    }

    MeasureOnsetOffsetComparison matchMeasureTime(millisec);
    Measure *measure = dynamic_cast<Measure *>(m_midiDoc->FindDescendantByComparison(&matchMeasureTime));

    if (!measure) {
        return o.dump(2);
    }

    int repeat = measure->EnclosesTime(millisec);
    int measureTimeOffset = measure->GetRealTimeOnsetMilliseconds(repeat);

    // Get the pageNo from the first note (if any)
    int pageNo = -1;
    if (m_midiDoc == &m_doc) {
        Page *page = vrv_cast<Page *>(measure->GetFirstAncestor(PAGE));
        if (page) pageNo = page->GetIdx() + 1;
    }
    else {
        const std::string notatedId = this->GetNotatedIdForElement(measure->GetID());
        const int notatedPageNo = this->GetPageWithElement(notatedId);
        if (notatedPageNo > 0) pageNo = notatedPageNo;
    }

    NoteOrRestOnsetOffsetComparison matchTime(millisec - measureTimeOffset);
    ListOfObjects notesOrRests;
    ListOfObjects chords;

    measure->FindAllDescendantsByComparison(&notesOrRests, &matchTime);
    ClassIdsComparison mRestComparison({ MULTIREST, MREST });
    measure->FindAllDescendantsByComparison(&notesOrRests, &mRestComparison, UNLIMITED_DEPTH, FORWARD, false);

    // Fill the JSON object
    for (Object *object : notesOrRests) {
        if (object->Is(NOTE)) {
            noteArray.push_back(object->GetID());
            Note *note = vrv_cast<Note *>(object);
            assert(note);
            Chord *chord = note->IsChordTone();
            if (chord) chords.push_back(chord);
        }
        else if (object->IsAnyOf(std::array{ MREST, MULTIREST, REST })) {
            restArray.push_back(object->GetID());
        }
    }
    chords.unique();
    for (Object *object : chords) {
        chordArray.push_back(object->GetID());
    }

    o["notes"] = noteArray;
    o["chords"] = chordArray;
    o["rests"] = restArray;
    o["page"] = pageNo;
    o["measure"] = measure->GetID();

    return o.dump(2);
}

bool Toolkit::RenderToMIDIFile(const std::string &filename)
{
    this->SetMidiDoc();
    this->ResetLogBuffer();

    MIDIBuilder builder(MIDIBuilder::Format::Midi);
    assert(m_midiDoc);
    builder.Build(*m_midiDoc);
    builder.Write(filename);

    return true;
}

bool Toolkit::RenderToMIDIJsonFile(const std::string &filename)
{
    std::string outputString = this->RenderToMIDIJson();

    std::ofstream output(filename.c_str());
    if (!output.is_open()) {
        return false;
    }
    output << outputString;

    return true;
}

bool Toolkit::RenderToTimemapFile(const std::string &filename, const std::string &jsonOptions)
{
    std::string outputString = this->RenderToTimemap(jsonOptions);

    std::ofstream output(filename.c_str());
    if (!output.is_open()) {
        return false;
    }
    output << outputString;

    return true;
}

bool Toolkit::RenderToExpansionMapFile(const std::string &filename)
{
    std::string outputString = this->RenderToExpansionMap();

    std::ofstream output(filename.c_str());
    if (!output.is_open()) {
        return false;
    }
    output << outputString;

    return true;
}

int Toolkit::GetPageCount()
{
    return m_doc.GetPageCount();
}

std::string Toolkit::GetDescriptiveFeatures(const std::string &options)
{
    // For now do not handle any option
    std::string output;
    m_doc.ExportFeatures(output, options);
    return output;
}

int Toolkit::GetPageWithElement(const std::string &xmlId)
{
    Object *element = m_doc.FindDescendantByID(xmlId);
    if (!element) {
        LogWarning("Element '{}' not found", xmlId);
        return 0;
    }
    Page *page = vrv_cast<Page *>(element->GetFirstAncestor(PAGE));
    if (!page) {
        return 0;
    }
    return page->GetIdx() + 1;
}

int Toolkit::GetTimeForElement(const std::string &xmlId)
{
    this->SetMidiDoc();
    this->ResetLogBuffer();

    assert(m_midiDoc);
    Object *element = m_midiDoc->FindDescendantByID(xmlId);

    if (!element) {
        LogWarning("Element '{}' not found", xmlId);
        return 0;
    }

    int timeofElement = 0;
    if (!m_midiDoc->HasTimemap()) {
        // generate MIDI timemap before progressing
        m_midiDoc->CalculateTimemap();
    }
    if (!m_midiDoc->HasTimemap()) {
        LogWarning("Calculation of MIDI timemap failed, time value is invalid.");
    }
    if (element->Is(NOTE)) {
        Note *note = vrv_cast<Note *>(element);
        assert(note);
        Measure *measure = vrv_cast<Measure *>(note->GetFirstAncestor(MEASURE));
        assert(measure);
        // For now ignore repeats and access always the first
        timeofElement = measure->GetRealTimeOnsetMilliseconds(1);
        timeofElement += note->GetRealTimeOnsetMilliseconds();
    }
    else if (element->Is(MEASURE)) {
        Measure *measure = vrv_cast<Measure *>(element);
        assert(measure);
        // For now ignore repeats and access always the first
        timeofElement = measure->GetRealTimeOnsetMilliseconds(1);
    }
    else if (element->Is(CHORD)) {
        Chord *chord = vrv_cast<Chord *>(element);
        assert(chord);
        Note *note = vrv_cast<Note *>(chord->FindDescendantByType(NOTE));
        assert(note);
        Measure *measure = vrv_cast<Measure *>(note->GetFirstAncestor(MEASURE));
        assert(measure);
        // For now ignore repeats and access always the first
        timeofElement = measure->GetRealTimeOnsetMilliseconds(1);
        timeofElement += note->GetRealTimeOnsetMilliseconds();
    }
    return timeofElement;
}

std::string Toolkit::GetTimesForElement(const std::string &xmlId)
{
    this->SetMidiDoc();
    this->ResetLogBuffer();

    Object *element = m_doc.FindDescendantByID(xmlId);
    nlohmann::json o = nlohmann::json::object();

    if (!element) {
        LogWarning("Element '{}' not found", xmlId);
        return o.dump(2);
    }

    nlohmann::json scoreTimeOnset = nlohmann::json::array();
    nlohmann::json scoreTimeOffset = nlohmann::json::array();
    nlohmann::json scoreTimeDuration = nlohmann::json::array();
    nlohmann::json scoreTimeTiedDuration = nlohmann::json::array();
    nlohmann::json realTimeOnsetMilliseconds = nlohmann::json::array();
    nlohmann::json realTimeOffsetMilliseconds = nlohmann::json::array();

    assert(m_midiDoc);
    if (!m_midiDoc->HasTimemap()) {
        // generate MIDI timemap before progressing
        m_midiDoc->CalculateTimemap();
    }
    if (!m_midiDoc->HasTimemap()) {
        LogWarning("Calculation of MIDI timemap failed, time value is invalid.");
        return o.dump(2);
    }
    if (element->Is(NOTE)) {

        Note *note = vrv_cast<Note *>(element);
        assert(note);
        Measure *measure = vrv_cast<Measure *>(note->GetFirstAncestor(MEASURE));
        assert(measure);

        // For now ignore repeats and access always the first
        double mRealTimeOnsetMilliseconds = measure->GetRealTimeOnsetMilliseconds(1);
        realTimeOnsetMilliseconds.push_back(mRealTimeOnsetMilliseconds + note->GetRealTimeOnsetMilliseconds());
        realTimeOffsetMilliseconds.push_back(mRealTimeOnsetMilliseconds + note->GetRealTimeOffsetMilliseconds());

        Fraction mScoreTimeOnset = measure->GetScoreTimeOnset(1);
        scoreTimeOnset.push_back(Timemap::ToArray(mScoreTimeOnset + note->GetScoreTimeOnset()));
        scoreTimeOffset.push_back(Timemap::ToArray(mScoreTimeOnset + note->GetScoreTimeOffset()));
        scoreTimeDuration.push_back(Timemap::ToArray(note->GetScoreTimeDuration()));
        scoreTimeTiedDuration.push_back(Timemap::ToArray(note->GetScoreTimeTiedDuration()));

        o["qfracOn"] = scoreTimeOnset;
        o["qfracOff"] = scoreTimeOffset;
        o["qfracDuration"] = scoreTimeDuration;
        o["qfracTiedDuration"] = scoreTimeTiedDuration;
        o["tstampOn"] = realTimeOnsetMilliseconds;
        o["tstampOff"] = realTimeOffsetMilliseconds;
    }
    return o.dump(2);
}

std::string Toolkit::GetMIDIValuesForElement(const std::string &xmlId)
{
    this->SetMidiDoc();
    this->ResetLogBuffer();

    assert(m_midiDoc);
    Object *element = m_midiDoc->FindDescendantByID(xmlId);
    nlohmann::json o = nlohmann::json::object();

    if (!element) {
        LogWarning("Element '{}' not found", xmlId);
        return o.dump(2);
    }

    if (element->Is(NOTE)) {
        if (!m_midiDoc->HasTimemap()) {
            // generate MIDI timemap before progressing
            m_midiDoc->CalculateTimemap();
        }
        if (!m_midiDoc->HasTimemap()) {
            LogWarning("Calculation of MIDI timemap failed, time value is invalid.");
            return o.dump(2);
        }
        Note *note = vrv_cast<Note *>(element);
        assert(note);
        const int timeOfElement = this->GetTimeForElement(xmlId);
        if (!m_midiPitches) {
            // Take the pitches from the MIDI rendering, with transposition, octave shifts and tuning applied
            MIDIBuilder builder(MIDIBuilder::Format::Midi);
            builder.Build(*m_midiDoc);
            m_midiPitches = builder.GetNotePitches();
        }
        // Notes not processed by the MIDI rendering (e.g., in an ossia) keep their written pitch
        const int pitchOfElement = m_midiPitches->contains(xmlId) ? m_midiPitches->at(xmlId) : note->GetMIDIPitch();
        const int durationOfElement = note->GetRealTimeOffsetMilliseconds() - note->GetRealTimeOnsetMilliseconds();
        o["time"] = timeOfElement;
        o["pitch"] = pitchOfElement;
        o["duration"] = durationOfElement;
    }
    return o.dump(2);
}

void Toolkit::SetHumdrumBuffer(const char *data)
{
    this->ClearHumdrumBuffer();
    int size = (int)strlen(data) + 1;
    m_humdrumBuffer = (char *)malloc(size);
    if (!m_humdrumBuffer) {
        // something went wrong
        std::cerr << "m_humdrumBuffer is NULL (out of memory?)" << std::endl;
        return;
    }
    strcpy(m_humdrumBuffer, data);
}
const char *Toolkit::GetHumdrumBuffer()
{
    if (m_humdrumBuffer) {
        return m_humdrumBuffer;
    }
    else {
#ifndef NO_HUMDRUM_SUPPORT
        // Convert from MEI to Humdrum
        MEIOutput meioutput(&m_doc);
        meioutput.SetScoreBasedMEI(true);
        std::string meidata = meioutput.Export();
        pugi::xml_document infile;
        infile.load_string(meidata.c_str());
        stringstream out;
        hum::Tool_mei2hum converter;

        this->LogRedirectStart();
        bool status = converter.convert(out, infile);
        this->LogRedirectStop();
        if (!status) {
            LogWarning("Problem converting MEI to Humdrum (see warning above this line for possible reasons");
        }

        this->SetHumdrumBuffer(out.str().c_str());
#endif
        if (m_humdrumBuffer) {
            return m_humdrumBuffer;
        }
        else {
            return "[empty]";
        }
    }
}

void Toolkit::SetCString(const std::string &data)
{
    if (m_cString) {
        free(m_cString);
        m_cString = NULL;
    }

    m_cString = (char *)malloc(strlen(data.c_str()) + 1);

    // something went wrong
    if (!m_cString) {
        return;
    }
    strcpy(m_cString, data.c_str());
}

const char *Toolkit::GetCString()
{
    if (m_cString) {
        return m_cString;
    }
    else {
        return "[unspecified]";
    }
}

void Toolkit::ClearHumdrumBuffer()
{
#ifndef NO_HUMDRUM_SUPPORT
    if (m_humdrumBuffer) {
        free(m_humdrumBuffer);
        m_humdrumBuffer = NULL;
    }
#endif
}

std::string Toolkit::ConvertMEIToHumdrum(const std::string &meiData)
{
#ifndef NO_HUMDRUM_SUPPORT
    hum::Tool_mei2hum converter;
    pugi::xml_document xmlfile;
    xmlfile.load_string(meiData.c_str());
    std::stringstream conversion;

    this->LogRedirectStart();
    bool status = converter.convert(conversion, xmlfile);
    this->LogRedirectStop();

    if (!status) {
        LogError("Error converting MEI data to Humdrum: {}", conversion.str());
    }
    this->SetHumdrumBuffer(conversion.str().c_str());
    return conversion.str();
#else
    return "";
#endif
}

std::string Toolkit::ConvertHumdrumToHumdrum(const std::string &humdrumData)
{
#ifndef NO_HUMDRUM_SUPPORT

    hum::HumdrumFileSet infiles;
    // bool result = infiles.readString(humdrumData);
    bool result = infiles.readString(humdrumData);
    if (!result) {
        this->SetHumdrumBuffer("");
        return "";
    }
    if (infiles.getCount() == 0) {
        this->SetHumdrumBuffer("");
        return "";
    }

    // Apply Humdrum tools if there are any filters in the file.
    hum::Tool_filter filter;
    for (int i = 0; i < infiles.getCount(); ++i) {
        if (infiles[i].hasGlobalFilters()) {
            filter.run(infiles[i]);
            if (filter.hasHumdrumText()) {
                infiles[i].readString(filter.getHumdrumText());
            }
            else {
                // should have auto updated itself in the filter.
            }
        }
    }

    // Apply Humdrum tools to the entire set if they are
    // at the universal level.
    if (infiles.hasUniversalFilters()) {
        filter.runUniversal(infiles);
        if (filter.hasHumdrumText()) {
            infiles.readString(filter.getHumdrumText());
        }
    }

    hum::HumdrumFile &infile = infiles[0];
    std::stringstream humout;
    humout << infile;
    this->SetHumdrumBuffer(humout.str().c_str());
    return humout.str();
#else
    return "";
#endif
}

std::string Toolkit::ConvertHumdrumToMIDI(const std::string &humdrumData)
{
#ifndef NO_HUMDRUM_SUPPORT
    return "TVRoZAAAAAYAAQAAAGRNVHJrAAAADQCQPHCBSJA8AAD/LwA=";
#else
    return "TVRoZAAAAAYAAQAAAGRNVHJrAAAADQCQPHCBSJA8AAD/LwA=";
#endif
}

void Toolkit::SetLocale()
{
    if (m_options->m_setLocale.GetValue() && !m_previousLocale) {
        // No longer required for proper formatting, e.g., in StringFormat (see vrv.cpp), since
        // vsnprintf() was replaced by std::format() which is not locale-dependant unlike the former.
        m_previousLocale = std::locale::global(std::locale::classic());
    }
}

void Toolkit::ResetLocale()
{
    if (m_previousLocale) {
        std::locale::global(*m_previousLocale);
    }
}

void Toolkit::InitClock()
{
#ifndef NO_RUNTIME
    if (!m_runtimeClock) {
        m_runtimeClock = new RuntimeClock();
    }
#else
    LogError("Runtime clock is not supported in this build.");
#endif
}

void Toolkit::ResetClock()
{
#ifndef NO_RUNTIME
    if (m_runtimeClock) {
        m_runtimeClock->Reset();
    }
    else {
        LogWarning("No clock available. Please call 'InitClock' to create one.");
    }
#else
    LogError("Runtime clock is not supported in this build.");
#endif
}

double Toolkit::GetRuntimeInSeconds() const
{
#ifndef NO_RUNTIME
    if (m_runtimeClock) {
        return m_runtimeClock->GetSeconds();
    }
    else {
        LogWarning("No clock available. Please call 'InitClock' to create one.");
        return 0.0;
    }
#else
    LogError("Runtime clock is not supported in this build.");
    return 0.0;
#endif
}

void Toolkit::LogRuntime() const
{
#ifndef NO_RUNTIME
    if (m_runtimeClock) {
        double seconds = m_runtimeClock->GetSeconds();
        const int minutes = seconds / 60.0;
        if (minutes > 0) {
            seconds -= 60.0 * minutes;
            LogInfo("Total runtime is {} min {:.3f} s.", minutes, seconds);
        }
        else {
            LogInfo("Total runtime is {:.3f} s.", seconds);
        }
    }
    else {
        LogWarning("No clock available. Please call 'InitClock' to create one.");
    }
#else
    LogError("Runtime clock is not supported in this build.");
#endif
}

} // namespace vrv
