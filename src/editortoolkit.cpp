/////////////////////////////////////////////////////////////////////////////
// Name:        editortoolkit.cpp
// Author:      Laurent Pugin
// Created:     27/08/2025
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#include "editortoolkit.h"

//--------------------------------------------------------------------------------

#include "cursor.h"
#include "findfunctor.h"
#include "object.h"
#include "page.h"
#include "score.h"
#include "vrv.h"

//--------------------------------------------------------------------------------

namespace vrv {

EditorToolkit::EditorToolkit(Doc *doc, View *view)
{
    m_selectionClassId = UNSPECIFIED;
    m_cursor = NULL;
    m_doc = doc;
    m_view = view;
    m_editStatus = nlohmann::json::object();
    m_editResponse = nlohmann::json::object();
    m_options = 0;
#ifndef NO_EDIT_SUPPORT
    m_clipboard.SetDoc(doc);
#endif
}

#ifndef NO_EDIT_SUPPORT

void EditorToolkit::ResetSelect()
{
    m_selectionId = "";
    m_selectionClassId = UNSPECIFIED;
    m_selectionSecondaryId = "";
}

bool EditorToolkit::AppendChild(std::string &elementId, const std::string &elementName, bool noDuplicate)
{
    Object *element = this->ResolveElement(elementId);
    if (!element) return false;

    if (noDuplicate) {
        ClassId classId = ObjectFactory::GetInstance().GetClassId(elementName);
        Object *existingChildElement = element->FindDescendantByType(classId, 1);
        if (existingChildElement) {
            existingChildElement->Reset();
            m_chainedId = existingChildElement->GetID();
            return true;
        }
    }

    Object *childElement = this->PrepareInsertion(element, elementName);
    if (!childElement) return false;

    if (!element->AddChild(childElement)) {
        delete childElement;
        return false;
    }

    return true;
}

bool EditorToolkit::InsertBefore(std::string &elementId, const std::string &elementName)
{
    Object *element = this->ResolveElement(elementId);
    if (!element) return false;

    Object *parent = element->GetParent();
    assert(parent);

    Object *childElement = this->PrepareInsertion(parent, elementName);
    if (!childElement) return false;

    parent->InsertBefore(element, childElement);

    return true;
}

bool EditorToolkit::InsertAfter(std::string &elementId, const std::string &elementName)
{
    Object *element = this->ResolveElement(elementId);
    if (!element) return false;

    Object *parent = element->GetParent();
    assert(parent);

    Object *childElement = this->PrepareInsertion(parent, elementName);
    if (!childElement) return false;

    parent->InsertAfter(element, childElement);

    return true;
}

Object *EditorToolkit::GetElement(const std::string &elementId, bool logError)
{
    Object *element = NULL;

    if (elementId == MAIN_SCOREDEF) {
        ScoreOrPartElement *scoreOrPart = m_doc->GetFirstVisibleScoreOrPart();
        return scoreOrPart ? scoreOrPart->GetScoreDef() : NULL;
    }

    // A chained action may also refer to an element outside the current layer.
    if (m_lookupLayer) {
        if (m_lookupLayer->GetID() == elementId) return m_lookupLayer;
        element = m_lookupLayer->FindDescendantByID(elementId);
    }
    // Try to get the element on the current drawing page
    if (!element && m_doc->GetDrawingPage()) {
        element = m_doc->GetDrawingPage()->FindDescendantByID(elementId);
    }
    // If it wasn't there, try on the whole doc
    if (!element) {
        element = m_doc->FindDescendantByID(elementId);
    }
    if (!element && logError) {
        LogError("Element '{}' could not be found", elementId);
    }

    return element;
}

Object *EditorToolkit::PrepareInsertion(Object *parent, const std::string &elementName)
{
    assert(parent);

    ClassId classId = ObjectFactory::GetInstance().GetClassId(elementName);
    if (!parent->IsSupportedChild(classId)) {
        LogError("Element '{}' is not supported as child of '{}'", elementName, parent->GetClassName());
        return NULL;
    }

    Object *childElement = ObjectFactory::GetInstance().Create(elementName);
    if (!childElement) {
        LogError("Creating a '{}' object failed", elementName);
    }
    else {
        m_chainedId = childElement->GetID();
    }

    return childElement;
}

Object *EditorToolkit::ResolveElement(std::string &elementId, bool chain)
{
    if (elementId == CHAINED_ID) {
        if (m_chainedId.empty()) LogWarning("Chained id not set");
        elementId = m_chainedId;
    }
    else if (elementId == SELECTION_ID) {
        if (m_selectionId.empty()) LogWarning("Selection id not set");
        elementId = m_selectionId;
        if (chain) m_chainedId = elementId;
    }
    else if (elementId == SELECTION_SECONDARY_ID) {
        if (m_selectionSecondaryId.empty()) LogWarning("Selection secondary id not set");
        elementId = m_selectionSecondaryId;
        if (chain) m_chainedId = elementId;
    }
    else {
        m_chainedId = elementId;
    }

    return this->GetElement(elementId);
}

#endif /* NO_EDIT_SUPPORT */

} // namespace vrv
