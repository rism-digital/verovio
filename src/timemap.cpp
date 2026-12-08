/////////////////////////////////////////////////////////////////////////////
// Name:        timemap.cpp
// Author:      Laurent Pugin
// Created:     29/01/2022
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#include "timemap.h"

//----------------------------------------------------------------------------

#include <cassert>

//----------------------------------------------------------------------------

#include "measure.h"
#include "note.h"
#include "rest.h"
#include "vrv.h"

//----------------------------------------------------------------------------

#include "json.hpp"

namespace vrv {

//----------------------------------------------------------------------------
// Timemap
//----------------------------------------------------------------------------

Timemap::Timemap()
{
    this->Reset();
}

Timemap::~Timemap() {}

void Timemap::Reset()
{
    m_map.clear();
}

void Timemap::ToJson(std::string &output, bool includeRests, bool includeMeasures, bool useFractions)
{
    nlohmann::json timemap = nlohmann::json::array();
    timemap.get_ref<nlohmann::json::array_t &>().reserve(m_map.size());
    double currentTempo = -1000.0;
    for (const std::pair<const Fraction, TimemapEntry> &item : m_map) {
        const Fraction &quarter = item.first;
        const TimemapEntry &entry = item.second;
        nlohmann::json &event = timemap.emplace_back(nlohmann::json::object());
        if (useFractions)
            event["qfrac"] = { quarter.GetNumerator(), quarter.GetDenominator() };
        else
            event["qstamp"] = quarter.ToDouble();
        event["tstamp"] = entry.tstamp;
        if (!entry.notesOn.empty()) event["on"] = entry.notesOn;
        if (!entry.notesOff.empty()) event["off"] = entry.notesOff;
        if (includeRests) {
            if (!entry.restsOn.empty()) event["restsOn"] = entry.restsOn;
            if (!entry.restsOff.empty()) event["restsOff"] = entry.restsOff;
        }
        if (entry.tempo != -1000.0 && entry.tempo != currentTempo) {
            currentTempo = entry.tempo;
            event["tempo"] = currentTempo;
        }
        if (includeMeasures && !entry.measureOn.empty()) {
            event["measureOn"] = entry.measureOn;
        }
    }
    output = timemap.dump(2);
}

nlohmann::json Timemap::ToArray(const Fraction &fraction)
{
    return nlohmann::json::array({ fraction.GetNumerator(), fraction.GetDenominator() });
}

} // namespace vrv
