/* SPDX-License-Identifier: GPL-2.0-or-later */

#define PAGE_ID "accessibility"

#include "config.h"
#include "accessibility-resources.h"
#include "gis-accessibility-page.h"

#include <glib/gi18n.h>
#include <glib/gstdio.h>

#include "gis-page-header.h"
#include "gis-util.h"

struct _GisAccessibilityPage
{
  GisPage parent_instance;

  GtkSwitch *reader;
  GtkSwitch *keyboard;
  GtkSwitch *contrast;
  GtkSwitch *motion;
  GtkSwitch *voice;
  GtkWidget *voice_row;
};

G_DEFINE_TYPE (GisAccessibilityPage, gis_accessibility_page, GIS_TYPE_PAGE);

static gboolean
gis_accessibility_page_apply (GisPage *gis_page, GCancellable *cancellable)
{
  GisAccessibilityPage *page = GIS_ACCESSIBILITY_PAGE (gis_page);
  g_autofree char *directory = g_build_filename (g_get_user_config_dir (), "ersa-search", NULL);

  if (!gtk_widget_get_visible (page->voice_row))
    return FALSE;

  if (g_mkdir_with_parents (directory, 0700) != 0)
    {
      g_warning ("Could not create %s: %s", directory, g_strerror (errno));
      return FALSE;
    }
  gis_keep_setup_choice (directory, "setup-accessibility",
                         gtk_switch_get_active (page->voice), "chosen at setup\n");
  return FALSE;
}

static void
gis_accessibility_page_locale_changed (GisPage *page)
{
  gis_page_set_title (page, _("Accessibility"));
}

static void
gis_accessibility_page_class_init (GisAccessibilityPageClass *klass)
{
  GisPageClass *page_class = GIS_PAGE_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/initial-setup/gis-accessibility-page.ui");
  gtk_widget_class_bind_template_child (widget_class, GisAccessibilityPage, reader);
  gtk_widget_class_bind_template_child (widget_class, GisAccessibilityPage, keyboard);
  gtk_widget_class_bind_template_child (widget_class, GisAccessibilityPage, contrast);
  gtk_widget_class_bind_template_child (widget_class, GisAccessibilityPage, motion);
  gtk_widget_class_bind_template_child (widget_class, GisAccessibilityPage, voice);
  gtk_widget_class_bind_template_child (widget_class, GisAccessibilityPage, voice_row);

  page_class->page_id = PAGE_ID;
  page_class->locale_changed = gis_accessibility_page_locale_changed;
  page_class->apply = gis_accessibility_page_apply;
}

static gboolean
motion_to_switch (GValue *value, GVariant *setting, gpointer data)
{
  g_value_set_boolean (value, g_str_equal (g_variant_get_string (setting, NULL), "reduce"));
  return TRUE;
}

static GVariant *
switch_to_motion (const GValue *value, const GVariantType *type, gpointer data)
{
  return g_variant_new_string (g_value_get_boolean (value) ? "reduce" : "no-preference");
}

static void
gis_accessibility_page_init (GisAccessibilityPage *page)
{
  g_autoptr(GSettings) apps = g_settings_new ("org.gnome.desktop.a11y.applications");
  g_autoptr(GSettings) interface = g_settings_new ("org.gnome.desktop.a11y.interface");
  g_autofree char *setup = g_find_program_in_path ("ersa-setup-accessibility");
  g_autofree char *pending = g_build_filename (g_get_user_config_dir (), "ersa-search",
                                               "setup-accessibility", NULL);
  g_autofree char *enabled = g_build_filename (g_get_user_data_dir (), "ersa-search",
                                               "accessibility.enabled", NULL);

  g_type_ensure (GIS_TYPE_PAGE_HEADER);
  gtk_widget_init_template (GTK_WIDGET (page));
  g_settings_bind (apps, "screen-reader-enabled", page->reader, "active", G_SETTINGS_BIND_DEFAULT);
  g_settings_bind (apps, "screen-keyboard-enabled", page->keyboard, "active", G_SETTINGS_BIND_DEFAULT);
  g_settings_bind (interface, "high-contrast", page->contrast, "active", G_SETTINGS_BIND_DEFAULT);
  g_settings_bind_with_mapping (interface, "reduced-motion", page->motion, "active",
                                G_SETTINGS_BIND_DEFAULT, motion_to_switch, switch_to_motion,
                                NULL, NULL);

  gtk_widget_set_visible (page->voice_row, setup != NULL && !g_file_test (enabled, G_FILE_TEST_EXISTS));
  gtk_switch_set_active (page->voice, g_file_test (pending, G_FILE_TEST_EXISTS));
  gis_page_set_complete (GIS_PAGE (page), TRUE);
}

GisPage *
gis_prepare_accessibility_page (GisDriver *driver)
{
  return g_object_new (GIS_TYPE_ACCESSIBILITY_PAGE, "driver", driver, NULL);
}
