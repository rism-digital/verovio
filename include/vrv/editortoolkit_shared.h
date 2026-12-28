/////////////////////////////////////////////////////////////////////////////
// Name:        editortoolkit_shared.h
// Author:      Laurent Pugin
// Created:     03/02/2026
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#ifndef __VRV_EDITOR_TOOLKIT_SHARED_H__
#define __VRV_EDITOR_TOOLKIT_SHARED_H__

#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

//--------------------------------------------------------------------------------

#include "cursor.h"
#include "devicecontextbase.h"
#include "doc.h"
#include "editortoolkit.h"
#include "view.h"

#include "json.hpp"

#ifndef NO_EDIT_SUPPORT

namespace vrv {

class EditorTreeObject;
class Page;
class ScoreDef;
class Staff;

//--------------------------------------------------------------------------------
// EditorToolkitShared
//--------------------------------------------------------------------------------

class EditorToolkitShared : public EditorToolkit {
public:
    EditorToolkitShared(Doc *doc, View *view);
    virtual ~EditorToolkitShared();
    bool ParseEditorAction(const std::string &json_editorAction) override
    {
        return ParseEditorAction(json_editorAction, false);
    }
    bool ParseEditorAction(const std::string &json_editorAction, bool commitOnly = false);

protected:
    enum SelectCustom : int8_t { SELECT_NONE = 0, PARENT_CHORD, PARENT_MEASURE, FIRST_DESCENDANT_TEXT, SELECT_LAYER };

    enum class SelectMode : int8_t { NONE = 0, LAYER, DRAG };

    struct State {
        std::string data;
        std::string status;
        int options;
    };

    struct ActionSet {
        bool usesSelection = false;
        bool useLayerLookup = true;
        bool deleteOnly = true;
        bool undoPending = false;
        bool commitPending = false;
        MapOfReferringIds referringIds;
        std::map<std::string, std::vector<std::string>> selectedChildren;
    };

    enum DeleteNavigation : int8_t { DELETE_NO_NAVIGATON = 0, DELETE_BACKSPACE, DELETE_FORWARD };

    enum DragPhase : int8_t { DRAG_START = 0, DRAG_MOVE, DRAG_END };

    struct DragSelection {
        struct Candidate {
            std::string id;
            ClassId classId;
            Point position;
        };

        std::string pageId;
        Point origin;
        std::vector<Candidate> candidates;
    };

    enum ScoreDefUpdate : int8_t {
        INSERT_ABOVE = 0,
        INSERT_BELOW,
        INSERT_LAYER,
        MOVE_UP,
        MOVE_DOWN,
        DELETE_STAFF,
        DELETE_LAYER
    };

    /**
     * Parse JSON instructions for experimental editor functions.
     */
    ///@{
    bool ApplyEditorAction(const nlohmann::json &json, bool commitOnly);
    bool PrepareSelectionAction(nlohmann::json &json, ActionSet &actionSet) const;
    bool ApplyActionToSelection(const nlohmann::json &json);
    std::vector<std::string> PrepareDragTargets();
    bool ApplyActionToElement(const nlohmann::json &json, const std::string &elementId);
    bool Chain(const nlohmann::json &actions);
    void Commit();
    bool ParseCopyAction(const nlohmann::json &param, std::string &elementId);
    bool ParseContextAction(const nlohmann::json &param, std::string &elementId, bool &scores, bool &sections);
    bool ParseCutAction(const nlohmann::json &param, std::string &elementId);
    bool ParseElementId(const nlohmann::json &param, std::string &elementId);
    bool ParseDeleteAction(const nlohmann::json &param, std::string &elementId, DeleteNavigation &navigation);
    bool ParseDeleteContentAction(const nlohmann::json &param, std::string &elementId, std::vector<ClassId> &classIds);
    bool ParseDragAction(const nlohmann::json &param, DragPhase &phase, int &startX, int &startY, int &dx, int &dy);
    bool ParseDragCoordinates(const nlohmann::json &param, DragPhase &phase, double &x, double &y);
    bool ParseKeyDownAction(
        const nlohmann::json &param, std::string &elementid, int &key, bool &shiftKey, bool &ctrlKey);
    bool ParseInsertAction(
        const nlohmann::json &param, std::string &elementName, std::string &elementId, std::string &insertMode);
    bool ParseInsertControlAction(
        const nlohmann::json &param, std::string &elementName, std::string &startId, std::string &endId);
    bool ParseNavigate(const nlohmann::json &param, std::string &elementId, int &direction);
    bool ParseGetScoreDefAction(const nlohmann::json &param, std::string &scoreDefId);
    bool ParseGetScoreDefKeySigAction(const nlohmann::json &param, std::string &scoreDefId);
    bool ParseGetScoreDefMeterSigAction(const nlohmann::json &param, std::string &scoreDefId);
    bool ParseGetScoreDefStaffDefAction(const nlohmann::json &param, std::string &scoreDefId, int &staffN);
    bool ParseGetScoreDefStaffGrpAction(const nlohmann::json &param, std::string &scoreDefId);
    bool ParseResetCursorAction(const nlohmann::json &param, bool &maintainChordMode);
    bool ParseSelectAction(const nlohmann::json &param, std::string &elementId, bool &secondary, SelectCustom &custom);
    bool ParseSetAction(
        const nlohmann::json &param, std::string &elementId, std::string &attribute, std::string &value);
    bool ParseSetCursorAction(const nlohmann::json &param, std::string &elementId, Cursor::InputMode &inputMode,
        bool &chordMode, bool &autoBeam);
    bool ParseUpdateCursorAction(
        const nlohmann::json &param, bool &restMode, bool &chordMode, Cursor::TieMode &tieMode, bool &autoBeam);
    bool ParseUpdatePitchAction(const nlohmann::json &param, std::string &elementId, data_PITCHNAME &pname, int &oct,
        data_ACCIDENTAL_WRITTEN &accid, int &midi);
    bool ParseSetScoreDefAction(const nlohmann::json &param, std::string &scoreDefId, nlohmann::json &subTree);
    bool ParseSetScoreDefKeySigAction(const nlohmann::json &param, std::string &scoreDefId, nlohmann::json &subTree);
    bool ParseSetScoreDefMeterSigAction(const nlohmann::json &param, std::string &scoreDefId, nlohmann::json &subTree);
    bool ParseSetScoreDefStaffDefAction(
        const nlohmann::json &param, std::string &scoreDefId, int &staffN, nlohmann::json &subTree);
    bool ParseSetScoreDefStaffGrpAction(const nlohmann::json &param, std::string &scoreDefId, nlohmann::json &subTree);
    bool ParseUpdateScoreDefAction(const nlohmann::json &param, ScoreDefUpdate &update);

    ///@}

    void SetEditStatus();
    void ReloadEditStatus(const std::string &statusStr, bool insertMode);
    void ResetSelect();
    void ResetSelectMode();
    Layer *ResolveLayer(Object *element) const;
    bool SelectLayer();
    void RefreshLayerSelection();
    void StartDragSelection(const Page *page, Point origin);
    void ResetDragOrigin();
    void PrepareUndo(bool ignoreInsertMode = false);
    void PushUndo(State &&state);
    State GetCurrentState();
    bool ReloadState(const State &state);
    void TrimUndoMemory();
    bool CanUndo() const;
    bool CanRedo() const;
    bool CanCopyOrCut() const;
    bool CanPaste() const;
    bool Undo();
    bool Redo();

    /**
     * Experimental editor functions.
     */
    ///@{
    bool SetCursor(std::string &elementId, Cursor::InputMode inputMode, bool chordMode, bool autoBeam);
    bool UpdateCursor(bool restMode, bool chordMode, Cursor::TieMode tieMode, bool autoBeam);
    bool ResetCursor(bool maintainChordMode);
    bool Copy(std::string &elementId);
    bool Cut(std::string &elementId);
    bool Delete(std::string &elementId, DeleteNavigation navigation);
    bool DeleteContent(std::string &elementId, const std::vector<ClassId> &classIds = {});
    bool Drag(DragPhase phase, int startX, int startY, int dx, int dy);
    bool DragCursor(DragPhase phase, int drawingDeltaY);
    bool DragElement(DragPhase phase, int drawingDeltaY);
    bool InsertControl(std::string &elementName, std::string &startId, std::string &endId);
    bool KeyDown(std::string &elementId, int key, bool shiftKey, bool ctrlKey);
    bool Navigate(std::string &elementId, const int &direction);
    bool Paste(std::string &elementId);
    bool Select(std::string &elementId, bool secondary, SelectCustom custom);
    bool SelectDrag(DragPhase phase, Point position);
    bool Set(std::string &elementId, const std::string &attribute, const std::string &value);
    bool UpdatePitch(std::string &elementId, data_PITCHNAME pname, int oct, data_ACCIDENTAL_WRITTEN accid, int midi);

    ///@}

    void ClearContext();
    bool ContextForElement(std::string &elementId);
    bool ContextForScores(bool updateResponse);
    bool ContextForSections(bool updateResponse);

    bool GetScoreDef(std::string &scoreDefId);
    bool GetScoreDefKeySig(std::string &scoreDefId);
    bool GetScoreDefMeterSig(std::string &scoreDefId);
    bool GetScoreDefStaffDef(std::string &scoreDefId, int staffN);
    bool GetScoreDefStaffGrp(std::string &scoreDefId);
    bool SetScoreDef(std::string &scoreDefId, const nlohmann::json &subTree);
    bool SetScoreDefKeySig(std::string &scoreDefId, const nlohmann::json &subTree);
    bool SetScoreDefMeterSig(std::string &scoreDefId, const nlohmann::json &subTree);
    bool SetScoreDefStaffDef(std::string &scoreDefId, int staffN, const nlohmann::json &subTree);
    bool SetScoreDefStaffGrp(std::string &scoreDefId, const nlohmann::json &subTree);
    bool UpdateScoreDef(ScoreDefUpdate update);

    ScoreDef *ResolveScoreDef(std::string elementId);
    Staff *ResolveScoreDefStaff(Layer *&layer);
    void FinalizeScoreDefUpdate();

    bool IsContextElement(const Object *object) const;
    void ContextForObject(const Object *object, nlohmann::json &element, bool recursive = false);
    void ContextForObjects(const ArrayOfConstObjects &objects, nlohmann::json &siblings);
    void ContextForReferences(const ListOfObjectAttNamePairs &objects, nlohmann::json &links);
    bool ContextForMainScoreDef(Object *scoreDef);

    ArrayOfConstObjects GetScoreBasedChildrenFor(const Object *object);

    bool DeleteContentContainer(const Object *container, ArrayOfConstObjects &targets) const;
    void DeleteContentMeasure(const Measure *measure, ArrayOfConstObjects &targets) const;
    void DeleteContentStaff(const Staff *staff, ArrayOfConstObjects &targets) const;
    void DeleteContentLayer(const Layer *layer, ArrayOfConstObjects &targets) const;
    void DeleteContentControls(
        const Measure *measure, const Staff *staff, const Layer *layer, ArrayOfConstObjects &targets) const;
    void DeleteObjects(const ArrayOfConstObjects &objects);
    void PostProcessDeleteObjects(const Object *element, std::set<std::string> &toPostProcess);
    void PostProcessDelete(const std::string &elementId);

    void PostEditRestriction(Object *element);

    void MoveCursor(LayerElement *element, bool maintainChordMode = false);

    data_ACCIDENTAL_WRITTEN GetAccidBefore(const LayerElement *element, data_PITCHNAME pname, int oct);
    std::pair<data_ACCIDENTAL_WRITTEN, bool> GetActualAccid(Object *element, data_ACCIDENTAL_WRITTEN accid);

    const Measure *GetPreviousMeasure(const Measure *measure);
    const Staff *GetPreviousStaff(const Staff *staff);
    const Layer *GetPreviousLayer(const Layer *layer);
    const Measure *GetNextMeasure(const Measure *measure);
    const Staff *GetNextStaff(const Staff *staff);
    const Layer *GetNextLayer(const Layer *layer);

public:
    //
protected:
    bool m_undoPrepared;
    std::optional<ActionSet> m_actionSet;

    std::deque<State> m_undoStack;
    std::deque<State> m_redoStack;
    size_t m_undoMemoryUsage = 0;

    EditorTreeObject *m_scoreContext;
    EditorTreeObject *m_sectionContext;
    EditorTreeObject *m_currentContext;

    SelectMode m_selectMode = SelectMode::NONE;
    int m_selectionStaffN = VRV_UNSET;
    int m_selectionLayerN = VRV_UNSET;
    std::vector<std::string> m_selectionSet;

    std::map<std::string, Point> m_dragElementOrigins;
    std::optional<int> m_dragCursorPitchOrigin;
    std::optional<DragSelection> m_dragSelection;

private:
    struct MidiSpelling {
        data_PITCHNAME pname;
        data_ACCIDENTAL_WRITTEN accid;
    };

    const Object *GetElementInScoreDef(std::string &elementId) const;
    MidiSpelling SpellMidi(int midi, const data_KEYSIGNATURE &keySig);
};

//----------------------------------------------------------------------------
// EditorTreeObject
//----------------------------------------------------------------------------

/**
 * This class stores an alignment position elements will point to
 */
class EditorTreeObject : public Object, public VisibilityDrawingInterface {

public:
    /**
     * @name Constructors, destructors, reset methods
     * Reset method resets all attribute classes
     */
    ///@{
    EditorTreeObject(const Object *object, bool ownChildren);
    virtual ~EditorTreeObject() {};
    void Reset() override;
    std::string GetClassName() const override { return m_className; }
    ///@}

    /**
     * @name Methods for adding allowed content
     */
    ///@{
    bool IsSupportedChild(ClassId classId) override { return true; }
    ///@}

    /**
     * @name Getter to interfaces
     */
    ///@{
    VisibilityDrawingInterface *GetVisibilityDrawingInterface() override
    {
        return vrv_cast<VisibilityDrawingInterface *>(this);
    }
    const VisibilityDrawingInterface *GetVisibilityDrawingInterface() const override
    {
        return vrv_cast<const VisibilityDrawingInterface *>(this);
    }
    ///@}

    ArrayOfConstObjects GetChildObjects() const;

private:
    //
public:
    std::string m_className;
    const Object *m_object;

private:
    //
};

} // namespace vrv

#endif /* NO_EDIT_SUPPORT */

#endif
