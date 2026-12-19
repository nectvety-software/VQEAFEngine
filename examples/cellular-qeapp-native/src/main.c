/* Carrier Lab - mobile-network model demo on qeaf_cellular.h (ABI v8).
 *
 * Shows the portable model of a private cellular network (the 3GPP carrier lab
 * concepts): PLMN and ePDG FQDN, SIM/eSIM, registration, RAT, signal, APN data,
 * IMS Wi-Fi Calling, calls, SMS, handover, audio jack routing and the QMI /
 * modem-step vocabulary shared with the Redmi Note 7 Pro driver stack
 * (D:\os-system\REDMI-NOTE-7-PRO\drives, drv-telephony + drv-audio).
 *
 * ABI v9 has no modem/SIM/telephony/audio service, so this app drives the
 * model: it makes no real call and sends no real SMS. The header says so.
 *
 * Text uses qeaf_fonts.h (Inter, Roboto fallback), not the 8x8 ABI face.
 * Canvas 720x1560, arm64 manifest; host builds override to x86_64.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_cellular.h"
#include "qeaf_fonts.h"
#include "qeaf_visual_feedback.h"

#define UI_FAMILY QEAF_FONTS_FAMILY_INTER
#define UI_FALLBACK QEAF_FONTS_FAMILY_ROBOTO

#define SCREEN_W 720
#define SCREEN_H 1560
#define HDR_H 100

#define STATUS_X 24
#define STATUS_Y 116
#define STATUS_W 672
#define STATUS_H 312

#define NET_HEAD_Y 438
#define NET_ROW_Y 462
#define NET_ROW_H 64
#define NET_GAP 6

#define ACTION_Y 610
#define ACTION_W 216
#define ACTION_H 54
#define ACTION_GX 12
#define ACTION_GY 8

#define CHIP_Y 864
#define CHIP_W 160
#define CHIP_H 42
#define CHIP_GAP 8

#define CALL_X 24
#define CALL_Y 918
#define CALL_W 672
#define CALL_H 140

#define INFO_X 24
#define INFO_Y 1070
#define INFO_W 672
#define INFO_H 360

#define COL_BG 0x0861u
#define COL_CARD 0x18E3u
#define COL_CARD_LIGHT 0x2945u
#define COL_PRIMARY 0x0A7Eu
#define COL_PRIMARY_LIGHT 0x2D7Fu
#define COL_ACCENT 0xFD20u
#define COL_TEXT 0xFFFFu
#define COL_SOFT 0x8410u
#define COL_DIM 0x4208u
#define COL_OK 0x07E0u
#define COL_BAD 0xF800u

static const qeaf_app_api_v6 *g_api;
static const qeaf_app_api_v8 *g_v8;
static qeaf_cell_modem_t g_modem;
static qeaf_cell_call_t g_call;
static uint8_t g_rat = QEAF_CELL_RAT_LTE;
static uint8_t g_sms = QEAF_CELL_SMS_GSM7;
static uint32_t g_jack_ohm = 2000u;
static uint32_t g_last_second;
static qeaf_vf_touch_t g_touch;

/* ---- text helpers ------------------------------------------------------ */
static char *put_str(char *p, const char *s)
{
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *put_int(char *p, int v)
{
    char digits[12];
    int n = 0;
    unsigned int u;
    if(v < 0) {
        *p++ = '-';
        u = (unsigned int)(-(v + 1)) + 1u;
    } else {
        u = (unsigned int)v;
    }
    if(u == 0u) {
        *p++ = '0';
        return p;
    }
    while(u > 0u && n < 12) {
        digits[n++] = (char)('0' + (int)(u % 10u));
        u /= 10u;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static int text_w(const char *s, uint32_t size, uint32_t weight)
{
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, weight != 0u ? QEAF_FONTS_SEMIBOLD : QEAF_FONTS_REGULAR,
        (int32_t)size, COL_TEXT, COL_BG);
    if(s == NULL) return 0;
    return qeaf_fonts_measure(&style, s);
}

static int line_h(uint32_t size)
{
    return qeaf_fonts_line_height((int32_t)size);
}

static void text_at(int x, int y, const char *s, uint32_t size, uint16_t fg,
                    uint16_t bg, uint32_t weight)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, weight != 0u ? QEAF_FONTS_SEMIBOLD : QEAF_FONTS_REGULAR,
        (int32_t)size, fg, bg);
    style.fallback = UI_FALLBACK;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static void text_center(int cx, int y, const char *s, uint32_t size,
                        uint16_t fg, uint16_t bg, uint32_t weight)
{
    text_at(cx - text_w(s, size, weight) / 2, y, s, size, fg, bg, weight);
}

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void rect(int x, int y, int w, int h, int radius, uint16_t color)
{
    if(g_api == NULL) return;
    (void)g_api->fill_rounded_rect(x, y, w, h, radius, color);
}

static void log_text(const char *text)
{
    if(g_api != NULL) g_api->log_utf8(text);
}

static void log_int(const char *label, int value)
{
    char buf[64];
    char *p = put_str(buf, label);
    p = put_int(p, value);
    *p = '\0';
    log_text(buf);
}

static void fmt_clock(char *out, uint64_t ms)
{
    uint32_t seconds = (uint32_t)(ms / 1000u);
    char *p = out;
    p = put_int(p, (int)(seconds / 60u));
    *p++ = ':';
    uint32_t rest = seconds % 60u;
    if(rest < 10u) *p++ = '0';
    p = put_int(p, (int)rest);
    *p = '\0';
}

/* ---- status card ------------------------------------------------------- */
static void draw_status(void)
{
    char plmn[16];
    char fqdn[QEAF_CELL_FQDN];
    char line[96];
    char *p;

    qeaf_cell_plmn_text(g_modem.serving, plmn, sizeof(plmn));
    qeaf_cell_epdg_fqdn(g_modem.home, fqdn, sizeof(fqdn));

    rect(STATUS_X, STATUS_Y, STATUS_W, STATUS_H, 24, COL_CARD);
    p = put_str(line, "SIM: ");
    p = put_str(p, qeaf_cell_sim_name(g_modem.sim));
    *p = '\0';
    text_at(48, 132, line, 16, COL_SOFT, COL_CARD, 0);
    text_at(696 - text_w(qeaf_cell_rat_name(g_modem.rat), 16, 0), 132,
            qeaf_cell_rat_name(g_modem.rat), 16, COL_ACCENT, COL_CARD, 1);

    text_at(48, 158, plmn, 28, COL_TEXT, COL_CARD, 1);
    {
        const char *badge = g_modem.roaming ? "ROAM" : "HOME";
        uint16_t color = g_modem.roaming ? COL_ACCENT : COL_PRIMARY;
        int w = text_w(badge, 14, 0) + 20;
        rect(696 - w, 160, w, 26, 13, color);
        text_center(696 - w / 2, 160 + (26 - line_h(14)) / 2, badge, 14,
                    COL_TEXT, color, 0);
    }

    p = put_str(line, "Signal ");
    p = put_int(p, (int)g_modem.bars);
    p = put_str(p, "/5 ");
    p = put_str(p, qeaf_cell_signal_label(g_modem.bars));
    p = put_str(p, "  ");
    p = put_int(p, (int)g_modem.rsrp_dbm);
    p = put_str(p, " dBm");
    *p = '\0';
    text_at(48, 198, line, 14, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "Reg ");
    p = put_str(p, qeaf_cell_reg_name(g_modem.reg));
    p = put_str(p, "  Data ");
    p = put_str(p, qeaf_cell_data_name(g_modem.data));
    p = put_str(p, "  IMS ");
    p = put_str(p, qeaf_cell_ims_name(g_modem.ims));
    *p = '\0';
    text_at(48, 222, line, 14, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "VoWiFi ");
    p = put_str(p, g_modem.vowifi ? "on" : "off");
    p = put_str(p, "  Call ");
    p = put_str(p, qeaf_cell_call_name(g_modem.call));
    p = put_str(p, "  Route ");
    p = put_str(p, qeaf_cell_route_name(g_modem.audio_route));
    *p = '\0';
    text_at(48, 246, line, 14, COL_SOFT, COL_CARD, 0);

    text_at(48, 272, fqdn, 12, COL_DIM, COL_CARD, 0);

    p = put_str(line, "Modem ");
    p = put_str(p, qeaf_cell_modem_step_name(QEAF_CELL_MODEM_QMI_SERVICES));
    p = put_str(p, " -> ");
    p = put_str(p, qeaf_cell_modem_step_name(QEAF_CELL_MODEM_ONLINE));
    p = put_str(p, "  Jack ");
    p = put_str(p, qeaf_cell_jack_name(qeaf_cell_jack_classify(g_jack_ohm)));
    *p = '\0';
    text_at(48, 296, line, 13, COL_DIM, COL_CARD, 0);

    p = put_str(line, "QMI UIM ");
    p = put_int(p, (int)QEAF_CELL_QMI_UIM);
    p = put_str(p, " VOICE ");
    p = put_int(p, (int)QEAF_CELL_QMI_VOICE);
    p = put_str(p, " WDS ");
    p = put_int(p, (int)QEAF_CELL_QMI_WDS);
    p = put_str(p, " WMS ");
    p = put_int(p, (int)QEAF_CELL_QMI_WMS);
    p = put_str(p, " DMS ");
    p = put_int(p, (int)QEAF_CELL_QMI_DMS);
    *p = '\0';
    text_at(48, 318, line, 13, COL_DIM, COL_CARD, 0);
}

/* ---- network list ------------------------------------------------------ */
static qeaf_cell_plmn_t g_roam;

static void draw_networks(void)
{
    text_at(24, NET_HEAD_Y, "Networks", 20, COL_TEXT, COL_BG, 1);
    for(int i = 0; i < 2; i++) {
        qeaf_cell_plmn_t plmn = i == 0 ? g_modem.home : g_roam;
        int y = NET_ROW_Y + i * (NET_ROW_H + NET_GAP);
        int selected = qeaf_cell_plmn_equal(g_modem.serving, plmn);
        uint16_t bg = selected ? COL_PRIMARY : COL_CARD;
        uint16_t soft = selected ? 0xE71Fu : COL_SOFT;
        char text[16];
        qeaf_cell_plmn_text(plmn, text, sizeof(text));
        rect(24, y, 672, NET_ROW_H, 16, bg);
        text_at(48, y + 6, text, 20, COL_TEXT, bg, 1);
        text_at(48, y + 34, i == 0 ? "VQEAF Lab (home)" : "Roaming Test",
                12, soft, bg, 0);
        text_at(672 - text_w(selected ? "SERVING" : "TAP", 12, 0), y + 22,
                selected ? "SERVING" : "TAP", 12, soft, bg, 0);
    }
}

/* ---- actions ----------------------------------------------------------- */
static const char *const ACTION_LABELS[12] = {
    "Airplane", "Scan", "Register", "Roaming",
    "Data", "IMS", "Wi-Fi Call", "Dial",
    "Answer", "Hangup", "SMS send", "SMS recv",
};

static int action_active(int index)
{
    switch(index) {
    case 0: return g_modem.airplane != 0;
    case 1: return g_modem.reg == QEAF_CELL_REG_SEARCHING;
    case 4: return g_modem.data == QEAF_CELL_DATA_CONNECTED;
    case 5: return g_modem.ims == QEAF_CELL_IMS_REGISTERED;
    case 6: return g_modem.vowifi != 0;
    case 7: case 8: case 9: return g_modem.call != QEAF_CELL_CALL_IDLE;
    default: return 0;
    }
}

static void draw_actions(void)
{
    for(int i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        int x = 24 + col * (ACTION_W + ACTION_GX);
        int y = ACTION_Y + row * (ACTION_H + ACTION_GY);
        int active = action_active(i);
        uint16_t bg = active ? COL_PRIMARY_LIGHT : COL_CARD;
        uint16_t fg = active ? COL_TEXT : COL_SOFT;
        rect(x, y, ACTION_W, ACTION_H, 14, bg);
        text_center(x + ACTION_W / 2, y + (ACTION_H - line_h(14)) / 2,
                    ACTION_LABELS[i], 14, fg, bg, 0);
    }
}

/* ---- chips ------------------------------------------------------------- */
static void draw_chips(void)
{
    char labels[4][32];
    char *p;
    p = put_str(labels[0], "RAT: ");
    p = put_str(p, g_rat == QEAF_CELL_RAT_NR ? "NR" : "LTE");
    *p = '\0';
    p = put_str(labels[1], "Jack: ");
    p = put_str(p, qeaf_cell_jack_name(qeaf_cell_jack_classify(g_jack_ohm)));
    *p = '\0';
    p = put_str(labels[2], "Route: ");
    p = put_str(p, qeaf_cell_route_name(g_modem.audio_route));
    *p = '\0';
    p = put_str(labels[3], "SMS: ");
    p = put_str(p, qeaf_cell_sms_encoding_name(g_sms));
    *p = '\0';
    for(int i = 0; i < 4; i++) {
        int x = 24 + i * (CHIP_W + CHIP_GAP);
        int active = (i == 1 && qeaf_cell_jack_classify(g_jack_ohm) !=
                                 QEAF_CELL_JACK_NONE) ||
                     (i == 2 && g_modem.audio_route != QEAF_CELL_ROUTE_EARPIECE) ||
                     (i == 0 && g_rat == QEAF_CELL_RAT_NR);
        uint16_t bg = active ? COL_PRIMARY : COL_CARD;
        uint16_t fg = active ? COL_TEXT : COL_SOFT;
        rect(x, CHIP_Y, CHIP_W, CHIP_H, CHIP_H / 2, bg);
        text_center(x + CHIP_W / 2, CHIP_Y + (CHIP_H - line_h(12)) / 2,
                    labels[i], 12, fg, bg, 0);
    }
}

/* ---- call card --------------------------------------------------------- */
static void draw_call(void)
{
    char line[96];
    char *p;
    rect(CALL_X, CALL_Y, CALL_W, CALL_H, 20, COL_CARD);
    text_at(48, CALL_Y + 10, "Call", 16, COL_SOFT, COL_CARD, 0);
    text_at(48, CALL_Y + 34, qeaf_cell_call_name(g_modem.call), 26, COL_TEXT,
            COL_CARD, 1);
    text_at(696 - text_w(g_modem.number[0] ? g_modem.number : "-", 14, 0),
            CALL_Y + 40, g_modem.number[0] ? g_modem.number : "-", 14,
            COL_SOFT, COL_CARD, 0);
    p = put_str(line, "Mute ");
    p = put_str(p, g_call.muted ? "on" : "off");
    p = put_str(p, "  id ");
    p = put_int(p, (int)g_call.id);
    p = put_str(p, "  IMS ");
    p = put_str(p, qeaf_cell_ims_name(g_modem.ims));
    *p = '\0';
    text_at(48, CALL_Y + 86, line, 14, COL_SOFT, COL_CARD, 0);
    p = put_str(line, "Driver call ");
    p = put_str(p, qeaf_cell_call_name(g_call.state));
    *p = '\0';
    text_at(48, CALL_Y + 108, line, 12, COL_DIM, COL_CARD, 0);
}

/* ---- driver info ------------------------------------------------------- */
static void draw_info(void)
{
    char line[128];
    char clock[16];
    char *p;
    rect(INFO_X, INFO_Y, INFO_W, INFO_H, 24, COL_CARD);
    text_at(48, INFO_Y + 14, "Driver alignment", 18, COL_TEXT, COL_CARD, 1);
    fmt_clock(clock, g_modem.connected_ms);

    const char *const fixed[] = {
        "drv-telephony: MSS modem + QMI UIM/VOICE/WDS/WMS/DMS",
        "drv-audio: SoundWire + WCD9375 + TAS2563 + LPASS",
        "MBHC: 10 ohm line-out, 100 ohm headset, 2000 ohm headphone",
    };
    for(int i = 0; i < 3; i++)
        text_at(48, INFO_Y + 52 + i * 26, fixed[i], 12, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "Modem steps: ");
    for(uint8_t step = QEAF_CELL_MODEM_POWER_RAILS;
        step != QEAF_CELL_MODEM_NONE; step = qeaf_cell_modem_next(step)) {
        if(step != QEAF_CELL_MODEM_POWER_RAILS) p = put_str(p, " > ");
        p = put_str(p, qeaf_cell_modem_step_name(step));
    }
    *p = '\0';
    text_at(48, INFO_Y + 138, line, 12, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "Counters calls=");
    p = put_int(p, (int)g_modem.calls);
    p = put_str(p, " dropped=");
    p = put_int(p, (int)g_modem.dropped);
    p = put_str(p, " handovers=");
    p = put_int(p, (int)g_modem.handovers);
    *p = '\0';
    text_at(48, INFO_Y + 168, line, 12, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "Data ");
    p = put_str(p, clock);
    p = put_str(p, "  TX ");
    p = put_int(p, (int)g_modem.bytes_up);
    p = put_str(p, " B  RX ");
    p = put_int(p, (int)g_modem.bytes_down);
    p = put_str(p, " B");
    *p = '\0';
    text_at(48, INFO_Y + 198, line, 12, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "SMS ");
    p = put_str(p, qeaf_cell_sms_encoding_name(g_sms));
    p = put_str(p, " sent=");
    p = put_int(p, (int)g_modem.sms_sent);
    p = put_str(p, " received=");
    p = put_int(p, (int)g_modem.sms_received);
    *p = '\0';
    text_at(48, INFO_Y + 228, line, 12, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "APN ");
    p = put_str(p, g_modem.apn_count > 0 ? g_modem.apns[0].apn : "-");
    p = put_str(p, " active=");
    p = put_int(p, (int)g_modem.apn_active);
    p = put_str(p, " profiles=");
    p = put_int(p, (int)g_modem.profile_count);
    p = put_str(p, " enabled=");
    p = put_int(p, (int)g_modem.profile_active);
    *p = '\0';
    text_at(48, INFO_Y + 258, line, 12, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "ePDG ");
    p = put_str(p, qeaf_cell_plmn_is_test(g_modem.home) ? "test PLMN 001/01"
                                                       : "custom PLMN");
    *p = '\0';
    text_at(48, INFO_Y + 288, line, 12, COL_DIM, COL_CARD, 0);
}

/* ---- full frame -------------------------------------------------------- */
static void draw(void)
{
    rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BG);
    rect(0, 0, SCREEN_W, HDR_H, 0, COL_PRIMARY);
    text_at(28, 4, "Carrier Lab", 30, COL_TEXT, COL_PRIMARY, 1);
    text_at(28, 58, "Mobile network model - ABI v8 - no modem service", 14,
            0xD71Fu, COL_PRIMARY, 0);
    draw_status();
    draw_networks();
    draw_actions();
    draw_chips();
    draw_call();
    draw_info();
    text_center(SCREEN_W / 2, 1508,
                "Model only - no real call, SMS or radio on ABI v9", 13,
                COL_DIM, COL_BG, 0);
    qeaf_vf_touch_paint(g_api, &g_touch);
}

/* ---- actions ----------------------------------------------------------- */
static void run_action(int index)
{
    switch(index) {
    case 0:
        qeaf_cell_airplane(&g_modem, !g_modem.airplane);
        log_int("cell: airplane ", g_modem.airplane);
        break;
    case 1:
        (void)qeaf_cell_scan(&g_modem);
        log_text("cell: scan");
        break;
    case 2:
        (void)qeaf_cell_register(&g_modem, g_modem.home, g_rat);
        log_text("cell: register home");
        break;
    case 3:
        (void)qeaf_cell_register(&g_modem, g_roam, g_rat);
        log_text("cell: register roam");
        break;
    case 4:
        if(g_modem.data == QEAF_CELL_DATA_CONNECTED) {
            qeaf_cell_detach_data(&g_modem);
        } else {
            (void)qeaf_cell_attach_data(&g_modem, 0);
            (void)qeaf_cell_data_connected(&g_modem);
        }
        log_int("cell: data ", g_modem.data);
        break;
    case 5:
        if(g_modem.ims == QEAF_CELL_IMS_REGISTERED) {
            qeaf_cell_ims_deregister(&g_modem);
        } else {
            (void)qeaf_cell_ims_register(&g_modem, g_modem.vowifi);
            (void)qeaf_cell_ims_registered(&g_modem);
        }
        log_int("cell: ims ", g_modem.ims);
        break;
    case 6:
        if(qeaf_cell_handover(&g_modem, !g_modem.vowifi) == 0)
            log_int("cell: handover ", (int)g_modem.handovers);
        break;
    case 7:
        if(qeaf_cell_dial(&g_modem, "+84900000000") == 0) {
            (void)qeaf_cell_call_handle(&g_call, QEAF_CELL_EVENT_DIAL, 1);
            log_text("cell: dial");
        }
        break;
    case 8:
        if(g_modem.call == QEAF_CELL_CALL_IDLE) {
            (void)qeaf_cell_incoming(&g_modem, "+84911111111");
            (void)qeaf_cell_call_handle(&g_call, QEAF_CELL_EVENT_INCOMING, 2);
            log_text("cell: incoming");
        } else {
            (void)qeaf_cell_answer(&g_modem);
            (void)qeaf_cell_call_handle(&g_call, QEAF_CELL_EVENT_ACCEPT, 2);
            log_text("cell: answer");
        }
        break;
    case 9:
        qeaf_cell_hangup(&g_modem);
        (void)qeaf_cell_call_handle(&g_call, QEAF_CELL_EVENT_HANGUP, 1);
        qeaf_cell_call_reset(&g_call);
        log_text("cell: hangup");
        break;
    case 10:
        (void)qeaf_cell_send_sms(&g_modem, 12);
        log_int("cell: sms sent ", (int)g_modem.sms_sent);
        break;
    default:
        (void)qeaf_cell_receive_sms(&g_modem, 20);
        log_int("cell: sms received ", (int)g_modem.sms_received);
        break;
    }
    draw();
}

static void run_chip(int index)
{
    switch(index) {
    case 0:
        g_rat = g_rat == QEAF_CELL_RAT_LTE ? QEAF_CELL_RAT_NR
                                          : QEAF_CELL_RAT_LTE;
        log_int("cell: rat ", g_rat);
        break;
    case 1:
        g_jack_ohm = g_jack_ohm == 2000u ? 100u
                     : g_jack_ohm == 100u ? 10u : 2000u;
        (void)qeaf_cell_apply_jack(&g_modem, g_jack_ohm);
        log_int("cell: jack ohm ", (int)g_jack_ohm);
        break;
    case 2:
        qeaf_cell_set_audio_route(&g_modem,
                                  (uint8_t)((g_modem.audio_route + 1u) % 4u));
        log_int("cell: route ", g_modem.audio_route);
        break;
    default:
        g_sms = g_sms == QEAF_CELL_SMS_GSM7 ? QEAF_CELL_SMS_UCS2
                                           : QEAF_CELL_SMS_GSM7;
        log_int("cell: sms encoding ", g_sms);
        break;
    }
    draw();
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL) return;
    if(event->type != QEAF_INPUT_TOUCH) return;
    uint32_t now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : 0;
    int x = event->x;
    int y = event->y;

    if(!event->pressed) {
        if(g_touch.active) {
            qeaf_vf_touch_end(&g_touch, now);
            draw();
        }
        return;
    }

    for(int i = 0; i < 2; i++) {
        int ry = NET_ROW_Y + i * (NET_ROW_H + NET_GAP);
        if(inside(x, y, 24, ry, 672, NET_ROW_H)) {
            qeaf_vf_touch_begin(&g_touch, 24, ry, 672, NET_ROW_H, 16,
                                qeaf_cell_plmn_equal(
                                    g_modem.serving,
                                    i == 0 ? g_modem.home : g_roam)
                                    ? COL_PRIMARY : COL_CARD, now);
            (void)qeaf_cell_register(&g_modem,
                                     i == 0 ? g_modem.home : g_roam, g_rat);
            log_text(i == 0 ? "cell: select home" : "cell: select roam");
            draw();
            return;
        }
    }

    for(int i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        int ax = 24 + col * (ACTION_W + ACTION_GX);
        int ay = ACTION_Y + row * (ACTION_H + ACTION_GY);
        if(inside(x, y, ax, ay, ACTION_W, ACTION_H)) {
            qeaf_vf_touch_begin(&g_touch, ax, ay, ACTION_W, ACTION_H, 14,
                                action_active(i) ? COL_PRIMARY_LIGHT : COL_CARD,
                                now);
            run_action(i);
            return;
        }
    }

    for(int i = 0; i < 4; i++) {
        int cx = 24 + i * (CHIP_W + CHIP_GAP);
        if(inside(x, y, cx, CHIP_Y, CHIP_W, CHIP_H)) {
            qeaf_vf_touch_begin(&g_touch, cx, CHIP_Y, CHIP_W, CHIP_H, CHIP_H / 2,
                                COL_CARD, now);
            run_chip(i);
            return;
        }
    }
}

/* ---- lifecycle --------------------------------------------------------- */
void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    g_v8 = qeaf_api_v8(g_api);
    if(g_v8 == NULL) return NULL;
    return (void *)&g_modem;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    qeaf_cell_init(&g_modem, 1, 1, 2);
    g_roam = qeaf_cell_plmn(310, 260, 3);
    g_call = qeaf_cell_call_init();
    g_rat = QEAF_CELL_RAT_LTE;
    g_sms = QEAF_CELL_SMS_GSM7;
    g_jack_ohm = 2000u;
    g_last_second = 0;

    (void)qeaf_cell_insert_sim(&g_modem, 0);
    (void)qeaf_cell_scan(&g_modem);
    (void)qeaf_cell_register(&g_modem, g_modem.home, g_rat);
    qeaf_cell_signal(&g_modem, -95, -10, 15);
    (void)qeaf_cell_add_apn(&g_modem, "internet", "internet", 1, 1);
    (void)qeaf_cell_attach_data(&g_modem, 0);
    (void)qeaf_cell_data_connected(&g_modem);
    (void)qeaf_cell_ims_register(&g_modem, 0);
    (void)qeaf_cell_ims_registered(&g_modem);
    (void)qeaf_cell_add_profile(&g_modem, "8985230000000000001", "Lab",
                                "smdp.example.com");
    (void)qeaf_cell_enable_profile(&g_modem, 0);

    log_text("carrier-lab: start (ABI v8, model only)");
    draw();
    return 0;
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    int drew = 0;
    qeaf_cell_tick(&g_modem, dt_ms);
    uint32_t second = (uint32_t)(g_modem.connected_ms / 1000u);
    if(second != g_last_second) {
        g_last_second = second;
        draw();
        drew = 1;
    }
    qeaf_vf_touch_update(&g_touch, (uint32_t)now_ms);
    if(!drew && qeaf_vf_touch_animating(&g_touch)) draw();
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    log_text("carrier-lab: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_v8 = NULL;
}
