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

#ifndef __LIBMEI_ATTS_FINGERING_H__
#define __LIBMEI_ATTS_FINGERING_H__

#include "att.h"
#include "attdef.h"
#include "pugixml.hpp"

//----------------------------------------------------------------------------

#include <string>

namespace vrv {

//----------------------------------------------------------------------------
// AttFingFinger
//----------------------------------------------------------------------------

class AttFingFinger : public Att {
protected:
    AttFingFinger();
    ~AttFingFinger() = default;

public:
    /** Reset the default values for the attribute class **/
    void ResetFingFinger();

    /** Read the values for the attribute class **/
    bool ReadFingFinger(pugi::xml_node element, bool removeAttr = true);

    /** Write the values for the attribute class **/
    bool WriteFingFinger(pugi::xml_node element);

    /**
     * @name Setters, getters and presence checker for class members.
     * The checker returns true if the attribute class is set (e.g., not equal
     * to the default value)
     **/
    ///@{
    void SetFinger(fingFinger_FINGER finger_) { m_finger = finger_; }
    fingFinger_FINGER GetFinger() const { return m_finger; }
    bool HasFinger() const;
    ///@}

private:
    /** --- **/
    fingFinger_FINGER m_finger;
};

//----------------------------------------------------------------------------
// InstFingFinger
//----------------------------------------------------------------------------

/**
 * Instantiable version of AttFingFinger
 */

class InstFingFinger : public AttFingFinger {
public:
    InstFingFinger() = default;
    virtual ~InstFingFinger() = default;
};

//----------------------------------------------------------------------------
// AttFingHand
//----------------------------------------------------------------------------

class AttFingHand : public Att {
protected:
    AttFingHand();
    ~AttFingHand() = default;

public:
    /** Reset the default values for the attribute class **/
    void ResetFingHand();

    /** Read the values for the attribute class **/
    bool ReadFingHand(pugi::xml_node element, bool removeAttr = true);

    /** Write the values for the attribute class **/
    bool WriteFingHand(pugi::xml_node element);

    /**
     * @name Setters, getters and presence checker for class members.
     * The checker returns true if the attribute class is set (e.g., not equal
     * to the default value)
     **/
    ///@{
    void SetHandRole(data_HANDROLE handRole_) { m_handRole = handRole_; }
    data_HANDROLE GetHandRole() const { return m_handRole; }
    bool HasHandRole() const;
    ///@}

private:
    /** Records the role of the hand in a fingering indication. **/
    data_HANDROLE m_handRole;
};

//----------------------------------------------------------------------------
// InstFingHand
//----------------------------------------------------------------------------

/**
 * Instantiable version of AttFingHand
 */

class InstFingHand : public AttFingHand {
public:
    InstFingHand() = default;
    virtual ~InstFingHand() = default;
};

//----------------------------------------------------------------------------
// AttFingGrpLog
//----------------------------------------------------------------------------

class AttFingGrpLog : public Att {
protected:
    AttFingGrpLog();
    ~AttFingGrpLog() = default;

public:
    /** Reset the default values for the attribute class **/
    void ResetFingGrpLog();

    /** Read the values for the attribute class **/
    bool ReadFingGrpLog(pugi::xml_node element, bool removeAttr = true);

    /** Write the values for the attribute class **/
    bool WriteFingGrpLog(pugi::xml_node element);

    /**
     * @name Setters, getters and presence checker for class members.
     * The checker returns true if the attribute class is set (e.g., not equal
     * to the default value)
     **/
    ///@{
    void SetForm(fingGrpLog_FORM form_) { m_form = form_; }
    fingGrpLog_FORM GetForm() const { return m_form; }
    bool HasForm() const;
    ///@}

private:
    /** Indicates to what degree the harmonic label is supported by the notation. **/
    fingGrpLog_FORM m_form;
};

//----------------------------------------------------------------------------
// InstFingGrpLog
//----------------------------------------------------------------------------

/**
 * Instantiable version of AttFingGrpLog
 */

class InstFingGrpLog : public AttFingGrpLog {
public:
    InstFingGrpLog() = default;
    virtual ~InstFingGrpLog() = default;
};

} // namespace vrv

#endif // __LIBMEI_ATTS_FINGERING_H__
