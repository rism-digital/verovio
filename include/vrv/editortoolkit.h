/////////////////////////////////////////////////////////////////////////////
// Name:        editortoolkit.h
// Author:      Laurent Pugin, Juliette Regimbal
// Created:     16/05/2018
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#ifndef __VRV_EDITOR_TOOLKIT_H__
#define __VRV_EDITOR_TOOLKIT_H__

#include <cmath>
#include <string>
#include <utility>

//--------------------------------------------------------------------------------

#include "clipboard.h"
#include "doc.h"
#include "view.h"

#include "json.hpp"

namespace vrv {

class Cursor;

//--------------------------------------------------------------------------------
// EditorToolkit
//--------------------------------------------------------------------------------

class EditorToolkit {
public:
    EditorToolkit(Doc *doc, View *view);
    virtual ~EditorToolkit() {}

    /**
     * In child classes, this parses the provided editor action and then performs the correct action.
     */
    virtual bool ParseEditorAction(const std::string &json_editorAction) = 0;
    /**
     * Get status of the editor (undo, selection, etc.)
     */
    virtual std::string EditStatus() { return m_editStatus.dump(2); }
    /**
     * Get response on the last editor function used
     */
    virtual std::string EditResponse() { return m_editResponse.dump(2); }

    /**
     * Increase the option change count
     */
    void OptionsChanged() { m_options++; }

#ifndef NO_EDIT_SUPPORT
protected:
    void ResetSelect();
    bool AppendChild(std::string &elementId, const std::string &elementName, bool unique);
    bool InsertBefore(std::string &elementId, const std::string &elementName);
    bool InsertAfter(std::string &elementId, const std::string &elementName);
    Object *GetElement(const std::string &elementId, bool logError = true);
    Object *PrepareInsertion(Object *parent, const std::string &elementName);
    Object *ResolveElement(std::string &elementId, bool chain = true);
    bool InsertMode() const { return (m_cursor); }
#endif

protected:
    std::string m_chainedId;
    std::string m_selectionId;
    ClassId m_selectionClassId;
    std::string m_selectionSecondaryId;
    Cursor *m_cursor;

    Doc *m_doc;
    View *m_view;
    nlohmann::json m_editStatus;
    nlohmann::json m_editResponse;

    /** Record option changes  */
    int m_options;

#ifndef NO_EDIT_SUPPORT
    Clipboard m_clipboard;
    // Non-owning lookup scope while applying an edit to the contents of a layer.
    Object *m_lookupLayer = NULL;
#endif
};
} // namespace vrv

#endif
