/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Whether Ersa Intelligence is wanted. Setup runs before the account has a
 * session of its own, so nothing is downloaded here: the choice is left as
 * files in the person's configuration, which the copy worker carries over and
 * Ersa Search acts on at the first sign-in.
 */

#define PAGE_ID "intelligence"

#include "config.h"
#include "intelligence-resources.h"
#include "gis-intelligence-page.h"

#include <errno.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>

#include "gis-page-header.h"

struct _GisIntelligencePage
{
  GisPage parent_instance;

  GtkToggleButton *local;
  GtkToggleButton *off;
};

G_DEFINE_TYPE (GisIntelligencePage, gis_intelligence_page, GIS_TYPE_PAGE);

static void
keep (const char *directory, const char *name, gboolean wanted, const char *contents)
{
  g_autofree char *path = g_build_filename (directory, name, NULL);
  g_autoptr(GError) error = NULL;

  if (!wanted)
    {
      if (g_unlink (path) != 0 && errno != ENOENT)
        g_warning ("Could not remove %s: %s", path, g_strerror (errno));
    }
  else if (!g_file_set_contents (path, contents, -1, &error))
    {
      g_warning ("Could not write %s: %s", path, error->message);
    }
}

static gboolean
gis_intelligence_page_apply (GisPage *gis_page, GCancellable *cancellable)
{
  GisIntelligencePage *page = GIS_INTELLIGENCE_PAGE (gis_page);
  g_autofree char *directory = g_build_filename (g_get_user_config_dir (), "ersa-search", NULL);
  gboolean off = gtk_toggle_button_get_active (page->off);

  if (g_mkdir_with_parents (directory, 0700) != 0)
    {
      g_warning ("Could not create %s: %s", directory, g_strerror (errno));
      return FALSE;
    }
  keep (directory, "intelligence.disabled", off, "disabled\n");
  keep (directory, "download-model", !off, "chosen at setup\n");

  return FALSE;
}

static void
gis_intelligence_page_locale_changed (GisPage *page)
{
  gis_page_set_title (page, _("Ersa Intelligence"));
}

static void
gis_intelligence_page_class_init (GisIntelligencePageClass *klass)
{
  GisPageClass *page_class = GIS_PAGE_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/initial-setup/gis-intelligence-page.ui");
  gtk_widget_class_bind_template_child (widget_class, GisIntelligencePage, local);
  gtk_widget_class_bind_template_child (widget_class, GisIntelligencePage, off);

  page_class->page_id = PAGE_ID;
  page_class->locale_changed = gis_intelligence_page_locale_changed;
  page_class->apply = gis_intelligence_page_apply;
}

static void
gis_intelligence_page_init (GisIntelligencePage *page)
{
  g_type_ensure (GIS_TYPE_PAGE_HEADER);
  gtk_widget_init_template (GTK_WIDGET (page));
  gis_page_set_complete (GIS_PAGE (page), TRUE);
}

GisPage *
gis_prepare_intelligence_page (GisDriver *driver)
{
  g_autofree char *ersa = g_find_program_in_path ("ersa-search");

  if (ersa == NULL)
    return NULL;
  return g_object_new (GIS_TYPE_INTELLIGENCE_PAGE, "driver", driver, NULL);
}
