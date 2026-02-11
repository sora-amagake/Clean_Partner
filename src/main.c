
#include <gtk/gtk.h>
#include <dirent.h>
#include <locale.h>

GtkWidget *main_window;
static char current_path[512] = "C:/";
GtkWidget *global_list;
GtkWidget *path_label;

typedef struct {
    GtkWidget *image;
    GdkPixbuf *frames[3];
    int frame_count;
    int current_frame;
} AnimatedGif;

// ★ ここにプロトタイプを追加（これでエラー消える）
static AnimatedGif* load_gif_96(const char *filepath);
static gboolean animate_gif(gpointer data);


//static const char *MASCOT_FILE = "character.gif";

// =========================
// キャッシュファイル判定 (.txt は除外)
// =========================
static gboolean is_cache_file(const char *filepath) {
    const char *exts[] = {
        ".tmp", ".cache", ".dat", ".log",
        ".bak", ".old", ".cfg",
        NULL
    };

    if (!filepath) return FALSE;

    for (int i = 0; exts[i] != NULL; i++) {
        if (g_str_has_suffix(filepath, exts[i])) {
            return TRUE;
        }
    }
    return FALSE;
}

// =========================
// ディレクトリ以下のキャッシュを再帰削除
// =========================
static void delete_cache_recursive(const char *dirpath) {
    DIR *dir = opendir(dirpath);
    if (!dir) return;

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (g_strcmp0(entry->d_name, ".") == 0 ||
            g_strcmp0(entry->d_name, "..") == 0) continue;

        gchar *fullpath = g_build_filename(dirpath, entry->d_name, NULL);

        if (g_file_test(fullpath, G_FILE_TEST_IS_DIR)) {
            delete_cache_recursive(fullpath);
        } else {
            if (is_cache_file(fullpath)) {
                if (remove(fullpath) == 0) {
                    g_print("[CACHE DELETE] %s\n", fullpath);
                } else {
                    g_print("[CACHE DELETE FAILED] %s\n", fullpath);
                }
            }
        }
        g_free(fullpath);
    }
    closedir(dir);
}

// =======================
// ディレクトリ内容を表示
// =======================
static void show_directory_contents(GtkWidget *list) {
    GList *rows = gtk_container_get_children(GTK_CONTAINER(list));
    for (GList *l = rows; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(rows);

    gtk_label_set_text(GTK_LABEL(path_label), current_path);

    DIR *dir = opendir(current_path);
    if (!dir) return;

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (g_strcmp0(entry->d_name, ".") == 0 ||
            g_strcmp0(entry->d_name, "..") == 0) continue;

        gchar *fullpath = g_build_filename(current_path, entry->d_name, NULL);

        GtkWidget *row_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);

        GtkWidget *check = gtk_check_button_new();
        gtk_widget_set_name(check, "check-box");  // ★ CSS 用の名前
        gtk_box_pack_start(GTK_BOX(row_box), check, FALSE, FALSE, 5);

        GtkWidget *icon;
        if (g_file_test(fullpath, G_FILE_TEST_IS_DIR)) {
            icon = gtk_image_new_from_icon_name("folder", GTK_ICON_SIZE_SMALL_TOOLBAR);
        } else {
            icon = gtk_image_new_from_icon_name("text-x-generic", GTK_ICON_SIZE_SMALL_TOOLBAR);
        }
        gtk_box_pack_start(GTK_BOX(row_box), icon, FALSE, FALSE, 5);

        gchar *utf8_name = g_locale_to_utf8(entry->d_name, -1, NULL, NULL, NULL);
        GtkWidget *label = gtk_label_new(utf8_name ? utf8_name : entry->d_name);
        if (utf8_name) g_free(utf8_name);

        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(row_box), label, TRUE, TRUE, 5);

        GtkWidget *separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
        GtkWidget *row_container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_box_pack_start(GTK_BOX(row_container), row_box, FALSE, FALSE, 2);
        gtk_box_pack_start(GTK_BOX(row_container), separator, FALSE, FALSE, 2);

        GtkWidget *row = gtk_list_box_row_new();
        gtk_container_add(GTK_CONTAINER(row), row_container);

        g_object_set_data_full(G_OBJECT(row), "filepath",
                               g_strdup(fullpath), g_free);

        gtk_widget_show_all(row);
        gtk_list_box_insert(GTK_LIST_BOX(list), row, -1);

        g_free(fullpath);
    }
    closedir(dir);
}


// =======================
// 単体削除ダイアログ（完全版）
// =======================
static void confirm_delete_file(const char *filepath) {
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(main_window),
                                               GTK_DIALOG_MODAL,
                                               GTK_MESSAGE_QUESTION,
                                               GTK_BUTTONS_NONE,
                                               "ファイルを削除しますか？"
    );
    gtk_dialog_add_button(GTK_DIALOG(dialog), "はい", GTK_RESPONSE_YES);
    gtk_dialog_add_button(GTK_DIALOG(dialog), "いいえ", GTK_RESPONSE_NO);

    gint response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);

    if (response != GTK_RESPONSE_YES) return;

    // --- 削除中ダイアログ ---
    GtkWidget *progress_dialog = gtk_dialog_new_with_buttons("削除中...",
                                                             GTK_WINDOW(main_window),
                                                             GTK_DIALOG_MODAL,
                                                             NULL);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(progress_dialog));
    GtkWidget *bar = gtk_progress_bar_new();
    gtk_container_add(GTK_CONTAINER(content), bar);
    gtk_widget_show_all(progress_dialog);

    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(bar));
    while (g_main_context_iteration(NULL, FALSE));

    if (remove(filepath) == 0) {
        g_print("[DELETE] %s\n", filepath);
    } else {
        g_print("[DELETE FAILED] %s\n", filepath);
    }

    gtk_widget_destroy(progress_dialog);

    // ============================
    // ★ カスタム削除完了ダイアログ
    // ============================
    GtkWidget *done = gtk_dialog_new_with_buttons(
        "削除完了！",
        GTK_WINDOW(main_window),
        GTK_DIALOG_MODAL,
        "_OK",
        GTK_RESPONSE_OK,
        NULL
    );

    GtkWidget *done_area = gtk_dialog_get_content_area(GTK_DIALOG(done));

    // 横並びの箱
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_add(GTK_CONTAINER(done_area), hbox);

    // ★ キャラ画像（縮小して表示）
    // ★ 96×96 GIF アニメーション
    AnimatedGif *ag = load_gif_96("character_walk01.gif");
    g_timeout_add(100, animate_gif, ag);
    gtk_box_pack_start(GTK_BOX(hbox), ag->image, FALSE, FALSE, 5);


    // ★ 吹き出しラベル（フォント適用・左寄せ）
    GtkWidget *label = gtk_label_new("データを消せたよ！");
    gtk_widget_set_name(label, "speech-bubble");
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_box_pack_start(GTK_BOX(hbox), label, TRUE, TRUE, 5);

    gtk_widget_show_all(done);
    gtk_dialog_run(GTK_DIALOG(done));
    gtk_widget_destroy(done);

    show_directory_contents(global_list);
}

// =======================
// 行ダブルクリック（フォルダ移動 or 単体削除）
// =======================
static void on_row_activated(GtkListBox *box,
                             GtkListBoxRow *row,
                             gpointer user_data) {
    const char *filepath =
        (const char *)g_object_get_data(G_OBJECT(row), "filepath");
    if (!filepath) return;

    if (g_file_test(filepath, G_FILE_TEST_IS_DIR)) {
        g_strlcpy(current_path, filepath, sizeof(current_path));
        show_directory_contents(global_list);
    } else {
        // 単体削除（.txt も含めてユーザー操作は許可）
        confirm_delete_file(filepath);
    }
}

// =======================
// 「戻る」ボタン
// =======================
static void on_back_button_clicked(GtkButton *button, gpointer user_data) {
    gchar *parent = g_path_get_dirname(current_path);
    g_strlcpy(current_path, parent, sizeof(current_path));
    g_free(parent);
    show_directory_contents(global_list);
}

// =======================
// 「キャッシュ一括削除」ボタン（完全版）
// =======================
static void on_delete_cache_button_clicked(GtkButton *button, gpointer user_data) {

    // --- 削除確認ダイアログ ---
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(main_window),
                                               GTK_DIALOG_MODAL,
                                               GTK_MESSAGE_WARNING,
                                               GTK_BUTTONS_NONE,
        "現在の階層以下のキャッシュデータを\n一括削除しますか？\n(.txt は削除されません)");
    gtk_dialog_add_button(GTK_DIALOG(dialog), "はい", GTK_RESPONSE_YES);
    gtk_dialog_add_button(GTK_DIALOG(dialog), "いいえ", GTK_RESPONSE_NO);

    gint response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    if (response != GTK_RESPONSE_YES) return;

    // --- 削除中ダイアログ ---
    GtkWidget *progress_dialog = gtk_dialog_new_with_buttons("キャッシュ削除中...",
                                                             GTK_WINDOW(main_window),
                                                             GTK_DIALOG_MODAL,
                                                             NULL);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(progress_dialog));
    GtkWidget *bar = gtk_progress_bar_new();
    gtk_container_add(GTK_CONTAINER(content), bar);
    gtk_widget_show_all(progress_dialog);

    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(bar));
    while (g_main_context_iteration(NULL, FALSE));

    // --- 実際の削除処理 ---
    delete_cache_recursive(current_path);

    gtk_widget_destroy(progress_dialog);

    // ============================
    // ★ カスタム削除完了ダイアログ
    // ============================
    GtkWidget *done = gtk_dialog_new_with_buttons(
        "削除完了！",
        GTK_WINDOW(main_window),
        GTK_DIALOG_MODAL,
        "_OK",
        GTK_RESPONSE_OK,
        NULL
    );

    GtkWidget *done_area = gtk_dialog_get_content_area(GTK_DIALOG(done));

    // 横並びの箱
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_add(GTK_CONTAINER(done_area), hbox);

    // ★ キャラ画像（GIF対応・縮小して表示）
    // ★ 96×96 GIF アニメーション
    AnimatedGif *ag = load_gif_96("character_walk01.gif");
    g_timeout_add(100, animate_gif, ag);
    gtk_box_pack_start(GTK_BOX(hbox), ag->image, FALSE, FALSE, 5);

    // ★ 吹き出しラベル（フォント適用・左寄せ）
    GtkWidget *label = gtk_label_new("キャッシュを消せたよ！");
    gtk_widget_set_name(label, "speech-bubble");
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_box_pack_start(GTK_BOX(hbox), label, TRUE, TRUE, 5);

    gtk_widget_show_all(done);
    gtk_dialog_run(GTK_DIALOG(done));
    gtk_widget_destroy(done);

    // --- 最後に画面更新 ---
    show_directory_contents(global_list);
}



// =======================
// 「選択削除」ボタン（完全版）
// =======================
static void on_delete_selected_button_clicked(GtkButton *button, gpointer user_data) {
    GList *rows = gtk_container_get_children(GTK_CONTAINER(global_list));
    gboolean any_deleted = FALSE;

    for (GList *l = rows; l != NULL; l = l->next) {
        GtkWidget *row = GTK_WIDGET(l->data);

        const char *filepath =
            (const char *)g_object_get_data(G_OBJECT(row), "filepath");
        if (!filepath) continue;

        GtkWidget *row_container = gtk_bin_get_child(GTK_BIN(row));
        GList *row_children = gtk_container_get_children(GTK_CONTAINER(row_container));
        if (!row_children) {
            g_list_free(row_children);
            continue;
        }

        GtkWidget *row_box = GTK_WIDGET(row_children->data);
        g_list_free(row_children);

        GList *hbox_children = gtk_container_get_children(GTK_CONTAINER(row_box));
        if (!hbox_children) {
            g_list_free(hbox_children);
            continue;
        }

        GtkWidget *check = GTK_WIDGET(hbox_children->data);
        g_list_free(hbox_children);

        gboolean active =
            gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(check));
        if (!active) continue;

        // ディレクトリはスキップ（ファイルのみ削除）
        if (g_file_test(filepath, G_FILE_TEST_IS_DIR)) continue;

        if (remove(filepath) == 0) {
            g_print("[SELECTED DELETE] %s\n", filepath);
            any_deleted = TRUE;
        } else {
            g_print("[SELECTED DELETE FAILED] %s\n", filepath);
        }
    }

    g_list_free(rows);

    // ============================
    // ★ カスタム削除完了ダイアログ
    // ============================
    GtkWidget *done = gtk_dialog_new_with_buttons(
        "削除完了！",
        GTK_WINDOW(main_window),
        GTK_DIALOG_MODAL,
        "_OK",
        GTK_RESPONSE_OK,
        NULL
    );

    GtkWidget *done_area = gtk_dialog_get_content_area(GTK_DIALOG(done));

    // 横並びの箱
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_add(GTK_CONTAINER(done_area), hbox);

    // ★ キャラ画像（縮小して表示）
    // ★ キャラ画像（96×96で動くGIF）
    AnimatedGif *ag = load_gif_96("character_walk01.gif");

    // 100msごとにフレーム切り替え
    g_timeout_add(100, animate_gif, ag);

    gtk_box_pack_start(GTK_BOX(hbox), ag->image, FALSE, FALSE, 5);

    // ★ 吹き出しラベル（状況でセリフ変更）
    GtkWidget *label;
    if (any_deleted) {
        label = gtk_label_new("選んだファイルを消せたよ！");
    } else {
        label = gtk_label_new("削除できるファイルがなかったよ…");
    }

    gtk_widget_set_name(label, "speech-bubble");
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_box_pack_start(GTK_BOX(hbox), label, TRUE, TRUE, 5);

    gtk_widget_show_all(done);
    gtk_dialog_run(GTK_DIALOG(done));
    gtk_widget_destroy(done);

    show_directory_contents(global_list);
}

static AnimatedGif* load_gif_96(const char *filepath) {
    AnimatedGif *ag = g_malloc(sizeof(AnimatedGif));
    ag->frame_count = 3;
    ag->current_frame = 0;

    // GIF アニメーションを読み込む
    GdkPixbufAnimation *anim = gdk_pixbuf_animation_new_from_file(filepath, NULL);
    GdkPixbufAnimationIter *iter = gdk_pixbuf_animation_get_iter(anim, NULL);

    // ★ 3フレームを確実に取得する
    for (int i = 0; i < 3; i++) {

        // 現在のフレームを取得
        GdkPixbuf *frame = gdk_pixbuf_animation_iter_get_pixbuf(iter);

        // 96×96 に縮小
        ag->frames[i] = gdk_pixbuf_scale_simple(
            frame,
            96,
            96,
            GDK_INTERP_BILINEAR
        );

        // 次のフレームへ（advance が false でも進める）
        gdk_pixbuf_animation_iter_advance(iter, NULL);
    }

    // 最初のフレームを GtkImage にセット
    ag->image = gtk_image_new_from_pixbuf(ag->frames[0]);

    return ag;
}

static gboolean animate_gif(gpointer data) {
    AnimatedGif *ag = (AnimatedGif*)data;

    ag->current_frame = (ag->current_frame + 1) % ag->frame_count;

    gtk_image_set_from_pixbuf(GTK_IMAGE(ag->image),
                              ag->frames[ag->current_frame]);

    return TRUE;
}

// =======================
// メイン画面を表示
// =======================
static gboolean show_main_window(gpointer splash) {
    if (splash) gtk_widget_destroy(GTK_WIDGET(splash));

    main_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_default_size(GTK_WINDOW(main_window), 700, 500);
    gtk_window_set_resizable(GTK_WINDOW(main_window), FALSE);
    gtk_window_set_title(GTK_WINDOW(main_window), "Clean Partner");

    // ============================
    // ① Overlay（全体の土台）
    // ============================
    GtkWidget *overlay = gtk_overlay_new();

    // ============================
    // ② 背景画像（最背面）
    // ============================
    GtkWidget *background = gtk_image_new_from_file("background.png"); 
    gtk_widget_set_halign(background, GTK_ALIGN_FILL);
    gtk_widget_set_valign(background, GTK_ALIGN_FILL);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), background);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(overlay), background, TRUE);

    // ============================
    // ③ main_box（UI本体）
    // ============================
    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);

    // --- 上部バー ---
    GtkWidget *top_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);

    GtkWidget *back_button = gtk_button_new_with_label("戻る");
    gtk_box_pack_start(GTK_BOX(top_bar), back_button, FALSE, FALSE, 5);
    g_signal_connect(back_button, "clicked",
                     G_CALLBACK(on_back_button_clicked), NULL);

    GtkWidget *delete_cache_button = gtk_button_new_with_label("キャッシュ一括削除");
    gtk_box_pack_start(GTK_BOX(top_bar), delete_cache_button, FALSE, FALSE, 5);
    g_signal_connect(delete_cache_button, "clicked",
                     G_CALLBACK(on_delete_cache_button_clicked), NULL);

    GtkWidget *delete_selected_button = gtk_button_new_with_label("選択削除");
    gtk_box_pack_start(GTK_BOX(top_bar), delete_selected_button, FALSE, FALSE, 5);
    g_signal_connect(delete_selected_button, "clicked",
                     G_CALLBACK(on_delete_selected_button_clicked), NULL);

    path_label = gtk_label_new(current_path);
    gtk_box_pack_start(GTK_BOX(top_bar), path_label, TRUE, TRUE, 5);

    // --- ファイル一覧 ---
    GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_set_border_width(GTK_CONTAINER(scrolled), 10);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);

    global_list = gtk_list_box_new();
    gtk_widget_set_name(global_list, "file-list");   // ★ CSS 用の名前
    gtk_container_add(GTK_CONTAINER(scrolled), global_list);

    g_signal_connect(global_list, "row-activated",
                     G_CALLBACK(on_row_activated), NULL);

    show_directory_contents(global_list);

    gtk_box_pack_start(GTK_BOX(main_box), top_bar, FALSE, FALSE, 5);
    gtk_box_pack_start(GTK_BOX(main_box), scrolled, TRUE, TRUE, 5);

    // main_box を overlay に重ねる（背景の上）
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), main_box);

    // ============================
    // ④ キャラクターGIF（最前面）
    // ============================
    GtkWidget *mascot_main = gtk_image_new_from_file("character2.gif");
    gtk_widget_set_size_request(mascot_main, 96, 96);
    gtk_widget_set_halign(mascot_main, GTK_ALIGN_END);
    gtk_widget_set_valign(mascot_main, GTK_ALIGN_END);

    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), mascot_main);

    // ============================
    // ⑤ ウィンドウに overlay を追加
    // ============================
    gtk_container_add(GTK_CONTAINER(main_window), overlay);

    g_signal_connect(main_window, "destroy",
                     G_CALLBACK(gtk_main_quit), NULL);

    // ============================
    // ★ CSS 読み込み（ここが今回の追加）
    // ============================
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_path(provider, "style.css", NULL);

    GtkStyleContext *context;

    // ListBox（ファイル一覧）に適用
    context = gtk_widget_get_style_context(global_list);
    gtk_style_context_add_provider(context,
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_USER);

    // スクロール領域にも適用（任意）
    gtk_widget_set_name(scrolled, "file-scrolled");
    context = gtk_widget_get_style_context(scrolled);
    gtk_style_context_add_provider(context,
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_USER);

    // ============================
    // ウィンドウ表示
    // ============================
    gtk_widget_show_all(main_window);
    return FALSE;
}

// =======================
// スプラッシュ画面を作成
// =======================
static GtkWidget* create_splash_screen(void) {
    GtkWidget *splash = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_default_size(GTK_WINDOW(splash), 400, 300);
    gtk_window_set_resizable(GTK_WINDOW(splash), FALSE);
    gtk_window_set_title(GTK_WINDOW(splash), "Loading...");

    // ★ 背景色を黒にする
    GdkRGBA black = {0, 0, 0, 1};
    gtk_widget_override_background_color(splash, GTK_STATE_FLAG_NORMAL, &black);

    // ★ 横並びのボックス（画像 + テキスト）
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_add(GTK_CONTAINER(splash), hbox);

    // ★ キャラ画像（左寄せ）
    GtkWidget *image = gtk_image_new_from_file("character.gif");
    gtk_box_pack_start(GTK_BOX(hbox), image, FALSE, FALSE, 20);

    // ★ プロデューサータグ（右側）
    GtkWidget *label = gtk_label_new("Made  by  Sora");
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_widget_set_valign(label, GTK_ALIGN_CENTER);

    // フォントの色とサイズの変更
    gtk_widget_override_font(label, pango_font_description_from_string("16px"));
    gtk_widget_override_color(label, GTK_STATE_FLAG_NORMAL, &(GdkRGBA){1, 1, 1, 1});  // 完全な白

    gtk_box_pack_start(GTK_BOX(hbox), label, FALSE, FALSE, 10);

    gtk_widget_show_all(splash);
    return splash;
}

// =======================
// main 関数（エントリーポイント）
// =======================
int main(int argc, char *argv[]) {
    // ロケール設定（日本語ファイル名などのため）
    setlocale(LC_ALL, "");

    // GTK 初期化
    gtk_init(&argc, &argv);

    // スプラッシュ画面を表示
    GtkWidget *splash = create_splash_screen();

    // 4秒後にメイン画面へ切り替え
    g_timeout_add(4000, show_main_window, splash);

    // メインループ開始
    gtk_main();

    return 0;
}