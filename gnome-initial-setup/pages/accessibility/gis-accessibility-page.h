/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "gis-driver.h"

G_BEGIN_DECLS

#define GIS_TYPE_ACCESSIBILITY_PAGE (gis_accessibility_page_get_type ())
G_DECLARE_FINAL_TYPE (GisAccessibilityPage, gis_accessibility_page, GIS, ACCESSIBILITY_PAGE, GisPage)

GisPage *gis_prepare_accessibility_page (GisDriver *driver);

G_END_DECLS
