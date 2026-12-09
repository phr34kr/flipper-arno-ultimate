#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/button_panel.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <lib/subghz/devices/cc1101_configs.h>
#include <stdlib.h>
#include "ventilador_icons.h"

#define FREQUENCY    433920000
#define REPEATS      12
#define PRE_H        1100
#define PRE_L        900
#define BIT0_L       1398
#define BIT0_H       601
#define BIT1_L       350
#define BIT1_H       1649
#define SYNC_EXTRA   3840
#define FRAME_ITEMS  48
#define ADDR_BASE    0x10
#define CONFIG_PATH  APP_DATA_PATH("canal.txt")
#define HEADER_TITLE "Arno Ultimate"

typedef enum {
    CmdPower,
    CmdSpeedUp,
    CmdSpeedDown,
    CmdLight,
    CmdReverse,
    CmdCount,
} Cmd;

static const uint8_t command_codes[CmdCount] = {
    [CmdPower] = 0x55,
    [CmdSpeedUp] = 0xF0,
    [CmdSpeedDown] = 0x0F,
    [CmdLight] = 0xAA,
    [CmdReverse] = 0xCC,
};

#define ITEM_CHANNEL CmdCount

typedef enum {
    ViewMain,
    ViewChannel,
} ViewId;

typedef struct {
    int16_t buf[FRAME_ITEMS * REPEATS];
    size_t len;
    size_t pos;
} TxSignal;

typedef struct App App;

typedef struct {
    App* app;
} ChannelModel;

struct App {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    ButtonPanel* panel;
    View* channel_view;
    NotificationApp* notifications;
    TxSignal signal;
    bool dip[4];
    uint8_t cursor;
};

// Chave DIP para cima = 1; chave 1 e o bit 3 do endereco, chave 4 o bit 0.
static uint8_t app_address(const App* app) {
    return ADDR_BASE | (app->dip[0] << 3) | (app->dip[1] << 2) | (app->dip[2] << 1) |
           app->dip[3];
}

static void config_load(App* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    char buf[4];
    if(storage_file_open(f, CONFIG_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(f, buf, 4) == 4) {
        for(int i = 0; i < 4; i++)
            app->dip[i] = (buf[i] == '1');
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

static void config_save(App* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    char buf[5];
    for(int i = 0; i < 4; i++)
        buf[i] = app->dip[i] ? '1' : '0';
    buf[4] = '\n';
    if(storage_file_open(f, CONFIG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, buf, sizeof(buf));
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

static void signal_build(TxSignal* s, uint16_t code) {
    s->len = 0;
    s->pos = 0;
    for(int r = 0; r < REPEATS; r++) {
        for(int i = 0; i < 7; i++) {
            s->buf[s->len++] = PRE_H;
            s->buf[s->len++] = -PRE_L;
        }
        s->buf[s->len++] = PRE_H;
        for(int b = 15; b >= 0; b--) {
            bool one = (code >> b) & 1;
            s->buf[s->len++] = -(one ? BIT1_L : BIT0_L);
            int16_t high = one ? BIT1_H : BIT0_H;
            if(b == 0) high += SYNC_EXTRA; // sincronismo colado no ultimo bit
            s->buf[s->len++] = high;
        }
        s->buf[s->len++] = -PRE_L;
    }
}

static LevelDuration signal_yield(void* ctx) {
    TxSignal* s = ctx;
    if(s->pos >= s->len) return level_duration_reset();
    int16_t v = s->buf[s->pos++];
    return level_duration_make(v > 0, (uint32_t)(v > 0 ? v : -v));
}

static bool send_command(App* app, Cmd c) {
    uint16_t code = ((uint16_t)app_address(app) << 8) | command_codes[c];
    signal_build(&app->signal, code);

    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_subghz_load_custom_preset(subghz_device_cc1101_preset_ook_650khz_async_regs);
    furi_hal_subghz_set_frequency_and_path(FREQUENCY);

    furi_hal_power_suppress_charge_enter();
    bool ok = furi_hal_subghz_start_async_tx(signal_yield, &app->signal);
    if(ok) {
        notification_message(app->notifications, &sequence_blink_start_magenta);
        while(!furi_hal_subghz_is_async_tx_complete()) {
            furi_delay_ms(20);
        }
        furi_hal_subghz_stop_async_tx();
        notification_message(app->notifications, &sequence_blink_stop);
    } else {
        notification_message(app->notifications, &sequence_error);
    }
    furi_hal_power_suppress_charge_exit();
    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
    return ok;
}

static void panel_callback(void* context, uint32_t index, InputType type) {
    App* app = context;
    if(type == InputTypeShort) view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

#define TITLE_2L_DY 6

static uint16_t panel_add_title(App* app) {
    static const char* line1 = "Arno";
    static const char* line2 = "Ultimate";
    Canvas* canvas = gui_direct_draw_acquire(app->gui);
    canvas_set_font(canvas, FontPrimary);
    uint16_t w_full = canvas_string_width(canvas, HEADER_TITLE);
    uint16_t w1 = canvas_string_width(canvas, line1);
    uint16_t w2 = canvas_string_width(canvas, line2);
    gui_direct_draw_release(app->gui);

    if(w_full <= 62) {
        button_panel_add_label(app->panel, (64 - w_full) / 2, 11, FontPrimary, HEADER_TITLE);
        return 0;
    }
    button_panel_add_label(app->panel, w1 < 64 ? (64 - w1) / 2 : 0, 10, FontPrimary, line1);
    button_panel_add_label(app->panel, w2 < 64 ? (64 - w2) / 2 : 0, 21, FontPrimary, line2);
    return TITLE_2L_DY;
}

static void panel_build(App* app) {
    ButtonPanel* p = app->panel;
    button_panel_reserve(p, 2, 3);
    const uint16_t dy = panel_add_title(app);
    button_panel_add_item(
        p, CmdPower, 0, 0, 6, 24 + dy, &I_fw_power_19x20, &I_fw_power_hover_19x20, panel_callback, app);
    button_panel_add_icon(p, 2, 46 + dy, &I_onoff_text_28x5);

    button_panel_add_item(
        p, CmdLight, 1, 0, 39, 24 + dy, &I_light_19x20, &I_light_hover_19x20, panel_callback, app);
    button_panel_add_icon(p, 42, 46 + dy, &I_luz_text_14x5);

    button_panel_add_item(
        p,
        CmdSpeedUp,
        1,
        1,
        37,
        55 + dy,
        &I_fw_volup_24x21,
        &I_fw_volup_hover_24x21,
        panel_callback,
        app);
    button_panel_add_item(
        p,
        CmdSpeedDown,
        1,
        2,
        37,
        89 + dy,
        &I_fw_voldown_24x21,
        &I_fw_voldown_hover_24x21,
        panel_callback,
        app);

    button_panel_add_item(
        p,
        CmdReverse,
        0,
        1,
        6,
        58 + dy,
        &I_fw_rotate_19x20,
        &I_fw_rotate_hover_19x20,
        panel_callback,
        app);
    button_panel_add_icon(p, 0, 80 + dy, &I_inverte_text_31x5);

    button_panel_add_item(
        p,
        ITEM_CHANNEL,
        0,
        2,
        6,
        87 + dy,
        &I_canal_19x20,
        &I_canal_hover_19x20,
        panel_callback,
        app);
    button_panel_add_icon(p, 4, 109 + dy, &I_canal_text_24x5);

    button_panel_add_icon(p, 34, 68 + dy, &I_veloc_text_30x30);
}

static void channel_draw(Canvas* canvas, void* model) {
    App* app = ((ChannelModel*)model)->app;
    char txt[32];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 1, AlignCenter, AlignTop, "Canal (chaves)");

    const int x0 = 36, w = 10, gap = 6, y0 = 22, h = 22;
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, x0, 19, "ON");
    canvas_draw_str_aligned(canvas, x0 + 4 * w + 3 * gap, 19, AlignRight, AlignBottom, "KE");
    canvas_draw_rframe(canvas, x0 - 3, y0 - 2, 4 * w + 3 * gap + 6, h + 4, 2);

    for(int i = 0; i < 4; i++) {
        int sx = x0 + i * (w + gap);
        canvas_draw_frame(canvas, sx, y0, w, h);
        int ky = app->dip[i] ? y0 + 2 : y0 + h - 2 - 9;
        canvas_draw_box(canvas, sx + 2, ky, w - 4, 9);
        snprintf(txt, sizeof(txt), "%d", i + 1);
        if(app->cursor == i) {
            canvas_draw_box(canvas, sx + 1, y0 + h + 3, w - 2, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, sx + w / 2, y0 + h + 4, AlignCenter, AlignTop, txt);
        canvas_set_color(canvas, ColorBlack);
    }

    snprintf(txt, sizeof(txt), "End. 0x%02X", app_address(app));
    canvas_draw_str(canvas, 0, 63, txt);
    canvas_draw_str_aligned(canvas, 127, 63, AlignRight, AlignBottom, "OK salva");
}

static bool channel_input(InputEvent* ev, void* context) {
    App* app = context;
    if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) return true;
    switch(ev->key) {
    case InputKeyLeft:
        if(app->cursor > 0) app->cursor--;
        break;
    case InputKeyRight:
        if(app->cursor < 3) app->cursor++;
        break;
    case InputKeyUp:
        app->dip[app->cursor] = true;
        break;
    case InputKeyDown:
        app->dip[app->cursor] = false;
        break;
    case InputKeyOk:
    case InputKeyBack:
        if(ev->type == InputTypeShort) {
            config_save(app);
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
        }
        return true;
    default:
        return true;
    }
    with_view_model(app->channel_view, ChannelModel * m, { UNUSED(m); }, true);
    return true;
}

static bool custom_event_callback(void* context, uint32_t event) {
    App* app = context;
    if(event == ITEM_CHANNEL) {
        app->cursor = 0;
        with_view_model(app->channel_view, ChannelModel * m, { UNUSED(m); }, true);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewChannel);
    } else if(event < CmdCount) {
        send_command(app, (Cmd)event);
    }
    return true;
}

static bool navigation_callback(void* context) {
    App* app = context;
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

// Sem isso o `loader close` recusa fechar o app.
static bool exit_signal(uint32_t signal, void* arg, void* context) {
    UNUSED(arg);
    App* app = context;
    if(signal != FuriSignalExit) return false;
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

int32_t ventilador_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    config_load(app);
    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event_callback);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, navigation_callback);

    app->panel = button_panel_alloc();
    panel_build(app);
    View* panel_view = button_panel_get_view(app->panel);
    view_set_orientation(panel_view, ViewOrientationVertical);
    view_dispatcher_add_view(app->view_dispatcher, ViewMain, panel_view);

    app->channel_view = view_alloc();
    view_allocate_model(app->channel_view, ViewModelTypeLocking, sizeof(ChannelModel));
    with_view_model(app->channel_view, ChannelModel * m, { m->app = app; }, false);
    view_set_context(app->channel_view, app);
    view_set_draw_callback(app->channel_view, channel_draw);
    view_set_input_callback(app->channel_view, channel_input);
    view_dispatcher_add_view(app->view_dispatcher, ViewChannel, app->channel_view);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewMain);
    furi_thread_set_signal_callback(furi_thread_get_current(), exit_signal, app);

    view_dispatcher_run(app->view_dispatcher);

    furi_thread_set_signal_callback(furi_thread_get_current(), NULL, NULL);
    view_dispatcher_remove_view(app->view_dispatcher, ViewMain);
    view_dispatcher_remove_view(app->view_dispatcher, ViewChannel);
    view_free(app->channel_view);
    button_panel_free(app->panel);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
