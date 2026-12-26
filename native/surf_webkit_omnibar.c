#include "surf_webkit_internal.h"

#include <string.h>

/* Omnibar helpers and widget callbacks */

void
omnibar_close_local(ClientSlot *slot)
{
    if (!slot)
        return;
    slot->omni_open = 0u;
    if (slot->omni_backdrop)
        gtk_widget_hide(slot->omni_backdrop);
    if (slot->view)
        gtk_widget_grab_focus(GTK_WIDGET(slot->view));
}

void
omnibar_move_selection(ClientSlot *slot, int delta)
{
    GList *rows;
    guint n;
    GtkListBoxRow *sel;
    GtkListBoxRow *target;
    int cur;
    int next;

    if (!slot || !slot->omni_list)
        return;
    rows = gtk_container_get_children(GTK_CONTAINER(slot->omni_list));
    n = g_list_length(rows);
    g_list_free(rows);
    if (n == 0)
        return;

    sel = gtk_list_box_get_selected_row(GTK_LIST_BOX(slot->omni_list));
    cur = sel ? gtk_list_box_row_get_index(sel) : -1;
    if (cur < 0)
        next = (delta > 0) ? 0 : (int)n - 1;
    else
        next = (cur + delta + (int)n) % (int)n;

    target = gtk_list_box_get_row_at_index(GTK_LIST_BOX(slot->omni_list), next);
    if (!target)
        return;

    gtk_list_box_select_row(GTK_LIST_BOX(slot->omni_list), target);
    if (slot->omni_scroll) {
        GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(
            GTK_SCROLLED_WINDOW(slot->omni_scroll));
        GtkAllocation alloc;
        if (vadj) {
            double val = gtk_adjustment_get_value(vadj);
            double page = gtk_adjustment_get_page_size(vadj);
            gtk_widget_get_allocation(GTK_WIDGET(target), &alloc);
            if (alloc.y < val)
                gtk_adjustment_set_value(vadj, (double)alloc.y);
            else if (alloc.y + alloc.height > val + page)
                gtk_adjustment_set_value(vadj, (double)(alloc.y + alloc.height) - page);
        }
    }
}

gboolean
on_omni_backdrop_press(GtkWidget *w, GdkEventButton *e, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev = {0};

    if (!slot || !slot->omni_open)
        return FALSE;
    if (e->window != gtk_widget_get_window(w))
        return FALSE;
    if (slot->omni_box) {
        GtkAllocation alloc;
        gint bx = 0;
        gint by = 0;
        gtk_widget_get_allocation(slot->omni_box, &alloc);
        if (gtk_widget_translate_coordinates(slot->omni_box, w, 0, 0, &bx, &by)) {
            if (e->x >= bx && e->x < bx + alloc.width &&
                e->y >= by && e->y < by + alloc.height)
                return TRUE;
        }
    }

    omnibar_close_local(slot);
    ev.kind = SURF_EV_OMNIBAR_CANCEL;
    ev.code = slot->omni_mode;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
    return TRUE;
}

gboolean
on_omni_entry_key(GtkWidget *w, GdkEventKey *e, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    uint32_t kv;
    uint32_t kvl;
    uint32_t mods;
    SurfEvent ev = {0};
    (void)w;

    if (!slot || !slot->omni_open)
        return FALSE;

    kv = e->keyval;
    kvl = gdk_keyval_to_lower(kv);
    mods = SURF_CLEANMASK(e->state);

    if (kv == GDK_KEY_Escape) {
        omnibar_close_local(slot);
        ev.kind = SURF_EV_OMNIBAR_CANCEL;
        ev.code = slot->omni_mode;
        ev.client_id = slot->id;
        rt_push_event(slot->rt, &ev, NULL, NULL);
        return TRUE;
    }

    if (kv == GDK_KEY_Down ||
        (kv == GDK_KEY_Tab && !(mods & GDK_SHIFT_MASK)) ||
        (mods == GDK_CONTROL_MASK && (kvl == GDK_KEY_j || kvl == GDK_KEY_n))) {
        omnibar_move_selection(slot, 1);
        return TRUE;
    }

    if (kv == GDK_KEY_Up ||
        kv == GDK_KEY_ISO_Left_Tab ||
        (kv == GDK_KEY_Tab && (mods & GDK_SHIFT_MASK)) ||
        (mods == GDK_CONTROL_MASK && (kvl == GDK_KEY_k || kvl == GDK_KEY_p))) {
        omnibar_move_selection(slot, -1);
        return TRUE;
    }

    if (kv == GDK_KEY_Return || kv == GDK_KEY_KP_Enter) {
        GtkListBoxRow *sel = slot->omni_list
                             ? gtk_list_box_get_selected_row(GTK_LIST_BOX(slot->omni_list))
                             : NULL;
        const char *txt = gtk_entry_get_text(GTK_ENTRY(slot->omni_entry));
        ev.kind = SURF_EV_OMNIBAR_SUBMIT;
        ev.code = slot->omni_mode;
        ev.ival = sel ? (int32_t)gtk_list_box_row_get_index(sel) : -1;
        ev.client_id = slot->id;
        rt_push_event(slot->rt, &ev, txt ? txt : "", NULL);
        return TRUE;
    }

    if (mods == GDK_CONTROL_MASK && kvl == GDK_KEY_l) {
        gtk_editable_select_region(GTK_EDITABLE(slot->omni_entry), 0, -1);
        return TRUE;
    }

    return FALSE;
}

void
on_omni_entry_changed(GtkEditable *editable, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    const char *txt;
    SurfEvent ev = {0};
    (void)editable;

    if (!slot || slot->omni_suppress_change || !slot->omni_open || !slot->omni_entry)
        return;

    txt = gtk_entry_get_text(GTK_ENTRY(slot->omni_entry));
    ev.kind = SURF_EV_OMNIBAR_CHANGED;
    ev.code = slot->omni_mode;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, txt ? txt : "", NULL);
}

void
on_omni_row_activated(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    const char *txt;
    SurfEvent ev = {0};
    (void)box;

    if (!slot || !slot->omni_open)
        return;

    txt = slot->omni_entry ? gtk_entry_get_text(GTK_ENTRY(slot->omni_entry)) : "";
    ev.kind = SURF_EV_OMNIBAR_SUBMIT;
    ev.code = slot->omni_mode;
    ev.ival = row ? (int32_t)gtk_list_box_row_get_index(row) : -1;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, txt ? txt : "", NULL);
}

/* Omnibar control API */

void
impl_surf_ui_omnibar_open(SurfRuntime *rt, uint64_t cid, const char *initial_text,
                          const char *badge_text, const char *hint_text, uint32_t mode)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->omni_backdrop || !slot->omni_entry)
        return;

    slot->omni_mode = mode;
    slot->omni_open = 1u;

    if (slot->omni_badge) {
        gtk_label_set_text(GTK_LABEL(slot->omni_badge), badge_text ? badge_text : "");
        if (badge_text && badge_text[0])
            gtk_widget_show(slot->omni_badge);
        else
            gtk_widget_hide(slot->omni_badge);
    }
    if (slot->omni_hint)
        gtk_label_set_text(GTK_LABEL(slot->omni_hint), hint_text ? hint_text : "");

    gtk_entry_set_placeholder_text(
        GTK_ENTRY(slot->omni_entry),
        mode == 1u ? "Find in page..."
                   : "Enter URL, ?bang query, or search history & bookmarks...");

    slot->omni_suppress_change = 1u;
    gtk_entry_set_text(GTK_ENTRY(slot->omni_entry), initial_text ? initial_text : "");
    slot->omni_suppress_change = 0u;

    gtk_widget_show(slot->omni_backdrop);
    gtk_widget_grab_focus(slot->omni_entry);
    gtk_editable_select_region(GTK_EDITABLE(slot->omni_entry), 0, -1);
}

void
impl_surf_ui_omnibar_close(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    omnibar_close_local(slot);
}

void
impl_surf_ui_omnibar_clear_items(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GList *children;
    GList *iter;
    if (!slot || !slot->omni_list)
        return;

    children = gtk_container_get_children(GTK_CONTAINER(slot->omni_list));
    for (iter = children; iter != NULL; iter = iter->next)
        gtk_widget_destroy(GTK_WIDGET(iter->data));
    g_list_free(children);

    if (slot->omni_scroll)
        gtk_widget_hide(slot->omni_scroll);
}

void
impl_surf_ui_omnibar_add_item(SurfRuntime *rt, uint64_t cid, const char *tag,
                              const char *title, const char *subtitle)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    gboolean is_first;
    GtkWidget *row;
    GtkWidget *hbox;
    GtkWidget *vbox;
    GtkWidget *title_lbl;

    if (!slot || !slot->omni_list)
        return;

    is_first = (gtk_list_box_get_row_at_index(GTK_LIST_BOX(slot->omni_list), 0) == NULL);

    row = gtk_list_box_row_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(row), "surf-omnibar-row");

    hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_add(GTK_CONTAINER(row), hbox);

    if (tag && tag[0]) {
        GtkWidget *tag_lbl = gtk_label_new(tag);
        gtk_style_context_add_class(gtk_widget_get_style_context(tag_lbl), "surf-row-tag");
        gtk_widget_set_valign(tag_lbl, GTK_ALIGN_CENTER);
        gtk_label_set_width_chars(GTK_LABEL(tag_lbl), 5);
        gtk_box_pack_start(GTK_BOX(hbox), tag_lbl, FALSE, FALSE, 0);
    }

    vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(vbox, TRUE);

    title_lbl = gtk_label_new(title ? title : "");
    gtk_style_context_add_class(gtk_widget_get_style_context(title_lbl), "surf-row-title");
    gtk_label_set_xalign(GTK_LABEL(title_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(title_lbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_single_line_mode(GTK_LABEL(title_lbl), TRUE);
    gtk_box_pack_start(GTK_BOX(vbox), title_lbl, FALSE, FALSE, 0);

    if (subtitle && subtitle[0]) {
        GtkWidget *sub_lbl = gtk_label_new(subtitle);
        gtk_style_context_add_class(gtk_widget_get_style_context(sub_lbl), "surf-row-sub");
        gtk_label_set_xalign(GTK_LABEL(sub_lbl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(sub_lbl), PANGO_ELLIPSIZE_END);
        gtk_label_set_single_line_mode(GTK_LABEL(sub_lbl), TRUE);
        gtk_box_pack_start(GTK_BOX(vbox), sub_lbl, FALSE, FALSE, 0);
    }

    gtk_box_pack_start(GTK_BOX(hbox), vbox, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(slot->omni_list), row);
    gtk_widget_show_all(row);
    if (slot->omni_scroll)
        gtk_widget_show(slot->omni_scroll);
    if (is_first)
        gtk_list_box_select_row(GTK_LIST_BOX(slot->omni_list), GTK_LIST_BOX_ROW(row));
}

uint32_t
impl_surf_ui_omnibar_is_open(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    return (slot && slot->omni_open) ? 1u : 0u;
}
