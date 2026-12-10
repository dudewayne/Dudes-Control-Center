// SPDX-License-Identifier: GPL-2.0-only
/*
 * gui-tray.c
 * Tray icon and its menu.
 * Part of dcc-gui.c, which #includes it: one translation unit, so the
 * static functions and AppData stay shared (split up in 1.48.1).
 */


/* Destroy a replaced tray menu once the current event is over: the rebuild
 * can run from one of its own items (Exit -> leaving the keyboard tab). */
static gboolean destroy_old_tray_menu(gpointer data) {
    GtkWidget *old = data;
    gtk_widget_destroy(old);
    g_object_unref(old);
    return G_SOURCE_REMOVE;
}

/* Update tray menu - build a new one with the current profile states and
 * export it for the panel. The GUI holds its own reference to the menu; the
 * old one is destroyed after the current event. */
static void update_tray_menu(AppData *app) {
    GtkWidget *old = app->tray_menu;
    app->tray_menu = create_tray_menu(app);
    g_object_ref_sink(app->tray_menu);
    if (app->sni_menu) {
        DbusmenuMenuitem *root = dbusmenu_gtk_parse_menu_structure(app->tray_menu);
        dbusmenu_server_set_root(app->sni_menu, root);
        if (root) g_object_unref(root);
    }
    if (old) g_idle_add(destroy_old_tray_menu, old);
}

/* Left click: show or hide the window (as before 1.52.0); a window that is
 * open behind other windows comes to the front (1.52.2) */
static void tray_toggle_window(AppData *app) {
    if (!app->window || !GTK_IS_WIDGET(app->window)) return;
    if (gtk_widget_get_visible(app->window) && !gtk_window_is_active(GTK_WINDOW(app->window))) {
        g_print("[GUI] Tray icon clicked: window behind others, raising it\n");
        window_present_now(app);
    } else if (gtk_widget_get_visible(app->window)) {
        gtk_window_get_position(GTK_WINDOW(app->window), &app->window_x, &app->window_y);
        app->window_width = gtk_widget_get_allocated_width(app->window);
        app->window_height = gtk_widget_get_allocated_height(app->window);
        save_window_position(app);
        g_print("[GUI] Tray icon clicked: hiding window\n");
        gtk_widget_hide(app->window);
    } else {
        g_print("[GUI] Tray icon clicked: showing window\n");
        on_tray_show_app(NULL, app);
    }
}

/* Right click where the panel does not show the exported menu itself */
static void tray_popup_menu(AppData *app) {
    if (!app->tray_menu || !GTK_IS_MENU(app->tray_menu)) return;
    gtk_widget_show_all(app->tray_menu);
    gtk_menu_popup_at_pointer(GTK_MENU(app->tray_menu), NULL);
}

/* --- StatusNotifierItem (1.52.2) ---
 * The KDE/freedesktop tray protocol, shown by the panels of KDE, Cinnamon,
 * Xfce, MATE, Budgie and GNOME (AppIndicator extension), on X11 and on
 * Wayland. ItemIsMenu is false, so a left click calls Activate (show/hide
 * the window) and a right click opens the menu, which libdbusmenu-gtk3
 * exports from the GtkMenu. libayatana-appindicator (1.52.0/1.52.1) has no
 * Activate: there a left click opened the menu. */
#define SNI_PATH      "/StatusNotifierItem"
#define SNI_MENU_PATH "/MenuBar"
#define SNI_WATCHER   "org.kde.StatusNotifierWatcher"

static const char sni_introspection[] =
    "<node><interface name='org.kde.StatusNotifierItem'>"
    "<property name='Category' type='s' access='read'/>"
    "<property name='Id' type='s' access='read'/>"
    "<property name='Title' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/>"
    "<property name='WindowId' type='i' access='read'/>"
    "<property name='IconName' type='s' access='read'/>"
    "<property name='IconThemePath' type='s' access='read'/>"
    "<property name='OverlayIconName' type='s' access='read'/>"
    "<property name='AttentionIconName' type='s' access='read'/>"
    "<property name='ToolTip' type='(sa(iiay)ss)' access='read'/>"
    "<property name='ItemIsMenu' type='b' access='read'/>"
    "<property name='Menu' type='o' access='read'/>"
    "<method name='ContextMenu'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "<method name='Activate'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "<method name='SecondaryActivate'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "<method name='ProvideXdgActivationToken'><arg name='token' type='s' direction='in'/></method>"
    "<method name='Scroll'><arg name='delta' type='i' direction='in'/><arg name='orientation' type='s' direction='in'/></method>"
    "<signal name='NewTitle'/><signal name='NewIcon'/><signal name='NewAttentionIcon'/>"
    "<signal name='NewOverlayIcon'/><signal name='NewToolTip'/>"
    "<signal name='NewStatus'><arg name='status' type='s'/></signal>"
    "</interface></node>";

static gboolean sni_activate_idle(gpointer data) { tray_toggle_window(data); return G_SOURCE_REMOVE; }
static gboolean sni_show_idle(gpointer data) { on_tray_show_app(NULL, data); return G_SOURCE_REMOVE; }
static gboolean sni_menu_idle(gpointer data) { tray_popup_menu(data); return G_SOURCE_REMOVE; }

static void sni_method(GDBusConnection *c, const gchar *sender, const gchar *path, const gchar *iface,
                       const gchar *method, GVariant *params, GDBusMethodInvocation *inv, gpointer data) {
    (void)c; (void)sender; (void)path; (void)iface;
    AppData *app = data;
    /* Wayland: the panel sends an activation token before Activate */
    if (!strcmp(method, "ProvideXdgActivationToken")) {
        g_free(app->sni_activation_token);
        g_variant_get(params, "(s)", &app->sni_activation_token);
    }
    /* answer first, act from the main loop: the panel waits for the reply */
    g_dbus_method_invocation_return_value(inv, NULL);
    if (!strcmp(method, "Activate")) g_idle_add(sni_activate_idle, app);
    else if (!strcmp(method, "SecondaryActivate")) g_idle_add(sni_show_idle, app);
    else if (!strcmp(method, "ContextMenu")) {
#ifdef GDK_WINDOWING_X11
        if (GDK_IS_X11_DISPLAY(gdk_display_get_default())) g_idle_add(sni_menu_idle, app);
#endif
    }
}

static GVariant *sni_property(GDBusConnection *c, const gchar *sender, const gchar *path, const gchar *iface,
                              const gchar *prop, GError **err, gpointer data) {
    (void)c; (void)sender; (void)path; (void)iface; (void)err;
    AppData *app = data;
    if (!strcmp(prop, "Category")) return g_variant_new_string("Hardware");
    if (!strcmp(prop, "Id")) return g_variant_new_string("dudes-control-center");
    if (!strcmp(prop, "Title")) return g_variant_new_string("Dudes Control Center");
    if (!strcmp(prop, "Status")) return g_variant_new_string("Active");
    if (!strcmp(prop, "WindowId")) return g_variant_new_int32(0);
    if (!strcmp(prop, "IconName")) return g_variant_new_string(app->sni_icon);
    if (!strcmp(prop, "IconThemePath")) return g_variant_new_string(app->sni_theme_path ? app->sni_theme_path : "");
    if (!strcmp(prop, "OverlayIconName") || !strcmp(prop, "AttentionIconName")) return g_variant_new_string("");
    if (!strcmp(prop, "ToolTip"))
        return g_variant_new("(s@a(iiay)ss)", app->sni_icon, g_variant_new_array(G_VARIANT_TYPE("(iiay)"), NULL, 0),
                             "Dudes Control Center", "");
    if (!strcmp(prop, "ItemIsMenu")) return g_variant_new_boolean(FALSE);
    if (!strcmp(prop, "Menu")) return g_variant_new_object_path(SNI_MENU_PATH);
    return NULL;
}

static const GDBusInterfaceVTable sni_vtable = { sni_method, sni_property, NULL, { 0 } };

/* X11 fallback icon shown only while no watcher takes the item; created
 * visible when first needed (creating it hidden and showing it later makes
 * GTK log a critical warning about frozen window updates) */
static void tray_fallback_create(AppData *app);
static void tray_fallback_show(AppData *app, gboolean show) {
    if (!app->status_icon) {
        if (show) tray_fallback_create(app);
        return;
    }
    gtk_status_icon_set_visible(app->status_icon, show);
}

static void sni_register_done(GObject *src, GAsyncResult *res, gpointer data) {
    AppData *app = data;
    GError *e = NULL;
    GVariant *r = g_dbus_connection_call_finish(G_DBUS_CONNECTION(src), res, &e);
    if (r) {
        g_variant_unref(r);
        app->sni_registered = 1;
        tray_fallback_show(app, FALSE);
        gui_event("[GUI] Tray icon registered with the StatusNotifierWatcher\n");
    } else {
        gui_event("[GUI] Tray icon: StatusNotifierWatcher refused the registration: %s\n", e ? e->message : "?");
        g_clear_error(&e);
        tray_fallback_show(app, TRUE);
    }
    tray_mode_detect(app);
}

static void sni_watcher_appeared(GDBusConnection *c, const gchar *name, const gchar *owner, gpointer data) {
    (void)name; (void)owner;
    AppData *app = data;
    if (!app->sni_object_id) return;   /* own name not there yet: registers once it is */
    g_dbus_connection_call(c, SNI_WATCHER, "/StatusNotifierWatcher", SNI_WATCHER, "RegisterStatusNotifierItem",
                           g_variant_new("(s)", g_dbus_connection_get_unique_name(c)), NULL,
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, NULL, sni_register_done, app);
}

static void sni_watcher_vanished(GDBusConnection *c, const gchar *name, gpointer data) {
    (void)c; (void)name;
    AppData *app = data;
    if (app->sni_registered) gui_event("[GUI] StatusNotifierWatcher gone\n");
    app->sni_registered = 0;
    tray_fallback_show(app, TRUE);
    tray_mode_detect(app);
}

static void sni_bus_acquired(GDBusConnection *c, const gchar *name, gpointer data) {
    (void)name;
    AppData *app = data;
    GError *e = NULL;
    GDBusNodeInfo *node = g_dbus_node_info_new_for_xml(sni_introspection, &e);
    if (!node) {
        g_printerr("[GUI] Tray icon: %s\n", e ? e->message : "bad introspection data");
        g_clear_error(&e);
        return;
    }
    app->sni_bus = g_object_ref(c);
    app->sni_object_id = g_dbus_connection_register_object(c, SNI_PATH, node->interfaces[0], &sni_vtable, app, NULL, &e);
    g_dbus_node_info_unref(node);
    if (!app->sni_object_id) {
        g_printerr("[GUI] Tray icon: cannot export %s: %s\n", SNI_PATH, e ? e->message : "?");
        g_clear_error(&e);
        return;
    }
    app->sni_menu = dbusmenu_server_new(SNI_MENU_PATH);
    update_tray_menu(app);
    app->sni_watch_id = g_bus_watch_name_on_connection(c, SNI_WATCHER, G_BUS_NAME_WATCHER_FLAGS_NONE,
                                                       sni_watcher_appeared, sni_watcher_vanished, app, NULL);
}

/* --- X11 fallback: the classic tray icon (GtkStatusIcon) --- */
static void on_status_icon_activate(GtkStatusIcon *icon, gpointer data) { (void)icon; tray_toggle_window(data); }
static void on_status_icon_menu(GtkStatusIcon *icon, guint button, guint time, gpointer data) {
    (void)icon; (void)button; (void)time; tray_popup_menu(data);
}

static void tray_fallback_create(AppData *app) {
#ifdef GDK_WINDOWING_X11
    if (!GDK_IS_X11_DISPLAY(gdk_display_get_default())) return;   /* no X11 tray on Wayland */
    gui_event("[GUI] Tray icon: no StatusNotifierWatcher, using the X11 tray icon\n");
    if (app->sni_theme_path) {
        gchar *f = g_strdup_printf("%s/%s.png", app->sni_theme_path, app->sni_icon);
        app->status_icon = gtk_status_icon_new_from_file(f);
        g_free(f);
    } else {
        app->status_icon = gtk_status_icon_new_from_icon_name(app->sni_icon);
    }
    gtk_status_icon_set_title(app->status_icon, "Dudes Control Center");
    gtk_status_icon_set_tooltip_text(app->status_icon, "Dudes Control Center");
    g_signal_connect(app->status_icon, "activate", G_CALLBACK(on_status_icon_activate), app);
    g_signal_connect(app->status_icon, "popup-menu", G_CALLBACK(on_status_icon_menu), app);
#else
    (void)app;
#endif
}

/* Create the tray icon: StatusNotifierItem, with the X11 tray as fallback */
static void create_system_tray(AppData *app) {
    /* Installed: the hicolor icon. From the source tree: resources/icons
     * next to the executable. */
    app->sni_icon = g_strdup("dudes-control-center");
    if (!gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), app->sni_icon)) {
        gchar *exe = g_file_read_link("/proc/self/exe", NULL);
        if (exe) {
            gchar *dir = g_path_get_dirname(exe);
            app->sni_theme_path = g_build_filename(dir, "resources", "icons", NULL);
            g_free(dir);
            g_free(exe);
        }
        g_free(app->sni_icon);
        app->sni_icon = g_strdup("dudes-control-center_128");
        g_print("[GUI] Tray icon not installed, using %s from %s\n", app->sni_icon,
                app->sni_theme_path ? app->sni_theme_path : "?");
    }

    if (!app->tray_menu) update_tray_menu(app);   /* exported once the bus is there */

    /* The well-known name the spec asks for: org.kde.StatusNotifierItem-PID-ID */
    gchar *name = g_strdup_printf("org.kde.StatusNotifierItem-%d-1", (int)getpid());
    app->sni_owner_id = g_bus_own_name(G_BUS_TYPE_SESSION, name, G_BUS_NAME_OWNER_FLAGS_NONE,
                                       sni_bus_acquired, NULL, NULL, app, NULL);
    g_free(name);
    g_print("[GUI] Tray icon created (StatusNotifierItem, X11 tray as fallback)\n");
    tray_mode_detect(app);   /* log it, and the hint in Settings (1.52.0) */
}

/* --- Is there a tray to show the icon? (1.52.0) ---
 * With a StatusNotifierWatcher on the session bus the icon goes there, and
 * shows if a host (the panel) is registered. Without a watcher the GUI
 * uses the classic X11 tray, which needs an X11 display with a tray
 * (owner of _NET_SYSTEM_TRAY_S<screen>). Wayland without a host, or plain
 * GNOME without the AppIndicator extension: no tray. */
static int tray_mode_from(int watcher, int sni_host, int x11, int xembed_tray) {
    if (watcher) return sni_host ? TRAY_SNI : TRAY_NONE;
    return (x11 && xembed_tray) ? TRAY_XEMBED : TRAY_NONE;
}

static const char *tray_mode_name(int mode) {
    return mode == TRAY_SNI ? "StatusNotifierItem host" : mode == TRAY_XEMBED ? "X11 tray" : "none";
}

/* StatusNotifierWatcher: 0 none, 1 there without a host, 2 there with one */
static int tray_watcher_state(void) {
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (!bus) return 0;
    GVariant *r = g_dbus_connection_call_sync(bus, "org.kde.StatusNotifierWatcher", "/StatusNotifierWatcher",
        "org.freedesktop.DBus.Properties", "Get",
        g_variant_new("(ss)", "org.kde.StatusNotifierWatcher", "IsStatusNotifierHostRegistered"),
        G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 500, NULL, NULL);
    g_object_unref(bus);
    if (!r) return 0;
    GVariant *v = NULL;
    g_variant_get(r, "(v)", &v);
    int host = v && g_variant_is_of_type(v, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean(v);
    if (v) g_variant_unref(v);
    g_variant_unref(r);
    return host ? 2 : 1;
}

/* X11 display (1) with a classic tray (2) */
static void tray_x11_state(int *x11, int *xembed) {
    *x11 = *xembed = 0;
#ifdef GDK_WINDOWING_X11
    GdkDisplay *d = gdk_display_get_default();
    if (d && GDK_IS_X11_DISPLAY(d)) {
        *x11 = 1;
        Display *xd = GDK_DISPLAY_XDISPLAY(d);
        char name[32];
        snprintf(name, sizeof name, "_NET_SYSTEM_TRAY_S%d", DefaultScreen(xd));
        *xembed = XGetSelectionOwner(xd, XInternAtom(xd, name, False)) != None;
    }
#endif
}

/* Check now; logs changes and shows or hides the hint in Settings */
static int tray_mode_detect(AppData *app) {
    int w = tray_watcher_state(), x11, xembed;
    tray_x11_state(&x11, &xembed);
    int mode = tray_mode_from(w > 0, w == 2, x11, xembed);
    if (mode != app->tray_mode) {
        gui_event("[GUI] System tray: %s (StatusNotifierWatcher %s, %s display%s)\n", tray_mode_name(mode),
                  w == 2 ? "with host" : w == 1 ? "without host" : "absent",
                  x11 ? "X11" : "non-X11", x11 ? (xembed ? ", X11 tray present" : ", no X11 tray") : "");
        app->tray_mode = mode;
    }
    if (app->settings_no_tray_label) gtk_widget_set_visible(app->settings_no_tray_label, mode == TRAY_NONE);
    return mode;
}

/* Start minimized: the panel may still be starting at login, so wait up to
 * TRAY_WAIT_TICKS x 500 ms for a tray before opening the window. */
#define TRAY_WAIT_TICKS 20
static gboolean tray_wait_tick(gpointer data) {
    AppData *app = data;
    if (tray_mode_detect(app) != TRAY_NONE) {
        gui_event("[GUI] System tray appeared: staying minimized\n");
        app->tray_wait_id = 0;
        return G_SOURCE_REMOVE;
    }
    if (--app->tray_wait_left > 0) return G_SOURCE_CONTINUE;
    gui_event("[GUI] No system tray after %d s: opening the window\n", TRAY_WAIT_TICKS / 2);
    app->tray_wait_id = 0;
    if (!gtk_widget_get_visible(app->window)) on_tray_show_app(NULL, app);
    return G_SOURCE_REMOVE;
}

static void tray_start_minimized(AppData *app) {
    if (tray_mode_detect(app) != TRAY_NONE) {
        gui_event("[GUI] Starting minimized to system tray\n");
        return;
    }
    gui_event("[GUI] Starting minimized, waiting for a system tray\n");
    app->tray_wait_left = TRAY_WAIT_TICKS;
    app->tray_wait_id = g_timeout_add(500, tray_wait_tick, app);
}

/* Create the tray context menu */
static GtkWidget* create_tray_menu(AppData *app) {
    g_print("[GUI] Creating tray menu with %d profiles\n", app->num_profiles);

    /* Set flag to prevent callback recursion during menu creation */
    app->updating_tray_menu = 1;

    GtkWidget *menu = gtk_menu_new();

    /* Show/Hide application */
    GtkWidget *show_item = gtk_menu_item_new_with_label(_("Show Application"));
    g_signal_connect(show_item, "activate", G_CALLBACK(on_tray_show_app), app);
    gtk_container_add(GTK_CONTAINER(menu), show_item);
    gtk_widget_show(show_item);

    /* Separator */
    GtkWidget *separator1 = gtk_separator_menu_item_new();
    gtk_container_add(GTK_CONTAINER(menu), separator1);
    gtk_widget_show(separator1);

    /* CPU Profiles submenu (alphabetical: C before F) */
    if (app->cpu_connected) {
        GtkWidget *cpu_profiles_menuitem = gtk_menu_item_new_with_label(_("CPU Profiles"));
        GtkWidget *cpu_profiles_submenu = gtk_menu_new();
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(cpu_profiles_menuitem), cpu_profiles_submenu);
        gtk_container_add(GTK_CONTAINER(menu), cpu_profiles_menuitem);
        gtk_widget_show(cpu_profiles_menuitem);

        /* Get number of CPU profiles from the store */
        int cpu_profile_count = gtk_tree_model_iter_n_children(GTK_TREE_MODEL(app->cpu_custom_profile_store), NULL);

        GtkWidget *first_cpu_profile_radio = NULL;
        GtkTreeIter cpu_iter;
        gboolean has_iter = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(app->cpu_custom_profile_store), &cpu_iter);
        int i = 0;
        while (has_iter && i < cpu_profile_count) {
            char *raw_name = NULL;
            gtk_tree_model_get(GTK_TREE_MODEL(app->cpu_custom_profile_store), &cpu_iter, 0, &raw_name, -1);

            char label[256];
            if (raw_name) {
                const char *clean_name = cpu_profile_name_from_display(raw_name);
                if (i == app->cpu_active_custom_profile_idx) {
                    snprintf(label, sizeof(label), _("%s (Active)"), clean_name);
                } else {
                    snprintf(label, sizeof(label), "%s", clean_name);
                }
                g_free(raw_name);
            } else {
                snprintf(label, sizeof(label), _("Profile %d"), i);
            }

            g_print("[GUI] Adding CPU profile item: %s\n", label);

            GtkWidget *cpu_profile_item;
            if (first_cpu_profile_radio == NULL) {
                cpu_profile_item = gtk_radio_menu_item_new_with_label(NULL, label);
                first_cpu_profile_radio = cpu_profile_item;
            } else {
                cpu_profile_item = gtk_radio_menu_item_new_with_label_from_widget(GTK_RADIO_MENU_ITEM(first_cpu_profile_radio), label);
            }

            /* Store profile index in widget data */
            int *idx_ptr = g_malloc(sizeof(int));
            *idx_ptr = i;
            g_object_set_data(G_OBJECT(cpu_profile_item), "cpu_profile_idx", idx_ptr);

            if (i == app->cpu_active_custom_profile_idx) {
                gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(cpu_profile_item), TRUE);
            }
            g_signal_connect(cpu_profile_item, "activate", G_CALLBACK(on_tray_select_cpu_profile), app);
            gtk_container_add(GTK_CONTAINER(cpu_profiles_submenu), cpu_profile_item);
            gtk_widget_show(cpu_profile_item);

            /* Advance to next row */
            has_iter = gtk_tree_model_iter_next(GTK_TREE_MODEL(app->cpu_custom_profile_store), &cpu_iter);
            i++;
        }
    }

    /* Fan Profiles submenu */
    if (!dcc_component_disabled(COMP_FAN)) {
        GtkWidget *profiles_menuitem = gtk_menu_item_new_with_label(_("Fan Profiles"));
        GtkWidget *profiles_submenu = gtk_menu_new();
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(profiles_menuitem), profiles_submenu);
        gtk_container_add(GTK_CONTAINER(menu), profiles_menuitem);
        gtk_widget_show(profiles_menuitem);

        GtkWidget *first_profile_radio = NULL;
        for (int i = 0; i < app->num_profiles; i++) {
            char label[128];
            if (i == app->active_profile_idx) {
                snprintf(label, sizeof(label), _("%s (Active)"), app->profile_names[i]);
            } else {
                snprintf(label, sizeof(label), "%s", app->profile_names[i]);
            }

            g_print("[GUI] Adding profile item: %s\n", label);

            GtkWidget *profile_item;
            if (first_profile_radio == NULL) {
                profile_item = gtk_radio_menu_item_new_with_label(NULL, label);
                first_profile_radio = profile_item;
            } else {
                profile_item = gtk_radio_menu_item_new_with_label_from_widget(GTK_RADIO_MENU_ITEM(first_profile_radio), label);
            }

            int *idx_ptr = g_malloc(sizeof(int));
            *idx_ptr = i;
            g_object_set_data(G_OBJECT(profile_item), "profile_idx", idx_ptr);

            if (i == app->active_profile_idx) {
                gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(profile_item), TRUE);
            }
            g_signal_connect(profile_item, "activate", G_CALLBACK(on_tray_select_profile), app);
            gtk_container_add(GTK_CONTAINER(profiles_submenu), profile_item);
            gtk_widget_show(profile_item);
        }
    }

    /* Keyboard Profiles submenu (1.26.0; alphabetical: after Fan). Asks the
     * daemon only over an existing connection: a reconnect from here would
     * rebuild this menu while it is being built. */
    if (app->kbd_connected && app->kbd_socket_fd >= 0 && app->kbd_kind != KBD_UI_WHITE && app->kbd_kind != KBD_UI_NONE) {
        const char *r = send_keyboard_command_once(app, "LIST_PROFILES");
        if (r && strncmp(r, "PROFILES_START", 14) == 0) {
            GtkWidget *kbd_item = gtk_menu_item_new_with_label(_("Keyboard Profiles"));
            GtkWidget *kbd_submenu = gtk_menu_new();
            gtk_menu_item_set_submenu(GTK_MENU_ITEM(kbd_item), kbd_submenu);
            gtk_container_add(GTK_CONTAINER(menu), kbd_item);
            gtk_widget_show(kbd_item);
            GtkWidget *first_radio = NULL;
            gchar **lines = g_strsplit(r, "\n", -1);
            for (int i = 0; lines[i]; i++) {
                int idx = -1;
                if (sscanf(lines[i], "PROFILE %d [", &idx) != 1) continue;
                const char *marker = strchr(lines[i], '[');
                const char *name = strstr(lines[i], "] ");
                if (!marker || !name || !name[2]) continue;
                int active = marker[1] == '*';
                gchar *clean = g_strchomp(g_strdup(name + 2));
                gchar *label = active ? g_strdup_printf(_("%s (Active)"), clean) : g_strdup(clean);
                GtkWidget *it = first_radio
                    ? gtk_radio_menu_item_new_with_label_from_widget(GTK_RADIO_MENU_ITEM(first_radio), label)
                    : gtk_radio_menu_item_new_with_label(NULL, label);
                if (!first_radio) first_radio = it;
                g_object_set_data_full(G_OBJECT(it), "kbd_profile_name", clean, g_free);
                if (active) gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(it), TRUE);
                g_signal_connect(it, "activate", G_CALLBACK(on_tray_select_kbd_profile), app);
                gtk_container_add(GTK_CONTAINER(kbd_submenu), it);
                gtk_widget_show(it);
                g_free(label);
            }
            g_strfreev(lines);
        }
    }

    /* Separator */
    GtkWidget *separator2 = gtk_separator_menu_item_new();
    gtk_container_add(GTK_CONTAINER(menu), separator2);
    gtk_widget_show(separator2);

    /* Version label (greyed out) - wrapped in menu item */
    {
        char version_label[256];
        snprintf(version_label, sizeof(version_label), _("Version %s"), APP_VERSION);
        GtkWidget *version_menuitem = gtk_menu_item_new_with_label(version_label);
        gtk_widget_set_sensitive(version_menuitem, FALSE); /* Greyed out effect */
        gtk_container_add(GTK_CONTAINER(menu), version_menuitem);
        gtk_widget_show(version_menuitem);
    }

    /* Separator after version */
    GtkWidget *separator3 = gtk_separator_menu_item_new();
    gtk_container_add(GTK_CONTAINER(menu), separator3);
    gtk_widget_show(separator3);

    /* Exit */
    GtkWidget *exit_item = gtk_menu_item_new_with_label(_("Exit"));
    g_signal_connect(exit_item, "activate", G_CALLBACK(on_tray_exit), app);
    gtk_container_add(GTK_CONTAINER(menu), exit_item);
    gtk_widget_show(exit_item);

    /* Unset flag after menu creation */
    app->updating_tray_menu = 0;

    return menu;
}

/* Bring the window to the front (1.52.2). A click on the tray icon reaches
 * the GUI over D-Bus, without an input event of its own, and window managers
 * keep a window behind the one the user worked in last unless it comes with
 * a newer time: on X11 the X server's current time; on Wayland the activation
 * token the panel sent with the click (ProvideXdgActivationToken). */
static void window_present_now(AppData *app) {
    guint32 t = GDK_CURRENT_TIME;
    if (app->sni_activation_token) {
        gtk_window_set_startup_id(GTK_WINDOW(app->window), app->sni_activation_token);
        g_clear_pointer(&app->sni_activation_token, g_free);
    }
#ifdef GDK_WINDOWING_X11
    GdkWindow *w = gtk_widget_get_window(app->window);
    if (w && GDK_IS_X11_WINDOW(w)) t = gdk_x11_get_server_time(w);
#endif
    gtk_window_present_with_time(GTK_WINDOW(app->window), t);
}

/* Show application from tray menu */
static void on_tray_show_app(GtkMenuItem *menuitem, gpointer user_data) {
    (void)menuitem;
    AppData *app = (AppData *)user_data;

    if (!gtk_widget_get_visible(app->window)) {
        gtk_widget_show_all(app->window);
        /* Reapply saved window position after showing — WM ignores positions on hidden windows */
        gtk_window_move(GTK_WINDOW(app->window), app->window_x, app->window_y);
        gtk_widget_queue_draw(app->window);

        /* Fetch current status from daemon to sync manual mode state before showing window */
        const char *response = send_command(app, "STATUS");
        if (response != NULL) {
            parse_status(app, response);  /* Parse STATUS to update app->in_manual_mode flag */

            /* If we're on the Fan Profiles tab, defer refresh until widgets are realized.
             * gtk_widget_show_all() triggers realization asynchronously. */
            gint current_page = gtk_notebook_get_current_page(GTK_NOTEBOOK(app->notebook));
            if (current_page == PAGE_FAN) {
                g_idle_add(refresh_profile_tab_idle, app);
            }
        }
    }

    window_present_now(app);
}

/* Exit application from tray menu */
static void on_tray_exit(GtkMenuItem *menuitem, gpointer user_data) {
    (void)menuitem;
    AppData *app = (AppData *)user_data;

    /* Unsaved fan curve or CPU profile changes: ask before quitting */
    if (app->curve_points_modified) {
        int r = check_unsaved_changes(app);
        if (r < 0) return;
        if (r == 1) on_apply_clicked(NULL, app);
        app->curve_points_modified = 0;
    }
    if (cpu_check_unsaved_changes(app) < 0) return;
    if (kbd_leave_tab(app) < 0) return;

    /* Save window position before exiting if window is visible */
    if (gtk_widget_get_visible(app->window)) {
        gtk_window_get_position(GTK_WINDOW(app->window), &app->window_x, &app->window_y);
        app->window_width = gtk_widget_get_allocated_width(app->window);
        app->window_height = gtk_widget_get_allocated_height(app->window);
        save_window_position(app);
    }

    gtk_main_quit();
}

/* Select profile from tray context menu */
static void on_tray_select_profile(GtkRadioMenuItem *radiomenuitem, gpointer user_data) {
    AppData *app = (AppData *)user_data;

    /* Prevent callback during menu creation/update to avoid infinite loop */
    if (app->updating_tray_menu) {
        return;
    }

    /* Get the profile index stored in widget data */
    gpointer idx_ptr = g_object_get_data(G_OBJECT(radiomenuitem), "profile_idx");
    if (!idx_ptr) {
        g_printerr("[GUI] No profile index found in menu item\n");
        return;
    }

    int selected_idx = *(int*)idx_ptr;
    gui_event("[GUI] Tray profile selected: index %d (%s)\n", selected_idx, app->profile_names[selected_idx]);

    if (selected_idx >= 0 && selected_idx < app->num_profiles && selected_idx != app->active_profile_idx) {
        g_print("[GUI] Activating profile %d: %s\n", selected_idx, app->profile_names[selected_idx]);
        char cmd[64];
        snprintf(cmd, sizeof(cmd), "SET_ACTIVE_PROFILE %d", selected_idx);
        const char *response = send_command(app, cmd);
        if (response && strstr(response, "OK")) {
            gui_event("[GUI] Profile activated successfully\n");
            show_status_take(app, g_strdup_printf(_("Profile '%s' activated"), app->profile_names[selected_idx]));   /* frees it (1.50.2: leaked) */

            /* Update active profile index */
            app->active_profile_idx = selected_idx;
            app->pending_active_profile_idx = selected_idx;

            /* Refresh the dropdown so "(Active)" moves */
            refresh_profile_list(app);

            /* Update tray menu to reflect new active profile */
            update_tray_menu(app);
        } else {
            show_status(app, _("Failed to activate profile"));
        }
    }
}

/* Callback: select a keyboard profile from the system tray menu (1.26.0) */
static void on_tray_select_kbd_profile(GtkMenuItem *item, gpointer user_data) {
    AppData *app = (AppData *)user_data;
    if (app->updating_tray_menu) return;
    if (!gtk_check_menu_item_get_active(GTK_CHECK_MENU_ITEM(item))) return;   /* the one switched off */
    const char *name = g_object_get_data(G_OBJECT(item), "kbd_profile_name");
    if (!name) return;
    char pname[256];
    snprintf(pname, sizeof pname, "%s", name);

    /* While the Keyboard tab edits a profile: its unsaved changes first */
    int on_kbd_tab = gtk_notebook_get_current_page(GTK_NOTEBOOK(app->notebook)) == PAGE_KEYBOARD;
    if (on_kbd_tab && kbd_check_unsaved_changes(app) < 0) {
        update_tray_menu(app);              /* radio back to the active profile */
        return;
    }
    char cmd[512];
    snprintf(cmd, sizeof cmd, "LOAD_PROFILE::%s", pname);
    const char *r = send_keyboard_command(app, cmd);
    int ok = r && strncmp(r, "OK", 2) == 0;
    gui_event("[GUI] Tray keyboard profile '%s': %s\n", pname, r ? r : "NULL");
    if (on_kbd_tab) {
        load_keyboard_profiles_select(app, pname);
        if (ok && kbd_load_edit_profile(app, pname) == 0) kbd_edit_changed(app, 0, 0);
    }
    kbd_sync_power_switch(app);
    show_status(app, ok ? _("Keyboard profile activated") : _("Failed to activate keyboard profile"));
    update_tray_menu(app);
}

/* Callback: select a CPU profile from the system tray menu */
static void on_tray_select_cpu_profile(GtkRadioMenuItem *radiomenuitem, gpointer user_data) {
    AppData *app = (AppData *)user_data;

    /* Prevent callback during menu creation/update to avoid infinite loop */
    if (app->updating_tray_menu) {
        return;
    }

    /* Get the profile index stored in widget data */
    gpointer idx_ptr = g_object_get_data(G_OBJECT(radiomenuitem), "cpu_profile_idx");
    if (!idx_ptr) {
        g_printerr("[GUI] No CPU profile index found in menu item\n");
        return;
    }

    int selected_idx = *(int*)idx_ptr;

    /* Get the profile name from the store */
    char *profile_name = NULL;
    GtkTreeIter iter;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(app->cpu_custom_profile_store), &iter)) {
        if (selected_idx == 0) {
            gtk_tree_model_get(GTK_TREE_MODEL(app->cpu_custom_profile_store), &iter, 0, &profile_name, -1);
        } else {
            for (int k = 1; k < selected_idx; k++) {
                if (!gtk_tree_model_iter_next(GTK_TREE_MODEL(app->cpu_custom_profile_store), &iter))
                    break;
            }
            gtk_tree_model_get(GTK_TREE_MODEL(app->cpu_custom_profile_store), &iter, 0, &profile_name, -1);
        }
    }

    gui_event("[GUI] Tray CPU profile selected: index %d (%s)\n", selected_idx, profile_name ? profile_name : "(null)");

    if (selected_idx >= 0 && selected_idx != app->cpu_active_custom_profile_idx) {
        g_print("[GUI] Activating CPU profile %d\n", selected_idx);
        char cmd[256];
        snprintf(cmd, sizeof(cmd), "APPLY_CUSTOM_PROFILE|%d", selected_idx);
        const char *response = send_cpu_command(app, cmd);
        if (response && strncmp(response, "OK", 2) == 0) {
            gui_event("[GUI] CPU profile activated successfully\n");
            show_status_take(app, g_strdup_printf(_("CPU profile '%s' activated"), profile_name ? profile_name : _("Unknown")));   /* frees it (1.50.2: leaked) */

            /* Update active index */
            app->cpu_active_custom_profile_idx = selected_idx;

            /* Reload profile list to update markers */
            load_cpu_custom_profiles(app);

            /* Persist the active_profile_index */
            gui_save_profiles_to_disk(app);

            /* Update tray menu to reflect new active profile */
            update_tray_menu(app);
        } else {
            show_status(app, _("Failed to activate CPU profile"));
        }
    }

    if (profile_name) g_free(profile_name);
}
