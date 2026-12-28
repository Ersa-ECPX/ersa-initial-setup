/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "gis-driver.h"

G_BEGIN_DECLS

#define GIS_TYPE_INTELLIGENCE_PAGE (gis_intelligence_page_get_type ())
G_DECLARE_FINAL_TYPE (GisIntelligencePage, gis_intelligence_page, GIS, INTELLIGENCE_PAGE, GisPage)

GisPage *gis_prepare_intelligence_page (GisDriver *driver);

G_END_DECLS
