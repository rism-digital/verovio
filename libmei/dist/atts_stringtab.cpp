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

#include "atts_stringtab.h"

//----------------------------------------------------------------------------

#include <cassert>

//----------------------------------------------------------------------------

namespace vrv {

//----------------------------------------------------------------------------
// AttStaffDefVisTablature
//----------------------------------------------------------------------------

AttStaffDefVisTablature::AttStaffDefVisTablature() : Att()
{
    this->ResetStaffDefVisTablature();
}

void AttStaffDefVisTablature::ResetStaffDefVisTablature()
{
    m_tabAlign = VERTICALALIGNMENT_NONE;
    m_tabAnchorline = 0;
}

bool AttStaffDefVisTablature::ReadStaffDefVisTablature(pugi::xml_node element, bool removeAttr)
{
    bool hasAttribute = false;
    if (element.attribute("tab.align")) {
        this->SetTabAlign(StrToVerticalalignment(element.attribute("tab.align").value()));
        if (removeAttr) element.remove_attribute("tab.align");
        hasAttribute = true;
    }
    if (element.attribute("tab.anchorline")) {
        this->SetTabAnchorline(StrToInt(element.attribute("tab.anchorline").value()));
        if (removeAttr) element.remove_attribute("tab.anchorline");
        hasAttribute = true;
    }
    return hasAttribute;
}

bool AttStaffDefVisTablature::WriteStaffDefVisTablature(pugi::xml_node element)
{
    bool wroteAttribute = false;
    if (this->HasTabAlign()) {
        element.append_attribute("tab.align") = VerticalalignmentToStr(this->GetTabAlign()).c_str();
        wroteAttribute = true;
    }
    if (this->HasTabAnchorline()) {
        element.append_attribute("tab.anchorline") = IntToStr(this->GetTabAnchorline()).c_str();
        wroteAttribute = true;
    }
    return wroteAttribute;
}

bool AttStaffDefVisTablature::HasTabAlign() const
{
    return (m_tabAlign != VERTICALALIGNMENT_NONE);
}

bool AttStaffDefVisTablature::HasTabAnchorline() const
{
    return (m_tabAnchorline != 0);
}

//----------------------------------------------------------------------------
// AttStringtab
//----------------------------------------------------------------------------

AttStringtab::AttStringtab() : Att()
{
    this->ResetStringtab();
}

void AttStringtab::ResetStringtab()
{
    m_tabFret = MEI_UNSET;
    m_tabLine = 0;
    m_tabCourse = MEI_UNSET;
}

bool AttStringtab::ReadStringtab(pugi::xml_node element, bool removeAttr)
{
    bool hasAttribute = false;
    if (element.attribute("tab.fret")) {
        this->SetTabFret(StrToInt(element.attribute("tab.fret").value()));
        if (removeAttr) element.remove_attribute("tab.fret");
        hasAttribute = true;
    }
    if (element.attribute("tab.line")) {
        this->SetTabLine(StrToInt(element.attribute("tab.line").value()));
        if (removeAttr) element.remove_attribute("tab.line");
        hasAttribute = true;
    }
    if (element.attribute("tab.course")) {
        this->SetTabCourse(StrToInt(element.attribute("tab.course").value()));
        if (removeAttr) element.remove_attribute("tab.course");
        hasAttribute = true;
    }
    return hasAttribute;
}

bool AttStringtab::WriteStringtab(pugi::xml_node element)
{
    bool wroteAttribute = false;
    if (this->HasTabFret()) {
        element.append_attribute("tab.fret") = IntToStr(this->GetTabFret()).c_str();
        wroteAttribute = true;
    }
    if (this->HasTabLine()) {
        element.append_attribute("tab.line") = IntToStr(this->GetTabLine()).c_str();
        wroteAttribute = true;
    }
    if (this->HasTabCourse()) {
        element.append_attribute("tab.course") = IntToStr(this->GetTabCourse()).c_str();
        wroteAttribute = true;
    }
    return wroteAttribute;
}

bool AttStringtab::HasTabFret() const
{
    return (m_tabFret != MEI_UNSET);
}

bool AttStringtab::HasTabLine() const
{
    return (m_tabLine != 0);
}

bool AttStringtab::HasTabCourse() const
{
    return (m_tabCourse != MEI_UNSET);
}

//----------------------------------------------------------------------------
// AttStringtabPosition
//----------------------------------------------------------------------------

AttStringtabPosition::AttStringtabPosition() : Att()
{
    this->ResetStringtabPosition();
}

void AttStringtabPosition::ResetStringtabPosition()
{
    m_tabPos = MEI_UNSET;
}

bool AttStringtabPosition::ReadStringtabPosition(pugi::xml_node element, bool removeAttr)
{
    bool hasAttribute = false;
    if (element.attribute("tab.pos")) {
        this->SetTabPos(StrToInt(element.attribute("tab.pos").value()));
        if (removeAttr) element.remove_attribute("tab.pos");
        hasAttribute = true;
    }
    return hasAttribute;
}

bool AttStringtabPosition::WriteStringtabPosition(pugi::xml_node element)
{
    bool wroteAttribute = false;
    if (this->HasTabPos()) {
        element.append_attribute("tab.pos") = IntToStr(this->GetTabPos()).c_str();
        wroteAttribute = true;
    }
    return wroteAttribute;
}

bool AttStringtabPosition::HasTabPos() const
{
    return (m_tabPos != MEI_UNSET);
}

} // namespace vrv
