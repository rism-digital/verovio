/////////////////////////////////////////////////////////////////////////////
// Name:        cachehorizontallayoutfunctor.cpp
// Author:      David Bauer
// Created:     2023
// Copyright (c) Authors and others. All rights reserved.
/////////////////////////////////////////////////////////////////////////////

#include "cachehorizontallayoutfunctor.h"

//----------------------------------------------------------------------------

#include "arpeg.h"
#include "measure.h"
#include "system.h"
#include "tempo.h"

//----------------------------------------------------------------------------

namespace vrv {

//----------------------------------------------------------------------------
// CacheHorizontalLayoutFunctor
//----------------------------------------------------------------------------

CacheHorizontalLayoutFunctor::CacheHorizontalLayoutFunctor(Doc *doc) : DocFunctor(doc)
{
    m_restore = false;
    m_mismatch = false;
}

FunctorCode CacheHorizontalLayoutFunctor::VisitArpeg(Arpeg *arpeg)
{
    arpeg->CacheLayout(m_restore);

    return FUNCTOR_CONTINUE;
}

FunctorCode CacheHorizontalLayoutFunctor::VisitLayerElement(LayerElement *layerElement)
{
    layerElement->CacheLayout(m_restore);

    return FUNCTOR_CONTINUE;
}

FunctorCode CacheHorizontalLayoutFunctor::VisitMeasure(Measure *measure)
{
    measure->CacheLayout(m_restore);
    if (!measure->CacheAlignmentXRels(m_restore)) m_mismatch = true;

    return FUNCTOR_CONTINUE;
}

FunctorCode CacheHorizontalLayoutFunctor::VisitSystem(System *system)
{
    // The labels widths are used for casting off the system
    Measure *measure = vrv_cast<Measure *>(system->FindDescendantByType(MEASURE));
    if (measure) measure->CacheSystemLabelsWidths(system, m_restore);

    return FUNCTOR_CONTINUE;
}

FunctorCode CacheHorizontalLayoutFunctor::VisitTempo(Tempo *tempo)
{
    tempo->CacheLayout(m_restore);

    return FUNCTOR_CONTINUE;
}

} // namespace vrv
