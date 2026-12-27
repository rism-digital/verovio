/////////////////////////////////////////////////////////////////////////////
// Name:        editortoolkit_shared.cpp
// Author:      Laurent Pugin
// Created:     03/02/2026
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#include "editortoolkit_shared.h"

//--------------------------------------------------------------------------------

#include <algorithm>
#include <limits>
#include <locale>
#include <set>
#include <unordered_map>

//--------------------------------------------------------------------------------

#include "alignfunctor.h"
#include "chord.h"
#include "clef.h"
#include "comparison.h"
#include "controlelement.h"
#include "cursor.h"
#include "dir.h"
#include "dynam.h"
#include "editfunctor.h"
#include "editorial.h"
#include "editortoolkit_cmn.h"
#include "findfunctor.h"
#include "hairpin.h"
#include "iomei.h"
#include "layer.h"
#include "mdiv.h"
#include "measure.h"
#include "mnum.h"
#include "note.h"
#include "page.h"
#include "pages.h"
#include "plistinterface.h"
#include "rend.h"
#include "rest.h"
#include "scoreorpartelement.h"
#include "slur.h"
#include "staff.h"
#include "staffdef.h"
#include "surface.h"
#include "symboldef.h"
#include "system.h"
#include "systemelement.h"
#include "text.h"
#include "tie.h"
#include "timeinterface.h"
#include "vrv.h"
#include "zone.h"

//--------------------------------------------------------------------------------

#define UNDO_MEMORY_LIMIT (256 * 1024 * 1024) // 256 MB

#ifndef NO_EDIT_SUPPORT

namespace vrv {

EditorToolkitShared::EditorToolkitShared(Doc *doc, View *view) : EditorToolkit(doc, view)
{

    m_undoPrepared = false;
    m_scoreContext = NULL;
    m_sectionContext = NULL;
    m_currentContext = NULL;

    this->SetEditStatus();
}

EditorToolkitShared::~EditorToolkitShared()
{
    this->ClearContext();
}

bool EditorToolkitShared::ParseEditorAction(const std::string &json_editorAction, bool commitOnly)
{
    return this->ApplyEditorAction(nlohmann::json::parse(json_editorAction, nullptr, false), commitOnly);
}

bool EditorToolkitShared::ApplyEditorAction(const nlohmann::json &json, bool commitOnly)
{
    if (!json.is_object()) {
        LogError("Cannot parse JSON std::string.");
        return false;
    }

    if (!(json.contains("action") && json.at("action").is_string())) {
        LogWarning("Incorrectly formatted JSON action.");
        return false;
    }

    std::string action = json.at("action").get<std::string>();

    static const std::array<const char *, 9> noSetFocus = { "context", "getScoreDef", "getScoreDefMeterSig",
        "getScoreDefKeySig", "getScoreDefStaffDef", "getScoreDefStaffGrp", "properties", "select", "selectDrag" };
    if (!m_actionSet && (std::find(noSetFocus.begin(), noSetFocus.end(), action) == noSetFocus.end())) {
        m_doc->SetFocus();
    }

    // Action without parameter
    if (action == "commit") {
        if (m_actionSet) {
            m_actionSet->commitPending = true;
        }
        else {
            this->Commit();
        }
        // A trailing commit must not turn a rejected edit into a successful chain.
        return !commitOnly;
    }

    // Undo and redo - also without parameter
    if ((action == "undo") || (action == "redo")) {
        if (action == "undo") {
            this->Undo();
        }
        else {
            this->Redo();
        }
        m_undoPrepared = false;
        return true;
    }

    if (commitOnly) {
        // Only process commit actions
        return false;
    }

    const nlohmann::json::const_iterator param = json.find("param");
    if (param == json.end() || (action == "chain" ? !param->is_array() : !param->is_object())) {
        LogWarning("Incorrectly formatted JSON param.");
        return false;
    }

    if (action == "selectDrag") {
        DragPhase phase;
        double x, y;
        if (!this->ParseDragCoordinates(param.value(), phase, x, y)) return false;
        // Keep sub-unit precision when testing drawing positions against the rectangle edges.
        return this->SelectDrag(phase, Point(std::round(x * DEFINITION_FACTOR), std::round(y * DEFINITION_FACTOR)));
    }

    if ((m_selectMode != SelectMode::NONE) && !m_actionSet) {
        nlohmann::json selectionAction = json;
        ActionSet actionSet;
        if (this->PrepareSelectionAction(selectionAction, actionSet) && actionSet.usesSelection) {
            m_actionSet = actionSet;
            return this->ApplyActionToSelection(selectionAction);
        }
    }

    if (action == "chain") {
        return this->Chain(param.value());
    }
    else if (action == "context") {
        std::string elementId;
        bool scores;
        bool sections;
        if (this->ParseContextAction(param.value(), elementId, scores, sections)) {
            if (scores) {
                return this->ContextForScores(true);
            }
            else if (sections) {
                return this->ContextForSections(true);
            }
            else {
                return this->ContextForElement(elementId);
            }
        }
        LogWarning("Could not parse the context action");
    }
    else if (action == "copy") {
        std::string elementId;
        if (this->ParseCopyAction(param.value(), elementId)) return this->Copy(elementId);
    }
    else if (action == "cut") {
        std::string elementId;
        if (this->ParseCutAction(param.value(), elementId)) return this->Cut(elementId);
    }
    else if (action == "delete") {
        std::string elementId;
        DeleteNavigation navigation;
        if (this->ParseDeleteAction(param.value(), elementId, navigation)) {
            return (this->Delete(elementId, navigation));
        }
        LogWarning("Could not parse the delete action");
    }
    else if (action == "deleteContent") {
        std::string elementId;
        std::vector<ClassId> classIds;
        if (this->ParseDeleteContentAction(param.value(), elementId, classIds)) {
            return this->DeleteContent(elementId, classIds);
        }
        LogWarning("Could not parse the deleteContent action");
    }
    else if (action == "drag") {
        DragPhase phase;
        int startX, startY, dx, dy;
        if (this->ParseDragAction(param.value(), phase, startX, startY, dx, dy)) {
            return (this->Drag(phase, startX, startY, dx, dy));
        }
        LogWarning("Could not parse the drag action");
    }
    else if (action == "getScoreDef") {
        std::string scoreDefId;
        if (this->ParseGetScoreDefAction(param.value(), scoreDefId)) return this->GetScoreDef(scoreDefId);
    }
    else if (action == "getScoreDefKeySig") {
        std::string scoreDefId;
        if (this->ParseGetScoreDefKeySigAction(param.value(), scoreDefId)) {
            return this->GetScoreDefKeySig(scoreDefId);
        }
    }
    else if (action == "getScoreDefMeterSig") {
        std::string scoreDefId;
        if (this->ParseGetScoreDefMeterSigAction(param.value(), scoreDefId)) {
            return this->GetScoreDefMeterSig(scoreDefId);
        }
    }
    else if (action == "getScoreDefStaffDef") {
        std::string scoreDefId;
        int staffN;
        if (this->ParseGetScoreDefStaffDefAction(param.value(), scoreDefId, staffN)) {
            return this->GetScoreDefStaffDef(scoreDefId, staffN);
        }
    }
    else if (action == "getScoreDefStaffGrp") {
        std::string scoreDefId;
        if (this->ParseGetScoreDefStaffGrpAction(param.value(), scoreDefId)) {
            return this->GetScoreDefStaffGrp(scoreDefId);
        }
    }
    else if (action == "insert") {
        std::string elementName, elementId, insertMode;
        if (this->ParseInsertAction(param.value(), elementName, elementId, insertMode)) {
            this->PrepareUndo();
            // LogInfo("{} {} {}", elementName, elementId, insertMode);
            if (insertMode == "appendChild") {
                return (this->AppendChild(elementId, elementName, false));
            }
            else if (insertMode == "appendChildNoDuplicate") {
                return (this->AppendChild(elementId, elementName, true));
            }
            else if (insertMode == "insertBefore") {
                return (this->InsertBefore(elementId, elementName));
            }
            else if (insertMode == "insertAfter") {
                return (this->InsertAfter(elementId, elementName));
            }
        }
        LogWarning("Could not parse the insert action");
    }
    else if (action == "insertControl") {
        std::string elementName, startId, endId;
        if (this->ParseInsertControlAction(param.value(), elementName, startId, endId)) {
            this->PrepareUndo();
            // LogInfo("{} {} {}", elementName, elementId, insertMode);
            return (this->InsertControl(elementName, startId, endId));
        }
        LogWarning("Could not parse the insertControl action");
    }
    else if (action == "insertCursorByDur") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action insertCursorByDur available in CMN only");
    }
    else if (action == "insertCursorByPitch") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action insertCursorByPitch available in CMN only");
    }
    else if (action == "insertCursorByType") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action insertCursorByType available in CMN only");
    }
    else if (action == "insertCursorContainer") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action insertCursorContainer available in CMN only");
    }
    else if (action == "insertMeasure") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action insertMeasure available in CMN only");
    }
    else if (action == "insertScoreDef") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action insertScoreDef available in CMN only");
    }
    else if (action == "insertNote") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action insertNote available in CMN only");
    }
    else if (action == "insertRest") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action insertRest available in CMN only");
    }
    else if (action == "keyDown") {
        std::string elementId;
        int key;
        bool shiftKey, ctrlKey;
        if (this->ParseKeyDownAction(param.value(), elementId, key, shiftKey, ctrlKey)) {
            this->PrepareUndo(this->InsertMode());
            return (this->KeyDown(elementId, key, shiftKey, ctrlKey));
        }
        LogWarning("Could not parse the keyDown action");
    }
    else if (action == "navigate") {
        std::string elementId;
        int direction;
        if (this->ParseNavigate(param.value(), elementId, direction)) {
            return this->Navigate(elementId, direction);
        }
        LogWarning("Could not parse the navigate action");
    }
    else if (action == "paste") {
        std::string elementId;
        if (this->ParseElementId(param.value(), elementId)) {
            this->PrepareUndo();
            return this->Paste(elementId);
        }
    }
    else if (action == "setScoreDef") {
        std::string scoreDefId;
        nlohmann::json subTree = nlohmann::json::object();
        if (this->ParseSetScoreDefAction(param.value(), scoreDefId, subTree)) {
            this->PrepareUndo();
            return this->SetScoreDef(scoreDefId, subTree);
        }
    }
    else if (action == "setScoreDefKeySig") {
        std::string scoreDefId;
        nlohmann::json subTree = nlohmann::json::object();
        if (this->ParseSetScoreDefKeySigAction(param.value(), scoreDefId, subTree)) {
            this->PrepareUndo();
            return this->SetScoreDefKeySig(scoreDefId, subTree);
        }
    }
    else if (action == "setScoreDefMeterSig") {
        std::string scoreDefId;
        nlohmann::json subTree = nlohmann::json::object();
        if (this->ParseSetScoreDefMeterSigAction(param.value(), scoreDefId, subTree)) {
            this->PrepareUndo();
            return this->SetScoreDefMeterSig(scoreDefId, subTree);
        }
    }
    else if (action == "setScoreDefStaffDef") {
        std::string scoreDefId;
        int staffN;
        nlohmann::json subTree = nlohmann::json::object();
        if (this->ParseSetScoreDefStaffDefAction(param.value(), scoreDefId, staffN, subTree)) {
            this->PrepareUndo();
            return this->SetScoreDefStaffDef(scoreDefId, staffN, subTree);
        }
    }
    else if (action == "setScoreDefStaffGrp") {
        std::string scoreDefId;
        nlohmann::json subTree = nlohmann::json::object();
        if (this->ParseSetScoreDefStaffGrpAction(param.value(), scoreDefId, subTree)) {
            this->PrepareUndo();
            return this->SetScoreDefStaffGrp(scoreDefId, subTree);
        }
    }
    else if (action == "updateScoreDef") {
        ScoreDefUpdate update;
        if (this->ParseUpdateScoreDefAction(param.value(), update)) {
            this->PrepareUndo();
            return this->UpdateScoreDef(update);
        }
    }
    else if (action == "resetCursor") {
        bool maintainChordMode;
        if (this->ParseResetCursorAction(param.value(), maintainChordMode)) {
            return (this->ResetCursor(maintainChordMode));
        }
        LogWarning("Could not parse the resetCursor action");
    }
    else if (action == "resetCursorContainer") {
        EditorToolkitCMN *editorToolkitCMN = dynamic_cast<EditorToolkitCMN *>(this);
        if (editorToolkitCMN) {
            return editorToolkitCMN->ParseEditorCMNAction(json);
        }
        LogWarning("Action resetCursorContainer available in CMN only");
    }
    else if (action == "select") {
        std::string elementId;
        bool secondary;
        SelectCustom custom;
        if (this->ParseSelectAction(param.value(), elementId, secondary, custom)) {
            return this->Select(elementId, secondary, custom);
        }
    }
    else if (action == "set") {
        std::string elementId, attribute, value;
        if (this->ParseSetAction(param.value(), elementId, attribute, value)) {
            this->PrepareUndo(this->InsertMode());
            return (this->Set(elementId, attribute, value));
        }
        LogWarning("Could not parse the set action");
    }
    else if (action == "setCursor") {
        std::string elementId;
        Cursor::InputMode inputMode;
        bool chordMode;
        bool autoBeam;
        if (this->ParseSetCursorAction(param.value(), elementId, inputMode, chordMode, autoBeam)) {
            return (this->SetCursor(elementId, inputMode, chordMode, autoBeam));
        }
        LogWarning("Could not parse the setCursor action");
    }
    else if (action == "updateCursor") {
        bool restMode;
        bool chordMode;
        Cursor::TieMode tieMode;
        bool autoBeam;
        if (this->ParseUpdateCursorAction(param.value(), restMode, chordMode, tieMode, autoBeam)) {
            return (this->UpdateCursor(restMode, chordMode, tieMode, autoBeam));
        }
        LogWarning("Could not parse the setCursor action");
    }
    else if (action == "updatePitch") {
        std::string elementId;
        data_PITCHNAME pname;
        int oct;
        data_ACCIDENTAL_WRITTEN accid;
        int midi;
        if (this->ParseUpdatePitchAction(param.value(), elementId, pname, oct, accid, midi)) {
            this->PrepareUndo(this->InsertMode());
            return (this->UpdatePitch(elementId, pname, oct, accid, midi));
        }
        LogWarning("Could not parse the updatePitch action");
    }
    else {
        LogWarning("Unknown action type '{}'.", action);
    }
    return false;
}

bool EditorToolkitShared::ParseCopyAction(const nlohmann::json &param, std::string &elementId)
{
    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();

    return true;
}

bool EditorToolkitShared::ParseContextAction(
    const nlohmann::json &param, std::string &elementId, bool &scores, bool &sections)
{
    scores = false;
    sections = false;
    if (param.contains("elementId") && param.at("elementId").is_string()) {
        elementId = param.at("elementId").get<std::string>();
        return true;
    }
    else if (param.contains("document") && param.at("document").is_string()) {
        scores = (param.at("document").get<std::string>() == "scores");
        sections = !scores;
        return true;
    }
    return false;
}

bool EditorToolkitShared::ParseCutAction(const nlohmann::json &param, std::string &elementId)
{
    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();

    return true;
}

bool EditorToolkitShared::ParseElementId(const nlohmann::json &param, std::string &elementId)
{
    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();

    return true;
}

bool EditorToolkitShared::ParseDeleteAction(
    const nlohmann::json &param, std::string &elementId, DeleteNavigation &navigation)
{
    navigation = DELETE_FORWARD;
    if (!this->ParseElementId(param, elementId)) return false;
    if (param.contains("backspace") && param.at("backspace").is_boolean())
        navigation = (param.at("backspace").get<bool>() ? DELETE_BACKSPACE : DELETE_FORWARD);
    return true;
}

bool EditorToolkitShared::ParseDeleteContentAction(
    const nlohmann::json &param, std::string &elementId, std::vector<ClassId> &classIds)
{
    if (!this->ParseElementId(param, elementId)) return false;
    if (!param.contains("elementNames")) return true;

    // Only an omitted filter may clear the entire container.
    const nlohmann::json &elementNames = param.at("elementNames");
    if (!elementNames.is_array() || elementNames.empty()) return false;
    for (const nlohmann::json &name : elementNames) {
        if (!name.is_string()) return false;
        const ClassId classId = ObjectFactory::GetInstance().GetClassId(name.get<std::string>());
        if (!Object::IsLayerElement(classId) && !Object::IsControlElement(classId) && !Object::IsTextElement(classId)) {
            return false;
        }
        classIds.push_back(classId);
    }
    return true;
}

bool EditorToolkitShared::ParseDragAction(
    const nlohmann::json &param, DragPhase &phase, int &startX, int &startY, int &dx, int &dy)
{
    double x, y;
    if (!this->ParseDragCoordinates(param, phase, x, y)) return false;
    startX = (phase == DRAG_START) ? x : 0;
    startY = (phase == DRAG_START) ? y : 0;
    dx = (phase == DRAG_START) ? 0 : x;
    dy = (phase == DRAG_START) ? 0 : y;
    return true;
}

bool EditorToolkitShared::ParseDragCoordinates(const nlohmann::json &param, DragPhase &phase, double &x, double &y)
{
    if (!(param.contains("phase") && param.at("phase").is_string())) return false;
    const std::string phaseStr = param.at("phase").get<std::string>();
    if (phaseStr == "start") {
        phase = DRAG_START;
    }
    else if (phaseStr == "move") {
        phase = DRAG_MOVE;
    }
    else if (phaseStr == "end") {
        phase = DRAG_END;
    }
    else {
        return false;
    }

    const char *keyX = (phase == DRAG_START) ? "startX" : "dx";
    const char *keyY = (phase == DRAG_START) ? "startY" : "dy";
    if (!param.contains(keyX) || !param.at(keyX).is_number()) return false;
    if (!param.contains(keyY) || !param.at(keyY).is_number()) return false;
    x = param.at(keyX).get<double>();
    y = param.at(keyY).get<double>();
    // The origin plus the cumulative delta must fit in a drawing coordinate.
    constexpr int limit = std::numeric_limits<int>::max() / (2 * DEFINITION_FACTOR);
    return (std::abs(x) <= limit) && (std::abs(y) <= limit);
}

bool EditorToolkitShared::ParseInsertAction(
    const nlohmann::json &param, std::string &elementName, std::string &elementId, std::string &insertMode)
{
    if (!(param.contains("elementName") && param.at("elementName").is_string())) return false;
    elementName = param.at("elementName").get<std::string>();
    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();
    if (!(param.contains("insertMode") && param.at("insertMode").is_string())) return false;
    insertMode = param.at("insertMode").get<std::string>();
    return true;
}

bool EditorToolkitShared::ParseInsertControlAction(
    const nlohmann::json &param, std::string &elementName, std::string &startId, std::string &endId)
{
    if (!(param.contains("elementName") && param.at("elementName").is_string())) return false;
    elementName = param.at("elementName").get<std::string>();
    if (!(param.contains("startId") && param.at("startId").is_string())) return false;
    startId = param.at("startId").get<std::string>();
    if (!(param.contains("endId") && param.at("endId").is_string())) return true;
    endId = param.at("endId").get<std::string>();
    return true;
}

bool EditorToolkitShared::ParseKeyDownAction(
    const nlohmann::json &param, std::string &elementId, int &key, bool &shiftKey, bool &ctrlKey)
{
    // assign optional member
    shiftKey = false;
    ctrlKey = false;

    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();
    if (!(param.contains("key") && param.at("key").is_number())) return false;
    key = param.at("key").get<double>();
    // optional
    if (param.contains("shiftKey") && param.at("shiftKey").is_boolean()) {
        shiftKey = param.at("shiftKey").get<bool>();
    }
    if (param.contains("ctrlKey") && param.at("ctrlKey").is_boolean()) {
        ctrlKey = param.at("ctrlKey").get<bool>();
    }
    return true;
}

bool EditorToolkitShared::ParseNavigate(const nlohmann::json &param, std::string &elementId, int &direction)
{
    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();
    if (!(param.contains("direction") && param.at("direction").is_number())) return false;
    direction = param.at("direction").get<double>();
    return true;
}

bool EditorToolkitShared::ParseResetCursorAction(const nlohmann::json &param, bool &maintainChordMode)
{
    maintainChordMode = false;

    if (param.contains("maintainChordMode") && param.at("maintainChordMode").is_boolean())
        maintainChordMode = param.at("maintainChordMode").get<bool>();

    return true;
}

bool EditorToolkitShared::ParseGetScoreDefAction(const nlohmann::json &param, std::string &scoreDefId)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    return true;
}

bool EditorToolkitShared::ParseGetScoreDefKeySigAction(const nlohmann::json &param, std::string &scoreDefId)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    return true;
}

bool EditorToolkitShared::ParseGetScoreDefMeterSigAction(const nlohmann::json &param, std::string &scoreDefId)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    return true;
}

bool EditorToolkitShared::ParseGetScoreDefStaffDefAction(
    const nlohmann::json &param, std::string &scoreDefId, int &staffN)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    if (!(param.contains("staffN") && param.at("staffN").is_number())) return false;
    staffN = param.at("staffN").get<double>();
    return true;
}

bool EditorToolkitShared::ParseGetScoreDefStaffGrpAction(const nlohmann::json &param, std::string &scoreDefId)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    return true;
}

bool EditorToolkitShared::ParseSelectAction(
    const nlohmann::json &param, std::string &elementId, bool &secondary, SelectCustom &custom)
{
    custom = SELECT_NONE;
    secondary = false;

    // Layer mode uses the current primary selection and needs no new element ID.
    if (param.contains("custom") && param.at("custom") == "layer") {
        custom = SELECT_LAYER;
        return (!param.contains("secondary") || param.at("secondary") == false)
            && (!param.contains("elementId") || param.at("elementId").is_string());
    }

    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();
    if (param.contains("secondary") && param.at("secondary").is_boolean()) {
        secondary = param.at("secondary").get<bool>();
    }
    else if (param.contains("custom") && param.at("custom").is_string()) {
        const std::string customStr = param.at("custom").get<std::string>();
        if (customStr == "parentChord") {
            custom = PARENT_CHORD;
        }
        else if (customStr == "parentMeasure") {
            custom = PARENT_MEASURE;
        }
        else if (customStr == "firstDescendantText") {
            custom = FIRST_DESCENDANT_TEXT;
        }
    }
    return true;
}

bool EditorToolkitShared::ParseSetAction(
    const nlohmann::json &param, std::string &elementId, std::string &attribute, std::string &value)
{
    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();
    if (!(param.contains("attribute") && param.at("attribute").is_string())) return false;
    attribute = param.at("attribute").get<std::string>();
    if (!(param.contains("value") && param.at("value").is_string())) return false;
    value = param.at("value").get<std::string>();
    return true;
}

bool EditorToolkitShared::ParseSetCursorAction(
    const nlohmann::json &param, std::string &elementId, Cursor::InputMode &inputMode, bool &chordMode, bool &autoBeam)
{
    elementId = "";
    inputMode = Cursor::PITCH_FIRST;
    chordMode = false;
    autoBeam = true;

    if (param.contains("elementId") && param.at("elementId").is_string())
        elementId = param.at("elementId").get<std::string>();
    if (!(param.contains("inputMode") && param.at("inputMode").is_string())) return false;
    const std::string inputModeStr = (param.at("inputMode").get<std::string>());
    inputMode = Cursor::GetInputModeFromStr(inputModeStr);
    if (!(param.contains("chordMode") && param.at("chordMode").is_boolean())) return false;
    chordMode = param.at("chordMode").get<bool>();
    if (!(param.contains("autoBeam") && param.at("autoBeam").is_boolean())) return false;
    autoBeam = param.at("autoBeam").get<bool>();

    return true;
}

bool EditorToolkitShared::ParseUpdateCursorAction(
    const nlohmann::json &param, bool &restMode, bool &chordMode, Cursor::TieMode &tieMode, bool &autoBeam)
{
    chordMode = false;
    restMode = false;
    tieMode = Cursor::TieMode::TIE_NONE;
    autoBeam = true;

    if (param.contains("chordMode") && param.at("chordMode").is_boolean()) {
        chordMode = param.at("chordMode").get<bool>();
    }
    else if (param.contains("restMode") && param.at("restMode").is_boolean()) {
        restMode = param.at("restMode").get<bool>();
    }
    else if (param.contains("tieMode") && param.at("tieMode").is_string()) {
        tieMode = (param.at("tieMode").get<std::string>() == "tie") ? Cursor::TieMode::TIE : Cursor::TieMode::COPY;
    }
    else if (param.contains("autoBeam") && param.at("autoBeam").is_boolean()) {
        autoBeam = param.at("autoBeam").get<bool>();
    }

    return true;
}

bool EditorToolkitShared::ParseUpdatePitchAction(const nlohmann::json &param, std::string &elementId,
    data_PITCHNAME &pname, int &oct, data_ACCIDENTAL_WRITTEN &accid, int &midi)
{
    pname = PITCHNAME_NONE;
    oct = VRV_UNSET;
    accid = ACCIDENTAL_WRITTEN_NONE;
    midi = VRV_UNSET;
    Note noteConverter;
    Accid accidConverter;

    if (!(param.contains("elementId") && param.at("elementId").is_string())) return false;
    elementId = param.at("elementId").get<std::string>();

    if (param.contains("pname") && param.at("pname").is_string())
        pname = noteConverter.AttPitch::StrToPitchname(param.at("pname").get<std::string>());
    if (param.contains("oct") && param.at("oct").is_number()) oct = param.at("oct").get<double>();
    if (param.contains("accid") && param.at("accid").is_string())
        accid = accidConverter.AttAccidental::StrToAccidentalWritten(param.at("accid").get<std::string>());
    if (param.contains("midi") && param.at("midi").is_number()) midi = param.at("midi").get<double>();

    return true;
}

bool EditorToolkitShared::ParseSetScoreDefAction(
    const nlohmann::json &param, std::string &scoreDefId, nlohmann::json &subTree)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    if (!(param.contains("subTree") && param.at("subTree").is_object())) return false;
    subTree = param.at("subTree");
    return true;
}

bool EditorToolkitShared::ParseSetScoreDefKeySigAction(
    const nlohmann::json &param, std::string &scoreDefId, nlohmann::json &subTree)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    if (!(param.contains("subTree") && param.at("subTree").is_object())) return false;
    subTree = param.at("subTree");
    return true;
}

bool EditorToolkitShared::ParseSetScoreDefMeterSigAction(
    const nlohmann::json &param, std::string &scoreDefId, nlohmann::json &subTree)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    if (!(param.contains("subTree") && param.at("subTree").is_object())) return false;
    subTree = param.at("subTree");
    return true;
}

bool EditorToolkitShared::ParseSetScoreDefStaffDefAction(
    const nlohmann::json &param, std::string &scoreDefId, int &staffN, nlohmann::json &subTree)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    if (!(param.contains("staffN") && param.at("staffN").is_number())) return false;
    staffN = param.at("staffN").get<double>();
    if (!(param.contains("subTree") && param.at("subTree").is_object())) return false;
    subTree = param.at("subTree");
    return true;
}

bool EditorToolkitShared::ParseSetScoreDefStaffGrpAction(
    const nlohmann::json &param, std::string &scoreDefId, nlohmann::json &subTree)
{
    if (!(param.contains("scoreDefId") && param.at("scoreDefId").is_string())) return false;
    scoreDefId = param.at("scoreDefId").get<std::string>();
    if (!(param.contains("subTree") && param.at("subTree").is_object())) return false;
    subTree = param.at("subTree");
    return true;
}

bool EditorToolkitShared::ParseUpdateScoreDefAction(const nlohmann::json &param, ScoreDefUpdate &update)
{
    if (!(param.contains("update") && param.at("update").is_string())) return false;

    const std::string updateStr = param.at("update").get<std::string>();
    if (updateStr == "insertAbove") {
        update = INSERT_ABOVE;
    }
    else if (updateStr == "insertBelow") {
        update = INSERT_BELOW;
    }
    else if (updateStr == "insertLayer") {
        update = INSERT_LAYER;
    }
    else if (updateStr == "moveUp") {
        update = MOVE_UP;
    }
    else if (updateStr == "moveDown") {
        update = MOVE_DOWN;
    }
    else if (updateStr == "deleteStaff") {
        update = DELETE_STAFF;
    }
    else if (updateStr == "deleteLayer") {
        update = DELETE_LAYER;
    }
    else {
        return false;
    }

    return true;
}

void EditorToolkitShared::PrepareUndo(bool ignoreInsertMode)
{
    if (m_undoPrepared) return;
    if (ignoreInsertMode && this->InsertMode()) return;
    if (m_actionSet) {
        m_actionSet->undoPending = true;
        return;
    }

    this->PushUndo(this->GetCurrentState());
}

void EditorToolkitShared::PushUndo(State &&state)
{
    m_undoMemoryUsage += state.data.size();
    m_undoStack.push_back(std::move(state));
    // When new edit happens, redo stack is cleared
    while (!m_redoStack.empty()) {
        m_undoMemoryUsage -= m_redoStack.back().data.size();
        m_redoStack.pop_back();
    }
    this->TrimUndoMemory();
    m_undoPrepared = true;
}

void EditorToolkitShared::SetEditStatus()
{
    if (m_actionSet) return;

    m_editStatus.clear();
    m_editStatus["chainedId"] = m_chainedId;
    m_editStatus["canUndo"] = this->CanUndo();
    m_editStatus["canRedo"] = this->CanRedo();
    m_editStatus["canCopyOrCut"] = this->CanCopyOrCut();
    m_editStatus["canPaste"] = this->CanPaste();
    m_editStatus["isMensuralMusicOnly"] = m_doc->IsMensuralMusicOnly();
    m_editStatus["insertMode"] = this->InsertMode();
    if (!m_selectionId.empty()) {
        nlohmann::json selection = nlohmann::json::object();
        selection["id"] = m_selectionId;
        selection["element"] = ObjectFactory::GetInstance().GetClassName(m_selectionClassId);
        if (!m_selectionSecondaryId.empty()) selection["secondaryId"] = m_selectionSecondaryId;
        if (m_selectMode != SelectMode::NONE) {
            m_editStatus["selectMode"] = (m_selectMode == SelectMode::LAYER) ? "layer" : "drag";
            selection["set"] = m_selectionSet;
        }
        if (m_selectMode == SelectMode::LAYER) {
            selection["staffN"] = m_selectionStaffN;
            selection["layerN"] = m_selectionLayerN;
        }
        m_editStatus["selection"] = std::move(selection);
    }
    if (this->InsertMode()) {
        nlohmann::json insertion = nlohmann::json::object();
        insertion["oct"] = m_cursor->HasOct() ? static_cast<int>(m_cursor->GetOct()) : 4;
        insertion["pname"] = m_cursor->HasPname() ? m_cursor->AttPitch::PitchnameToStr(m_cursor->GetPname()) : "c";
        insertion["dur"] = m_cursor->HasDur() ? m_cursor->AttDurationLog::DurationToStr(m_cursor->GetDur()) : "4";
        insertion["dots"] = m_cursor->HasDots() ? m_cursor->GetDots() : 0;
        insertion["inputMode"] = Cursor::GetInputModeFromValue(m_cursor->GetInputMode());
        insertion["chordMode"] = m_cursor->IsChordMode();
        insertion["restMode"] = m_cursor->IsRestMode();
        insertion["accid"] = m_cursor->HasAccid()
            ? m_cursor->GetAccidElement()->AttAccidental::AccidentalWrittenToStr(m_cursor->GetAccid())
            : "";
        insertion["autoBeam"] = m_cursor->IsAutoBeam();
        insertion["accidImplicit"] = m_cursor->IsAccidImplicit();
        m_editStatus["insertion"] = insertion;
    }
}

void EditorToolkitShared::ResetSelect()
{
    EditorToolkit::ResetSelect();
    this->ResetSelectMode();
    this->ResetDragOrigin();
}

void EditorToolkitShared::ResetSelectMode()
{
    m_selectMode = SelectMode::NONE;
    m_selectionStaffN = VRV_UNSET;
    m_selectionLayerN = VRV_UNSET;
    m_selectionSet.clear();
    m_dragSelection.reset();
}

bool EditorToolkitShared::SelectLayer()
{
    if (m_selectionId.empty()) return false;
    const Object *element = this->GetElement(m_selectionId, false);
    if (!element || !element->IsLayerElement()) return false;

    // Use the encoded layer and staff even when the element is drawn on another staff.
    const Layer *layer = vrv_cast<const Layer *>(element->GetFirstAncestor(LAYER));
    if (!layer || !layer->HasN()) return false;
    const Staff *staff = vrv_cast<const Staff *>(layer->GetFirstAncestor(STAFF));
    if (!staff || !staff->HasN()) return false;

    ListOfObjects layers;
    ClassIdComparison comparison(LAYER);
    FindAllByComparisonFunctor findAllByComparison(&comparison, &layers);
    findAllByComparison.SetContinueDepthSearchForMatches(false);
    Filters filters;
    AttNIntegerComparison matchStaff(STAFF, staff->GetN());
    AttNIntegerComparison matchLayer(LAYER, layer->GetN());
    filters.Add(&matchStaff);
    filters.Add(&matchLayer);
    findAllByComparison.SetFilters(&filters);
    m_doc->Process(findAllByComparison);

    this->ResetSelectMode();
    m_selectionSecondaryId = "";
    m_selectMode = SelectMode::LAYER;
    m_selectionStaffN = staff->GetN();
    m_selectionLayerN = layer->GetN();
    m_selectionSet.reserve(layers.size());
    for (const Object *match : layers) {
        m_selectionSet.push_back(match->GetID());
    }
    return true;
}

void EditorToolkitShared::RefreshLayerSelection()
{
    if (m_selectMode != SelectMode::LAYER) return;
    if (!this->SelectLayer()) this->ResetSelectMode();
}

void EditorToolkitShared::StartDragSelection(const Page *page, Point origin)
{
    this->ResetSelectMode();
    this->ResetDragOrigin();
    m_selectionSecondaryId.clear();
    if (!Object::IsLayerElement(m_selectionClassId) && !Object::IsControlElement(m_selectionClassId)) {
        EditorToolkit::ResetSelect();
    }
    if (!m_selectionId.empty()) m_selectMode = SelectMode::DRAG;

    // Snapshot the rendered page once. Mouse moves only need the drawing positions and IDs.
    DragSelection &drag = m_dragSelection.emplace();
    drag.pageId = page->GetID();
    drag.origin = origin;
    ListOfConstObjects objects;
    page->FillFlatList(objects);
    for (const Object *object : objects) {
        if (!object->IsLayerElement() && !object->IsControlElement()) continue;
        if (!this->IsContextElement(object)) continue;

        // Controls store their drawing position and bounding box on the floating positioner.
        const BoundingBox *box = object;
        if (object->IsControlElement()) {
            box = vrv_cast<const ControlElement *>(object)->GetCurrentFloatingPositioner();
        }
        if (!box || !box->HasContentBB() || box->HasEmptyBB()) continue;
        const Point position = m_view->ToDeviceContext(Point(object->GetDrawingX(), object->GetDrawingY()));
        drag.candidates.push_back({ object->GetID(), object->GetClassId(), position });
    }
}

void EditorToolkitShared::ResetDragOrigin()
{
    m_dragElementOrigins.clear();
    m_dragCursorPitchOrigin.reset();
    m_dragSelection.reset();
}

void EditorToolkitShared::ReloadEditStatus(const std::string &statusStr, bool insertMode)
{
    const nlohmann::json status = nlohmann::json::parse(statusStr, nullptr, false);
    if (!status.is_object()) {
        return;
    }

    if (!insertMode) m_chainedId = "";

    this->ResetSelect();

    // Selection object
    if (status.contains("selection") && status.at("selection").is_object()) {
        const nlohmann::json &selection = status.at("selection");

        if (selection.contains("id") && selection.at("id").is_string()) {
            m_selectionId = selection.at("id").get<std::string>();
        }
        if (selection.contains("element") && selection.at("element").is_string()) {
            std::string element = selection.at("element").get<std::string>();
            m_selectionClassId = ObjectFactory::GetInstance().GetClassId(element);
        }
        if (selection.contains("secondaryId") && selection.at("secondaryId").is_string()) {
            m_selectionSecondaryId = selection.at("secondaryId").get<std::string>();
        }
        else {
            m_selectionSecondaryId.clear();
        }
        const std::string selectMode = status.value("selectMode", "");
        if (selectMode == "layer") {
            this->SelectLayer();
        }
        else if ((selectMode == "drag") && selection.contains("set") && selection.at("set").is_array()) {
            m_selectMode = SelectMode::DRAG;
            for (const nlohmann::json &id : selection.at("set")) {
                if (id.is_string()) m_selectionSet.push_back(id.get<std::string>());
            }
        }
    }

    // Insertion object
    if ((status.contains("insertion") && status.at("insertion").is_object()) && insertMode) {
        const nlohmann::json &insertion = status.at("insertion");

        Cursor::InputMode inputMode = Cursor::PITCH_FIRST;
        if ((insertion.contains("inputMode") && insertion.at("inputMode").is_string())) {
            std::string inputModeStr = insertion.at("inputMode").get<std::string>();
            inputMode = Cursor::GetInputModeFromStr(inputModeStr);
        }

        bool chordMode = false;
        if (insertion.contains("chordMode") && insertion.at("chordMode").is_boolean()) {
            chordMode = insertion.at("chordMode").get<bool>();
        }

        bool autoBeam = true;
        if (insertion.contains("autoBeam") && insertion.at("autoBeam").is_boolean()) {
            autoBeam = insertion.at("autoBeam").get<bool>();
        }

        this->SetCursor(m_selectionId, inputMode, chordMode, autoBeam);
        // Undo and redo restore the cursor, but the previous gesture is over.
        this->ResetDragOrigin();

        if (insertion.contains("oct") && insertion.at("oct").is_number()) {
            int oct = insertion.at("oct").get<double>();
            m_cursor->SetOct(oct);
        }
        if (insertion.contains("pname") && insertion.at("pname").is_string()) {
            data_PITCHNAME pname = m_cursor->AttPitch::StrToPitchname(insertion.at("pname").get<std::string>());
            m_cursor->SetPname(pname);
        }
        if (insertion.contains("dur") && insertion.at("dur").is_string()) {
            data_DURATION dur = m_cursor->AttDurationLog::StrToDuration(insertion.at("dur").get<std::string>());
            m_cursor->SetDur(dur);
        }
        if (insertion.contains("dots") && insertion.at("dots").is_number()) {
            int dots = insertion.at("dots").get<double>();
            if (dots != 0) m_cursor->SetDots(dots);
        }
        if (insertion.contains("restMode") && insertion.at("restMode").is_boolean()) {
            bool restMode = insertion.at("restMode").get<bool>();
            if (restMode) m_cursor->SetRestMode(restMode);
        }
        if (insertion.contains("accid") && insertion.at("accid").is_string()) {
            data_ACCIDENTAL_WRITTEN accid = m_cursor->GetAccidElement()->AttAccidental::StrToAccidentalWritten(
                insertion.at("accid").get<std::string>());
            m_cursor->SetAccid(accid);
        }
        if (insertion.contains("accidImplicit") && insertion.at("accidImplicit").is_boolean()) {
            bool implicit = insertion.at("accidImplicit").get<bool>();
            m_cursor->SetAccidImplicit(implicit);
        }
    }

    this->SetEditStatus();
}

EditorToolkitShared::State EditorToolkitShared::GetCurrentState()
{
    MEIOutput meioutput(m_doc);
    meioutput.SetSerializing(true);
    meioutput.SetBasic(false);
    meioutput.SetScoreBasedMEI(false);
    return { meioutput.Export(), this->EditStatus(), m_options };
}

bool EditorToolkitShared::ReloadState(const State &state)
{
    this->ClearContext();
    const bool insertMode = this->InsertMode();
    m_cursor = NULL;

    MEIInput meiinput(m_doc);
    meiinput.SetDeserializing(true);
    bool success = meiinput.Import(state.data);
    if (success) {
        m_doc->PrepareData();
        m_doc->ScoreDefSetCurrentDoc(true);
        this->ReloadEditStatus(state.status, insertMode);
        if (state.options != m_options) m_editStatus["invalidLayout"] = true;
    }
    else {
        this->SetEditStatus();
    }
    return success;
}

bool EditorToolkitShared::CanUndo() const
{
    return (!m_undoStack.empty());
}

bool EditorToolkitShared::CanRedo() const
{
    return (!m_redoStack.empty());
}

bool EditorToolkitShared::CanCopyOrCut() const
{
    if (m_selectionId.empty()) return false;

    return true;
}

bool EditorToolkitShared::CanPaste() const
{
    if (m_selectionId.empty() || m_clipboard.GetClipboardType() == Clipboard::CLIPBOARD_NONE) return false;

    return true;
}

bool EditorToolkitShared::Undo()
{
    if (!CanUndo()) return false;

    m_redoStack.push_back(this->GetCurrentState());

    // Pop the previous state from undo stack
    State previous = m_undoStack.back();
    m_undoStack.pop_back();

    return ReloadState(previous);
}

bool EditorToolkitShared::Redo()
{
    if (!CanRedo()) return false;

    m_undoStack.push_back(this->GetCurrentState());

    // Pop redo state and load it
    State redoState = m_redoStack.back();
    m_redoStack.pop_back();

    return ReloadState(redoState);
}

void EditorToolkitShared::TrimUndoMemory()
{
    // Drop the oldest undo entries if we exceed the limit
    while ((m_undoMemoryUsage > UNDO_MEMORY_LIMIT) && !m_undoStack.empty()) {
        m_undoMemoryUsage -= m_undoStack.front().data.size();
        m_undoStack.pop_front();
    }
    LogInfo("Undo stack size: {}MB", m_undoMemoryUsage / 1024 / 1024);
}

bool EditorToolkitShared::PrepareSelectionAction(nlohmann::json &json, ActionSet &actionSet) const
{
    if (!json.contains("action") || !json.at("action").is_string()) return false;
    const std::string action = json.at("action").get<std::string>();
    if (action == "commit") return true;
    if (!json.contains("param")) return false;
    nlohmann::json &param = json.at("param");
    if (action == "chain") {
        if (!param.is_array()) return false;
        for (nlohmann::json &step : param) {
            if (!this->PrepareSelectionAction(step, actionSet)) return false;
        }
        return true;
    }
    // Only filtered deleteContent can be applied to individual selected elements.
    const bool isDelete = (action == "delete") || ((action == "deleteContent") && param.contains("elementNames"));
    // A mixed chain may create or change references between deletions.
    if (!isDelete) actionSet.deleteOnly = false;
    if (action == "drag") {
        actionSet.usesSelection = true;
        return true;
    }

    // Only repeat edits on the selection. Commands such as select, undo and score updates run once.
    static const std::array<const char *, 10> edits = { "copy", "cut", "insert", "insertControl", "insertNote",
        "insertRest", "keyDown", "paste", "set", "updatePitch" };
    if (!isDelete && (std::find(edits.begin(), edits.end(), action) == edits.end())) return false;
    // Deleting a target or replacing a staff can invalidate layer pointers anywhere in the chain.
    if ((action == "cut") || isDelete || (action == "paste")) {
        actionSet.useLayerLookup = false;
    }
    const char *key = (action == "insertControl") ? "startId" : "elementId";
    if (!param.contains(key)) return false;
    nlohmann::json &target = param.at(key);
    if (target == CHAINED_ID) return true;
    if ((target != SELECTION_ID) && (target != m_selectionId)) {
        return false;
    }
    target = SELECTION_ID;
    actionSet.usesSelection = true;
    return true;
}

bool EditorToolkitShared::ApplyActionToSelection(const nlohmann::json &json)
{
    // Capture undo before replacing the primary selection with individual targets.
    std::optional<State> undo;
    if (!m_undoPrepared) undo = this->GetCurrentState();
    const std::string selectionId = m_selectionId;
    const ClassId selectionClassId = m_selectionClassId;
    const bool layerSelection = (m_selectMode == SelectMode::LAYER);
    std::vector<std::string> dragRoots;
    if (!layerSelection) dragRoots = this->PrepareDragTargets();
    std::vector<std::string> selectedIds = std::move(m_selectionSet);
    this->ResetSelectMode();

    if (m_actionSet->deleteOnly) {
        FindAllReferencedObjectsFunctor findReferences(m_actionSet->referringIds);
        m_doc->Process(findReferences);
    }

    // Resolve layers in one traversal, without visiting their contents or caching individual edit targets.
    std::unordered_map<std::string, Object *> layers;
    if (layerSelection && m_actionSet->useLayerLookup) {
        for (Object *layer : m_doc->FindAllDescendantsByType(LAYER, false)) {
            layers.emplace(layer->GetID(), layer);
        }
    }

    bool success = false;
    const std::vector<std::string> &roots = layerSelection ? selectedIds : dragRoots;
    for (const std::string &id : roots) {
        if (layerSelection) {
            const std::unordered_map<std::string, Object *>::const_iterator it = layers.find(id);
            m_lookupLayer = (it == layers.end()) ? NULL : it->second;
        }
        if (this->ApplyActionToElement(json, id)) success = true;
    }
    m_lookupLayer = NULL;

    m_selectionId = selectionId;
    m_selectionClassId = selectionClassId;
    // Chained IDs belong to individual elements. The action set has no single target to reselect.
    m_chainedId.clear();
    if (layerSelection) {
        if (!this->SelectLayer()) this->ResetSelect();
    }
    else if (this->GetElement(selectionId, false)) {
        m_selectMode = SelectMode::DRAG;
        m_selectionSet = std::move(selectedIds);
        std::erase_if(m_selectionSet, [this](const std::string &id) { return !this->GetElement(id, false); });
    }
    else {
        this->ResetSelect();
    }

    // A failed chain can still have made changes before the failing step.
    if (undo && m_actionSet->undoPending && (success || (undo->data != this->GetCurrentState().data))) {
        this->PushUndo(std::move(*undo));
    }

    const bool commit = m_actionSet->commitPending;
    m_actionSet.reset();
    if (commit) {
        this->Commit();
    }
    else {
        this->SetEditStatus();
    }
    return success;
}

std::vector<std::string> EditorToolkitShared::PrepareDragTargets()
{
    // The primary selection can be a descendant of another selected element.
    std::vector<std::string> ids = { m_selectionId };
    ids.insert(ids.end(), m_selectionSet.begin(), m_selectionSet.end());
    for (const std::string &id : ids) {
        m_actionSet->selectedChildren.try_emplace(id);
    }

    // Link each target to its nearest selected ancestor before any edits can change the tree.
    std::vector<std::string> roots;
    for (const std::string &id : ids) {
        const Object *element = this->GetElement(id, false);
        if (!element) continue;
        const Object *parent = element->GetParent();
        while (parent && !m_actionSet->selectedChildren.contains(parent->GetID())) {
            parent = parent->GetParent();
        }
        if (parent) {
            m_actionSet->selectedChildren.at(parent->GetID()).push_back(id);
        }
        else {
            roots.push_back(id);
        }
    }
    return roots;
}

bool EditorToolkitShared::ApplyActionToElement(const nlohmann::json &json, const std::string &elementId)
{
    const Object *element = this->GetElement(elementId, false);
    if (!element) return false;

    // An edit may insert, move or delete children. Visit only the original children that still exist.
    std::vector<std::string> childIds;
    if (!m_actionSet->selectedChildren.empty()) {
        childIds = std::move(m_actionSet->selectedChildren.at(elementId));
    }
    else {
        childIds.reserve(element->GetChildCount());
        for (const Object *child : element->GetChildren()) {
            childIds.push_back(child->GetID());
        }
    }

    if (!element->Is(LAYER)) {
        m_selectionId = elementId;
        m_selectionClassId = element->GetClassId();
        m_chainedId.clear();
        if (this->ApplyEditorAction(json, false)) return true;
    }

    // Stop at the first accepting element on each branch, but always visit its siblings.
    bool success = false;
    for (const std::string &childId : childIds) {
        if (this->ApplyActionToElement(json, childId)) success = true;
    }
    return success;
}

void EditorToolkitShared::Commit()
{
    m_doc->PrepareData();
    m_doc->ScoreDefSetCurrentDoc(true);
    m_doc->RefreshLayout();
    m_undoPrepared = false;
    this->SetEditStatus();
}

bool EditorToolkitShared::Chain(const nlohmann::json &actions)
{
    bool status = true;
    m_chainedId = "";
    for (const nlohmann::json &action : actions) {
        status = this->ApplyEditorAction(action, !status);
    }
    return status;
}

bool EditorToolkitShared::SetCursor(std::string &elementId, Cursor::InputMode inputMode, bool chordMode, bool autoBeam)
{
    Layer *layer = NULL;
    LayerElement *position = NULL;
    Object *element = this->ResolveElement(elementId);
    if (!element) return false;
    this->ResetDragOrigin();
    bool updateAccid = false;
    if (element->Is(STAFF)) {
        updateAccid = true;
        layer = vrv_cast<Layer *>(element->FindDescendantByType(LAYER));
    }
    else if (element->Is(LAYER)) {
        updateAccid = true;
        layer = vrv_cast<Layer *>(element);
    }
    else if (element->IsLayerElement()) {
        layer = vrv_cast<Layer *>(element->GetFirstAncestor(LAYER));
        position = vrv_cast<LayerElement *>(element);
    }
    CursorFunctor cursorFunctor(layer, position);
    m_doc->Process(cursorFunctor);
    m_cursor = cursorFunctor.GetCursor();

    // Get the accid from the layer key signature
    if (m_cursor) {
        this->ResetSelectMode();
        m_cursor->SetInputMode(inputMode);
        m_cursor->SetAutoBeam(autoBeam);
        if (chordMode && m_cursor->GetPosition() && m_cursor->GetPosition()->IsAnyOf(std::array{ NOTE, CHORD })) {
            m_cursor->SetRestMode(false);
            m_cursor->SetChordMode(Cursor::ChordMode::EDIT_EXISTING);
        }
        if (updateAccid) {
            std::string placeholder;
            this->UpdatePitch(
                placeholder, m_cursor->GetPname(), m_cursor->GetOct(), ACCIDENTAL_WRITTEN_NONE, VRV_UNSET);
        }
        if (inputMode == Cursor::MOUSE) this->DragCursor(DRAG_START, 0);
    }

    this->SetEditStatus();

    return true;
}

bool EditorToolkitShared::UpdateCursor(bool restMode, bool chordMode, Cursor::TieMode tieMode, bool autoBeam)
{
    if (!InsertMode()) return true;

    if (chordMode) {
        m_cursor->SetRestMode(false);
        m_cursor->SetChordMode(Cursor::ChordMode::NEW);
    }
    else if (tieMode != Cursor::TieMode::TIE_NONE) {
        m_cursor->SetTieMode(tieMode);
    }
    else if (m_cursor->GetInputMode() == Cursor::PITCH_FIRST) {
        m_cursor->SetRestMode(restMode);
    }
    else if (autoBeam != m_cursor->IsAutoBeam()) {
        m_cursor->SetAutoBeam(autoBeam);
    }

    this->SetEditStatus();

    return true;
}

bool EditorToolkitShared::ResetCursor(bool maintainChordMode)
{
    if (this->InsertMode() && m_cursor->IsChordMode()) {
        if (m_cursor->GetPosition()) {
            // Use the bottom pitch
            if (m_cursor->GetPosition()->Is(CHORD)) {
                Chord *chord = vrv_cast<Chord *>(m_cursor->GetPosition());
                assert(chord);
                Note *note = chord->GetBottomNote();
                std::string placeholder;
                this->UpdatePitch(placeholder, note->GetPname(), note->GetOct(), ACCIDENTAL_WRITTEN_NONE, VRV_UNSET);
            }
            this->MoveCursor(m_cursor->GetPosition(), maintainChordMode);
        }
        if (m_cursor) {
            if (maintainChordMode) {
                this->UpdateCursor(false, true, Cursor::TieMode::TIE_NONE, false);
            }
            else {
                m_cursor->SetChordMode(Cursor::ChordMode::CHORD_NONE);
            }
        }
        this->ResetDragOrigin();
        return true;
    }

    CursorFunctor cursorFunctor(NULL, NULL);
    m_doc->Process(cursorFunctor);
    m_cursor = NULL;
    this->ResetDragOrigin();

    this->SetEditStatus();

    return true;
}

bool EditorToolkitShared::Copy(std::string &elementId)
{
    if (!this->CanCopyOrCut()) return false;

    Object *object = this->ResolveElement(elementId);
    return object && m_clipboard.Copy(object);
}

bool EditorToolkitShared::Cut(std::string &elementId)
{
    if (this->InsertMode() || !this->Copy(elementId)) return false;

    const Object *element = this->GetElement(elementId);
    if (element && element->IsAnyOf(std::array{ LAYER, STAFF, MEASURE })) return this->DeleteContent(elementId);
    return this->Delete(elementId, DELETE_NO_NAVIGATON);
}

bool EditorToolkitShared::Paste(std::string &elementId)
{
    if (!this->CanPaste()) return false;

    Object *object = this->ResolveElement(elementId);
    if (!object) return false;

    if (m_clipboard.Paste(object)) {
        this->ResetSelect();
        // Paste replaces the staff but preserves the target ID.
        m_chainedId = elementId;
        this->Select(m_chainedId, false, SelectCustom::SELECT_NONE);
        this->ClearContext();
        this->SetEditStatus();
        return true;
    }
    else {
        return false;
    }
}

bool EditorToolkitShared::Delete(std::string &elementId, DeleteNavigation navigation)
{
    if (this->InsertMode()) return true;

    Object *element = this->ResolveElement(elementId);
    if (!element) return false;
    const Measure *measure = element->Is(MEASURE) ? vrv_cast<const Measure *>(element) : NULL;
    if (!measure && !element->IsLayerElement() && !element->IsControlElement()) return false;
    if (measure && measure->IsFirstInSystem() && measure->IsLastInSystem()) {
        if (m_doc->FindAllDescendantsByType(MEASURE, false).size() < 2) return false;
    }

    this->PrepareUndo();
    if (measure) {
        const bool forward = navigation == DELETE_FORWARD;
        const Measure *next = forward ? this->GetNextMeasure(measure) : this->GetPreviousMeasure(measure);
        if (!next) next = forward ? this->GetPreviousMeasure(measure) : this->GetNextMeasure(measure);
        m_chainedId = next ? next->GetID() : "";
    }
    else if (navigation != DELETE_NO_NAVIGATON) {
        int direction = (navigation == DELETE_BACKSPACE) ? 37 : 39;
        this->Navigate(elementId, direction);
        if (m_chainedId.empty() && element->GetParent()) m_chainedId = element->GetParent()->GetID();
    }

    std::set<std::string> postProcessObjects;
    this->PostProcessDeleteObjects(element, postProcessObjects);
    this->DeleteObjects({ element });

    for (auto id : postProcessObjects) {
        this->PostProcessDelete(id);
    }

    this->ResetSelect();
    // Check that is has not been deleted in post-processing
    if (!m_chainedId.empty() && !m_doc->FindDescendantByID(m_chainedId)) {
        m_chainedId = "";
    }
    if (!m_chainedId.empty()) {
        this->Select(m_chainedId, false, SelectCustom::SELECT_NONE);
    }

    this->ClearContext();
    this->SetEditStatus();
    return true;
}

bool EditorToolkitShared::DeleteContent(std::string &elementId, const std::vector<ClassId> &classIds)
{
    if (this->InsertMode()) return false;

    const Object *container = this->ResolveElement(elementId);
    if (!container) return false;

    ArrayOfConstObjects targets;
    if (classIds.empty()) {
        if (!this->DeleteContentContainer(container, targets)) return false;
    }
    else {
        // Skip the target itself and stop at each match, since deletion removes its subtree.
        ClassIdsComparison matches(classIds);
        ListOfConstObjects descendants;
        FindAllConstByComparisonFunctor findMatches(&matches, &descendants);
        findMatches.SetContinueDepthSearchForMatches(false);
        container->Process(findMatches, UNLIMITED_DEPTH, true);
        for (const Object *object : descendants) {
            // An articulation or accidental can also be encoded as an attribute.
            if (object->IsAttribute() || this->IsContextElement(object)) targets.push_back(object);
        }
    }

    if (!targets.empty()) {
        this->PrepareUndo();
        this->DeleteObjects(targets);
        this->ClearContext();

        // The caller may have targeted a container by ID while one of its notes was selected.
        if (!m_selectionId.empty() && !this->GetElement(m_selectionId, false)) {
            return this->Select(elementId, false, SELECT_NONE);
        }
        if (!m_selectionSecondaryId.empty() && !this->GetElement(m_selectionSecondaryId, false)) {
            m_selectionSecondaryId.clear();
        }
        if (m_selectMode == SelectMode::DRAG) {
            std::erase_if(m_selectionSet, [this](const std::string &id) { return !this->GetElement(id, false); });
        }
    }
    this->SetEditStatus();
    return true;
}

bool EditorToolkitShared::DeleteContentContainer(const Object *container, ArrayOfConstObjects &targets) const
{
    if (!container->IsAnyOf(std::array{ LAYER, STAFF, MEASURE })) return false;
    const Measure *measure
        = vrv_cast<const Measure *>(container->Is(MEASURE) ? container : container->GetFirstAncestor(MEASURE));
    if (!measure) return false;
    const Layer *layer = container->Is(LAYER) ? vrv_cast<const Layer *>(container) : NULL;
    const Staff *staff = NULL;
    if (!container->Is(MEASURE)) {
        staff = vrv_cast<const Staff *>(layer ? layer->GetFirstAncestor(STAFF) : container);
        if (!staff) return false;
    }

    if (layer) {
        this->DeleteContentLayer(layer, targets);
    }
    else if (staff) {
        this->DeleteContentStaff(staff, targets);
    }
    else {
        this->DeleteContentMeasure(measure, targets);
    }
    this->DeleteContentControls(measure, staff, layer, targets);
    return true;
}

void EditorToolkitShared::DeleteContentMeasure(const Measure *measure, ArrayOfConstObjects &targets) const
{
    for (const Object *staff : measure->FindAllDescendantsByType(STAFF, false, 1)) {
        this->DeleteContentStaff(vrv_cast<const Staff *>(staff), targets);
    }
}

void EditorToolkitShared::DeleteContentStaff(const Staff *staff, ArrayOfConstObjects &targets) const
{
    for (const Object *layer : staff->FindAllDescendantsByType(LAYER, false, 1)) {
        this->DeleteContentLayer(vrv_cast<const Layer *>(layer), targets);
    }
}

void EditorToolkitShared::DeleteContentLayer(const Layer *layer, ArrayOfConstObjects &targets) const
{
    // Depth one includes editorial wrappers but stops at the outermost layer elements.
    ListOfConstObjects objects;
    AddToFlatListFunctor addToFlatList(&objects);
    layer->Process(addToFlatList, 1, true);
    for (const Object *object : objects) {
        if (object->IsLayerElement()) targets.push_back(object);
    }
}

void EditorToolkitShared::DeleteContentControls(
    const Measure *measure, const Staff *staff, const Layer *layer, ArrayOfConstObjects &targets) const
{
    // Controls live under the measure. Check them once for the original selection.
    ListOfConstObjects objects;
    AddToFlatListFunctor addToFlatList(&objects);
    measure->Process(addToFlatList, 1, true);
    const bool singleStaff = staff && (measure->GetStaffCount() == 1);
    for (const Object *object : objects) {
        if (!object->IsControlElement() || !this->IsContextElement(object)) continue;

        // DeleteObjects collects ID-based controls with their anchors, even across measures.
        if (staff) {
            const TimePointInterface *timePoint = object->GetTimePointInterface();
            if (!timePoint || timePoint->HasStartid()) continue;
            const bool onStaff = timePoint->HasStaff() ? timePoint->IsOnStaff(staff->GetN()) : singleStaff;
            if (!onStaff) continue;
            if (layer && !object->HasAttribute("layer", std::to_string(layer->GetN()))) continue;
        }
        targets.push_back(object);
    }
}

void EditorToolkitShared::DeleteObjects(const ArrayOfConstObjects &objects)
{
    if (objects.empty()) return;

    // Resolve all references before removing anything. A single index covers the entire container.
    MapOfReferringIds referringIds;
    const MapOfReferringIds *index = (m_actionSet && m_actionSet->deleteOnly) ? &m_actionSet->referringIds : NULL;
    if (!index && ((objects.size() > 1) || objects.front()->Is(MEASURE))) {
        FindAllReferencedObjectsFunctor findReferences(referringIds);
        m_doc->Process(findReferences);
        index = &referringIds;
    }
    std::set<std::string> ids;
    SetOfConstObjects visited;
    for (const Object *object : objects) {
        ids.insert(object->GetID());
        m_doc->CollectReferringObjects(object, ids, visited, index);
    }
    for (const std::string &id : ids) {
        Object *object = m_doc->FindDescendantByID(id);
        if (object && object->GetParent()) object->GetParent()->DeleteChild(object);
    }
}

void EditorToolkitShared::PostProcessDeleteObjects(const Object *element, std::set<std::string> &toPostProcess)
{
    if (element->Is(NOTE)) {
        const Note *note = vrv_cast<const Note *>(element);
        assert(note);
        if (note->IsChordTone()) toPostProcess.insert(note->IsChordTone()->GetID());
    }
    if (element->HasInterface(INTERFACE_DURATION) && element->IsLayerElement()) {
        const Object *beam = element->GetFirstAncestor(BEAM);
        if (beam) toPostProcess.insert(beam->GetID());
        const Object *tuplet = element->GetFirstAncestor(TUPLET);
        if (tuplet) toPostProcess.insert(tuplet->GetID());
        const Object *graceGrp = element->GetFirstAncestor(GRACEGRP);
        if (graceGrp) toPostProcess.insert(graceGrp->GetID());
    }
}

void EditorToolkitShared::PostProcessDelete(const std::string &elementId)
{
    Object *object = m_doc->FindDescendantByID(elementId);
    if (!object) return;

    if (object->Is(CHORD)) {
        Chord *chord = vrv_cast<Chord *>(object);
        assert(chord);
        int count = chord->GetChildCount(NOTE, UNLIMITED_DEPTH);
        if (count != 1) return;

        Note *note = chord->GetTopNote();
        note->DurationInterface::operator=(*chord);
        note->AttCue::operator=(*chord);
        note->AttGraced::operator=(*chord);
        note->AttStems::operator=(*chord);
        note->AttStemsCmn::operator=(*chord);
        ListOfObjects artics = chord->FindAllDescendantsByType(ARTIC, false, 1);
        for (Object *artic : artics) {
            artic->MoveItselfTo(note);
        }

        Object *parent = chord->GetParent();
        assert(parent);
        int idx = chord->GetIdx();
        chord->DetachChild(note->GetIdx());
        parent->InsertChild(note, idx);

        std::string placeholder = chord->GetID();
        this->Delete(placeholder, DELETE_NO_NAVIGATON);
        m_chainedId = note->GetID();
    }
    else if (object->Is(BEAM)) {
        Beam *beam = vrv_cast<Beam *>(object);
        assert(beam);
        ListOfObjects descendants;
        ClassIdsComparison comparison({ CHORD, NOTE, REST });
        beam->FindAllDescendantsByComparison(&descendants, &comparison, 1);
        if (descendants.size() != 1) return;

        Object *parent = beam->GetParent();
        assert(parent);
        int idx = beam->GetIdx();
        beam->DetachChild(descendants.front()->GetIdx());
        parent->InsertChild(descendants.front(), idx);

        std::string placeholder = beam->GetID();
        this->Delete(placeholder, DELETE_NO_NAVIGATON);
        m_chainedId = descendants.front()->GetID();
    }
    else if (object->IsAnyOf(std::array{ GRACEGRP, TUPLET })) {
        ListOfObjects descendants;
        ClassIdsComparison comparison({ CHORD, NOTE, REST });
        object->FindAllDescendantsByComparison(&descendants, &comparison);
        if (!descendants.empty()) return;

        Object *parent = object->GetParent();
        assert(parent);
        std::string placeholder = object->GetID();
        this->Delete(placeholder, DELETE_NO_NAVIGATON);
        m_chainedId = parent->GetID();
    }
}

void EditorToolkitShared::PostEditRestriction(Object *element)
{
    if (element->HasInterface(INTERFACE_DURATION) && element->IsLayerElement()) {
        LayerElement *layerElement = vrv_cast<LayerElement *>(element);
        assert(layerElement);
        if (layerElement->IsInBeam()) {
            DurationInterface *interface = layerElement->GetDurationInterface();
            assert(interface);
            if (interface->HasDur()) interface->SetDur(std::max(interface->GetDur(), DURATION_8));
        }
    }
}

bool EditorToolkitShared::Drag(DragPhase phase, int startX, int startY, int dx, int dy)
{
    if ((phase == DRAG_START) && !m_actionSet) this->ResetDragOrigin();

    // dy is cumulative from the start of the gesture. Drawing coordinates increase upwards.
    const int drawingDeltaY = -dy * DEFINITION_FACTOR;
    const bool success
        = this->InsertMode() ? this->DragCursor(phase, drawingDeltaY) : this->DragElement(phase, drawingDeltaY);

    if (phase == DRAG_END) {
        m_dragElementOrigins.erase(m_selectionId);
        m_dragCursorPitchOrigin.reset();
    }
    return success;
}

bool EditorToolkitShared::DragCursor(DragPhase phase, int drawingDeltaY)
{
    if (m_cursor->GetInputMode() != Cursor::MOUSE) return true;

    if (phase == DRAG_START) {
        // SetCursor can start a drag before the cursor has a drawing position.
        m_dragCursorPitchOrigin = PitchInterface::CalcLoc(m_cursor->GetPname(), m_cursor->GetOct(), 0);
        return true;
    }
    if (!m_dragCursorPitchOrigin) return false;

    const Staff *staff = m_cursor->GetAncestorStaff(ANCESTOR_ONLY, false);
    if (!staff) return false;
    const int unit = m_doc->GetDrawingUnit(staff->m_drawingStaffSize);
    if (unit <= 0) return false;

    const int minLoc = PitchInterface::CalcLoc(PITCHNAME_c, 0, 0);
    const int maxLoc = PitchInterface::CalcLoc(PITCHNAME_b, 9, 0);
    const int loc = std::clamp(*m_dragCursorPitchOrigin + drawingDeltaY / unit, minLoc, maxLoc);
    data_PITCHNAME pname;
    int oct;
    std::tie(pname, oct) = PitchInterface::CalcPitch(loc, 0);
    if ((pname == m_cursor->GetPname()) && (oct == m_cursor->GetOct())) {
        return true;
    }

    std::string elementId;
    return this->UpdatePitch(elementId, pname, oct, ACCIDENTAL_WRITTEN_NONE, VRV_UNSET);
}

bool EditorToolkitShared::DragElement(DragPhase phase, int drawingDeltaY)
{
    if (m_selectionId.empty()) return false;
    Object *element = this->GetElement(m_selectionId);
    if (!element || !element->IsAnyOf(std::array{ NOTE, REST })) return false;

    if (phase == DRAG_START) {
        // A partial layout can move each element independently during the same gesture.
        m_dragElementOrigins[m_selectionId] = Point(element->GetDrawingX(), element->GetDrawingY());
        return true;
    }
    const std::map<std::string, Point>::const_iterator origin = m_dragElementOrigins.find(m_selectionId);
    if (origin == m_dragElementOrigins.end()) return false;

    LayerElement *layerElement = vrv_cast<LayerElement *>(element);
    assert(layerElement);
    Layer *layer = NULL;
    const Staff *staff = layerElement->GetCrossStaff(layer);
    if (!staff) {
        layer = vrv_cast<Layer *>(element->GetFirstAncestor(LAYER));
        staff = layerElement->GetAncestorStaff(ANCESTOR_ONLY, false);
    }
    if (!layer || !staff) return false;

    const int unit = m_doc->GetDrawingUnit(staff->m_drawingStaffSize);
    if (unit <= 0) return false;

    const int steps = drawingDeltaY / unit;
    const int y = origin->second.y + steps * unit;
    if (!std::in_range<int>(y)) return false;

    int oct;
    const data_PITCHNAME pname
        = static_cast<data_PITCHNAME>(m_view->CalculatePitchCode(layer, y, origin->second.x, &oct));
    if (element->Is(NOTE)) {
        this->PrepareUndo();
        // Keep the written accidental during the preview and recalculate it on release.
        if (phase == DRAG_END) {
            return this->UpdatePitch(m_selectionId, pname, oct, ACCIDENTAL_WRITTEN_NONE, VRV_UNSET);
        }
        PitchInterface *pitch = element->GetPitchInterface();
        pitch->SetPname(pname);
        pitch->SetOct(oct);
        return true;
    }

    PositionInterface *position = element->GetPositionInterface();
    assert(position);
    if ((steps == 0) && !position->HasPloc() && !position->HasOloc()) {
        return true;
    }

    this->PrepareUndo();
    position->ResetStaffLoc();
    position->SetPloc(pname);
    position->SetOloc(oct);
    return true;
}

bool EditorToolkitShared::InsertControl(std::string &elementName, std::string &startId, std::string &endId)
{
    if (this->InsertMode()) return true;

    Object *start = this->ResolveElement(startId, false);
    if (!start) return false;

    Measure *measure = vrv_cast<Measure *>(start->GetFirstAncestor(MEASURE));
    if (!measure) return false;

    Object *childElement = this->PrepareInsertion(measure, elementName);
    if (!childElement) return false;

    if (!measure->AddChild(childElement)) {
        delete childElement;
        return false;
    }

    TimePointInterface *timePointInterface = childElement->GetTimePointInterface();
    if (timePointInterface) timePointInterface->SetStartid("#" + startId);

    if (!endId.empty()) {
        Object *end = this->ResolveElement(endId, false);
        if (!end) return false;

        TimeSpanningInterface *timeSpanningInterface = childElement->GetTimeSpanningInterface();
        if (timeSpanningInterface && !endId.empty()) timeSpanningInterface->SetEndid("#" + endId);
    }

    return true;
}

bool EditorToolkitShared::KeyDown(std::string &elementId, int key, bool shiftKey, bool ctrlKey)
{
    Object *element = (m_cursor) ? m_cursor : this->ResolveElement(elementId);
    if (!element) return false;

    // Let the traversal reach the notes in a chord for pitch keys, or stop at the chord for duration keys.
    if (m_actionSet) {
        const bool pitchKey = (key == KEY_UP) || (key == KEY_DOWN);
        const bool durationKey = (key == KEY_LEFT) || (key == KEY_RIGHT) || (key == KEY_DOT);
        if (!(pitchKey && element->HasInterface(INTERFACE_PITCH))
            && !(durationKey && element->HasInterface(INTERFACE_DURATION))) {
            return false;
        }
    }

    // For elements whose y-position corresponds to a certain pitch
    const bool mouseMode = m_cursor && (m_cursor->GetInputMode() == Cursor::MOUSE);
    if (element->HasInterface(INTERFACE_PITCH) && !mouseMode) {
        PitchInterface *interface = element->GetPitchInterface();
        assert(interface);
        int step;
        switch (key) {
            case KEY_UP: step = 1; break;
            case KEY_DOWN: step = -1; break;
            default: step = 0;
        }
        if (ctrlKey) step *= 7;
        interface->AdjustPitchByOffset(step);
        // This will reset the accidental also for octave shifts
        this->UpdatePitch(elementId, interface->GetPname(), interface->GetOct(), ACCIDENTAL_WRITTEN_NONE, VRV_UNSET);
    }
    if (element->HasInterface(INTERFACE_DURATION) && (!m_cursor || !m_cursor->Veto("dur"))) {
        DurationInterface *interface = element->GetDurationInterface();
        assert(interface);
        switch (key) {
            case KEY_LEFT: interface->DecreaseCMNDuration(); break;
            case KEY_RIGHT: interface->IncreaseCMNDuration(); break;
            case KEY_DOT: interface->HasDots() ? interface->ResetAugmentDots() : interface->SetDots(1);
            default: break;
        }
        //
        if (m_cursor && (key == KEY_LEFT || key == KEY_RIGHT)) m_cursor->OnSet("dur");
    }

    this->PostEditRestriction(element);

    this->SetEditStatus();

    return true;
}

bool EditorToolkitShared::Navigate(std::string &elementId, const int &direction)
{
    static auto classIds = { CHORD, MREST, NOTE, REST };

    if (this->InsertMode()) return true;

    // disable horizontal navigation for now
    if (direction != 37 && direction != 39) return true;

    const bool forward = (direction == 39);

    m_chainedId = "";
    this->SetEditStatus();

    const Object *element = this->GetElement(elementId);
    if (!element) return false;

    const LayerElement *layerElement = dynamic_cast<const LayerElement *>(element);
    if (!layerElement) return true;

    const Layer *layer = vrv_cast<const Layer *>(layerElement->GetFirstAncestor(LAYER));
    if (!layer) return true;

    const LayerElement *result = layerElement;

    while (result) {
        // keycode left
        result = (forward) ? layer->GetNextInLayer(result) : layer->GetPreviousInLayer(result);

        if (!result || (layerElement->GetAlignment() == result->GetAlignment())) continue;

        if (result->IsAnyOf(classIds)) break;
    }

    if (!result) {
        ClassIdsComparison matches(classIds);
        if (forward) {
            layer = this->GetNextLayer(layer);
            if (!layer) return true;
            result = vrv_cast<const LayerElement *>(layer->FindDescendantByComparison(&matches));
        }
        else {
            layer = this->GetPreviousLayer(layer);
            if (!layer) return true;
            result = vrv_cast<const LayerElement *>(
                layer->FindDescendantByComparison(&matches, UNLIMITED_DEPTH, BACKWARD));
        }
    }

    if (result) {
        if (result->Is(NOTE)) {
            const Note *note = vrv_cast<const Note *>(result);
            assert(note);
            if (note->IsChordTone()) result = note->IsChordTone();
        }
        if (result->Is(CHORD)) {
            const Chord *chord = vrv_cast<const Chord *>(result);
            assert(chord);
            result = chord->GetTopNote();
        }
    }

    if (result) m_chainedId = result->GetID();

    this->SetEditStatus();
    return true;
}

const Object *EditorToolkitShared::GetElementInScoreDef(std::string &elementId) const
{
    FindElementInLayerStaffDefFunctor findElementInLayerStaffDef(elementId);
    if (m_doc->GetDrawingPage()) {
        m_doc->GetDrawingPage()->Process(findElementInLayerStaffDef);
    }
    if (!findElementInLayerStaffDef.GetElement()) {
        m_doc->Process(findElementInLayerStaffDef);
    }

    const Object *scoreDefElement = findElementInLayerStaffDef.GetElement();
    if (!scoreDefElement) return NULL;

    ScoreOrPartElement *scoreOfPart = m_doc->GetFirstVisibleScoreOrPart();
    const ScoreDef *mainScoreDef = scoreOfPart ? scoreOfPart->GetScoreDef() : NULL;
    if (findElementInLayerStaffDef.IsInMainScoreDef()) {
        elementId = MAIN_SCOREDEF;
        return mainScoreDef;
    }

    const Object *start = scoreDefElement->GetFirstAncestor(LAYER);
    if (!start) {
        if (mainScoreDef) elementId = MAIN_SCOREDEF;
        return mainScoreDef;
    }

    ClassIdComparison scoreDefComparison(SCOREDEF);
    FindPreviousChildByComparisonFunctor findPreviousScoreDef(&scoreDefComparison, start);
    m_doc->Process(findPreviousScoreDef);
    const Object *scoreDef = findPreviousScoreDef.GetElement();

    if (scoreDef) {
        elementId = scoreDef->GetID();
        return scoreDef;
    }

    if (mainScoreDef) elementId = MAIN_SCOREDEF;
    return mainScoreDef;
}

bool EditorToolkitShared::Select(std::string &elementId, bool secondary, SelectCustom custom)
{
    if (this->InsertMode()) return (custom != SELECT_LAYER);

    if (custom == SELECT_LAYER) {
        if (!this->SelectLayer()) return false;
    }
    else if (secondary) {
        m_selectionSecondaryId = "";
        if (!m_selectionId.empty() && Object::IsLayerElement(m_selectionClassId)) {
            Object *element = this->GetElement(elementId);
            if (!element) return false;
            m_selectionSecondaryId = elementId;
        }
    }
    else if (custom == PARENT_CHORD) {
        m_selectionSecondaryId = "";
        if (!m_selectionId.empty()) {
            Object *element = this->GetElement(elementId);
            if (!element || !element->Is(NOTE)) return false;
            Note *note = vrv_cast<Note *>(element);
            if (note && note->IsChordTone()) {
                Chord *chord = note->IsChordTone();
                m_selectionId = chord->GetID();
                m_selectionClassId = chord->GetClassId();
            }
        }
    }
    else if (custom == PARENT_MEASURE) {
        m_selectionSecondaryId = "";
        if (!m_selectionId.empty()) {
            Object *element = this->GetElement(elementId);
            if (!element || !element->Is(STAFF)) return false;
            Object *measure = element->GetFirstAncestor(MEASURE);
            if (measure) {
                m_selectionId = measure->GetID();
                m_selectionClassId = measure->GetClassId();
            }
        }
    }
    else if (custom == FIRST_DESCENDANT_TEXT) {
        m_selectionSecondaryId = "";
        if (!m_selectionId.empty()) {
            Object *element = this->GetElement(elementId);
            if (!element || !element->IsAnyOf(std::array{ DIR, DYNAM, FING, SYL })) return false;
            Object *text = element->FindDescendantByType(TEXT);
            if (text) {
                m_selectionId = text->GetID();
                m_selectionClassId = text->GetClassId();
            }
        }
    }
    else {
        this->ResetSelect();

        // No log error because we would still look in staffDef
        const Object *element = this->GetElement(elementId, false);
        if (!element) {
            element = this->GetElementInScoreDef(elementId);
        }
        if (!element) return false;

        m_selectionId = elementId;
        m_selectionClassId = element->GetClassId();
    }

    if ((m_selectMode != SelectMode::NONE) && (custom != SELECT_LAYER)) {
        this->ResetSelectMode();
    }
    this->SetEditStatus();

    return true;
}

bool EditorToolkitShared::SelectDrag(DragPhase phase, Point position)
{
    const Page *page = m_doc->GetDrawingPage();
    if (!page || this->InsertMode()) return false;

    if (phase == DRAG_START) {
        this->StartDragSelection(page, position);
    }
    else {
        if (!m_dragSelection) return false;
        if (m_dragSelection->pageId != page->GetID()) {
            m_dragSelection.reset();
            return false;
        }
        const Point origin = m_dragSelection->origin;
        const Point end = origin + position;
        const Point min = Point::Min(origin, end);
        const Point max = Point::Max(origin, end);
        bool primaryInside = false;
        ClassId firstClassId = UNSPECIFIED;
        m_selectionSet.clear();
        for (const DragSelection::Candidate &candidate : m_dragSelection->candidates) {
            const Point &p = candidate.position;
            if ((p.x < min.x) || (p.x > max.x) || (p.y < min.y) || (p.y > max.y)) continue;

            // Keep the primary selection stable while the rectangle changes.
            if (m_selectionId.empty()) {
                m_selectionId = candidate.id;
                m_selectionClassId = candidate.classId;
                m_selectMode = SelectMode::DRAG;
            }
            if (candidate.id == m_selectionId) {
                primaryInside = true;
            }
            else if (Object::IsLayerElement(candidate.classId) == Object::IsLayerElement(m_selectionClassId)) {
                if (m_selectionSet.empty()) firstClassId = candidate.classId;
                m_selectionSet.push_back(candidate.id);
            }
        }
        if (phase == DRAG_END) {
            if (!primaryInside && !m_selectionSet.empty()) {
                m_selectionId = m_selectionSet.front();
                m_selectionClassId = firstClassId;
                m_selectionSet.erase(m_selectionSet.begin());
            }
            m_dragSelection.reset();
        }
    }

    m_chainedId.clear();
    this->SetEditStatus();
    return true;
}

bool EditorToolkitShared::Set(std::string &elementId, const std::string &attribute, const std::string &value)
{
    static const std::array<const char *, 5> allowCursor = { "oct", "pname", "dots", "dur", "accid" };

    // Restrict set action on cursor
    if (this->InsertMode()) {
        if (std::find(allowCursor.begin(), allowCursor.end(), attribute) == allowCursor.end()) return true;
        if (m_cursor->Veto(attribute)) return true;
        m_cursor->OnSet(attribute);
    }

    Object *element = (m_cursor) ? m_cursor : this->ResolveElement(elementId);
    if (!element) return false;

    if (m_cursor && attribute == "accid") {
        element = m_cursor->GetAccidElement();
    }

    bool success = false;
    if (element->Is(TEXT) && (attribute == "text")) {
        Text *text = vrv_cast<Text *>(element);
        assert(text);
        text->SetText(UTF8to32(value));
        success = true;
    }
    else if (AttModule::SetAnalytical(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetCmn(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetCmnornaments(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetCritapp(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetEdittrans(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetExternalsymbols(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetFacsimile(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetFigtable(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetFingering(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetGestural(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetHarmony(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetHeader(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetMei(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetMensural(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetMidi(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetNeumes(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetPagebased(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetPerformance(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetShared(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetStringtab(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetUsersymbols(element, attribute, value)) {
        success = true;
    }
    else if (AttModule::SetVisual(element, attribute, value)) {
        success = true;
    }

    if (m_actionSet && !success) return false;

    // Restriction on some actions
    this->PostEditRestriction(element);

    if (attribute == "n") this->RefreshLayerSelection();
    this->SetEditStatus();

    return success;
}

bool EditorToolkitShared::UpdatePitch(
    std::string &elementId, data_PITCHNAME pname, int oct, data_ACCIDENTAL_WRITTEN accid, int midi)
{
    Object *element = (m_cursor) ? m_cursor : this->ResolveElement(elementId);
    if (!element) return false;

    // For elements whose y-position corresponds to a certain pitch
    if (!element->HasInterface(INTERFACE_PITCH)) return !m_actionSet;

    const Layer *layer = vrv_cast<const Layer *>(element->GetFirstAncestor(LAYER));
    assert(layer);

    PitchInterface *interface = element->GetPitchInterface();

    if (pname != PITCHNAME_NONE) {
        interface->SetPname(pname);
        if (oct != VRV_UNSET) interface->SetOct(oct);
        if (m_cursor) m_cursor->SetAccid(accid);
    }
    else if (midi != VRV_UNSET) {
        data_KEYSIGNATURE keySig;
        if (layer->GetCurrentKeySig()) keySig = layer->GetCurrentKeySig()->ConvertToSig();
        MidiSpelling spelling = this->SpellMidi(midi, keySig);
        interface->SetPname(spelling.pname);
        accid = spelling.accid;
        if (accid == ACCIDENTAL_WRITTEN_NONE) accid = ACCIDENTAL_WRITTEN_n;
        interface->SetOct(midi / 12 - 1);
    }

    if (!m_cursor) {
        Accid *accid = vrv_cast<Accid *>(element->FindDescendantByType(ACCID, 1));
        if (accid) element->DeleteChild(accid);
    }
    else {
        m_cursor->SetAccid(ACCIDENTAL_WRITTEN_NONE);
    }

    data_ACCIDENTAL_WRITTEN actualAccid;
    bool isImplicit;
    // Since we do not know the pitch yet just set it to the cursor
    if (m_cursor && m_cursor->GetInputMode() == Cursor::InputMode::DURATION_FIRST) {
        actualAccid = accid;
        isImplicit = false;
    }
    else {
        std::tie(actualAccid, isImplicit) = this->GetActualAccid(element, accid);
    }

    if (actualAccid != ACCIDENTAL_WRITTEN_NONE) {
        if (m_cursor) {
            m_cursor->SetAccid(actualAccid);
            m_cursor->SetAccidImplicit(isImplicit);
        }
        else if (element->IsSupportedChild(ACCID)) {
            Accid *accidElement = new Accid();
            if (isImplicit) {
                accidElement->SetAccidGes(Att::AccidentalWrittenToGestural(actualAccid));
            }
            else {
                accidElement->SetAccid(actualAccid);
            }
            element->AddChild(accidElement);
            this->ClearContext();
        }
    }

    this->SetEditStatus();

    return true;
}

std::pair<data_ACCIDENTAL_WRITTEN, bool> EditorToolkitShared::GetActualAccid(
    Object *element, data_ACCIDENTAL_WRITTEN accid)
{
    PitchInterface *interface = element->GetPitchInterface();
    assert(interface);

    const Layer *layer = vrv_cast<const Layer *>(element->GetFirstAncestor(LAYER));
    assert(layer);

    const LayerElement *reference = vrv_cast<const LayerElement *>(element);
    assert(reference);
    data_ACCIDENTAL_WRITTEN previousAccid = this->GetAccidBefore(
        (m_cursor ? m_cursor->GetPosition() : reference), interface->GetPname(), interface->GetOct());

    if (previousAccid == ACCIDENTAL_WRITTEN_NONE) {
        MapOfOctavedPitchAccid currentAccids;
        if (layer->GetCurrentKeySig()) layer->GetCurrentKeySig()->FillMap(currentAccids);
        const int octavedPitch = interface->GetPname() + interface->GetOct() * 7;
        previousAccid = currentAccids.contains(octavedPitch) ? currentAccids.at(octavedPitch) : ACCIDENTAL_WRITTEN_NONE;
    }

    data_ACCIDENTAL_WRITTEN actualAccid = ACCIDENTAL_WRITTEN_NONE;
    bool isImplicit = true;
    if (accid != ACCIDENTAL_WRITTEN_NONE) {
        if (accid != ACCIDENTAL_WRITTEN_n || previousAccid != ACCIDENTAL_WRITTEN_NONE) {
            actualAccid = accid;
            isImplicit = (accid == previousAccid);
        }
    }
    else if (previousAccid != ACCIDENTAL_WRITTEN_NONE) {
        actualAccid = previousAccid;
    }

    return { actualAccid, isImplicit };
}

data_ACCIDENTAL_WRITTEN EditorToolkitShared::GetAccidBefore(const LayerElement *element, data_PITCHNAME pname, int oct)
{
    if (!element) return ACCIDENTAL_WRITTEN_NONE;

    const Layer *layer = vrv_cast<const Layer *>(element->GetFirstAncestor(LAYER));
    assert(layer);
    ListOfConstObjects notes = layer->FindAllDescendantsByType(NOTE);
    bool breakAtNext = false;
    data_ACCIDENTAL_WRITTEN previous = ACCIDENTAL_WRITTEN_NONE;
    for (auto &object : notes) {
        const Note *note = vrv_cast<const Note *>(object);
        assert(note);
        // Still go through all the notes because it might be a chord
        if (element->GetAlignment() == note->GetAlignment()) {
            breakAtNext = true;
        }
        else if (breakAtNext) {
            break;
        }
        if (note->GetPname() != pname || note->GetOct() != oct) continue;
        const Accid *accid = note->GetDrawingAccid();
        if (accid) {
            previous
                = (accid->HasAccidGes()) ? Att::AccidentalGesturalToWritten(accid->GetAccidGes()) : accid->GetAccid();
        }
    }

    return previous;
}

bool EditorToolkitShared::ContextForScores(bool updateResponse)
{
    if (!m_scoreContext) {
        m_scoreContext = new EditorTreeObject(m_doc, false);
        ScoreContextFunctor scoreContextFunctor(m_scoreContext);
        m_doc->Process(scoreContextFunctor);
    }
    m_currentContext = m_scoreContext;

    if (!updateResponse) return true;

    m_editResponse.clear();

    // The target object
    nlohmann::json jsonObject = nlohmann::json::object();
    this->ContextForObject(m_scoreContext, jsonObject, true);

    m_editResponse = jsonObject;

    return true;
}

bool EditorToolkitShared::ContextForSections(bool updateResponse)
{
    if (!m_sectionContext) {
        m_sectionContext = new EditorTreeObject(m_doc, false);
        SectionContextFunctor sectionContextFunctor(m_sectionContext);
        m_doc->Process(sectionContextFunctor);
    }
    m_currentContext = m_sectionContext;

    if (!updateResponse) return true;

    m_editResponse.clear();

    // The target object
    nlohmann::json jsonObject = nlohmann::json::object();
    this->ContextForObject(m_sectionContext, jsonObject, true);

    m_editResponse = jsonObject;

    return true;
}

void EditorToolkitShared::ClearContext()
{
    if (m_sectionContext) {
        delete m_sectionContext;
        m_sectionContext = NULL;
    }
}

bool EditorToolkitShared::ContextForElement(std::string &elementId)
{
    m_editResponse.clear();

    // Make sure we have a section tree - this also sets m_currentContext
    this->ContextForSections(false);
    assert(m_sectionContext);

    if (elementId == MAIN_SCOREDEF) {
        Object *scoreDef = this->ResolveElement(elementId);
        return this->ContextForMainScoreDef(scoreDef);
    }

    bool hasTargetID = (elementId != "");
    const Object *object = NULL;
    if (hasTargetID) {
        object = this->ResolveElement(elementId);
    }
    // Retrieve the context from the first measure in the document
    else {
        object = m_doc->FindDescendantByType(MEASURE);
    }
    // We cannot continue without object
    if (!object || !object->GetParent()) return false;

    // Keep a pointer to the orignal object for the attributes
    const Object *originalObject = object;
    ArrayOfConstObjects siblings;
    ArrayOfConstObjects::iterator targetIt;

    const Object *contextRoot = NULL;

    // If the object parent (context root) is a sytem, this means it must be selected from the MEI section context tree
    // - and so must its siblings
    if (object->GetParent()->Is(SYSTEM)) {
        const Object *editorTreeObject = m_sectionContext->FindDescendantByID(object->GetID());
        if (!editorTreeObject) {
            return false;
        }
        // If the object is a milestone, the we must look for it in the editor tree
        if (object->IsMilestoneElement()) object = editorTreeObject;
        contextRoot = editorTreeObject->GetParent();
        siblings = this->GetScoreBasedChildrenFor(contextRoot);
        targetIt = std::find(siblings.begin(), siblings.end(), object);
        // It is not found in the siblings, something is wrong
        if (targetIt == siblings.end()) return false;
    }
    else {
        contextRoot = object->GetParent();
        siblings = object->GetParent()->GetChildren();
        targetIt = std::find(siblings.begin(), siblings.end(), object);
        // This should not happen
        if (targetIt == siblings.end()) return false;
    }
    assert(contextRoot);

    ArrayOfConstObjects previousSiblings;
    if (targetIt != siblings.begin()) std::copy(siblings.begin(), targetIt, std::back_inserter(previousSiblings));

    ArrayOfConstObjects followingSiblings;
    if (targetIt != siblings.end())
        std::copy(std::next(targetIt), siblings.end(), std::back_inserter(followingSiblings));

    ArrayOfConstObjects ancestors;
    // Reserved size for optimizing loop filling
    ancestors.reserve(10);
    nlohmann::json jsonAncestors = nlohmann::json::array();

    // Look for ancestors starting from the object parent
    const Object *current = object;
    while (current->GetParent()) {
        if (current->GetParent()->Is(SYSTEM)) {
            // Switch to the MEI sectionContext tree
            current = m_sectionContext->FindDescendantByID(current->GetID());
            if (!current || !current->GetParent()) return false;
        }
        // For non-measured music, skip the parent measure object
        if (current->GetParent()->Is(MEASURE)) {
            const Measure *measure = vrv_cast<const Measure *>(current->GetParent());
            assert(measure);
            if (!measure->IsMeasuredMusic()) {
                current = current->GetParent();
                continue;
            }
        }
        // Top element in the score subtree
        if (current->GetParent()->IsScoreOrPartElement()) break;
        current = current->GetParent();
        ancestors.push_back(current);
    }
    this->ContextForObjects(ancestors, jsonAncestors);
    m_editResponse["ancestors"] = jsonAncestors;

    nlohmann::json jsonContextRoot = nlohmann::json::object();
    this->ContextForObject(contextRoot, jsonContextRoot);
    nlohmann::json jsonContext = nlohmann::json::array();

    // Preceeding siblings
    nlohmann::json elements = nlohmann::json::array();
    this->ContextForObjects(previousSiblings, elements);
    jsonContext.insert(jsonContext.end(), elements.begin(), elements.end());

    // The target object
    nlohmann::json jsonObject = nlohmann::json::object();
    this->ContextForObject(object, jsonObject);
    // Include its children, but only if we specified a target ID
    if (hasTargetID) {
        nlohmann::json jsonObjectChildren = nlohmann::json::array();
        ArrayOfConstObjects objectChildren;
        if (dynamic_cast<const EditorTreeObject *>(object)) {
            objectChildren = this->GetScoreBasedChildrenFor(object);
        }
        else {
            objectChildren = object->GetChildren();
        }
        this->ContextForObjects(objectChildren, jsonObjectChildren);
        if (!jsonObjectChildren.empty()) jsonObject["children"] = jsonObjectChildren;
    }
    // Add it to the list
    jsonContext.push_back(jsonObject);

    // Following siblings
    this->ContextForObjects(followingSiblings, elements);
    jsonContext.insert(jsonContext.end(), elements.begin(), elements.end());

    // Add all children of to context (include target and surrounding siblings)
    jsonContextRoot["children"] = jsonContext;
    m_editResponse["context"] = jsonContextRoot;

    // Stop here without targetID, but still add empty objects or arrays to the info
    if (!hasTargetID) {
        m_editResponse["object"] = nlohmann::json::object();
        m_editResponse["referringElements"] = nlohmann::json::array();
        m_editResponse["referencedElements"] = nlohmann::json::array();
        return true;
    }

    // Inlude all attributes
    ArrayOfStrAttr attributes;
    originalObject->GetAttributes(&attributes);
    nlohmann::json jsonAttributes = nlohmann::json::object();
    for (const auto &attribute : attributes) {
        jsonAttributes[attribute.first] = attribute.second;
    }
    jsonObject["attributes"] = jsonAttributes;
    std::string textStr;
    if (!dynamic_cast<const EditorTreeObject *>(object) && object->Is(TEXT)) {
        const Text *text = vrv_cast<const Text *>(object);
        assert(text);
        jsonObject["text"] = UTF32to8(text->GetText());
    }
    m_editResponse["object"] = jsonObject;

    // Find referring objects
    ListOfObjectAttNamePairs referringObjects;
    FindAllReferringObjectsFunctor findAllReferringObjects(object, &referringObjects);
    m_doc->Process(findAllReferringObjects);
    this->ContextForReferences(referringObjects, elements);
    m_editResponse["referringElements"] = elements;

    // Find referenced objects
    ListOfObjectAttNamePairs referencedObjects;
    FindAllReferencedObjectsFunctor findAllReferencedObjects(NULL, &referencedObjects);
    object->Process(findAllReferencedObjects, 0);
    this->ContextForReferences(referencedObjects, elements);
    m_editResponse["referencedElements"] = elements;

    return true;
}

bool EditorToolkitShared::ContextForMainScoreDef(Object *scoreDef)
{
    if (!scoreDef || !scoreDef->Is(SCOREDEF)) return false;

    const Object *target = scoreDef;

    m_editResponse["ancestors"] = nlohmann::json::array();

    // The target object as it appears in the context, including its direct children.
    nlohmann::json jsonObject = nlohmann::json::object();
    this->ContextForObject(target, jsonObject);
    // Force the id in the context
    jsonObject["id"] = MAIN_SCOREDEF;

    // The main scoreDef is the context root and therefore has no siblings.
    m_editResponse["context"] = jsonObject;

    // Include all attributes in the detailed target object.
    ArrayOfStrAttr attributes;
    target->GetAttributes(&attributes);
    nlohmann::json jsonAttributes = nlohmann::json::object();
    for (const auto &attribute : attributes) {
        jsonAttributes[attribute.first] = attribute.second;
    }
    jsonObject["attributes"] = jsonAttributes;
    m_editResponse["object"] = jsonObject;

    m_editResponse["referringElements"] = nlohmann::json::array();
    m_editResponse["referencedElements"] = nlohmann::json::array();

    return true;
}

bool EditorToolkitShared::IsContextElement(const Object *object) const
{
    if (object->IsAttribute()) return false;
    if (object->Is(MNUM)) {
        const MNum *mNum = vrv_cast<const MNum *>(object);
        assert(mNum);
        if (mNum->IsGenerated()) return false;
    }
    return !object->IsAnyOf(std::array{ DOTS, FLAG, STEM, TUPLET_NUM, TUPLET_BRACKET });
}

void EditorToolkitShared::ContextForObject(const Object *object, nlohmann::json &element, bool recursive)
{
    element["element"] = object->GetClassName();
    element["id"] = object->GetID();
    nlohmann::json attributes = nlohmann::json::object();
    if (object->HasAttClass(ATT_NINTEGER)) {
        const AttNInteger *att = dynamic_cast<const AttNInteger *>(object);
        assert(att);
        attributes["n"] = att->GetN();
    }
    if (object->HasAttClass(ATT_NNUMBERLIKE)) {
        const AttNNumberLike *att = dynamic_cast<const AttNNumberLike *>(object);
        assert(att);
        attributes["n"] = att->GetN();
    }
    if (!attributes.empty()) {
        element["attributes"] = attributes;
    }

    ArrayOfConstObjects children;
    // First check that this is an EditorTreeObject
    if (dynamic_cast<const EditorTreeObject *>(object)) {
        children = this->GetScoreBasedChildrenFor(object);
    }
    else {
        children = object->GetChildren();
    }
    // Remove children that are added as element parts (never exist in EditorTreeObject)
    children.erase(std::remove_if(children.begin(), children.end(),
                       [](const Object *item) {
                           return item->IsAnyOf(std::array{ DOTS, FLAG, STEM, TUPLET_NUM, TUPLET_BRACKET });
                       }),
        children.end());

    if (children.size() > 0) {
        // If we do not call it recusrively, still include an empty array
        nlohmann::json jsonChildren = nlohmann::json::array();
        if (recursive) {
            for (auto child : children) {
                nlohmann::json jsonChild = nlohmann::json::object();
                this->ContextForObject(child, jsonChild, true);
                jsonChildren.push_back(jsonChild);
            }
        }
        element["children"] = jsonChildren;
    }
    else {
        element["isLeaf"] = true;
    }
}

void EditorToolkitShared::ContextForObjects(const ArrayOfConstObjects &objects, nlohmann::json &elements)
{
    elements.clear();

    for (const Object *object : objects) {
        if (!this->IsContextElement(object)) continue;

        nlohmann::json element = nlohmann::json::object();
        this->ContextForObject(object, element);
        elements.push_back(element);
    }
}

void EditorToolkitShared::ContextForReferences(
    const ListOfObjectAttNamePairs &objectAttNames, nlohmann::json &references)
{
    references.clear();

    for (auto &objectAttName : objectAttNames) {
        nlohmann::json element = nlohmann::json::object();
        this->ContextForObject(objectAttName.first, element);
        element["referenceAttribute"] = objectAttName.second;
        references.push_back(element);
    }
}

ArrayOfConstObjects EditorToolkitShared::GetScoreBasedChildrenFor(const Object *object)
{
    // m_currentContext is set by ContextForScores or ContextForSections
    assert(m_currentContext);
    const EditorTreeObject *editorTreeObject = (m_currentContext->GetID() == object->GetID())
        ? vrv_cast<const EditorTreeObject *>(object)
        : vrv_cast<const EditorTreeObject *>(m_currentContext->FindDescendantByID(object->GetID()));
    if (!editorTreeObject) {
        return ArrayOfConstObjects();
    }
    return editorTreeObject->GetChildObjects();
}

ScoreDef *EditorToolkitShared::ResolveScoreDef(std::string scoreDefId)
{
    Object *scoreDef = this->ResolveElement(scoreDefId);
    if (!scoreDef || !scoreDef->Is(SCOREDEF)) {
        LogError("A scoreDef must be selected");
        return NULL;
    }
    return vrv_cast<ScoreDef *>(scoreDef);
}

Staff *EditorToolkitShared::ResolveScoreDefStaff(Layer *&layer)
{
    layer = NULL;
    std::string selectionId = m_selectionId;
    Object *selection = selectionId.empty() ? NULL : this->ResolveElement(selectionId);
    if (selection && (m_selectMode == SelectMode::LAYER)) {
        selection = selection->GetFirstAncestor(LAYER);
    }
    if (!selection || (!selection->Is(STAFF) && !selection->Is(LAYER))) {
        LogError("A staff or layer must be selected");
        return NULL;
    }
    if (selection->Is(STAFF)) return vrv_cast<Staff *>(selection);

    layer = vrv_cast<Layer *>(selection);
    return vrv_cast<Staff *>(layer->GetFirstAncestor(STAFF));
}

void EditorToolkitShared::FinalizeScoreDefUpdate()
{
    this->ClearContext();
    this->RefreshLayerSelection();
    this->SetEditStatus();
}

bool EditorToolkitShared::GetScoreDef(std::string &scoreDefId)
{
    if (scoreDefId != MAIN_SCOREDEF) {
        LogWarning("Setting spcecific scoreDef not implemented");
    }

    m_editResponse.clear();
    MEIOutputExtended output(m_doc);
    m_editResponse = output.ExportScoreDef();
    return true;
}

bool EditorToolkitShared::GetScoreDefKeySig(std::string &scoreDefId)
{
    m_editResponse.clear();
    ScoreDef *scoreDef = this->ResolveScoreDef(scoreDefId);
    if (!scoreDef) return false;

    MEIOutputExtended output(m_doc);
    m_editResponse = output.ExportKeySig(scoreDef);
    return true;
}

bool EditorToolkitShared::GetScoreDefMeterSig(std::string &scoreDefId)
{
    m_editResponse.clear();
    ScoreDef *scoreDef = this->ResolveScoreDef(scoreDefId);
    if (!scoreDef) return false;

    MEIOutputExtended output(m_doc);
    m_editResponse = output.ExportMeterSig(scoreDef);
    return true;
}

bool EditorToolkitShared::GetScoreDefStaffDef(std::string &scoreDefId, int staffN)
{
    m_editResponse.clear();
    ScoreDef *scoreDef = this->ResolveScoreDef(scoreDefId);
    if (!scoreDef) return false;

    MEIOutputExtended output(m_doc);
    m_editResponse = output.ExportStaffDef(scoreDef, staffN);
    return true;
}

bool EditorToolkitShared::GetScoreDefStaffGrp(std::string &scoreDefId)
{
    m_editResponse.clear();
    ScoreDef *scoreDef = this->ResolveScoreDef(scoreDefId);
    if (!scoreDef) return false;

    MEIOutputExtended output(m_doc);
    m_editResponse = output.ExportStaffGrp(scoreDef);
    return true;
}

bool EditorToolkitShared::SetScoreDef(std::string &scoreDefId, const nlohmann::json &subTree)
{
    if (scoreDefId != MAIN_SCOREDEF) {
        LogWarning("Setting spcecific scoreDef not implemented");
    }

    MEIInputExtended input(m_doc);
    input.ImportScoreDef(subTree);
    this->FinalizeScoreDefUpdate();
    return true;
}

bool EditorToolkitShared::SetScoreDefKeySig(std::string &scoreDefId, const nlohmann::json &subTree)
{
    ScoreDef *scoreDef = this->ResolveScoreDef(scoreDefId);
    if (!scoreDef) return false;

    MEIInputExtended input(m_doc);
    Layer layer;
    input.ImportKeySigIntoLayer(&layer, subTree);
    KeySig *keySig = (layer.GetChildCount() > 0) ? vrv_cast<KeySig *>(layer.GetFirst()) : NULL;
    // Passing NULL will remove it
    scoreDef->UpdateKeySig(keySig);

    this->FinalizeScoreDefUpdate();
    return true;
}

bool EditorToolkitShared::SetScoreDefMeterSig(std::string &scoreDefId, const nlohmann::json &subTree)
{
    ScoreDef *scoreDef = this->ResolveScoreDef(scoreDefId);
    if (!scoreDef) return false;

    MEIInputExtended input(m_doc);
    Layer layer;
    input.ImportMeterSigOrGrpIntoLayer(&layer, subTree);
    LayerElement *meterSig = (layer.GetChildCount() > 0) ? vrv_cast<LayerElement *>(layer.GetFirst()) : NULL;
    // Passing NULL will remove it
    scoreDef->UpdateMeterSig(meterSig);

    this->FinalizeScoreDefUpdate();
    return true;
}

bool EditorToolkitShared::SetScoreDefStaffDef(std::string &scoreDefId, int staffN, const nlohmann::json &subTree)
{
    ScoreDef *scoreDef = this->ResolveScoreDef(scoreDefId);
    if (!scoreDef) return false;

    MEIInputExtended input(m_doc);
    input.ImportStaffDef(subTree, scoreDef, staffN);
    this->FinalizeScoreDefUpdate();
    return true;
}

bool EditorToolkitShared::SetScoreDefStaffGrp(std::string &scoreDefId, const nlohmann::json &subTree)
{
    if (scoreDefId != MAIN_SCOREDEF) {
        LogError("Updating a staffGrp is supported only for the main scoreDef");
        return false;
    }

    ScoreOrPartElement *scoreOrPart = m_doc->GetFirstVisibleScoreOrPart();
    ScoreDef *scoreDef = scoreOrPart ? scoreOrPart->GetScoreDef() : NULL;
    if (!scoreDef) return false;

    MEIInputExtended input(m_doc);
    input.ImportStaffGrp(subTree, scoreDef);
    StaffGrp *staffGrp = vrv_cast<StaffGrp *>(scoreDef->FindDescendantByType(STAFFGRP, 1));
    if (!staffGrp) return false;

    UpdateStaffGrpFunctor updateStaffGrpFunctor(m_doc, scoreDef, staffGrp);
    m_doc->Process(updateStaffGrpFunctor);
    if (!updateStaffGrpFunctor.IsSuccess()) return false;

    ReorderStaffNFunctor reorderStaffNFunctor;
    m_doc->Process(reorderStaffNFunctor);

    this->FinalizeScoreDefUpdate();
    return true;
}

bool EditorToolkitShared::UpdateScoreDef(ScoreDefUpdate update)
{
    Layer *layer = NULL;
    Staff *staff = this->ResolveScoreDefStaff(layer);
    if (!staff) return false;

    if (update == INSERT_ABOVE || update == INSERT_BELOW) {
        StaffInsert staffInsert = (update == INSERT_ABOVE) ? StaffInsert::INSERT_ABOVE : StaffInsert::INSERT_BELOW;
        AddStaffFunctor addStaffFunctor(staff->GetN(), staffInsert);
        m_doc->Process(addStaffFunctor);
        ReorderStaffNFunctor reorderStaffNFunctor;
        m_doc->Process(reorderStaffNFunctor);
    }
    else if (update == INSERT_LAYER) {
        AddLayerFunctor addLayerFunctor(staff->GetN());
        m_doc->Process(addLayerFunctor);
    }
    else if (update == MOVE_UP || update == MOVE_DOWN) {
        StaffMove staffMove = (update == MOVE_UP) ? StaffMove::MOVE_UP : StaffMove::MOVE_DOWN;
        MoveStaffFunctor moveStaffFunctor(staff->GetN(), staffMove);
        m_doc->Process(moveStaffFunctor);
        ReorderStaffNFunctor reorderStaffNFunctor;
        m_doc->Process(reorderStaffNFunctor);
    }
    else if (update == DELETE_STAFF) {
        DeleteStaffFunctor deleteStaffFunctor(staff->GetN());
        m_doc->Process(deleteStaffFunctor);
        for (const std::string &id : deleteStaffFunctor.GetObjectsToDelete()) {
            Object *object = m_doc->FindDescendantByID(id);
            if (object && object->GetParent()) object->GetParent()->DeleteChild(object);
        }
        ReorderStaffNFunctor reorderStaffNFunctor;
        m_doc->Process(reorderStaffNFunctor);
        this->ResetSelect();
    }
    else if (update == DELETE_LAYER) {
        if (!layer) {
            LogError("A layer must be selected");
            return false;
        }
        DeleteLayerFunctor deleteLayerFunctor(staff->GetN(), layer->GetN());
        m_doc->Process(deleteLayerFunctor);
        this->ResetSelect();
    }

    this->FinalizeScoreDefUpdate();
    return true;
}

void EditorToolkitShared::MoveCursor(LayerElement *element, bool maintainChordMode)
{
    assert(m_cursor);

    if (!element) return;

    const Object *object = element;

    Layer *layer = vrv_cast<Layer *>(element->GetFirstAncestor(LAYER));
    assert(layer);

    const bool isInGraceGrp = (object->GetFirstAncestor(GRACEGRP, 3));

    ClassIdsComparison comparison({ CHORD, NOTE, REST });

    if (m_cursor->GetChordMode() == Cursor::ChordMode::NEW) {
        m_cursor->SetChordMode(Cursor::ChordMode::EDIT_NEW);
    }
    // Last element in the layer, check if we need to move to the next measure (or exit inputMode)
    else if (!isInGraceGrp && (element == layer->FindDescendantByComparison(&comparison, UNLIMITED_DEPTH, BACKWARD))) {
        AlignMeterParams params;
        params.meterSig = layer->GetCurrentMeterSig();
        assert(params.meterSig);
        const int meterCount = (params.meterSig->GetTotalCount() == 0) ? 4 : params.meterSig->GetTotalCount();
        const int meterUnit = (params.meterSig->GetUnit() == VRV_UNSET) ? meterCount : params.meterSig->GetUnit();
        assert(meterUnit);

        Fraction position = (m_cursor->GetAlignment()) ? m_cursor->GetAlignment()->GetTime() : 0;
        // Duration of the chord in chord editing mode is already included in the alignment
        Fraction duration
            = (m_cursor->IsChordEditMode()) ? 0 : element->GetAlignmentDuration(params, true, NOTATIONTYPE_cmn);
        Fraction measureDuration = Fraction(meterCount, meterUnit);
        // Assume 4/4 by default
        if (measureDuration == 0) measureDuration = 4;
        if ((position + duration) >= measureDuration) {
            object = this->GetNextLayer(layer);
            m_cursor->ClearContainers();
            m_cursor->SetAccidImplicit(false);
        }
    }

    if (object) {
        m_selectionId = object->GetID();
        m_chainedId = m_selectionId;
        m_selectionClassId = object->GetClassId();
        this->SetCursor(m_selectionId, m_cursor->GetInputMode(), false, m_cursor->IsAutoBeam());
    }
    else {
        // Exit inputMode
        m_cursor->SetChordMode(Cursor::ChordMode::CHORD_NONE);
        this->ResetCursor(false);
    }
}

const Measure *EditorToolkitShared::GetPreviousMeasure(const Measure *measure)
{
    const System *system = vrv_cast<const System *>(measure->GetFirstAncestor(SYSTEM));
    assert(system);

    const Measure *previousMeasure = vrv_cast<const Measure *>(system->GetPrevious(measure, MEASURE));
    if (previousMeasure) return previousMeasure;

    const Page *page = vrv_cast<const Page *>(system->GetFirstAncestor(PAGE));
    assert(page);

    const System *previousSystem = vrv_cast<const System *>(page->GetPrevious(system, SYSTEM));
    if (!previousSystem) {
        const Page *previousPage = vrv_cast<const Page *>(m_doc->GetPages()->GetPrevious(page, PAGE));
        if (!previousPage) return NULL;

        previousSystem = vrv_cast<const System *>(previousPage->GetLast(SYSTEM));
        if (!previousSystem) return NULL;
    }

    return vrv_cast<const Measure *>(previousSystem->GetLast(MEASURE));
}

const Staff *EditorToolkitShared::GetPreviousStaff(const Staff *staff)
{
    const Measure *measure = vrv_cast<const Measure *>(staff->GetFirstAncestor(MEASURE));
    assert(measure);

    const Measure *previousMeasure = GetPreviousMeasure(measure);
    if (!previousMeasure) return NULL;

    AttNIntegerComparison staffNComparison(STAFF, staff->GetN());
    return vrv_cast<const Staff *>(previousMeasure->FindDescendantByComparison(&staffNComparison));
}

const Layer *EditorToolkitShared::GetPreviousLayer(const Layer *layer)
{
    const Staff *staff = vrv_cast<const Staff *>(layer->GetFirstAncestor(STAFF));
    assert(staff);

    const Staff *previousStaff = GetPreviousStaff(staff);
    if (!previousStaff) return NULL;

    AttNIntegerComparison layerNComparison(LAYER, layer->GetN());
    return vrv_cast<const Layer *>(previousStaff->FindDescendantByComparison(&layerNComparison));
}

const Measure *EditorToolkitShared::GetNextMeasure(const Measure *measure)
{
    const System *system = vrv_cast<const System *>(measure->GetFirstAncestor(SYSTEM));
    assert(system);

    const Measure *nextMeasure = vrv_cast<const Measure *>(system->GetNext(measure, MEASURE));
    if (nextMeasure) return nextMeasure;

    const Page *page = vrv_cast<const Page *>(system->GetFirstAncestor(PAGE));
    assert(page);

    const System *nextSystem = vrv_cast<const System *>(page->GetNext(system, SYSTEM));
    if (!nextSystem) {
        const Page *nextPage = vrv_cast<const Page *>(m_doc->GetPages()->GetNext(page, PAGE));
        if (!nextPage) return NULL;

        nextSystem = vrv_cast<const System *>(nextPage->GetFirst(SYSTEM));
        if (!nextSystem) return NULL;
    }
    return vrv_cast<const Measure *>(nextSystem->GetFirst(MEASURE));
}

const Staff *EditorToolkitShared::GetNextStaff(const Staff *staff)
{
    const Measure *measure = vrv_cast<const Measure *>(staff->GetFirstAncestor(MEASURE));
    assert(measure);

    const Measure *nextMeasure = GetNextMeasure(measure);
    if (!nextMeasure) return NULL;

    AttNIntegerComparison staffNComparison(STAFF, staff->GetN());
    return vrv_cast<const Staff *>(nextMeasure->FindDescendantByComparison(&staffNComparison));
}

const Layer *EditorToolkitShared::GetNextLayer(const Layer *layer)
{
    const Staff *staff = vrv_cast<const Staff *>(layer->GetFirstAncestor(STAFF));
    assert(staff);

    const Staff *nextStaff = GetNextStaff(staff);
    if (!nextStaff) return NULL;

    AttNIntegerComparison layerNComparison(LAYER, layer->GetN());
    return vrv_cast<const Layer *>(nextStaff->FindDescendantByComparison(&layerNComparison));
}

EditorToolkitShared::MidiSpelling EditorToolkitShared::SpellMidi(int midi, const data_KEYSIGNATURE &keySig)
{
    using Spelling = EditorToolkitShared::MidiSpelling;

    static constexpr Spelling naturalTable[12] = {
        { PITCHNAME_c, ACCIDENTAL_WRITTEN_NONE }, // C
        {}, // C#/Db
        { PITCHNAME_d, ACCIDENTAL_WRITTEN_NONE }, // D
        {}, // D#/Eb
        { PITCHNAME_e, ACCIDENTAL_WRITTEN_NONE }, // E
        { PITCHNAME_f, ACCIDENTAL_WRITTEN_NONE }, // F
        {}, // F#/Gb
        { PITCHNAME_g, ACCIDENTAL_WRITTEN_NONE }, // G
        {}, // G#/Ab
        { PITCHNAME_a, ACCIDENTAL_WRITTEN_NONE }, // A
        {}, // A#/Bb
        { PITCHNAME_b, ACCIDENTAL_WRITTEN_NONE } // B
    };

    static constexpr Spelling sharpTable[12] = {
        {}, // C
        { PITCHNAME_c, ACCIDENTAL_WRITTEN_s }, // C#
        {}, // D
        { PITCHNAME_d, ACCIDENTAL_WRITTEN_s }, // D#
        {}, // E
        {}, // F
        { PITCHNAME_f, ACCIDENTAL_WRITTEN_s }, // F#
        {}, // G
        { PITCHNAME_g, ACCIDENTAL_WRITTEN_s }, // G#
        {}, // A
        { PITCHNAME_a, ACCIDENTAL_WRITTEN_s }, // A#
        {} // B
    };

    static constexpr Spelling flatTable[12] = {
        {}, // C
        { PITCHNAME_d, ACCIDENTAL_WRITTEN_f }, // Db
        {}, // D
        { PITCHNAME_e, ACCIDENTAL_WRITTEN_f }, // Eb
        {}, // E
        {}, // F
        { PITCHNAME_g, ACCIDENTAL_WRITTEN_f }, // Gb
        {}, // G
        { PITCHNAME_a, ACCIDENTAL_WRITTEN_f }, // Ab
        {}, // A
        { PITCHNAME_b, ACCIDENTAL_WRITTEN_f }, // Bb
        {} // B
    };

    // Major-key signature containing each sharp spelling as its tonic:
    //
    // C# -> D major  (+2)
    // D# -> E major  (+4)
    // F# -> G major  (+1)
    // G# -> A major  (+3)
    // A# -> B major  (+5)
    static constexpr int sharpSignature[12] = { 0, 2, 0, 4, 0, 0, 1, 0, 3, 0, 5, 0 };

    // Major-key signature containing each flat spelling as its tonic:
    //
    // Db -> Db major (-5)
    // Eb -> Eb major (-3)
    // Gb -> Gb major (-6)
    // Ab -> Ab major (-4)
    // Bb -> Bb major (-2)
    static constexpr int flatSignature[12] = { 0, -5, 0, -3, 0, 0, -6, 0, -4, 0, -2, 0 };

    const int pc = ((midi % 12) + 12) % 12;
    assert(pc >= 0 && pc < 12);

    // Naturals do not require enharmonic selection.
    switch (pc) {
        case 0:
        case 2:
        case 4:
        case 5:
        case 7:
        case 9:
        case 11: return naturalTable[pc];
    }

    int signature = 0;

    if (keySig.second == ACCIDENTAL_WRITTEN_s) {
        signature = keySig.first;
    }
    else if (keySig.second == ACCIDENTAL_WRITTEN_f) {
        signature = -keySig.first;
    }

    const int sharpCost = std::abs(signature - sharpSignature[pc]);
    const int flatCost = std::abs(signature - flatSignature[pc]);

    // On same cost, preserve the current key's general direction.
    if (sharpCost == flatCost) {
        return signature < 0 ? flatTable[pc] : sharpTable[pc];
    }

    return flatCost < sharpCost ? flatTable[pc] : sharpTable[pc];
}

//----------------------------------------------------------------------------
// EditorTreeObject
//----------------------------------------------------------------------------

EditorTreeObject::EditorTreeObject(const Object *object, bool ownChildren)
    : Object(object->GetClassId()), VisibilityDrawingInterface()
{
    this->Reset();

    this->SetID(object->GetID());
    m_className = object->GetClassName();
    if (this->IsEditorialElement() || this->Is(MDIV) || this->IsSystemElement()) {
        const VisibilityDrawingInterface *interface = object->GetVisibilityDrawingInterface();
        assert(interface);
        //  If we keep them hidden, then other functors will no process them.
        this->SetVisibility(interface->IsHidden() ? Hidden : Visible);
        // this->SetVisibility(Visible);
    }
    m_object = (ownChildren) ? object : NULL;
}

void EditorTreeObject::Reset()
{
    Object::Reset();
    VisibilityDrawingInterface::Reset();
}

ArrayOfConstObjects EditorTreeObject::GetChildObjects() const
{
    ArrayOfConstObjects childObjects;
    childObjects.reserve(this->GetChildCount());
    for (auto child : this->GetChildren()) {
        const EditorTreeObject *editorTreeChild = vrv_cast<const EditorTreeObject *>(child);
        // For non-measured music, get the measure object children
        if (editorTreeChild->Is(MEASURE) && editorTreeChild->m_object) {
            const Measure *measure = vrv_cast<const Measure *>(editorTreeChild->m_object);
            assert(measure);
            if (!measure->IsMeasuredMusic()) {
                ArrayOfConstObjects measureChildren = measure->GetChildren();
                std::copy(measureChildren.begin(), measureChildren.end(), std::back_inserter(childObjects));
                return childObjects;
            }
        }
        childObjects.push_back((editorTreeChild->m_object ? editorTreeChild->m_object : editorTreeChild));
    }

    return childObjects;
}

} // namespace vrv

#endif /* NO_EDIT_SUPPORT */
