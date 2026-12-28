/////////////////////////////////////////////////////////////////////////////
// Name:        editortoolkit_cmn.cpp
// Author:      Laurent Pugin, Juliette Regimbal, Zoe McLennan
// Created:     04/06/2019
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#include "editortoolkit_cmn.h"

//--------------------------------------------------------------------------------

#include <locale>
#include <set>

//--------------------------------------------------------------------------------

#include "alignfunctor.h"
#include "comparison.h"
#include "cursor.h"
#include "gracegrp.h"
#include "layer.h"
#include "miscfunctor.h"
#include "note.h"
#include "rest.h"
#include "scoredef.h"
#include "scoreorpartelement.h"
#include "staff.h"
#include "tie.h"
#include "tuplet.h"

#ifndef NO_EDIT_SUPPORT

namespace vrv {

EditorToolkitCMN::EditorToolkitCMN(Doc *doc, View *view) : EditorToolkitShared(doc, view) {}

EditorToolkitCMN::~EditorToolkitCMN() {}

bool EditorToolkitCMN::ParseEditorCMNAction(const nlohmann::json &json)
{
    std::string action = json.at("action").get<std::string>();

    if (action == "insertCursorByDur") {
        data_DURATION dur;
        int dots;
        if (this->ParseInsertCursorByDurAction(json.at("param"), dur, dots)) {
            this->PrepareUndo();
            return (this->InsertCursorByDur(dur, dots));
        }
        LogWarning("Could not parse the insertCursorByDur action");
    }
    else if (action == "insertCursorByPitch") {
        data_PITCHNAME pname;
        int oct;
        data_ACCIDENTAL_WRITTEN accid;
        int midi;
        if (this->ParseInsertCursorByPitchAction(json.at("param"), pname, oct, accid, midi)) {
            this->PrepareUndo();
            return (this->InsertCursorByPitch(pname, oct, accid, midi));
        }
        LogWarning("Could not parse the insertCursorByPitch action");
    }
    else if (action == "insertCursorByType") {
        CursorInsertType insertType;
        if (this->ParseInsertCursorByTypeAction(json.at("param"), insertType)) {
            this->PrepareUndo();
            return (this->InsertCursorByType(insertType));
        }
        LogWarning("Could not parse the insertCursorByType action");
    }
    else if (action == "insertCursorContainer") {
        ClassId container;
        if (this->ParseInsertCursorContainerAction(json.at("param"), container)) {
            this->PrepareUndo();
            return (this->InsertCursorContainer(container));
        }
        LogWarning("Could not parse the insertCursorContainer action");
    }
    else if (action == "insertMeasure") {
        std::string elementId;
        int number;
        bool insertBefore;
        if (this->ParseInsertMeasureAction(json.at("param"), elementId, number, insertBefore)) {
            this->PrepareUndo();
            return (this->InsertMeasure(elementId, number, insertBefore));
        }
        LogWarning("Could not parse the insertMeasure action");
    }
    else if (action == "insertScoreDef") {
        std::string elementId;
        bool insertBefore;
        if (this->ParseInsertScoreDefAction(json.at("param"), elementId, insertBefore)) {
            this->PrepareUndo();
            return (this->InsertScoreDef(elementId, insertBefore));
        }
        LogWarning("Could not parse the insertScoreDef action");
    }
    else if (action == "insertNote") {
        std::string elementId;
        data_PITCHNAME pname;
        int oct;
        data_ACCIDENTAL_WRITTEN accid;
        data_ACCIDENTAL_GESTURAL accidGes;
        data_DURATION dur;
        int dots;
        bool chordMode;
        if (this->ParseInsertNoteAction(
                json.at("param"), elementId, pname, oct, accid, accidGes, dur, dots, chordMode)) {
            this->PrepareUndo();
            return (this->InsertNote(elementId, pname, oct, accid, accidGes, dur, dots, chordMode));
        }
        LogWarning("Could not parse the insertNote action");
    }
    else if (action == "insertRest") {
        std::string elementId;
        data_DURATION dur;
        int dots;
        if (this->ParseInsertRestAction(json.at("param"), elementId, dur, dots)) {
            this->PrepareUndo();
            return (this->InsertRest(elementId, dur, dots));
        }
        LogWarning("Could not parse the insertRest action");
    }
    else if (action == "resetCursorContainer") {
        ClassId container;
        if (this->ParseResetCursorContainerAction(json.at("param"), container)) {
            this->PrepareUndo();
            return (this->ResetCursorContainer(container));
        }
        LogWarning("Could not parse the resetCursorContainer action");
    }
    return false;
}

bool EditorToolkitCMN::ParseInsertCursorByDurAction(const nlohmann::json &param, data_DURATION &dur, int &dots)
{
    dur = DURATION_NONE;
    dots = VRV_UNSET;
    Note noteConverter;

    if (!(param.contains("dur") && param.at("dur").is_string())) return false;
    dur = noteConverter.AttDurationLog::StrToDuration(param.at("dur").get<std::string>());

    if (param.contains("dots") && param.at("dots").is_number()) dots = param.at("dots").get<double>();

    return true;
}

bool EditorToolkitCMN::ParseInsertCursorByPitchAction(
    const nlohmann::json &param, data_PITCHNAME &pname, int &oct, data_ACCIDENTAL_WRITTEN &accid, int &midi)
{
    pname = PITCHNAME_NONE;
    oct = VRV_UNSET;
    accid = ACCIDENTAL_WRITTEN_NONE;
    midi = VRV_UNSET;
    Note noteConverter;
    Accid accidConverter;

    // At least one of the two
    if (param.contains("pname") && param.at("pname").is_string()) {
        pname = noteConverter.AttPitch::StrToPitchname(param.at("pname").get<std::string>());
    }
    else if (param.contains("midi") && param.at("midi").is_number()) {
        midi = param.at("midi").get<double>();
    }
    else {
        return false;
    }

    if (param.contains("oct") && param.at("oct").is_number()) oct = param.at("oct").get<double>();
    if (param.contains("accid") && param.at("accid").is_string())
        accid = accidConverter.AttAccidental::StrToAccidentalWritten(param.at("accid").get<std::string>());

    return true;
}

bool EditorToolkitCMN::ParseInsertCursorByTypeAction(const nlohmann::json &param, CursorInsertType &insertType)
{
    insertType = CursorInsertType::CURSOR_INSERT_NONE;

    if (!(param.contains("type") && param.at("type").is_string())) return false;

    if (param.at("type").get<std::string>() == "note") {
        insertType = CURSOR_INSERT_NOTE;
    }
    else if (param.at("type").get<std::string>() == "rest") {
        insertType = CURSOR_INSERT_REST;
    }
    else if (param.at("type").get<std::string>() == "tie") {
        insertType = CURSOR_INSERT_TIE;
    }
    else if (param.at("type").get<std::string>() == "copy") {
        insertType = CURSOR_INSERT_COPY;
    }
    else {
        return false;
    }
    return true;
}

bool EditorToolkitCMN::ParseInsertCursorContainerAction(const nlohmann::json &param, ClassId &container)
{
    container = OBJECT;

    if (!(param.contains("container") && param.at("container").is_string())) return false;

    if (param.at("container").get<std::string>() == "tuplet") {
        container = TUPLET;
    }
    else if (param.at("container").get<std::string>() == "graceGrp") {
        container = GRACEGRP;
    }
    else if (param.at("container").get<std::string>() == "beam") {
        container = BEAM;
    }
    else {
        return false;
    }
    return true;
}

bool EditorToolkitCMN::ParseInsertMeasureAction(
    const nlohmann::json &param, std::string &elementId, int &number, bool &insertBefore)
{
    number = 0;
    elementId = "";
    insertBefore = false;

    if (param.contains("elementId") && param.at("elementId").is_string())
        elementId = param.at("elementId").get<std::string>();
    if (!(param.contains("number") && param.at("number").is_number())) return false;
    number = param.at("number").get<double>();
    if (param.contains("insertBefore") && param.at("insertBefore").is_boolean())
        insertBefore = param.at("insertBefore").get<bool>();

    return true;
}

bool EditorToolkitCMN::ParseInsertScoreDefAction(
    const nlohmann::json &param, std::string &elementId, bool &insertBefore)
{
    insertBefore = false;

    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();
    if (elementId.empty()) return false;
    if (param.contains("insertBefore") && param.at("insertBefore").is_boolean())
        insertBefore = param.at("insertBefore").get<bool>();

    return true;
}

bool EditorToolkitCMN::ParseInsertNoteAction(const nlohmann::json &param, std::string &elementId, data_PITCHNAME &pname,
    int &oct, data_ACCIDENTAL_WRITTEN &accid, data_ACCIDENTAL_GESTURAL &accidGes, data_DURATION &dur, int &dots,
    bool &chordMode)
{
    chordMode = false;
    pname = PITCHNAME_NONE;
    oct = VRV_UNSET;
    accid = ACCIDENTAL_WRITTEN_NONE;
    accidGes = ACCIDENTAL_GESTURAL_NONE;
    dur = DURATION_NONE;
    dots = VRV_UNSET;
    Note noteConverter;
    Accid accidConverter;

    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();
    if (!(param.contains("pname") && param.at("pname").is_string())) return false;
    pname = noteConverter.AttPitch::StrToPitchname(param.at("pname").get<std::string>());
    if (!(param.contains("oct") && param.at("oct").is_number())) return false;
    oct = param.at("oct").get<double>();

    if (param.contains("accid") && param.at("accid").is_string())
        accid = accidConverter.AttAccidental::StrToAccidentalWritten(param.at("accid").get<std::string>());
    if (param.contains("accidGes") && param.at("accidGes").is_string())
        accidGes = accidConverter.AttAccidentalGes::StrToAccidentalGestural(param.at("accidGes").get<std::string>());

    // At least one of the two
    if (!(param.contains("dur") && param.at("dur").is_string())
        && !(param.contains("chordMode") && param.at("chordMode").is_boolean()))
        return false;

    if (param.contains("dur") && param.at("dur").is_string())
        dur = noteConverter.AttPitch::StrToDuration(param.at("dur").get<std::string>());

    if (param.contains("dots") && param.at("dots").is_number()) dots = param.at("dots").get<double>();

    if (param.contains("chordMode") && param.at("chordMode").is_boolean())
        chordMode = param.at("chordMode").get<bool>();

    return true;
}

bool EditorToolkitCMN::ParseInsertRestAction(
    const nlohmann::json &param, std::string &elementId, data_DURATION &dur, int &dots)
{
    dur = DURATION_NONE;
    dots = VRV_UNSET;
    Note noteConverter;

    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();

    if (!(param.contains("dur") && param.at("dur").is_string())) return false;
    dur = noteConverter.AttPitch::StrToDuration(param.at("dur").get<std::string>());

    if (param.contains("dots") && param.at("dots").is_number()) dots = param.at("dots").get<double>();

    return true;
}

bool EditorToolkitCMN::ParseResetCursorContainerAction(const nlohmann::json &param, ClassId &container)
{
    container = OBJECT;

    if (!(param.contains("container") && param.at("container").is_string())) return false;

    if (param.at("container").get<std::string>() == "tuplet") {
        container = TUPLET;
    }
    else if (param.at("container").get<std::string>() == "graceGrp") {
        container = GRACEGRP;
    }
    else if (param.at("container").get<std::string>() == "beam") {
        container = BEAM;
    }
    else {
        return false;
    }
    return true;
}

bool EditorToolkitCMN::InsertCursorByDur(data_DURATION dur, int dots)
{
    if (!this->InsertMode()) return false;

    if (m_cursor->GetInputMode() != Cursor::InputMode::PITCH_FIRST) return false;

    data_PITCHNAME pname = (m_cursor->HasPname()) ? m_cursor->GetPname() : PITCHNAME_c;
    int oct = (m_cursor->HasOct()) ? m_cursor->GetOct() : 3;
    auto [accid, accidGes] = m_cursor->GetAccidValue();

    if (dots == VRV_UNSET && m_cursor->HasDots()) dots = m_cursor->GetDots();

    std::string id = m_cursor->GetID();

    if (m_cursor->IsTieMode()) {
        return this->CopyCursorPosition(dur, dots, (m_cursor->GetTieMode() == Cursor::TieMode::TIE));
    }
    else if (m_cursor->IsRestMode()) {
        return this->InsertRest(id, dur, dots);
    }
    else {
        return this->InsertNote(id, pname, oct, accid, accidGes, dur, dots, m_cursor->IsChordMode());
    }
}

bool EditorToolkitCMN::InsertCursorByPitch(data_PITCHNAME pname, int oct, data_ACCIDENTAL_WRITTEN accid, int midi)
{
    if (!this->InsertMode()) return false;

    if (m_cursor->GetInputMode() != Cursor::InputMode::DURATION_FIRST) return false;

    if (midi != VRV_UNSET) {
        std::string placeholder = m_cursor->GetID();
        this->UpdatePitch(placeholder, PITCHNAME_NONE, VRV_UNSET, ACCIDENTAL_WRITTEN_NONE, midi);
        pname = m_cursor->GetPname();
        oct = VRV_UNSET;
        accid = ACCIDENTAL_WRITTEN_NONE;
    }

    if (oct == VRV_UNSET) oct = m_cursor->GetOct();

    // Since we did not know the pitch yet we need to calculate that actual accid
    if (pname != PITCHNAME_NONE) m_cursor->SetPname(pname);

    data_ACCIDENTAL_GESTURAL accidGes = ACCIDENTAL_GESTURAL_NONE;
    auto [actualAccid, isImplicit]
        = this->GetActualAccid(m_cursor, (accid == ACCIDENTAL_WRITTEN_NONE) ? m_cursor->GetAccid() : accid);
    m_cursor->SetAccid(actualAccid);
    m_cursor->SetAccidImplicit(isImplicit);
    const auto value = m_cursor->GetAccidValue();
    accid = value.first;
    accidGes = value.second;

    data_DURATION dur = (m_cursor->HasDur()) ? m_cursor->GetDur() : DURATION_4;
    int dots = (m_cursor->HasDots()) ? m_cursor->GetDots() : VRV_UNSET;

    std::string id = m_cursor->GetID();

    return this->InsertNote(id, pname, oct, accid, accidGes, dur, dots, m_cursor->IsChordMode());
}

bool EditorToolkitCMN::InsertCursorByType(CursorInsertType insertType)
{
    if (!this->InsertMode()) return false;

    if (m_cursor->GetInputMode() == Cursor::InputMode::PITCH_FIRST) return false;

    data_DURATION dur = (m_cursor->HasDur()) ? m_cursor->GetDur() : DURATION_4;
    int dots = (m_cursor->HasDots()) ? m_cursor->GetDots() : VRV_UNSET;

    std::string id = m_cursor->GetID();

    if (insertType == CURSOR_INSERT_NOTE) {
        data_PITCHNAME pname = (m_cursor->HasPname()) ? m_cursor->GetPname() : PITCHNAME_c;
        int oct = (m_cursor->HasOct()) ? m_cursor->GetOct() : 3;
        auto [accid, accidGes] = m_cursor->GetAccidValue();
        return this->InsertNote(id, pname, oct, accid, accidGes, dur, dots, m_cursor->IsChordMode());
    }
    else if (insertType == CURSOR_INSERT_REST) {
        m_cursor->SetChordMode(Cursor::ChordMode::CHORD_NONE);
        return this->InsertRest(id, dur, dots);
    }
    else {
        m_cursor->SetChordMode(Cursor::ChordMode::CHORD_NONE);
        return (this->CopyCursorPosition(m_cursor->GetDur(), m_cursor->GetDots(), (insertType == CURSOR_INSERT_TIE)));
    }
}

bool EditorToolkitCMN::InsertCursorContainer(ClassId container)
{
    if (!this->InsertMode()) return false;

    // No nested containers
    if (m_cursor->HasContainer(container)) return false;

    std::string id = m_cursor->GetID();

    Object *target = m_cursor->GetInsertTargetObject();

    if (!target || !target->IsAnyOf(std::array{ BEAM, CHORD, GRACEGRP, LAYER, NOTE, REST, TUPLET })) return false;

    if (target->Is(NOTE)) {
        Note *note = vrv_cast<Note *>(target);
        if (note->IsChordTone()) target = note->IsChordTone();
    }

    auto [targetContainer, previousElement] = this->GetTargetContainerFor(target);
    if (!targetContainer) return false;

    Object *containerObject = NULL;
    if (container == TUPLET) {
        Tuplet *tuplet = vrv_cast<Tuplet *>(this->PrepareInsertion(targetContainer, "tuplet"));
        if (!tuplet) return false;
        tuplet->SetNum(3);
        tuplet->SetNumbase(2);
        m_cursor->PushContainer(tuplet);
        containerObject = tuplet;
    }
    else if (container == GRACEGRP) {
        GraceGrp *graceGrp = vrv_cast<GraceGrp *>(this->PrepareInsertion(targetContainer, "graceGrp"));
        if (!graceGrp) return false;
        m_cursor->PushContainer(graceGrp);
        containerObject = graceGrp;
    }
    else if (container == BEAM) {
        Beam *beam = vrv_cast<Beam *>(this->PrepareInsertion(targetContainer, "beam"));
        if (!beam) return false;
        m_cursor->PushContainer(beam);
        containerObject = beam;
    }

    if (previousElement) {
        targetContainer->InsertAfter(previousElement, containerObject);
    }
    else {
        targetContainer->InsertChild(containerObject, 0);
    }

    this->ClearContext();
    this->SetEditStatus();

    return true;
}

bool EditorToolkitCMN::InsertMeasure(std::string &elementId, int number, bool insertBefore)
{
    bool endInsert = (elementId.empty());
    Measure *measure = NULL;

    int measureN = VRV_UNSET;
    if (endInsert) {
        measure = vrv_cast<Measure *>(m_doc->FindDescendantByType(MEASURE, UNLIMITED_DEPTH, BACKWARD));
    }
    else {
        measure = vrv_cast<Measure *>(this->ResolveElement(elementId, false));
    }

    if (!measure) return false;

    if (endInsert && IsValidInteger(measure->GetN())) measureN = std::stoi(measure->GetN());

    InitProcessingListsFunctor initProcessingLists;
    measure->Process(initProcessingLists);
    const IntTree &layerTree = initProcessingLists.GetLayerTree();

    for (int i = 0; i < number; i++) {
        Measure *newMeasure = new Measure();
        if (endInsert && (i == 0) && measure->HasRight()) {
            newMeasure->SetRight(measure->GetRight());
            measure->SetRight(BARRENDITION_NONE);
        }
        if (measureN != VRV_UNSET) {
            newMeasure->SetN(StringFormat("{}", measureN + number - i));
        }

        // Now we can process by layer and move their content to (measure) segments
        for (const auto &staves : layerTree.child) {
            Staff *staff = new Staff(staves.first);
            newMeasure->AddChildBack(staff);
            for (const auto &layers : staves.second.child) {
                Layer *layer = new Layer();
                layer->SetN(layers.first);
                staff->AddChild(layer);
            }
        }
        if (insertBefore) {
            measure->GetParent()->InsertBefore(measure, newMeasure);
        }
        else {
            measure->GetParent()->InsertAfter(measure, newMeasure);
        }
        m_chainedId = newMeasure->GetID();
    }

    this->ClearContext();
    if (m_selectMode == SelectMode::LAYER) {
        this->RefreshLayerSelection();
        this->SetEditStatus();
    }

    return true;
}

bool EditorToolkitCMN::InsertScoreDef(std::string &elementId, bool insertBefore)
{
    Measure *measure = vrv_cast<Measure *>(this->ResolveElement(elementId, false));
    if (!measure) return false;

    bool prevent = false;
    assert(measure->GetParent());
    if (insertBefore) {
        const Object *previous = measure->GetParent()->GetPrevious(measure);
        if (previous && previous->Is(SCOREDEF)) prevent = true;
        if (!this->GetPreviousMeasure(measure)) prevent = true;
    }
    else {
        const Measure *nextMeasure = this->GetNextMeasure(measure);
        if (!nextMeasure) prevent = true;
        const Object *next = (nextMeasure) ? measure->GetParent()->GetPrevious(nextMeasure) : NULL;
        if (next && next->Is(SCOREDEF)) prevent = true;
    }
    if (prevent) {
        LogError("ScoreDef cannot be added at this place.");
        return false;
    }

    ScoreOrPartElement *scoreOrPart = m_doc->GetFirstVisibleScoreOrPart();
    ScoreDef *scoreDef = (scoreOrPart) ? scoreOrPart->GetScoreDef() : NULL;
    if (!scoreDef) return false;

    ScoreDef *newScoreDef = vrv_cast<ScoreDef *>(scoreDef->Clone());
    newScoreDef->CloneReset();

    ClassIdsComparison comparison({ CLEF, LABEL, LABELABBR });
    ListOfObjects toDelete;
    newScoreDef->FindAllDescendantsByComparison(&toDelete, &comparison);
    for (Object *object : toDelete) {
        Object *parent = object->GetParent();
        assert(parent);
        parent->DeleteChild(object);
    }

    if (insertBefore) {
        measure->GetParent()->InsertBefore(measure, newScoreDef);
    }
    else {
        measure->GetParent()->InsertAfter(measure, newScoreDef);
    }
    m_chainedId = newScoreDef->GetID();

    this->ClearContext();

    return true;
}

bool EditorToolkitCMN::InsertNote(std::string &elementId, data_PITCHNAME pname, int oct, data_ACCIDENTAL_WRITTEN accid,
    data_ACCIDENTAL_GESTURAL accidGes, data_DURATION dur, int dots, bool chordMode)
{
    if (chordMode && (!this->InsertMode() || m_cursor->GetChordMode() != Cursor::ChordMode::NEW)) {
        return this->InsertNoteInChordMode(elementId, pname, oct, accid, accidGes);
    }

    Object *target = NULL;
    if (this->InsertMode()) {
        target = m_cursor->GetInsertTargetObject();
    }
    else {
        target = this->ResolveElement(elementId);
    }
    if (!target || !target->IsAnyOf(std::array{ BEAM, CHORD, GRACEGRP, LAYER, NOTE, REST, TUPLET })) return false;

    if (target->Is(NOTE)) {
        Note *note = vrv_cast<Note *>(target);
        if (note->IsChordTone()) target = note->IsChordTone();
    }

    auto [targetContainer, previousElement] = this->GetTargetContainerFor(target);
    if (!targetContainer) return false;

    Note *note = vrv_cast<Note *>(this->PrepareInsertion(targetContainer, "note"));
    if (!note) return false;

    this->SetNoteAttributes(note, pname, oct, accid, accidGes);

    note->SetDur(dur);
    if (dots != VRV_UNSET) {
        note->SetDots(dots);
    }

    if (previousElement) {
        targetContainer->InsertAfter(previousElement, note);
    }
    else {
        targetContainer->InsertChild(note, 0);
    }

    if (note->IsInBeam() || (m_cursor && m_cursor->HasContainer(BEAM))) {
        note->SetDur(std::max(DURATION_8, dur));
    }
    else if (this->InsertMode() && (note->GetDur() > DURATION_4)) {
        this->AutoBeam(note);
    }

    this->ClearContext();
    this->SetEditStatus();

    if (this->InsertMode()) {
        this->MoveCursor(note);
        if (chordMode) {
            if (m_cursor->GetInputMode() != Cursor::MOUSE) m_cursor->AdjustPitchByOffset(4);
            std::string placeholder = m_cursor->GetID();
            this->UpdatePitch(
                placeholder, m_cursor->GetPname(), m_cursor->GetOct(), ACCIDENTAL_WRITTEN_NONE, VRV_UNSET);
        }
        if (m_cursor->GetInputMode() == Cursor::InputMode::DURATION_FIRST) {
            m_cursor->SetAccid(ACCIDENTAL_WRITTEN_NONE);
            m_cursor->SetAccidImplicit(false);
        }
    }

    return true;
}

bool EditorToolkitCMN::ResetCursorContainer(ClassId container)
{
    if (!this->InsertMode() || !m_cursor->HasContainer()) return false;

    if (m_cursor->GetContainer()->Is(container)) m_cursor->PopContainer();

    return true;
}

std::pair<Object *, Object *> EditorToolkitCMN::GetTargetContainerFor(Object *target)
{
    Object *previousElement = NULL;
    Object *targetContainer = NULL;
    if (!target->IsAnyOf(std::array{ BEAM, GRACEGRP, LAYER, TUPLET })) {
        Object *targetParent = target->GetParent();
        // Inserting a note within a tuplet or a beam
        if (targetParent && targetParent->IsAnyOf(std::array{ BEAM, GRACEGRP, TUPLET })
            && targetParent->GetLast() != target) {
            previousElement = target;
            targetContainer = targetParent;
        }
        // Otherwise always insert in the layer
        else {
            previousElement = target->GetLastAncestorNot(LAYER);
            if (!previousElement) return { NULL, NULL };
            targetContainer = previousElement->GetParent();
            assert(targetContainer && targetContainer->Is(LAYER));
        }
    }
    else {
        targetContainer = target;
        if (target->IsAnyOf(std::array{ BEAM, GRACEGRP, TUPLET })) {
            previousElement = target->GetLast();
        }
    }
    return { targetContainer, previousElement };
}

bool EditorToolkitCMN::InsertNoteInChordMode(std::string &elementId, data_PITCHNAME pname, int oct,
    data_ACCIDENTAL_WRITTEN accid, data_ACCIDENTAL_GESTURAL accidGes)
{
    Object *target = NULL;
    if (this->InsertMode()) {
        target = (m_cursor->HasPosition()) ? m_cursor->GetPosition() : m_cursor->GetParent();
    }
    else {
        target = this->ResolveElement(elementId);
    }
    if (!target) return false;

    Chord *chord = NULL;
    Note *targetNote = NULL;

    if (target->Is(CHORD)) {
        chord = vrv_cast<Chord *>(target);
    }
    else if (target->Is(NOTE)) {
        targetNote = vrv_cast<Note *>(target);
        assert(targetNote);
        chord = targetNote->IsChordTone();
    }

    if (!chord && !targetNote) return false;

    if (!chord) {
        if (targetNote->HasEditorialContent()) {
            LogInfo("Inserting a note where a note has editorial content is not possible");
            return false;
        }

        ListOfObjects lyric;
        ClassIdsComparison lyricsComparison({ VERSE, SYL });
        targetNote->FindAllDescendantsByComparison(&lyric, &lyricsComparison);
        if (!lyric.empty()) {
            LogInfo("Inserting a note where a note has lyric content is not possible");
            return false;
        }
        chord = new Chord();
        chord->DurationInterface::operator=(*targetNote);
        chord->AttCue::operator=(*targetNote);
        chord->AttGraced::operator=(*targetNote);
        chord->AttStems::operator=(*targetNote);
        chord->AttStemsCmn::operator=(*targetNote);
        targetNote->DurationInterface::Reset();
        targetNote->ResetCue();
        targetNote->ResetGraced();
        targetNote->ResetStems();
        targetNote->ResetStemsCmn();
        Object *parent = targetNote->GetParent();
        assert(parent);
        parent->ReplaceChild(targetNote, chord);
        chord->AddChild(targetNote);

        ListOfObjects artics = targetNote->FindAllDescendantsByType(ARTIC);
        for (Object *artic : artics) {
            artic->MoveItselfTo(chord);
        }
        targetNote->ClearRelinquishedChildren();

        if (this->InsertMode()) m_cursor->SetPosition(chord);
    }

    Note *note = vrv_cast<Note *>(this->PrepareInsertion(chord, "note"));
    if (!note) return NULL;

    this->SetNoteAttributes(note, pname, oct, accid, accidGes);

    chord->AddChild(note);

    if (this->InsertMode()) {
        if (m_cursor->GetInputMode() == Cursor::PITCH_FIRST) m_cursor->AdjustPitchByOffset(4);
        std::string placeholder = m_cursor->GetID();
        this->UpdatePitch(placeholder, m_cursor->GetPname(), m_cursor->GetOct(), ACCIDENTAL_WRITTEN_NONE, VRV_UNSET);
    }

    this->ClearContext();
    this->SetEditStatus();

    return true;
}

void EditorToolkitCMN::SetNoteAttributes(
    Note *note, data_PITCHNAME pname, int oct, data_ACCIDENTAL_WRITTEN accid, data_ACCIDENTAL_GESTURAL accidGes)
{
    assert(note);

    note->SetPname(pname);
    note->SetOct(oct);

    if (accid != ACCIDENTAL_WRITTEN_NONE) {
        Accid *accidElement = new Accid();
        accidElement->SetAccid(accid);
        note->AddChild(accidElement);
    }
    else if (accidGes != ACCIDENTAL_GESTURAL_NONE) {
        Accid *accidElement = new Accid();
        accidElement->SetAccidGes(accidGes);
        note->AddChild(accidElement);
    }
}

bool EditorToolkitCMN::InsertRest(std::string &elementId, data_DURATION dur, int dots)
{
    Object *target = NULL;
    if (this->InsertMode()) {
        target = m_cursor->GetInsertTargetObject();
    }
    else {
        target = this->ResolveElement(elementId);
    }
    if (!target || !target->IsAnyOf(std::array{ BEAM, CHORD, LAYER, NOTE, REST, TUPLET })) return false;

    if (target->Is(NOTE)) {
        Note *note = vrv_cast<Note *>(target);
        if (note->IsChordTone()) target = note->IsChordTone();
    }

    auto [targetContainer, previousElement] = this->GetTargetContainerFor(target);
    if (!targetContainer) return false;

    Rest *rest = vrv_cast<Rest *>(this->PrepareInsertion(targetContainer, "rest"));
    if (!rest) return false;

    rest->SetDur(dur);

    if (dots != VRV_UNSET) {
        rest->SetDots(dots);
    }

    if (previousElement) {
        targetContainer->InsertAfter(previousElement, rest);
    }
    else {
        targetContainer->InsertChild(rest, 0);
    }

    if (rest->IsInBeam()) {
        rest->SetDur(std::max(DURATION_8, dur));
    }
    else if (this->InsertMode() && (rest->GetDur() > DURATION_4)) {
        this->AutoBeam(rest);
    }

    this->ClearContext();
    this->SetEditStatus();

    if (InsertMode()) this->MoveCursor(rest);

    return true;
}

void EditorToolkitCMN::AutoBeam(LayerElement *noteOrRest)
{
    assert(m_cursor);

    if (m_cursor->HasContainer(BEAM) || !m_cursor->IsAutoBeam()) return;

    if (!noteOrRest->IsAnyOf(std::array{ CHORD, NOTE, REST })) return;

    Layer *layer = vrv_cast<Layer *>(noteOrRest->GetFirstAncestor(LAYER));
    assert(layer);

    // Auto-beam with chord and notes only - rests could be added
    static auto classIds = { CHORD, NOTE };

    LayerElement *result = noteOrRest;

    while (result) {
        result = layer->GetPreviousInLayer(result);

        if (!result || (noteOrRest->GetAlignment() == result->GetAlignment())) continue;

        if (result->IsAnyOf(classIds)) break;
    }

    if (!result) return;

    if (result->Is(NOTE)) {
        Note *previousNote = vrv_cast<Note *>(result);
        assert(noteOrRest);
        LayerElement *chord = previousNote->IsChordTone();
        if (chord) result = chord;
    }

    // Do not beam notes a previous grace group when not in cursor
    if (result->IsGraceNote() && !m_cursor->HasContainer(GRACEGRP)) return;

    DurationInterface *interface = result->GetDurationInterface();
    assert(interface);

    if (interface->GetDur() < DURATION_8) return;

    if (!result->IsGraceNote()) {
        AlignMeterParams params;
        params.meterSig = layer->GetCurrentMeterSig();
        assert(params.meterSig);
        const int meterCount = (params.meterSig->GetTotalCount() == 0) ? 4 : params.meterSig->GetTotalCount();
        const int meterUnit = (params.meterSig->GetUnit() == VRV_UNSET) ? meterCount : params.meterSig->GetUnit();

        Fraction position = (m_cursor->GetAlignment()) ? m_cursor->GetAlignment()->GetTime() : 0;
        // Use compound-meter grouping for meters such as 6/8, 9/8 and 12/8.
        // Simple meters use one denominator unit per beat:
        //   4/4 -> 4 groups of 1/4
        // Compound meters use groups of three denominator units:
        //   6/8 -> 2 groups of 3/8

        const bool isCompoundMeter = ((meterCount % 3 == 0) && params.meterSig->GetUnit() == 8);

        Fraction beatDuration = Fraction(1, meterUnit);
        if (isCompoundMeter) beatDuration = beatDuration * 3;

        // A note beginning on a new beat must not be joined to the preceding
        // beam. Do not apply this at the beginning of the measure.
        if (position > 0) {
            const Fraction beatPosition = position / beatDuration;
            if (beatPosition.GetDenominator() == 1) return;
        }
    }

    if (result->IsInBeam()) {
        Object *previousParent = noteOrRest->GetParent();
        Beam *beam = result->GetAncestorBeam();
        noteOrRest->MoveItselfTo(beam);
        previousParent->ClearRelinquishedChildren();
    }
    else {
        Object *previousParent = result->GetParent();
        assert(previousParent);
        const int idx = result->GetIdx();
        Beam *beam = new Beam();
        previousParent->InsertChild(beam, idx);
        result->MoveItselfTo(beam);
        noteOrRest->MoveItselfTo(beam);
        previousParent->ClearRelinquishedChildren();
    }
}

bool EditorToolkitCMN::CopyCursorPosition(data_DURATION dur, int dots, bool tie)
{
    if (!this->InsertMode()) return false;

    const LayerElement *copyFrom = (m_cursor->HasPosition()) ? m_cursor->GetPosition() : NULL;
    if (!copyFrom) {
        const Layer *layer = vrv_cast<const Layer *>(m_cursor->GetParent());
        assert(layer);
        const Layer *previousLayer = this->GetPreviousLayer(layer);
        if (previousLayer) {
            ClassIdsComparison comparison({ CHORD, NOTE });
            copyFrom = vrv_cast<const LayerElement *>(
                previousLayer->FindDescendantByComparison(&comparison, UNLIMITED_DEPTH, BACKWARD));
        }
    }

    if (!copyFrom || !copyFrom->IsAnyOf(std::array{ CHORD, NOTE })) return false;

    // Make sure we copy the whole chord
    if (copyFrom->Is(NOTE)) {
        const Note *note = vrv_cast<const Note *>(copyFrom);
        if (note->IsChordTone()) copyFrom = note->IsChordTone();
    }

    LayerElement *copy = vrv_cast<LayerElement *>(copyFrom->Clone());
    copy->CloneReset();
    DurationInterface *durInterface = copy->GetDurationInterface();
    assert(durInterface);
    durInterface->SetDur(dur);
    durInterface->SetDots(dots);

    Object *target = (m_cursor->HasPosition()) ? m_cursor->GetPosition() : m_cursor->GetParent();
    if (target->Is(NOTE)) {
        Note *note = vrv_cast<Note *>(target);
        if (note->IsChordTone()) target = note->IsChordTone();
    }

    auto [targetContainer, previousElement] = this->GetTargetContainerFor(target);
    if (!targetContainer) return false;

    if (previousElement) {
        targetContainer->InsertAfter(previousElement, copy);
    }
    else {
        targetContainer->InsertChild(copy, 0);
    }
    if (tie) TieElements(copyFrom, copy);

    if (copy->IsInBeam()) {
        durInterface->SetDur(std::max(DURATION_8, dur));
    }
    else if (durInterface->GetDur() > DURATION_4) {
        this->AutoBeam(copy);
    }

    if (tie || copyFrom->GetFirstAncestor(MEASURE) == copy->GetFirstAncestor(MEASURE)) {
        if (copy->Is(CHORD)) {
            ListOfObjects endNotes = copy->FindAllDescendantsByType(NOTE);
            for (auto object : endNotes) {
                Note *note = vrv_cast<Note *>(object);
                assert(note);
                Accid *accid = note->GetDrawingAccid();
                if (accid && accid->HasAccid()) {
                    accid->SetAccidGes(note->AccidentalWrittenToGestural(accid->GetAccid()));
                    accid->ResetAccidental();
                }
            }
        }
        else {
            Note *note = vrv_cast<Note *>(copy);
            assert(note);
            Accid *accid = note->GetDrawingAccid();
            if (accid && accid->HasAccid()) {
                accid->SetAccidGes(note->AccidentalWrittenToGestural(accid->GetAccid()));
                accid->ResetAccidental();
            }
        }
    }

    this->ClearContext();
    this->SetEditStatus();

    this->MoveCursor(copy);
    if (m_cursor->GetInputMode() == Cursor::InputMode::DURATION_FIRST) {
        m_cursor->SetAccid(ACCIDENTAL_WRITTEN_NONE);
        m_cursor->SetAccidImplicit(false);
    }

    return true;
}

void EditorToolkitCMN::TieElements(const Object *start, const Object *end)
{
    assert(start);
    assert(end);

    // Make sure the tie is between notes or between chords
    if (!start->IsAnyOf(std::array{ CHORD, NOTE })) return;
    if (!end->IsAnyOf(std::array{ CHORD, NOTE })) return;
    if (start->GetClassId() != end->GetClassId()) return;

    Object *measure = const_cast<Object *>(start->GetFirstAncestor(MEASURE));
    assert(measure);

    if (end->Is(CHORD)) {
        ListOfConstObjects startNotes = start->FindAllDescendantsByType(NOTE);
        ListOfConstObjects endNotes = end->FindAllDescendantsByType(NOTE);
        // No note, or not the same number of notes, which should never happen because tied chords are copied
        if (startNotes.empty() || (startNotes.size() != endNotes.size())) return;
        ListOfConstObjects::const_iterator startIter, endIter;
        for (startIter = startNotes.begin(), endIter = endNotes.begin(); startIter != startNotes.end();
            ++startIter, ++endIter) {
            Tie *tie = new Tie();
            measure->AddChild(tie);
            tie->SetStartid("#" + (*startIter)->GetID());
            tie->SetEndid("#" + (*endIter)->GetID());
        }
    }
    else {
        Tie *tie = new Tie();
        measure->AddChild(tie);
        tie->SetStartid("#" + start->GetID());
        tie->SetEndid("#" + end->GetID());
    }
}

} // namespace vrv

#endif
