#include <gtk/gtk.h>
#include <gio/gio.h>

typedef struct {
    GtkWindow *window;
    GtkDropDown *format_dropdown;
    GtkTextView *log_view;
    GtkTextBuffer *log_buffer;
    gboolean is_running;
} AppState;

static const char *FORMATS[] = {".tar.zst", ".tar.gz", ".zip", ".7z", ".tar.xz", NULL};

static void append_log(AppState *state, const char *text) {
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(state->log_buffer, &end);
    gtk_text_buffer_insert(state->log_buffer, &end, text, -1);
    gtk_text_buffer_insert(state->log_buffer, &end, "\n", -1);
}

static void on_read_line(GObject *source, GAsyncResult *res, gpointer user_data) {
    GDataInputStream *stream = G_DATA_INPUT_STREAM(source);
    AppState *state = (AppState *)user_data;
    gsize length = 0;
    GError *error = NULL;

    char *line = g_data_input_stream_read_line_finish_utf8(stream, res, &length, &error);
    if (line) {
        append_log(state, line);
        g_free(line);
        g_data_input_stream_read_line_async(stream, G_PRIORITY_DEFAULT, NULL, on_read_line, state);
    } else {
        if (error) {
            g_error_free(error);
        }
        g_object_unref(stream);
    }
}

static void on_process_exit(GObject *source, GAsyncResult *res, gpointer user_data) {
    GSubprocess *proc = G_SUBPROCESS(source);
    AppState *state = (AppState *)user_data;
    GError *error = NULL;

    if (g_subprocess_wait_finish(proc, res, &error)) {
        int status = g_subprocess_get_exit_status(proc);
        if (status == 0) {
            append_log(state, "\n[Done]");
        } else {
            char *msg = g_strdup_printf("\n[Failed with exit code %d]", status);
            append_log(state, msg);
            g_free(msg);
        }
    } else {
        append_log(state, error ? error->message : "\n[Execution error]");
        if (error) g_error_free(error);
    }

    state->is_running = FALSE;
    g_object_unref(proc);
}

static void run_ouch(AppState *state, const char * const *argv) {
    if (state->is_running) {
        append_log(state, "A task is already running...");
        return;
    }

    gtk_text_buffer_set_text(state->log_buffer, "", -1);
    char *cmd_str = g_strjoinv(" ", (char **)argv);
    char *header = g_strdup_printf("$ %s\n", cmd_str);
    append_log(state, header);
    g_free(cmd_str);
    g_free(header);

    GError *error = NULL;
    GSubprocess *proc = g_subprocess_newv(
        argv,
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE,
        &error
    );

    if (!proc) {
        append_log(state, error ? error->message : "Failed to start ouch.");
        if (error) g_error_free(error);
        return;
    }

    state->is_running = TRUE;

    GInputStream *stdout_pipe = g_subprocess_get_stdout_pipe(proc);
    GDataInputStream *data_stream = g_data_input_stream_new(stdout_pipe);
    g_data_input_stream_read_line_async(data_stream, G_PRIORITY_DEFAULT, NULL, on_read_line, state);
    g_subprocess_wait_async(proc, NULL, on_process_exit, state);
}

// --- Decompress Flow ---
typedef struct {
    AppState *state;
    char *archive_path;
} DecompressContext;

static void on_extract_dir_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    DecompressContext *ctx = (DecompressContext *)user_data;
    GFile *folder = gtk_file_dialog_select_folder_finish(dialog, res, NULL);

    if (folder) {
        char *out_dir = g_file_get_path(folder);
        const char *argv[] = {"ouch", "decompress", ctx->archive_path, "--dir", out_dir, "--yes", NULL};
        run_ouch(ctx->state, argv);
        g_free(out_dir);
        g_object_unref(folder);
    }

    g_free(ctx->archive_path);
    g_free(ctx);
}

static void on_archive_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    AppState *state = (AppState *)user_data;
    GFile *file = gtk_file_dialog_open_finish(dialog, res, NULL);

    if (file) {
        DecompressContext *ctx = g_new0(DecompressContext, 1);
        ctx->state = state;
        ctx->archive_path = g_file_get_path(file);

        GtkFileDialog *dir_dialog = gtk_file_dialog_new();
        gtk_file_dialog_set_title(dir_dialog, "Extract To Folder");
        GFile *parent = g_file_get_parent(file);
        if (parent) {
            gtk_file_dialog_set_initial_folder(dir_dialog, parent);
            g_object_unref(parent);
        }

        gtk_file_dialog_select_folder(dir_dialog, state->window, NULL, on_extract_dir_chosen, ctx);
        g_object_unref(dir_dialog);
        g_object_unref(file);
    }
}

static void on_decompress_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *state = (AppState *)user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Select Archive to Decompress");
    gtk_file_dialog_open(dialog, state->window, NULL, on_archive_chosen, state);
    g_object_unref(dialog);
}

// --- Compress Flow ---
typedef struct {
    AppState *state;
    GPtrArray *input_paths;
} CompressContext;

static void free_compress_ctx(CompressContext *ctx) {
    g_ptr_array_free(ctx->input_paths, TRUE);
    g_free(ctx);
}

static void on_save_archive_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    CompressContext *ctx = (CompressContext *)user_data;
    GFile *dest = gtk_file_dialog_save_finish(dialog, res, NULL);

    if (dest) {
        char *out_path = g_file_get_path(dest);
        GPtrArray *argv = g_ptr_array_new();
        g_ptr_array_add(argv, "ouch");
        g_ptr_array_add(argv, "compress");

        for (guint i = 0; i < ctx->input_paths->len; i++) {
            g_ptr_array_add(argv, g_ptr_array_index(ctx->input_paths, i));
        }

        g_ptr_array_add(argv, out_path);
        g_ptr_array_add(argv, "--yes");
        g_ptr_array_add(argv, NULL);

        run_ouch(ctx->state, (const char * const *)argv->pdata);

        g_ptr_array_free(argv, TRUE);
        g_free(out_path);
        g_object_unref(dest);
    }

    free_compress_ctx(ctx);
}

static void prompt_save_destination(AppState *state, GPtrArray *paths, const char *base_name) {
    CompressContext *ctx = g_new0(CompressContext, 1);
    ctx->state = state;
    ctx->input_paths = paths;

    guint idx = gtk_drop_down_get_selected(state->format_dropdown);
    char *default_name = g_strdup_printf("%s%s", base_name, FORMATS[idx]);

    GtkFileDialog *save_dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(save_dialog, "Save Archive As");
    gtk_file_dialog_set_initial_name(save_dialog, default_name);
    gtk_file_dialog_save(save_dialog, state->window, NULL, on_save_archive_chosen, ctx);

    g_free(default_name);
    g_object_unref(save_dialog);
}

static void on_files_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    AppState *state = (AppState *)user_data;
    GListModel *files = gtk_file_dialog_open_multiple_finish(dialog, res, NULL);

    if (files) {
        guint n = g_list_model_get_n_items(files);
        if (n > 0) {
            GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
            for (guint i = 0; i < n; i++) {
                GFile *f = g_list_model_get_item(files, i);
                g_ptr_array_add(paths, g_file_get_path(f));
                g_object_unref(f);
            }
            prompt_save_destination(state, paths, "archive");
        }
        g_object_unref(files);
    }
}

static void on_compress_files_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *state = (AppState *)user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Select Files to Compress");
    gtk_file_dialog_open_multiple(dialog, state->window, NULL, on_files_chosen, state);
    g_object_unref(dialog);
}

static void on_folder_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    AppState *state = (AppState *)user_data;
    GFile *folder = gtk_file_dialog_select_folder_finish(dialog, res, NULL);

    if (folder) {
        GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
        char *folder_path = g_file_get_path(folder);
        char *base_name = g_path_get_basename(folder_path);
        g_ptr_array_add(paths, folder_path);

        prompt_save_destination(state, paths, base_name);

        g_free(base_name);
        g_object_unref(folder);
    }
}

static void on_compress_folder_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *state = (AppState *)user_data;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Select Folder to Compress");
    gtk_file_dialog_select_folder(dialog, state->window, NULL, on_folder_chosen, state);
    g_object_unref(dialog);
}

// --- App Initialization ---
static void activate(GtkApplication *app, gpointer user_data) {
    AppState *state = (AppState *)user_data;

    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "OuchGUI");
    gtk_window_set_default_size(GTK_WINDOW(window), 560, 360);
    state->window = GTK_WINDOW(window);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(vbox, 12);
    gtk_widget_set_margin_bottom(vbox, 12);
    gtk_widget_set_margin_start(vbox, 12);
    gtk_widget_set_margin_end(vbox, 12);
    gtk_window_set_child(GTK_WINDOW(window), vbox);

    // Top control bar
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *extract_btn = gtk_button_new_with_label("Decompress...");
    GtkWidget *files_btn = gtk_button_new_with_label("Compress Files...");
    GtkWidget *folder_btn = gtk_button_new_with_label("Compress Folder...");
	GtkWidget *fmt_label = gtk_label_new("Format:");
	GtkWidget *dropdown = gtk_drop_down_new_from_strings(FORMATS);
	state->format_dropdown = GTK_DROP_DOWN(dropdown);
	gtk_box_append(GTK_BOX(hbox), extract_btn);
	gtk_box_append(GTK_BOX(hbox), files_btn);
	gtk_box_append(GTK_BOX(hbox), folder_btn);
	gtk_box_append(GTK_BOX(hbox), fmt_label);
	gtk_box_append(GTK_BOX(hbox), dropdown);
	// Log output area
	GtkWidget *scrolled = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scrolled, TRUE);
	GtkWidget *text_view = gtk_text_view_new();
	gtk_text_view_set_editable(GTK_TEXT_VIEW(text_view), FALSE);
	gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(text_view), FALSE);
	gtk_text_view_set_monospace(GTK_TEXT_VIEW(text_view), TRUE);
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(text_view), GTK_WRAP_WORD_CHAR);
	state->log_view = GTK_TEXT_VIEW(text_view);
	state->log_buffer = gtk_text_view_get_buffer(state->log_view);
	append_log(state, "Ready. Choose an archive to decompress or files/folder to compress.");
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), text_view);
	gtk_box_append(GTK_BOX(vbox), hbox);
	gtk_box_append(GTK_BOX(vbox), scrolled);
	g_signal_connect(extract_btn, "clicked", G_CALLBACK(on_decompress_clicked), state);
	g_signal_connect(files_btn, "clicked", G_CALLBACK(on_compress_files_clicked), state);
	g_signal_connect(folder_btn, "clicked", G_CALLBACK(on_compress_folder_clicked), state);
	gtk_window_present(GTK_WINDOW(window));
	}
	int main(int argc, char **argv) {
	AppState state = {0};
	GtkApplication *app = gtk_application_new("com.saifan.ouchgui", G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(app, "activate", G_CALLBACK(activate), &state);
	int status = g_application_run(G_APPLICATION(app), argc, argv);
	g_object_unref(app);
	return status;
	}
