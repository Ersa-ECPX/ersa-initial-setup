/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include "gis-driver.h"

G_BEGIN_DECLS

#define GIS_TYPE_ERSAID_PAGE (gis_ersaid_page_get_type ())
G_DECLARE_FINAL_TYPE (GisErsaIdPage, gis_ersaid_page, GIS, ERSAID_PAGE, GisPage)

GisPage *gis_prepare_ersaid_page (GisDriver *driver);

G_END_DECLS
