/////////////////////////////////////////////////////////////////////////////
// Name:        editortoolkit_cmn.h
// Author:      Juliette Regimbal
// Created:     04/06/2019
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#ifndef __VRV_EDITOR_TOOLKIT_CMN_H__
#define __VRV_EDITOR_TOOLKIT_CMN_H__

#include <cmath>
#include <deque>
#include <string>
#include <utility>

//--------------------------------------------------------------------------------

#include "doc.h"
#include "editortoolkit_shared.h"
#include "view.h"

#include "json.hpp"

#ifndef NO_EDIT_SUPPORT

namespace vrv {

class EditorTreeObject;

//--------------------------------------------------------------------------------
// EditorToolkitCMN
//--------------------------------------------------------------------------------

class EditorToolkitCMN : public EditorToolkitShared {
public:
    EditorToolkitCMN(Doc *doc, View *view);
    virtual ~EditorToolkitCMN();

public:
    bool ParseEditorCMNAction(const nlohmann::json &json_editorAction);

protected:
    enum CursorInsertType : int8_t {
        CURSOR_INSERT_NONE = 0,
        CURSOR_INSERT_NOTE,
        CURSOR_INSERT_REST,
        CURSOR_INSERT_TIE,
        CURSOR_INSERT_COPY
    };

    /**
     * Parse JSON instructions for experimental editor functions.
     */
    ///@{
    bool ParseInsertCursorByDurAction(const nlohmann::json &param, data_DURATION &dur, int &dots);
    bool ParseInsertCursorByPitchAction(
        const nlohmann::json &param, data_PITCHNAME &pname, int &oct, data_ACCIDENTAL_WRITTEN &accid, int &midi);
    bool ParseInsertCursorByTypeAction(const nlohmann::json &param, CursorInsertType &insertType);
    bool ParseInsertCursorContainerAction(const nlohmann::json &param, ClassId &container);
    bool ParseInsertMeasureAction(const nlohmann::json &param, std::string &elementId, int &number, bool &insertBefore);
    bool ParseInsertScoreDefAction(const nlohmann::json &param, std::string &elementId, bool &insertBefore);
    bool ParseInsertNoteAction(const nlohmann::json &param, std::string &elementId, data_PITCHNAME &pname, int &oct,
        data_ACCIDENTAL_WRITTEN &accid, data_ACCIDENTAL_GESTURAL &accidGes, data_DURATION &dur, int &dots,
        bool &chordMode);
    bool ParseInsertRestAction(const nlohmann::json &param, std::string &elementId, data_DURATION &dur, int &dots);
    bool ParseResetCursorContainerAction(const nlohmann::json &param, ClassId &container);

    bool InsertCursorByDur(data_DURATION dur, int dots);
    bool InsertCursorByPitch(data_PITCHNAME pname, int oct, data_ACCIDENTAL_WRITTEN accid, int midi);
    bool InsertCursorByType(CursorInsertType insertType);
    bool InsertCursorContainer(ClassId container);
    bool InsertMeasure(std::string &elementId, int number, bool insertBefore);
    bool InsertScoreDef(std::string &elementId, bool insertBefore);
    bool InsertNote(const std::string &elementId, data_PITCHNAME pname, int oct, data_ACCIDENTAL_WRITTEN accid,
        data_ACCIDENTAL_GESTURAL accidGes, data_DURATION dur, int dots, bool chordMode);
    bool InsertRest(const std::string &elementId, data_DURATION dur, int dots);
    bool ResetCursorContainer(ClassId container);

private:
    bool InsertNoteInChordMode(const std::string &elementId, data_PITCHNAME pname, int oct,
        data_ACCIDENTAL_WRITTEN accid, data_ACCIDENTAL_GESTURAL accidGes);
    void SetNoteAttributes(
        Note *note, data_PITCHNAME pname, int oct, data_ACCIDENTAL_WRITTEN accid, data_ACCIDENTAL_GESTURAL accidGes);
    void AutoBeam(LayerElement *noteOrRest);
    bool CopyCursorPosition(data_DURATION dur, int dots, bool tie);
    std::pair<Object *, Object *> GetTargetContainerFor(Object *target);
    void TieElements(const Object *start, const Object *end);

public:
    //
protected:
    //
};

} // namespace vrv

#endif /* NO_EDIT_SUPPORT */

#endif
