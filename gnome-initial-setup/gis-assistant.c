/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
/* -*- encoding: utf8 -*- */
/*
 * Copyright (C) 2012 Red Hat
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://www.gnu.org/licenses/>.
 *
 * Written by:
 *     Jasper St. Pierre <jstpierre@mecheye.net>
 */

#include "config.h"
#include <adwaita.h>

#include <glib-object.h>
#include <glib/gi18n.h>
#include <gtk/gtk.h>

#include "gis-assistant.h"
#include "gis-page-header.h"

typedef enum {
  PROP_TITLE = 1,
} GisAssistantProps;

enum {
  PAGE_CHANGED,
  LAST_SIGNAL
};

static guint signals[LAST_SIGNAL];
static GParamSpec *obj_props[PROP_TITLE + 1];

struct _GisAssistant
{
  GtkBox     parent_instance;

  GtkWidget *forward;
  GtkWidget *skip;
  GtkWidget *back;
  GtkWidget *cancel;

  GtkWidget *spinner;
  GtkWidget *steps;
  GtkWidget *scheme;
  GtkCssProvider *css;
  gboolean light;
  gboolean narrow;
  gboolean low;
  GtkWidget *stack;

  GList *pages;
  GisPage *current_page;

  GisSaveDataCallback save_cb;
  gpointer            save_data;
  GList              *save_pages;
};

G_DEFINE_TYPE (GisAssistant, gis_assistant, GTK_TYPE_BOX)

static void
visible_child_changed (GisAssistant *assistant)
{
  GtkWidget *scroller = gtk_widget_get_ancestor (assistant->stack, GTK_TYPE_SCROLLED_WINDOW);

  /* A new page starts at its top. */
  if (scroller != NULL)
    gtk_adjustment_set_value (gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (scroller)), 0);
  /* The last page has its own button, where the others have theirs. */
  GtkWidget *page = gtk_stack_get_visible_child (GTK_STACK (assistant->stack));

  if (page != NULL)
    gtk_widget_set_visible (gtk_widget_get_parent (assistant->forward),
                            g_strcmp0 (GIS_PAGE_GET_CLASS (page)->page_id, "summary") != 0);
  g_signal_emit (assistant, signals[PAGE_CHANGED], 0);
}

static void
switch_to (GisAssistant          *assistant,
           GisPage               *page)
{
  g_return_if_fail (page != NULL);

  gtk_stack_set_visible_child (GTK_STACK (assistant->stack), GTK_WIDGET (page));
}

static inline gboolean
should_show_page (GisPage *page)
{
  return gtk_widget_get_visible (GTK_WIDGET (page));
}

static GisPage *
find_next_page (GisAssistant *self,
                GisPage      *page)
{
  GList *l = g_list_find (self->pages, page);

  g_return_val_if_fail (l != NULL, NULL);

  /* We need the next page */
  l = l->next;

  for (; l != NULL; l = l->next)
    {
      GisPage *page = GIS_PAGE (l->data);

      if (should_show_page (page))
        return page;
    }

  return NULL;
}

static void
switch_to_next_page (GisAssistant *assistant)
{
  switch_to (assistant, find_next_page (assistant, assistant->current_page));
}

static void
on_apply_done (GisPage *page,
               gboolean valid,
               gpointer user_data)
{
  GisAssistant *assistant = GIS_ASSISTANT (user_data);

  if (valid)
    switch_to_next_page (assistant);
}

void
gis_assistant_next_page (GisAssistant *assistant)
{
  if (assistant->current_page)
    gis_page_apply_begin (assistant->current_page, on_apply_done, assistant);
  else
    switch_to_next_page (assistant);
}

static GisPage *
find_prev_page (GisAssistant *self,
                GisPage      *page)
{
  GList *l = g_list_find (self->pages, page);

  g_return_val_if_fail (l != NULL, NULL);

  /* We need the previous page */
  l = l->prev;

  for (; l != NULL; l = l->prev)
    {
      GisPage *page = GIS_PAGE (l->data);

      if (should_show_page (page))
        return page;
    }

  return NULL;
}

void
gis_assistant_previous_page (GisAssistant *assistant)
{
  g_return_if_fail (assistant->current_page != NULL);
  switch_to (assistant, find_prev_page (assistant, assistant->current_page));
}

static void
set_navigation_button (GisAssistant *assistant,
                       GtkWidget    *widget,
                       gboolean     sensitive)
{
  gtk_widget_set_visible (assistant->forward, (widget == assistant->forward));
  gtk_widget_set_sensitive (assistant->forward, (widget == assistant->forward && sensitive));
  gtk_widget_set_visible (assistant->skip, (widget == assistant->skip));
  gtk_widget_set_sensitive (assistant->skip, (widget == assistant->skip && sensitive));
}

void
update_navigation_buttons (GisAssistant *assistant)
{
  GisPage *page = assistant->current_page;
  GList *l;
  gboolean is_last_page;

  if (page == NULL)
    return;

  l = g_list_find (assistant->pages, page);

  is_last_page = (l->next == NULL);

  if (is_last_page)
    {
      gtk_widget_set_visible (assistant->back, FALSE);
      gtk_widget_set_visible (assistant->forward, FALSE);
      gtk_widget_set_visible (assistant->skip, FALSE);
      gtk_widget_set_visible (assistant->cancel, FALSE);
    }
  else
    {
      gboolean is_first_page;

      is_first_page = (l->prev == NULL);
      gtk_widget_set_visible (assistant->back, !is_first_page);

      if (gis_page_get_complete (page)) {
        set_navigation_button (assistant, assistant->forward, TRUE);
      } else if (gis_page_get_skippable (page)) {
        set_navigation_button (assistant, assistant->skip, TRUE);
      } else {
        set_navigation_button (assistant, assistant->forward, FALSE);
      }

      /* This really means "page manages its own forward button" */
      if (gis_page_get_has_forward (page)) {
        GtkWidget *dummy_widget = NULL;
        /* Ensure neither forward nor skip is visible or sensitive */
        set_navigation_button (assistant, dummy_widget, FALSE);
      }
    }
}

static void
update_applying_state (GisAssistant *assistant)
{
  gboolean applying = FALSE;
  gboolean is_first_page = FALSE;

  if (assistant->current_page)
    {
      applying = gis_page_get_applying (assistant->current_page);
      is_first_page = assistant->pages->data == assistant->current_page;
    }
  gtk_widget_set_sensitive (assistant->forward, !applying);
  gtk_widget_set_visible (assistant->back, !applying && !is_first_page);
  gtk_widget_set_visible (assistant->cancel, applying);
  gtk_widget_set_visible (assistant->spinner, applying);

  if (applying)
    gtk_spinner_start (GTK_SPINNER (assistant->spinner));
  else
    gtk_spinner_stop (GTK_SPINNER (assistant->spinner));
}

/* One marker for each page on the way to the summary, lit up to this one. */
static void
update_steps (GisAssistant *assistant)
{
  GtkWidget *child;
  GList *l;
  gboolean done = TRUE;

  while ((child = gtk_widget_get_first_child (assistant->steps)) != NULL)
    gtk_box_remove (GTK_BOX (assistant->steps), child);

  for (l = assistant->pages; l != NULL && l->next != NULL; l = l->next)
    {
      GtkWidget *step;

      if (!should_show_page (l->data))
        continue;
      step = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
      gtk_widget_add_css_class (step, "ersa-step");
      if (done)
        gtk_widget_add_css_class (step, "done");
      if (l->data == assistant->current_page)
        done = FALSE;
      gtk_box_append (GTK_BOX (assistant->steps), step);
    }
  /* The summary keeps the row, so its heading sits where the others do. */
  gtk_widget_set_opacity (assistant->steps,
                          assistant->current_page != NULL &&
                          g_list_last (assistant->pages)->data != assistant->current_page);
}

static void
page_notify (GisPage      *page,
             GParamSpec   *pspec,
             GisAssistant *assistant)
{
  if (page != assistant->current_page)
    return;

  if (strcmp (pspec->name, "title") == 0)
    {
      g_object_notify_by_pspec (G_OBJECT (assistant), obj_props[PROP_TITLE]);
    }
  else if (strcmp (pspec->name, "applying") == 0)
    {
      update_applying_state (assistant);
    }
  else
    {
      update_navigation_buttons (assistant);
    }
}

/* Every page fills the same width: libadwaita's narrower columns are widened,
 * and headings lose their differing margins. */
static void
align_page (GtkWidget *widget)
{
  GtkWidget *child;

  if (ADW_IS_CLAMP (widget))
    {
      adw_clamp_set_maximum_size (ADW_CLAMP (widget), 880);
      adw_clamp_set_tightening_threshold (ADW_CLAMP (widget), 880);
    }
  else if (GIS_IS_PAGE_HEADER (widget))
    {
      gtk_widget_set_margin_top (widget, 0);
      gtk_widget_set_margin_bottom (widget, 16);
    }

  for (child = gtk_widget_get_first_child (widget); child != NULL;
       child = gtk_widget_get_next_sibling (child))
    align_page (child);
}

/* Refit for the screen: stacked columns on a narrow one, a tighter sign-in
 * card on a narrow or a low one. */
static void
fit (GtkWidget *widget, gboolean narrow, gboolean low)
{
  GtkWidget *child;
  int code = narrow || low ? 144 : 200;

  if (gtk_widget_has_css_class (widget, "ersa-flip"))
    gtk_orientable_set_orientation (GTK_ORIENTABLE (widget),
                                    narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
  else if (gtk_widget_has_css_class (widget, "ersa-card"))
    gtk_widget_set_size_request (widget, narrow ? -1 : 448, narrow || low ? -1 : 448);
  else if (gtk_widget_has_css_class (widget, "ersa-qr-picture"))
    gtk_widget_set_size_request (widget, code, code);
  /* A phone cannot scan its own screen: the address and code are what is used. */
  else if (gtk_widget_has_css_class (widget, "ersa-qr") || gtk_widget_has_css_class (widget, "ersa-scan"))
    gtk_widget_set_visible (widget, !narrow);

  for (child = gtk_widget_get_first_child (widget); child != NULL;
       child = gtk_widget_get_next_sibling (child))
    fit (child, narrow, low);
}

void
gis_assistant_set_fit (GisAssistant *assistant, gboolean narrow, gboolean low)
{
  assistant->narrow = narrow;
  assistant->low = low;
  if (narrow)
    gtk_widget_add_css_class (GTK_WIDGET (assistant), "narrow");
  else
    gtk_widget_remove_css_class (GTK_WIDGET (assistant), "narrow");
  if (low)
    gtk_widget_add_css_class (GTK_WIDGET (assistant), "low");
  else
    gtk_widget_remove_css_class (GTK_WIDGET (assistant), "low");
  fit (GTK_WIDGET (assistant), narrow, low);
}

static void
label_scheme (GisAssistant *assistant)
{
  const char *label = assistant->light ? _("Dark mode") : _("Light mode");

  gtk_button_set_icon_name (GTK_BUTTON (assistant->scheme),
                            assistant->light ? "weather-clear-night-symbolic" : "weather-clear-symbolic");
  gtk_widget_set_tooltip_text (assistant->scheme, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (assistant->scheme),
                                  GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
}

static void
show_scheme (GisAssistant *assistant)
{
  const char *colors = assistant->light ? "/org/gnome/initial-setup/gis-ersa-light.css"
                                        : "/org/gnome/initial-setup/gis-ersa-dark.css";
  g_autoptr(GBytes) palette = g_resources_lookup_data (colors, G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  g_autoptr(GBytes) rules = g_resources_lookup_data ("/org/gnome/initial-setup/gis-ersa.css", G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  g_autofree char *css = g_strconcat (g_bytes_get_data (palette, NULL), g_bytes_get_data (rules, NULL), NULL);

  adw_style_manager_set_color_scheme (adw_style_manager_get_default (),
                                      assistant->light ? ADW_COLOR_SCHEME_FORCE_LIGHT
                                                       : ADW_COLOR_SCHEME_FORCE_DARK);
  gtk_css_provider_load_from_string (assistant->css, css);
  label_scheme (assistant);
}

/* Kept in this account's settings, which the copy worker carries to the new one. */
static void
keep_scheme (GisAssistant *assistant)
{
  g_autoptr(GSettings) interface = g_settings_new ("org.gnome.desktop.interface");

  g_settings_set_string (interface, "color-scheme", assistant->light ? "default" : "prefer-dark");
}

static void
scheme_clicked (GtkWidget *button, GisAssistant *assistant)
{
  assistant->light = !assistant->light;
  show_scheme (assistant);
  keep_scheme (assistant);
}

void
gis_assistant_add_page (GisAssistant *assistant,
                        GisPage      *page)
{
  GList *link;

  /* Page shouldn't already exist */
  g_return_if_fail (!g_list_find (assistant->pages, page));

  assistant->pages = g_list_append (assistant->pages, page);
  link = g_list_last (assistant->pages);
  link = link->prev;

  g_signal_connect (page, "notify", G_CALLBACK (page_notify), assistant);

  align_page (GTK_WIDGET (page));
  gtk_stack_add_child (GTK_STACK (assistant->stack), GTK_WIDGET (page));
  fit (GTK_WIDGET (page), assistant->narrow, assistant->low);

  if (assistant->current_page)
    update_steps (assistant);

  /* Update buttons if current page is now the second last page */
  if (assistant->current_page && link &&
      link->data == assistant->current_page)
    update_navigation_buttons (assistant);
}

void
gis_assistant_remove_page (GisAssistant *assistant,
                           GisPage      *page)
{
  assistant->pages = g_list_remove (assistant->pages, page);
  if (page == assistant->current_page)
    assistant->current_page = NULL;

  gtk_stack_remove (GTK_STACK (assistant->stack), GTK_WIDGET (page));
}

GisPage *
gis_assistant_get_current_page (GisAssistant *assistant)
{
  return assistant->current_page;
}

GList *
gis_assistant_get_all_pages (GisAssistant *assistant)
{
  return assistant->pages;
}

static void
go_forward (GtkWidget    *button,
            GisAssistant *assistant)
{
  gis_assistant_next_page (assistant);
}

static void
go_backward (GtkWidget    *button,
             GisAssistant *assistant)
{
  gis_assistant_previous_page (assistant);
}

static void
do_cancel (GtkWidget    *button,
           GisAssistant *assistant)
{
  if (assistant->current_page)
    gis_page_apply_cancel (assistant->current_page);
}

const gchar *
gis_assistant_get_title (GisAssistant *assistant)
{
  if (assistant->current_page != NULL)
    return gis_page_get_title (assistant->current_page);
  else
    return "";
}

static void
update_current_page (GisAssistant *assistant,
                     GisPage      *page)
{
  if (assistant->current_page == page)
    return;

  assistant->current_page = page;
  g_object_notify_by_pspec (G_OBJECT (assistant), obj_props[PROP_TITLE]);

  update_steps (assistant);
  update_applying_state (assistant);
  update_navigation_buttons (assistant);

  gtk_widget_grab_focus (assistant->forward);

  if (page)
    gis_page_shown (page);
}

static void
current_page_changed (GObject    *gobject,
                      GParamSpec *pspec,
                      gpointer    user_data)
{
  GisAssistant *assistant = GIS_ASSISTANT (user_data);
  GtkStack *stack = GTK_STACK (gobject);
  GtkWidget *new_page = gtk_stack_get_visible_child (stack);

  update_current_page (assistant, GIS_PAGE (new_page));
}

void
gis_assistant_locale_changed (GisAssistant *assistant)
{
  GList *l;

  gtk_button_set_label (GTK_BUTTON (assistant->forward), _("_Next"));
  gtk_button_set_label (GTK_BUTTON (assistant->skip), _("_Skip"));
  gtk_button_set_label (GTK_BUTTON (assistant->back), _("_Back"));
  gtk_button_set_label (GTK_BUTTON (assistant->cancel), _("_Cancel"));

  label_scheme (assistant);

  for (l = assistant->pages; l != NULL; l = l->next)
    gis_page_locale_changed (l->data);

  update_steps (assistant);
}

static void
page_save_cb (GError *error,
              gpointer user_data)
{
  GisAssistant *assistant = GIS_ASSISTANT (user_data);
  GisSaveDataCallback callback;

  if (error == NULL && assistant->save_pages->next != NULL) {
    assistant->save_pages = assistant->save_pages->next;
    gis_page_save_data (assistant->save_pages->data, page_save_cb, user_data);
    return;
  }

  callback = assistant->save_cb;
  assistant->save_cb = NULL;
  user_data = assistant->save_data;
  assistant->save_data = NULL;

  (callback) (error, user_data);
  gtk_widget_set_cursor (GTK_WIDGET (assistant), NULL);
  return;
}

void
gis_assistant_save_data (GisAssistant *assistant,
                         GisSaveDataCallback cb,
                         gpointer user_data)
{
  g_return_if_fail (assistant->save_cb == NULL);

  assistant->save_cb = cb;
  assistant->save_data = user_data;
  assistant->save_pages = assistant->pages;

  gis_page_save_data (assistant->save_pages->data, page_save_cb, assistant);
  gtk_widget_set_cursor_from_name (GTK_WIDGET (assistant), "wait");
}

static void
gis_assistant_init (GisAssistant *assistant)
{
  gtk_widget_init_template (GTK_WIDGET (assistant));

  g_signal_connect (assistant->stack, "notify::visible-child",
                    G_CALLBACK (current_page_changed), assistant);

  g_signal_connect (assistant->forward, "clicked", G_CALLBACK (go_forward), assistant);
  g_signal_connect (assistant->skip, "clicked", G_CALLBACK (go_forward), assistant);

  g_signal_connect (assistant->back, "clicked", G_CALLBACK (go_backward), assistant);
  g_signal_connect (assistant->cancel, "clicked", G_CALLBACK (do_cancel), assistant);

  assistant->css = gtk_css_provider_new ();
  gtk_style_context_add_provider_for_display (gdk_display_get_default (),
                                              GTK_STYLE_PROVIDER (assistant->css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
  g_signal_connect (assistant->scheme, "clicked", G_CALLBACK (scheme_clicked), assistant);
  show_scheme (assistant);
  keep_scheme (assistant);

  gis_assistant_locale_changed (assistant);
  update_applying_state (assistant);
}

static void
gis_assistant_get_property (GObject    *object,
			    guint       prop_id,
			    GValue     *value,
			    GParamSpec *pspec)
{
  GisAssistant *assistant = GIS_ASSISTANT (object);

  switch ((GisAssistantProps) prop_id)
    {
    case PROP_TITLE:
      g_value_set_string (value, gis_assistant_get_title (assistant));
      break;
    }
}

static void
gis_assistant_class_init (GisAssistantClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);

  gtk_widget_class_set_template_from_resource (GTK_WIDGET_CLASS (klass), "/org/gnome/initial-setup/gis-assistant.ui");

  gtk_widget_class_bind_template_child (GTK_WIDGET_CLASS (klass), GisAssistant, forward);
  gtk_widget_class_bind_template_child (GTK_WIDGET_CLASS (klass), GisAssistant, skip);
  gtk_widget_class_bind_template_child (GTK_WIDGET_CLASS (klass), GisAssistant, back);
  gtk_widget_class_bind_template_child (GTK_WIDGET_CLASS (klass), GisAssistant, cancel);

  gtk_widget_class_bind_template_child (GTK_WIDGET_CLASS (klass), GisAssistant, spinner);
  gtk_widget_class_bind_template_child (GTK_WIDGET_CLASS (klass), GisAssistant, steps);
  gtk_widget_class_bind_template_child (GTK_WIDGET_CLASS (klass), GisAssistant, scheme);
  gtk_widget_class_bind_template_child (GTK_WIDGET_CLASS (klass), GisAssistant, stack);

  gtk_widget_class_bind_template_callback (GTK_WIDGET_CLASS (klass), visible_child_changed);

  gobject_class->get_property = gis_assistant_get_property;

  obj_props[PROP_TITLE] =
    g_param_spec_string ("title",
                         NULL, NULL,
                         NULL,
                         G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);


  /**
   * GisAssistant::page-changed:
   * @assistant: the #GisAssistant
   *
   * The ::page-changed signal is emitted when the visible page
   * changed.
   */
  signals[PAGE_CHANGED] =
    g_signal_new ("page-changed",
                  G_TYPE_FROM_CLASS (gobject_class),
                  G_SIGNAL_RUN_LAST,
                  0,
                  NULL, NULL, NULL,
                  G_TYPE_NONE, 0);

  g_object_class_install_properties (gobject_class, G_N_ELEMENTS (obj_props), obj_props);
}
