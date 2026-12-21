/////////////////////////////////////////////////////////////////////////////
// Authors:     Laurent Pugin and Rodolfo Zitellini
// Created:     2014
// Copyright (c) Authors and others. All rights reserved.
//
// Code generated using a modified version of libmei
// by Andrew Hankinson, Alastair Porter, and Others
/////////////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////////////
// NOTE: this file was generated with the Verovio libmei version and
// should not be edited because changes will be lost.
/////////////////////////////////////////////////////////////////////////////

#include "atts_fingering.h"

//----------------------------------------------------------------------------

#include <cassert>

//----------------------------------------------------------------------------

namespace vrv {

//----------------------------------------------------------------------------
// AttFingFinger
//----------------------------------------------------------------------------

AttFingFinger::AttFingFinger() : Att()
{
    this->ResetFingFinger();
}

void AttFingFinger::ResetFingFinger()
{
    m_finger = fingFinger_FINGER_NONE;
}

bool AttFingFinger::ReadFingFinger(pugi::xml_node element, bool removeAttr)
{
    bool hasAttribute = false;
    if (element.attribute("finger")) {
        this->SetFinger(StrToFingFingerFinger(element.attribute("finger").value()));
        if (removeAttr) element.remove_attribute("finger");
        hasAttribute = true;
    }
    return hasAttribute;
}

bool AttFingFinger::WriteFingFinger(pugi::xml_node element)
{
    bool wroteAttribute = false;
    if (this->HasFinger()) {
        element.append_attribute("finger") = FingFingerFingerToStr(this->GetFinger()).c_str();
        wroteAttribute = true;
    }
    return wroteAttribute;
}

bool AttFingFinger::HasFinger() const
{
    return (m_finger != fingFinger_FINGER_NONE);
}

//----------------------------------------------------------------------------
// AttFingHand
//----------------------------------------------------------------------------

AttFingHand::AttFingHand() : Att()
{
    this->ResetFingHand();
}

void AttFingHand::ResetFingHand()
{
    m_handRole = HANDROLE_NONE;
}

bool AttFingHand::ReadFingHand(pugi::xml_node element, bool removeAttr)
{
    bool hasAttribute = false;
    if (element.attribute("handRole")) {
        this->SetHandRole(StrToHandrole(element.attribute("handRole").value()));
        if (removeAttr) element.remove_attribute("handRole");
        hasAttribute = true;
    }
    return hasAttribute;
}

bool AttFingHand::WriteFingHand(pugi::xml_node element)
{
    bool wroteAttribute = false;
    if (this->HasHandRole()) {
        element.append_attribute("handRole") = HandroleToStr(this->GetHandRole()).c_str();
        wroteAttribute = true;
    }
    return wroteAttribute;
}

bool AttFingHand::HasHandRole() const
{
    return (m_handRole != HANDROLE_NONE);
}

//----------------------------------------------------------------------------
// AttFingGrpLog
//----------------------------------------------------------------------------

AttFingGrpLog::AttFingGrpLog() : Att()
{
    this->ResetFingGrpLog();
}

void AttFingGrpLog::ResetFingGrpLog()
{
    m_form = fingGrpLog_FORM_NONE;
}

bool AttFingGrpLog::ReadFingGrpLog(pugi::xml_node element, bool removeAttr)
{
    bool hasAttribute = false;
    if (element.attribute("form")) {
        this->SetForm(StrToFingGrpLogForm(element.attribute("form").value()));
        if (removeAttr) element.remove_attribute("form");
        hasAttribute = true;
    }
    return hasAttribute;
}

bool AttFingGrpLog::WriteFingGrpLog(pugi::xml_node element)
{
    bool wroteAttribute = false;
    if (this->HasForm()) {
        element.append_attribute("form") = FingGrpLogFormToStr(this->GetForm()).c_str();
        wroteAttribute = true;
    }
    return wroteAttribute;
}

bool AttFingGrpLog::HasForm() const
{
    return (m_form != fingGrpLog_FORM_NONE);
}

} // namespace vrv
