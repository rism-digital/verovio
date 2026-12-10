/////////////////////////////////////////////////////////////////////////////
// Name:        iomusxmlinput.h
// Author:      Laurent Pugin and Klaus Rettinghaus
// Created:     22/09/2015
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#ifndef __VRV_IOMUSXMLINPUT_H__
#define __VRV_IOMUSXMLINPUT_H__

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

//----------------------------------------------------------------------------

#include "attalternates.h"
#include "attdef.h"
#include "iobase.h"
#include "metersig.h"
#include "vrvdef.h"

//----------------------------------------------------------------------------

#include "pugixml.hpp"

namespace vrv {

class Arpeg;
class BeamSpan;
class BracketSpan;
class Clef;
class ControlElement;
class Dir;
class Dynam;
class F;
class Fermata;
class Fb;
class Gliss;
class Hairpin;
class Harm;
class InstrDef;
class KeySig;
class Label;
class LabelAbbr;
class Layer;
class LayerElement;
class Measure;
class MeterSigGrp;
class Octave;
class Pedal;
class ScoreDef;
class Section;
class Slur;
class StaffGrp;
class Tempo;
class Tie;
class Trill;

//----------------------------------------------------------------------------
// namespace for local MusicXML classes
//----------------------------------------------------------------------------

#ifndef NO_MUSICXML_SUPPORT

namespace musicxml {

    struct OpenSlur {
        OpenSlur(int measureCount, curvature_CURVEDIR curvedir)
        {
            m_measureCount = measureCount;
            m_curvedir = curvedir;
        }

        int m_measureCount;
        curvature_CURVEDIR m_curvedir;
    };

    template <typename Key, typename Start, typename Stop> class Spanners {
    public:
        explicit Spanners(std::function<void(const Start &, const Stop &)> join) : m_join(join) {}

        void Open(const Key &key, const Start &start)
        {
            typename std::vector<std::pair<Key, Stop>>::iterator stop = std::find_if(m_stops.begin(), m_stops.end(),
                [&key](const std::pair<Key, Stop> &waiting) { return waiting.first == key; });
            if (stop == m_stops.end()) {
                m_starts.push_back({ key, start });
                return;
            }
            m_join(start, stop->second);
            m_stops.erase(stop);
        }

        void Close(const Key &key, const Stop &stop)
        {
            typename std::vector<std::pair<Key, Start>>::reverse_iterator latest = std::find_if(m_starts.rbegin(),
                m_starts.rend(), [&key](const std::pair<Key, Start> &open) { return open.first == key; });
            if (latest == m_starts.rend()) {
                m_stops.push_back({ key, stop });
                return;
            }
            m_join(latest->second, stop);
            m_starts.erase(std::next(latest).base());
        }

        void CloseAll(const Key &key, const Stop &stop)
        {
            typename std::vector<std::pair<Key, Start>>::iterator closed = std::stable_partition(m_starts.begin(),
                m_starts.end(), [&key](const std::pair<Key, Start> &open) { return open.first != key; });
            if (closed == m_starts.end()) {
                m_stops.push_back({ key, stop });
                return;
            }
            std::for_each(closed, m_starts.end(),
                [this, &stop](const std::pair<Key, Start> &open) { m_join(open.second, stop); });
            m_starts.erase(closed, m_starts.end());
        }

        std::vector<std::pair<Key, Start>> DropStarts() { return std::exchange(m_starts, {}); }
        std::vector<std::pair<Key, Stop>> DropStops() { return std::exchange(m_stops, {}); }

    private:
        std::function<void(const Start &, const Stop &)> m_join;
        std::vector<std::pair<Key, Start>> m_starts;
        std::vector<std::pair<Key, Stop>> m_stops;
    };

    struct OpenSpanner {
        OpenSpanner(const int &dirN, const int &lastMeasureCount)
        {
            m_dirN = dirN;
            m_lastMeasureCount = lastMeasureCount;
        }

        int m_dirN;
        int m_lastMeasureCount;
    };

    struct SungNote {
        std::pair<int, int> m_time;
        int m_end;
        LayerElement *m_element;
        std::set<int> m_verses;
        std::set<int> m_extenderStops;
    };

    struct Syllable {
        std::pair<int, int> m_staffLayerN;
        int m_verseN;
        data_STAFFREL m_place;
        std::pair<int, int> m_time;
    };

    struct Extender {
        std::pair<int, int> m_staffLayerN;
        size_t m_sungNote;
        int m_verseN;
        data_STAFFREL m_place;
    };

    struct OpenArpeggio {
        OpenArpeggio(const int &arpegN, const Fraction &timeStamp)
        {
            m_arpegN = arpegN;
            m_timeStamp = timeStamp;
        }

        int m_arpegN;
        Fraction m_timeStamp;
    };

    struct EndingInfo {
        EndingInfo() {}

        EndingInfo(const std::string &number, const std::string &type, const std::string &text)
        {
            m_number = number;
            m_type = type;
            m_text = text;
        }

        std::string m_number;
        std::string m_type;
        std::string m_text;
    };

    struct RepeatInfo {
        RepeatInfo()
        {
            m_times = 1;
            m_afterJump = false;
        }

        RepeatInfo(int times, bool afterJump)
        {
            m_times = times;
            m_afterJump = afterJump;
        }

        int m_times;
        bool m_afterJump;
    };

    struct JumpInfo {
        typedef enum { NONE = 0, DALSEGNO, DACAPO, TOCODA } JUMPTYPE;

        JumpInfo() { m_jump = NONE; }
        JumpInfo(JUMPTYPE jump, const std::string &label, const std::list<int> &times)
        {
            m_label = label;
            m_jump = jump;
            m_times = times;
        }
        JumpInfo(JUMPTYPE jump, const std::list<int> &times)
        {
            m_jump = jump;
            m_times = times;
        }
        JumpInfo(JUMPTYPE jump) { m_jump = jump; }

        std::string m_label;
        JUMPTYPE m_jump;
        std::list<int> m_times;
    };

    struct FineInfo {
        FineInfo() { m_fine = false; }
        FineInfo(bool fine, const std::list<int> &times)
        {
            m_fine = fine;
            m_times = times;
        }

        bool m_fine;
        std::list<int> m_times;
    };

    struct SectionInfo {
        SectionInfo(bool repeatStart = false)
        {
            m_visited = 0;
            m_played = 0;
            m_classId = SECTION;
            m_target = NULL;
            m_repeatStart = repeatStart;
        }
        SectionInfo(const EndingInfo &endingInfo)
        {
            m_visited = 0;
            m_played = 0;
            m_classId = ENDING;
            m_target = NULL;
            m_endingInfo = endingInfo;
            m_repeatStart = false;
        }
        SectionInfo(const RepeatInfo &repeatInfo)
        {
            m_visited = 0;
            m_played = 0;
            m_classId = SECTION;
            m_target = NULL;
            m_repeatInfo = repeatInfo;
            m_repeatStart = false;
        }

        void merge(const EndingInfo &endingInfo)
        {
            m_classId = ENDING;
            m_endingInfo = endingInfo;
        }

        ClassId m_classId;
        Object *m_target;
        std::string m_label;
        EndingInfo m_endingInfo;
        RepeatInfo m_repeatInfo;
        bool m_repeatStart;
        JumpInfo m_jumpInfo;
        FineInfo m_fineInfo;
        int m_visited; // times visited (a repeat counts once)
        int m_played; // times played (each pass counted separately)
    };

    struct ClefChange {
        ClefChange(int measureCount, Staff *staff, Layer *layer, Clef *clef, const int &scoreOnset, bool afterBarline)
        {
            m_measureCount = measureCount;
            m_staff = staff;
            m_layer = layer;
            m_clef = clef;
            m_scoreOnset = scoreOnset;
            m_afterBarline = afterBarline;
        }

        int m_measureCount;
        Staff *m_staff;
        Layer *m_layer;
        Clef *m_clef;
        int m_scoreOnset; // the score position of clef change
        bool m_afterBarline = false; // musicXML attribute
    };

    struct OpenTie {
        OpenTie(Tie *tie, Note *note, int layerNum)
        {
            m_tie = tie;
            m_note = note;
            m_layerNum = layerNum;
        }

        Tie *m_tie = NULL;
        Note *m_note = NULL;
        int m_layerNum = 0;
    };

    struct CloseTie {
        CloseTie(Note *note, int layerNum)
        {
            m_note = note;
            m_layerNum = layerNum;
        }

        Note *m_note = NULL;
        int m_layerNum = 0;
    };

    struct Accidental {
        Accidental()
        {
            m_accid = ACCIDENTAL_WRITTEN_NONE;
            m_glyphName = "";
            m_glyphAuth = "";
        }

        Accidental(data_ACCIDENTAL_WRITTEN accid, std::string glyphName, std::string glyphAuth)
        {
            m_accid = accid;
            m_glyphName = glyphName;
            m_glyphAuth = glyphAuth;
        }

        data_ACCIDENTAL_WRITTEN m_accid;
        std::string m_glyphName;
        std::string m_glyphAuth;
    };
} // namespace musicxml

#endif // NO_MUSICXML_SUPPORT

//----------------------------------------------------------------------------
// MusicXmlInput
//----------------------------------------------------------------------------

class MusicXmlInput : public Input {
public:
    // constructors and destructors
    MusicXmlInput(Doc *doc);
    virtual ~MusicXmlInput();

private:
    /*
     * Objects that were not successfully added and should be destroyed at the end of the import
     */
    ListOfObjects m_garbage;

#ifndef NO_MUSICXML_SUPPORT
public:
    bool Import(const std::string &musicxml) override;

    /*
     * @name Public methods for converting MusicXML values to MEI attributes.
     */
    ///@{
    static data_ACCIDENTAL_WRITTEN ConvertAccidentalToAccid(const std::string &value);
    ///@}

private:
    /*
     * Top level method called from ImportFile or Import
     */
    bool ReadMusicXml(pugi::xml_node root);

    /*
     * Method to fill MEI header with title
     */
    void ReadMusicXmlTitle(pugi::xml_node title);

    /*
     * @name Top level methods for reading MusicXML part and measure elements.
     */
    ///@{
    bool ReadMusicXmlPart(pugi::xml_node node, Section *section, short int nbStaves, const short int staffOffset);
    bool ReadMusicXmlMeasure(pugi::xml_node node, Section *section, Measure *measure, short int nbStaves,
        const short int staffOffset, int index);
    ///@}

    /*
     * Methods for reading the first MusicXML attributes element as MEI staffDef.
     * Returns the number of staves in the part.
     * Attaches instrDef to the staff group or staff definition. The caller deletes it if it remains unattached.
     */
    short int ReadMusicXmlPartAttributesAsStaffDef(
        pugi::xml_node node, StaffGrp *staffGrp, const short int staffOffset, InstrDef *instrDef);

    /** Read instrument assignments that remain consistent for a staff and voice throughout the part. */
    void ReadMusicXmlLayerInstruments(
        pugi::xml_node scorePart, pugi::xml_node part, StaffGrp *staffGrp, int nbStaves, int staffOffset);

    /*
     * @name Methods for reading the content of a MusicXML measure.
     */
    ///@{
    void ReadMusicXmlAttributes(pugi::xml_node, Section *section, Measure *measure);
    void ReadMusicXmlBackup(pugi::xml_node, Measure *measure, const std::string &measureNum);
    void ReadMusicXmlBarLine(pugi::xml_node, Measure *measure);
    void ReadMusicXmlDirection(
        pugi::xml_node, Measure *measure, const std::string &measureNum, const short int staffOffset, Section *section);
    void ReadMusicXmlFigures(pugi::xml_node, Measure *measure);
    void ReadMusicXmlForward(pugi::xml_node, Measure *measure, const std::string &measureNum);
    void ReadMusicXmlHarmony(pugi::xml_node, Measure *measure);
    void ReadMusicXmlNote(pugi::xml_node, Measure *measure, const short int staffOffset, Section *section);
    void ReadMusicXmlPrint(pugi::xml_node, Section *section);
    void ReadMusicXmlSound(pugi::xml_node, Measure *measure, Section *section);
    bool ReadMusicXmlBeamsAndTuplets(const pugi::xml_node &node, Layer *layer, bool isChord);
    void ReadMusicXmlTupletStart(const pugi::xml_node &node, const pugi::xml_node &tupletStart, Layer *layer);
    void ReadMusicXmlBeamStart(const pugi::xml_node &node, const pugi::xml_node &beamStart, Layer *layer);
    void ReadMusicXMLMeterSig(const pugi::xml_node &node, Object *parent);
    void ReadMusicXmlTies(const pugi::xml_node &node, Layer *layer, Note *note, Measure *measure);
    ///@}

    /**
     * Process all clef change queue and add clefs to corresponding places in the score
     */
    void ProcessClefChangeQueue(Section *section);

    /**
     * Find the measure created for a given measure count (document position within the part).
     * Measure numbers are not unique, so control elements and clef changes resolve their
     * measure by count instead.
     */
    Measure *FindMeasureByCount(int measureCount) const;

    /**
     * Add clef changes to all layers of a given measure, staff, and time stamp
     */
    void AddClefs(Measure *measure, const musicxml::ClefChange &clefChange);

    /**
     * Add clef as layer element to specified layer and #sameas clefs to previous layers, if needed
     */
    void InsertClefToLayer(Staff *staff, Layer *layer, Clef *clef, int scoreOnSet);

    /*
     * @name Helper function to insert clef into correct position in layer/other parent based on the insertAfter
     * variable.
     */
    ///@{
    void InsertClefIntoObject(Object *layerElement, Clef *clef, Layer *layer, int scoreOnset, bool insertAfter);
    void InsertClefIntoObject(Object *parent, Clef *clef, Object *relevantChild, bool insertAfter);
    ///@}

    /*
     * Add a Measure to the section.
     * If the measure already exists it will move all its content.
     * The measure can contain only staves. Other elements must be stacked on m_floatingElements.
     */
    void AddMeasure(Section *section, Measure *measure, int i);

    /*
     * Add a Layer element to the layer or to the LayerElement at the top of m_elementStack.
     */
    void AddLayerElement(Layer *layer, LayerElement *element, int duration = 0);

    /*
     * Add an accidental to a note.
     */
    void AddAccidental(pugi::xml_node accidental, Note *note);

    /*
     * Returns the appropriate layer for a node looking at its MusicXML staff and voice elements.
     */
    Layer *SelectLayer(pugi::xml_node node, Measure *measure);

    /*
     * Returns the appropriate first layer of a staff.
     */
    Layer *SelectLayer(short int staffNb, Measure *measure);

    /*
     * Returns the layer with \@n=layerNb on the staff.
     * Creates the layer if not found.
     */
    Layer *SelectLayer(short int layerNb, Staff *staff);

    /*
     * @name Methods for converting the content of MusicXML attributes.
     */
    ///@{
    Clef *ConvertClef(const pugi::xml_node &clef);
    KeySig *ConvertKey(const pugi::xml_node &key);
    static std::set<data_PITCHNAME> ConvertKeyAlteredPitches(const pugi::xml_node &key);
    ///@}

    /*
     * Remove the last ClassId element on top of m_elementStack.
     * For example, when closing a beam, we need to remove it from the stack, but it is not
     * necessary the top one (for example we can have an opened chord there).
     */
    void RemoveLastFromStack(ClassId classId, Layer *layer);

    /**
     * Check if element of classId type is present on the specified layer
     */
    bool IsInStack(ClassId classId, Layer *layer);

    /*
     * @name Helper methods for checking presence of values of attributes or elements
     */
    ///@{
    bool HasAttributeWithValue(const pugi::xml_node node, const std::string &attribute, const std::string &value) const;
    bool IsElement(const pugi::xml_node node, const std::string &name) const;
    bool HasContentWithValue(const pugi::xml_node node, const std::string &value) const;
    ///@}

    /*
     * @name Helper methods to work with sections and expansions.
     */
    ///@{
    bool MeasureInExistingSection(const Measure *measure) const;
    void CreateExpansion(Section *section);
    ///@}

    /*
     * @name Helper methods for retrieving attribute values or element content
     */
    ///@{
    std::string GetContent(const pugi::xml_node node) const;
    std::string GetContentOfChild(const pugi::xml_node node, const std::string &child) const;
    ///@}

    /*
     * Set m_measureDuration from the current divisions and meter; call it whenever one of them changes
     */
    void UpdateMeasureDuration();

    /*
     * @name Methods for opening and closing ties.
     * Opened ties are stacked together with musicxml::OpenTie objects.
     */
    ///@{
    void OpenTie(Note *note, Tie *tie, int layerNum);
    void CloseTie(Note *note, int layerNum);
    void CloseBeamSpan(Staff *staff, Layer *layer, LayerElement *element);
    void MatchTies(bool matchLayers);
    bool MatchTieNotes(const Note *start, const Note *end) const;
    ///@}

    /*
     * @name Methods for ending lyric extenders without an <extend type="stop"/>
     */
    ///@{
    void EndExtenders();
    void EndExtender(const musicxml::Extender &extender);
    bool HasExtenderStop(const musicxml::Extender &extender) const;
    std::pair<int, int> NextSyllableInOtherLayer(const musicxml::Extender &extender) const;
    bool FollowsWithoutGap(const musicxml::SungNote &previous, const musicxml::SungNote &next) const;
    void AddEmptySyl(LayerElement *element, int verseN) const;
    ///@}

    /*
     * @name Helper methods for rendering text elements
     */
    ///@{
    std::string GetWordsOrDynamicsText(const pugi::xml_node node) const;
    void TextRendition(const pugi::xpath_node_set words, ControlElement *element) const;
    std::string StyleLabel(pugi::xml_node display);
    void PrintMetronome(pugi::xml_node metronome, Tempo *tempo);
    ///@}

    /*
     * @name Helper methods for filling in space elements
     */
    ///@{
    void FillSpace(Layer *layer, int dur, bool withClefs = false, int processed = 0);
    ///@}

    /*
     * @name Helper method for generating additional IDs
     */
    ///@{
    void GenerateID(pugi::xml_node node);
    ///@}

    /*
     * @name Helper method for meterSigGrp. Separates beat/beat-type into MeterSig and adds them to the MeterSigGrp.
     * Returns total meterCount and meterUnit for the group
     */
    ///@{
    std::pair<std::vector<int>, int> GetMeterSigGrpValues(const pugi::xml_node &node, MeterSigGrp *parent);
    ///@}

    /*
     * @name Helper method for multirests. Returns number of measure hidden by MRest before
     * measure with certain index
     */
    ///@{
    int GetMrestMeasuresCountBeforeIndex(int index) const;
    ///@}

    /*
     * @name Helper method for multirests. Checks whether measure should be hidden as part of MRest
     */
    ///@{
    bool IsMultirestMeasure(int index) const;
    ///@}

    /*
     * @name Helper method for styling fermatas
     */
    ///@{
    void SetFermataExternalSymbols(Fermata *fermata, const std::string &shape);
    void ShapeFermata(Fermata *fermata, pugi::xml_node node);
    ///@}

    /*
     * @name Helper method for getting glyph numbers for ornaments based on approach/depart attributes
     */
    ///@{
    std::string GetOrnamentGlyphNumber(int attributes) const;
    ///@}

    /*
     * @name Helper method for setting \@staff attribute for chords
     */
    ///@{
    void SetChordStaff(Layer *layer);
    ///@}

    /**
     * @name Find or create a ScoreDef before the given measure
     */
    ///@{
    ScoreDef *GetOrCreateLastScoreDef(Section *section);
    ///@}

    /*
     * @name Helper for detecting the slur curve direction
     */
    static curvature_CURVEDIR CombineCurvedir(curvature_CURVEDIR startDir, curvature_CURVEDIR stopDir);

    /*
     * @name Methods for converting MusicXML values to MEI attributes.
     */
    ///@{
    static data_ACCIDENTAL_GESTURAL ConvertAlterToAccid(const float value);
    static data_ARTICULATION ConvertArticulations(const std::string &value);
    static data_BARRENDITION ConvertStyleToRend(const std::string &value, const bool repeat);
    static data_BOOLEAN ConvertWordToBool(const std::string &value);
    static data_DURATION ConvertTypeToDur(const std::string &value);
    static data_HEADSHAPE ConvertNotehead(const std::string &value);
    static data_LINESTARTENDSYMBOL ConvertLineEndSymbol(const std::string &value);
    static data_MIDIVALUE ConvertDynamicsToMidiVal(const float dynamics);
    static data_PITCHNAME ConvertStepToPitchName(const std::string &value);
    static data_TEXTRENDITION ConvertEnclosure(const std::string &value);
    static beamRend_FORM ConvertBeamFanToForm(const std::string &value);
    static curvature_CURVEDIR InferCurvedir(const pugi::xml_node slurOrTie);
    static fermataVis_SHAPE ConvertFermataShape(const std::string &value);
    static pedalLog_DIR ConvertPedalTypeToDir(const std::string &value);
    static repeatMarkLog_FUNC ConvertJumpType(const std::string &value);
    static sylLog_CON ConvertElisionToCon(const pugi::xml_node elision);
    static tupletVis_NUMFORMAT ConvertTupletNumberValue(const std::string &value);
    static std::u32string ConvertTypeToVerovioText(const std::string &value);
    static std::string ConvertAlterToSymbol(const std::string &value, bool plusMinus = false);
    static std::string ConvertKindToSymbol(const std::string &value);
    static std::string ConvertKindToText(const std::string &value);
    static std::string ConvertDegreeToText(const pugi::xml_node harmony);
    static std::string ConvertFigureGlyph(const std::string &value);
    ///@}

    /*
     * @name Methods for converting between MusicXML <pitch> and MIDI note numbers.
     */
    ///@{
    static int PitchToMidi(const std::string &step, int alter, int octave);
    static void MidiToPitch(int midi, std::string &step, int &alter, int &octave);
    ///@}

    /*
     * @name Helper to create a string from pitch/alter values.
     */
    static std::string PitchAlterToString(data_PITCHNAME pname, float alter);

public:
    //
private:
    /* octave offset */
    std::vector<int> m_octDis;
    /* measure repeats */
    bool m_mRpt = false;
    /* measure repeats */
    bool m_slash = false;
    /* MIDI ticks */
    int m_ppq = -1;
    /* measure time */
    int m_durTotal = 0;
    /* measure time */
    int m_durFb = 0;
    /* meter signature */
    std::vector<int> m_meterCount = { 4 };
    int m_meterUnit = 4;
    MeterCountSign m_meterSign = MeterCountSign::None;
    /* number of m_meterUnit in a measure (MeterSig::GetTotalCount) */
    int m_meterTotalCount = 4;
    /* duration of a full measure in the current meter, in divisions (0 while unknown) */
    double m_measureDuration = 0.0;
    /* part information */
    Label *m_label = NULL;
    LabelAbbr *m_labelAbbr = NULL;
    /* MIDI keys of unpitched notes per part and instrument id ("" for a part with a single instrument) */
    std::map<std::string, std::map<std::string, int>> m_unpitchedKeys;
    /* LastElementID */
    std::string m_ID;
    /* A map of stacks for piling open LayerElements (beams, tuplets, chords, btrem, ftrem) separately per layer */
    std::map<Layer *, std::vector<LayerElement *>> m_elementStackMap;
    /* A maps of time stamps (score time) to indicate write pointer of a given layer */
    std::map<Layer *, int> m_layerEndTimes;
    std::map<Layer *, std::multimap<int, LayerElement *>> m_layerTimes;
    /* Verse numbers with a pending <extend type="stop"/> per staff/layer @n, to anchor on the following note */
    std::map<std::pair<int, int>, std::set<int>> m_pendingExtenderStops;
    std::map<std::pair<int, int>, std::vector<musicxml::SungNote>> m_sungNotes;
    std::vector<musicxml::Syllable> m_syllables;
    std::vector<musicxml::Extender> m_extenders;
    std::map<int, int> m_measureEnds;
    /* Verse numbers of lyric numbers that are not integers (e.g. "part1verse2") in the current part */
    std::map<std::string, int> m_lyricNumbers;
    /* To remember layer of last element (note) to handle chords */
    Layer *m_prevLayer = NULL;
    /* To remember current layer to properly handle layers/staves/cross-staff elements */
    Layer *m_currentLayer = NULL;
    bool m_isLayerInitialized = false;
    musicxml::Spanners<int, std::pair<Slur *, musicxml::OpenSlur>, std::pair<LayerElement *, curvature_CURVEDIR>>
        m_slurs;
    /* The stack for open ties */
    std::vector<musicxml::OpenTie> m_tieStack;
    /* The stack for tie stops that might come before that tie was opened */
    std::vector<musicxml::CloseTie> m_tieStopStack;
    /* The stack for hairpins */
    std::vector<std::pair<Hairpin *, musicxml::OpenSpanner>> m_hairpinStack;
    /* The stack for hairpin stops that might occur before a hairpin was started staffNumber, tStamp2, (hairpinNumber,
     * measureCount) */
    std::vector<std::tuple<int, double, musicxml::OpenSpanner>> m_hairpinStopStack;
    /* The stack for the beamspans with numbers of staff/layer where starting element is located*/
    std::vector<std::pair<BeamSpan *, std::pair<int, int>>> m_beamspanStack;
    std::vector<std::pair<BracketSpan *, musicxml::OpenSpanner>> m_bracketStack;
    std::vector<std::pair<Trill *, musicxml::OpenSpanner>> m_trillStack;
    /* Current section/ending info for start/stop */
    std::optional<musicxml::SectionInfo> m_sectionStart;
    std::optional<musicxml::SectionInfo> m_sectionStop;
    std::optional<musicxml::JumpInfo> m_jumpInfo;
    std::optional<musicxml::FineInfo> m_fineInfo;
    /* The list of sections/endings to be inserted at the end of XML import */
    std::vector<std::pair<musicxml::SectionInfo, std::vector<Measure *>>> m_sections;
    musicxml::Spanners<std::pair<int, int>, std::pair<ControlElement *, int>, std::pair<int, double>> m_dashes;
    /* The stacks for ControlElements */
    std::vector<Dir *> m_dirStack;
    std::vector<Dynam *> m_dynamStack;
    musicxml::Spanners<std::pair<int, std::string>, Gliss *, std::string> m_glisses;
    std::vector<Harm *> m_harmStack;
    std::vector<Octave *> m_octaveStack;
    std::vector<Pedal *> m_pedalStack;
    std::vector<Tempo *> m_tempoStack;
    /*
     * The stack of floating elements (tie, slur, etc.) to be added at the
     * end of each measure, keyed by the measure count (document position)
     */
    std::vector<std::pair<int, ControlElement *>> m_controlElements;
    /* stack of clef changes to be inserted to all layers of a given staff */
    std::deque<musicxml::ClefChange> m_clefChangeQueue;
    /* stack of new arpeggios that get more notes added. */
    std::vector<std::pair<Arpeg *, musicxml::OpenArpeggio>> m_ArpeggioStack;
    /* a map for the measure counts storing the index of each measure created */
    std::map<Measure *, int> m_measureCounts;
    /* measure rests */
    std::map<int, int> m_multiRests;
    /* a map of pitch/alter values to their corresponding accidental(s) */
    std::map<std::string, std::vector<musicxml::Accidental>> m_alterAccids;
    /* the pitches altered by the current key signature, by staff number */
    std::map<int, std::set<data_PITCHNAME>> m_keyAlteredPitches;
    /* A flag indicating we had a clef change */
    int m_clefChanged = 0;

#endif // NO_MUSICXML_SUPPORT
};

} // namespace vrv

#endif // __VRV_IOMUSXMLINPUT_H__
