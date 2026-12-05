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
 * hand it to the tray icon. The GUI holds its own reference to the menu:
 * the icon drops its reference to the old menu when it gets the new one. */
static void update_tray_menu(AppData *app) {
    GtkWidget *old = app->tray_menu;
    app->tray_menu = create_tray_menu(app);
    g_object_ref_sink(app->tray_menu);
    if (app->indicator) {
        /* the library checks the old middle-click item against the new menu */
        app_indicator_set_secondary_activate_target(app->indicator, NULL);
        app_indicator_set_menu(app->indicator, GTK_MENU(app->tray_menu));
        GtkWidget *show = g_object_get_data(G_OBJECT(app->tray_menu), "show_item");
        if (show) app_indicator_set_secondary_activate_target(app->indicator, show);
    }
    if (old) g_idle_add(destroy_old_tray_menu, old);
}

/* Create the tray icon (1.52.0): a StatusNotifierItem through
 * libayatana-appindicator3, which the panels of KDE, Cinnamon, Xfce, MATE,
 * Budgie and GNOME (with the AppIndicator extension) show on X11 and on
 * Wayland. Without a StatusNotifierItem host on X11 the library falls back
 * to the classic X11 tray icon by itself. A StatusNotifierItem gets no
 * left-click event of its own: a left click opens the menu (Show Application
 * first), a middle click shows the window. */
static void create_system_tray(AppData *app) {
    const char *icon = "dudes-control-center";
    gchar *theme_path = NULL;

    /* Installed: the hicolor icon. From the source tree: resources/icons
     * next to the executable. */
    if (!gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), icon)) {
        gchar *exe = g_file_read_link("/proc/self/exe", NULL);
        if (exe) {
            gchar *dir = g_path_get_dirname(exe);
            theme_path = g_build_filename(dir, "resources", "icons", NULL);
            g_free(dir);
            g_free(exe);
        }
        icon = "dudes-control-center_128";
        g_print("[GUI] Tray icon not installed, using %s from %s\n", icon, theme_path ? theme_path : "?");
    }

    app->indicator = app_indicator_new("dudes-control-center", icon, APP_INDICATOR_CATEGORY_HARDWARE);
    if (!app->indicator) {
        g_printerr("[GUI] Failed to create the tray icon\n");
        g_free(theme_path);
        return;
    }
    if (theme_path) app_indicator_set_icon_theme_path(app->indicator, theme_path);
    g_free(theme_path);
    app_indicator_set_icon_full(app->indicator, icon, "Dudes Control Center");
    app_indicator_set_title(app->indicator, "Dudes Control Center");
    app_indicator_set_status(app->indicator, APP_INDICATOR_STATUS_ACTIVE);

    /* Context menu (also hands it to the icon) */
    update_tray_menu(app);
    g_print("[GUI] Tray icon created (StatusNotifierItem, X11 tray as fallback)\n");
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
    g_object_set_data(G_OBJECT(menu), "show_item", show_item);   /* middle click (1.52.0) */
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

    gtk_window_present(GTK_WINDOW(app->window));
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
