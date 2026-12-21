/////////////////////////////////////////////////////////////////////////////
// Name:        featureextractor.h
// Author:      Laurent Pugin
// Created:     2021
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#ifndef __VRV_FEATURE_EXTRACTOR_H__
#define __VRV_FEATURE_EXTRACTOR_H__

//----------------------------------------------------------------------------

#include "options.h"

//----------------------------------------------------------------------------

#include "json.hpp"

namespace vrv {

class FeatureExtractor {

public:
    /**
     * @name Constructors, destructors, reset methods
     * Reset method resets all attribute classes
     */
    ///@{
    FeatureExtractor(const std::string &options);
    virtual ~FeatureExtractor();
    ///@}

    /*
     * Clear the content of the feature extractor.
     */
    virtual void Reset();

    /**
     * Extract a feature for the object
     */
    void Extract(const Object *object);

    /**
     * Write the current content of the extractor to a JSON string
     */
    void ToJson(std::string &output);

private:
    //
public:
    /**
     * A list of previous notes for interval calculation.
     * Usually one note, but sometimes more than one with tied notes.
     */
    std::list<const Note *> m_previousNotes;

    nlohmann::json m_pitchesChromatic;
    nlohmann::json m_pitchesChromaticWithDuration;
    nlohmann::json m_pitchesDiatonic;
    nlohmann::json m_pitchesIds;

    nlohmann::json m_intervalsChromatic;
    nlohmann::json m_intervalsDiatonic;
    nlohmann::json m_intervalGrossContour;
    nlohmann::json m_intervalRefinedContour;
    nlohmann::json m_intervalsIds;

private:
};

} // namespace vrv

#endif
