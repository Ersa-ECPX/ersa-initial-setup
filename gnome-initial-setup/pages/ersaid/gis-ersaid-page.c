/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Signing in to Ersa ID. Foundation does the sign-in: `foundation identity
 * login` prints where to go and the code to approve on any device, then waits.
 * The page only shows them. The session is copied to the new account by the
 * copy worker.
 */

#define PAGE_ID "ersaid"

#include "config.h"
#include "ersaid-resources.h"
#include "gis-ersaid-page.h"

#include <string.h>

#include <glib/gi18n.h>
#include <gio/gio.h>
#include <qrencode.h>

#include "gis-page-header.h"

struct _GisErsaIdPage
{
  GisPage parent_instance;

  GtkWidget *code_group;
  GtkPicture *qr;
  GtkLabel *address;
  GtkWidget *code;
  GtkLabel *status;
  GtkWidget *retry;
  gboolean signed_in;

  GSubprocess *login;
  GCancellable *cancellable;
  GString *complaint;
};

G_DEFINE_TYPE (GisErsaIdPage, gis_ersaid_page, GIS_TYPE_PAGE);

static void
say (GisErsaIdPage *page, const char *text)
{
  gtk_label_set_label (page->status, text);
  gtk_widget_set_visible (GTK_WIDGET (page->status), TRUE);
  gtk_widget_set_vexpand (GTK_WIDGET (page->status),
                          !gtk_widget_get_visible (page->code_group));
}

/* The address as a QR code, dark on transparent, at a whole number of pixels
 * for each module so it stays sharp. */
static void
show_qr (GisErsaIdPage *page, const char *address)
{
  QRcode *code = QRcode_encodeString (address, 0, QR_ECLEVEL_M, QR_MODE_8, 1);
  g_autoptr(GBytes) bytes = NULL;
  g_autoptr(GdkTexture) texture = NULL;
  int scale, side;
  guchar *pixels;

  if (code == NULL)
    return;
  /* A small screen asks for a smaller code. */
  gtk_widget_get_size_request (GTK_WIDGET (page->qr), &side, NULL);
  scale = MAX (1, side / code->width);
  side = code->width * scale;
  pixels = g_malloc0 ((gsize) side * side * 4);
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++)
      if (code->data[(y / scale) * code->width + x / scale] & 1)
        {
          guchar *pixel = pixels + ((gsize) y * side + x) * 4;

          pixel[0] = 0x1b;
          pixel[1] = 0x26;
          pixel[2] = 0x28;
          pixel[3] = 0xff;
        }
  bytes = g_bytes_new_take (pixels, (gsize) side * side * 4);
  texture = gdk_memory_texture_new (side, side, GDK_MEMORY_R8G8B8A8, bytes, (gsize) side * 4);
  gtk_picture_set_paintable (page->qr, GDK_PAINTABLE (texture));
  QRcode_free (code);
}

/* The code, a box for each character. */
static void
show_code (GisErsaIdPage *page, const char *code)
{
  GtkWidget *child;

  while ((child = gtk_widget_get_first_child (page->code)) != NULL)
    gtk_box_remove (GTK_BOX (page->code), child);

  for (const char *c = code; *c != '\0'; c = g_utf8_next_char (c))
    {
      g_autofree char *one = g_utf8_substring (c, 0, 1);
      GtkWidget *label = gtk_label_new (one);

      gtk_widget_add_css_class (label, *one == '-' ? "ersa-dash" : "ersa-digit");
      gtk_box_append (GTK_BOX (page->code), label);
    }
}

static void
finished (GObject *source, GAsyncResult *result, gpointer data)
{
  GSubprocess *login = G_SUBPROCESS (source);
  g_autoptr(GError) error = NULL;
  GisErsaIdPage *page;

  g_subprocess_wait_finish (login, result, &error);
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;

  page = GIS_ERSAID_PAGE (data);
  gtk_widget_set_visible (page->code_group, FALSE);
  gtk_widget_set_vexpand (GTK_WIDGET (page->status), TRUE);
  g_clear_object (&page->login);

  if (error == NULL && g_subprocess_get_successful (G_SUBPROCESS (source)))
    {
      page->signed_in = TRUE;
      /* The line naming the account may already be there. */
      if (!g_str_has_prefix (gtk_label_get_label (page->status), "Signed in as "))
        say (page, _("You are signed in."));
      gis_page_set_complete (GIS_PAGE (page), TRUE);
    }
  else
    {
      gtk_widget_set_visible (page->retry, TRUE);
      say (page, page->complaint->len ? page->complaint->str : _("Could not sign in."));
    }
}

static void read_line (GisErsaIdPage *page, GDataInputStream *output);

static void
line_read (GObject *source, GAsyncResult *result, gpointer data)
{
  GDataInputStream *output = G_DATA_INPUT_STREAM (source);
  g_autoptr(GError) error = NULL;
  g_autofree char *line = g_data_input_stream_read_line_finish_utf8 (output, result, NULL, &error);
  GisErsaIdPage *page;
  const char *rest;

  if (line == NULL)
    return;

  page = GIS_ERSAID_PAGE (data);
  if (g_str_has_prefix (line, "Open ") && g_str_has_suffix (line, " on any device"))
    {
      g_autofree char *address = g_strndup (line + 5, strlen (line) - 5 - strlen (" on any device"));
      g_autofree char *plain = g_strndup (address, strcspn (address, "?"));
      const char *query = strstr (address, "user_code=");

      /* The complete address carries the code, and then it is not printed
       * on a line of its own. The QR code takes the address as it is. */
      show_qr (page, address);
      gtk_label_set_label (page->address, plain);
      if (query != NULL)
        {
          g_autofree char *value = g_strndup (query + strlen ("user_code="), strcspn (query + strlen ("user_code="), "&"));
          g_autofree char *decoded = g_uri_unescape_string (value, NULL);

          show_code (page, decoded ? decoded : "");
        }
      gtk_widget_set_visible (page->code_group, TRUE);
      say (page, _("Waiting for your approval…"));
    }
  else if ((rest = strstr (line, "enter the code ")) != NULL)
    {
      show_code (page, rest + strlen ("enter the code "));
    }
  else if ((rest = strstr (line, "Signed in as ")) != NULL)
    {
      say (page, rest);
    }
  else if (!g_str_has_prefix (line, "Waiting"))
    {
      /* Anything else is said when it fails. */
      g_string_assign (page->complaint, line);
    }

  read_line (page, output);
}

static void
read_line (GisErsaIdPage *page, GDataInputStream *output)
{
  g_data_input_stream_read_line_async (output, G_PRIORITY_DEFAULT,
                                       page->cancellable, line_read, page);
}

static void
sign_in (GisErsaIdPage *page)
{
  g_autoptr(GSubprocessLauncher) launcher = NULL;
  g_autoptr(GDataInputStream) output = NULL;
  g_autoptr(GError) error = NULL;

  if (page->login != NULL || page->signed_in)
    return;

  gtk_widget_set_visible (page->retry, FALSE);
  g_string_truncate (page->complaint, 0);

  launcher = g_subprocess_launcher_new (G_SUBPROCESS_FLAGS_STDOUT_PIPE |
                                        G_SUBPROCESS_FLAGS_STDERR_MERGE);
  /* The lines are wanted as they are printed, not when the program ends. */
  g_subprocess_launcher_setenv (launcher, "PYTHONUNBUFFERED", "1", TRUE);
  g_subprocess_launcher_setenv (launcher, "NO_COLOR", "1", TRUE);
  g_subprocess_launcher_setenv (launcher, "LC_MESSAGES", "C", TRUE);
  page->login = g_subprocess_launcher_spawn (launcher, &error,
                                             "foundation", "identity", "login", NULL);
  if (page->login == NULL)
    {
      say (page, error->message);
      gtk_widget_set_visible (page->retry, TRUE);
      return;
    }

  say (page, _("Connecting…"));
  output = g_data_input_stream_new (g_subprocess_get_stdout_pipe (page->login));
  read_line (page, output);
  g_subprocess_wait_async (page->login, page->cancellable, finished, page);
}

static void
gis_ersaid_page_dispose (GObject *object)
{
  GisErsaIdPage *page = GIS_ERSAID_PAGE (object);

  g_cancellable_cancel (page->cancellable);
  if (page->login != NULL)
    g_subprocess_force_exit (page->login);
  g_clear_object (&page->login);
  g_clear_object (&page->cancellable);

  G_OBJECT_CLASS (gis_ersaid_page_parent_class)->dispose (object);
}

static void
gis_ersaid_page_finalize (GObject *object)
{
  GisErsaIdPage *page = GIS_ERSAID_PAGE (object);

  g_string_free (page->complaint, TRUE);

  G_OBJECT_CLASS (gis_ersaid_page_parent_class)->finalize (object);
}

static void
retry_clicked_cb (GtkButton *button, GisErsaIdPage *page)
{
  sign_in (page);
}

static void
gis_ersaid_page_shown (GisPage *page)
{
  sign_in (GIS_ERSAID_PAGE (page));
}

static void
gis_ersaid_page_locale_changed (GisPage *page)
{
  gis_page_set_title (page, _("Ersa ID"));
}

static void
gis_ersaid_page_class_init (GisErsaIdPageClass *klass)
{
  GisPageClass *page_class = GIS_PAGE_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/initial-setup/gis-ersaid-page.ui");
  gtk_widget_class_bind_template_child (widget_class, GisErsaIdPage, code_group);
  gtk_widget_class_bind_template_child (widget_class, GisErsaIdPage, address);
  gtk_widget_class_bind_template_child (widget_class, GisErsaIdPage, qr);
  gtk_widget_class_bind_template_child (widget_class, GisErsaIdPage, code);
  gtk_widget_class_bind_template_child (widget_class, GisErsaIdPage, status);
  gtk_widget_class_bind_template_child (widget_class, GisErsaIdPage, retry);
  gtk_widget_class_bind_template_callback (widget_class, retry_clicked_cb);

  page_class->page_id = PAGE_ID;
  page_class->shown = gis_ersaid_page_shown;
  page_class->locale_changed = gis_ersaid_page_locale_changed;
  object_class->dispose = gis_ersaid_page_dispose;
  object_class->finalize = gis_ersaid_page_finalize;
}

static void
gis_ersaid_page_init (GisErsaIdPage *page)
{
  g_type_ensure (GIS_TYPE_PAGE_HEADER);
  gtk_widget_init_template (GTK_WIDGET (page));
  page->cancellable = g_cancellable_new ();
  page->complaint = g_string_new (NULL);
  /* Signing in is optional: the bar offers Skip until it is done. */
  gis_page_set_skippable (GIS_PAGE (page), TRUE);
}

GisPage *
gis_prepare_ersaid_page (GisDriver *driver)
{
  g_autofree char *foundation = g_find_program_in_path ("foundation");

  if (foundation == NULL)
    return NULL;
  return g_object_new (GIS_TYPE_ERSAID_PAGE, "driver", driver, NULL);
}
