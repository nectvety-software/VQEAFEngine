/* Host probe for qeaf_cellular.h. Shared lines are mirrored by harness.rs;
 * lines prefixed "c-only " cover C-only text fields (APN names, eSIM).
 * ALL PASS only when every CHECK held. */
#include <stdio.h>

#include "qeaf_cellular.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

int main(void)
{
    char text[16];
    char digits[16];
    char fqdn[QEAF_CELL_FQDN];

    qeaf_cell_plmn_t test = qeaf_cell_plmn(1, 1, 2);
    qeaf_cell_plmn_text(test, text, sizeof(text));
    qeaf_cell_plmn_digits(test, digits, sizeof(digits));
    qeaf_cell_epdg_fqdn(test, fqdn, sizeof(fqdn));
    printf("plmn text=%s digits=%s test=%d epdg=%s\n", text, digits,
           qeaf_cell_plmn_is_test(test), fqdn);
    CHECK(qeaf_cell_plmn_is_test(test));

    qeaf_cell_plmn_t other = qeaf_cell_plmn(310, 260, 3);
    qeaf_cell_plmn_text(other, text, sizeof(text));
    qeaf_cell_plmn_digits(other, digits, sizeof(digits));
    qeaf_cell_epdg_fqdn(other, fqdn, sizeof(fqdn));
    printf("plmn2 text=%s digits=%s test=%d epdg=%s\n", text, digits,
           qeaf_cell_plmn_is_test(other), fqdn);

    qeaf_cell_plmn_t parsed;
    CHECK(qeaf_cell_plmn_parse("001-01", &parsed) == 1);
    CHECK(qeaf_cell_plmn_equal(parsed, test));
    CHECK(qeaf_cell_plmn_parse("001001", &parsed) == 1);
    CHECK(parsed.mnc_digits == 3);
    CHECK(qeaf_cell_plmn_parse("bad", &parsed) == 0);

    printf("names rat=%s gen=%d reg=%s sim=%s data=%s ims=%s call=%s\n",
           qeaf_cell_rat_name(QEAF_CELL_RAT_NR),
           qeaf_cell_rat_generation(QEAF_CELL_RAT_NR),
           qeaf_cell_reg_name(QEAF_CELL_REG_HOME),
           qeaf_cell_sim_name(QEAF_CELL_SIM_READY),
           qeaf_cell_data_name(QEAF_CELL_DATA_CONNECTED),
           qeaf_cell_ims_name(QEAF_CELL_IMS_REGISTERED),
           qeaf_cell_call_name(QEAF_CELL_CALL_ACTIVE));

    printf("signal %d=%d(%s) %d=%d(%s) %d=%d(%s)\n",
           -75, qeaf_cell_signal_bars(-75), qeaf_cell_signal_label(qeaf_cell_signal_bars(-75)),
           -105, qeaf_cell_signal_bars(-105), qeaf_cell_signal_label(qeaf_cell_signal_bars(-105)),
           -125, qeaf_cell_signal_bars(-125), qeaf_cell_signal_label(qeaf_cell_signal_bars(-125)));

    qeaf_cell_modem_t modem;
    qeaf_cell_init(&modem, 1, 1, 2);
    printf("init reg=%s sim=%s data=%s\n",
           qeaf_cell_reg_name(modem.reg), qeaf_cell_sim_name(modem.sim),
           qeaf_cell_data_name(modem.data));

    qeaf_cell_airplane(&modem, 1);
    printf("airplane reg=%s data=%s bars=%u\n",
           qeaf_cell_reg_name(modem.reg), qeaf_cell_data_name(modem.data),
           (unsigned)modem.bars);
    qeaf_cell_airplane(&modem, 0);

    qeaf_cell_insert_sim(&modem, 1);
    printf("insert pin=%s\n", qeaf_cell_sim_name(modem.sim));
    CHECK(qeaf_cell_unlock_sim(&modem, 0) == -1);
    printf("wrong-pin sim=%s\n", qeaf_cell_sim_name(modem.sim));
    qeaf_cell_insert_sim(&modem, 0);
    printf("insert-ready sim=%s\n", qeaf_cell_sim_name(modem.sim));

    CHECK(qeaf_cell_scan(&modem) == 0);
    printf("scan reg=%s\n", qeaf_cell_reg_name(modem.reg));
    CHECK(qeaf_cell_register(&modem, test, QEAF_CELL_RAT_LTE) ==
          QEAF_CELL_REG_HOME);
    printf("register reg=%s roaming=%u rat=%s\n",
           qeaf_cell_reg_name(modem.reg), (unsigned)modem.roaming,
           qeaf_cell_rat_name(modem.rat));
    qeaf_cell_signal(&modem, -95, -10, 15);
    printf("signal bars=%u label=%s\n", (unsigned)modem.bars,
           qeaf_cell_signal_label(modem.bars));

    int32_t a0 = qeaf_cell_add_apn(&modem, "internet", "internet", 1, 1);
    int32_t a1 = qeaf_cell_add_apn(&modem, "ims", "ims", 1, 0);
    printf("apn count=%d first=%d second=%d\n", (int)modem.apn_count,
           (int)a0, (int)a1);
    CHECK(qeaf_cell_attach_data(&modem, a0) == 0);
    printf("attach data=%s active=%d\n", qeaf_cell_data_name(modem.data),
           (int)modem.apn_active);
    CHECK(qeaf_cell_data_connected(&modem) == 0);
    printf("connected data=%s\n", qeaf_cell_data_name(modem.data));
    CHECK(qeaf_cell_ims_register(&modem, 1) == 0);
    printf("ims data=%s vowifi=%u\n", qeaf_cell_ims_name(modem.ims),
           (unsigned)modem.vowifi);
    CHECK(qeaf_cell_ims_registered(&modem) == 0);
    printf("ims-up ims=%s\n", qeaf_cell_ims_name(modem.ims));
    CHECK(qeaf_cell_handover(&modem, 0) == 0);
    printf("handover vowifi=%u n=%u\n", (unsigned)modem.vowifi,
           (unsigned)modem.handovers);

    CHECK(qeaf_cell_incoming(&modem, "+84900000000") == 0);
    printf("incoming call=%s\n", qeaf_cell_call_name(modem.call));
    CHECK(qeaf_cell_answer(&modem) == 0);
    printf("answer call=%s\n", qeaf_cell_call_name(modem.call));
    CHECK(qeaf_cell_hold(&modem) == 0);
    printf("hold call=%s\n", qeaf_cell_call_name(modem.call));
    CHECK(qeaf_cell_hold(&modem) == 0);
    printf("unhold call=%s\n", qeaf_cell_call_name(modem.call));
    qeaf_cell_hangup(&modem);
    printf("hangup call=%s\n", qeaf_cell_call_name(modem.call));

    CHECK(qeaf_cell_dial(&modem, "123") == 0);
    printf("dial call=%s calls=%u\n", qeaf_cell_call_name(modem.call),
           (unsigned)modem.calls);
    printf("c-only dial number=%s\n", modem.number);
    qeaf_cell_hangup(&modem);

    CHECK(qeaf_cell_send_sms(&modem, 12) == 0);
    CHECK(qeaf_cell_receive_sms(&modem, 20) == 0);
    printf("sms sent=%u received=%u up=%u down=%u\n",
           (unsigned)modem.sms_sent, (unsigned)modem.sms_received,
           (unsigned)modem.bytes_up, (unsigned)modem.bytes_down);
    qeaf_cell_tick(&modem, 1000);
    printf("tick connected_ms=%u\n", (unsigned)modem.connected_ms);

    CHECK(qeaf_cell_register(&modem, other, QEAF_CELL_RAT_NR) ==
          QEAF_CELL_REG_ROAMING);
    printf("roaming reg=%s roaming=%u\n", qeaf_cell_reg_name(modem.reg),
           (unsigned)modem.roaming);
    qeaf_cell_register_denied(&modem);
    printf("denied reg=%s data=%s dropped=%u\n", qeaf_cell_reg_name(modem.reg),
           qeaf_cell_data_name(modem.data), (unsigned)modem.dropped);

    char smdp[QEAF_CELL_TEXT];
    char matching[QEAF_CELL_TEXT];
    int ok = qeaf_cell_parse_activation_code("LPA:1$smdp.example.com$MATCH-42",
                                            smdp, sizeof(smdp), matching,
                                            sizeof(matching));
    CHECK(ok == 1);
    int32_t profile = qeaf_cell_add_profile(&modem, "8985231234567890123",
                                           "Lab", smdp);
    CHECK(qeaf_cell_enable_profile(&modem, profile) == 0);
    printf("c-only esim ok=%d smdp=%s matching=%s profile=%d state=%u sim=%s\n",
           ok, smdp, matching, (int)profile,
           (unsigned)modem.profiles[profile].state,
           qeaf_cell_sim_name(modem.sim));
    printf("c-only apn0=%s/%s apn1=%s/%s\n", modem.apns[0].name,
           modem.apns[0].apn, modem.apns[1].name, modem.apns[1].apn);

    CHECK(qeaf_cell_emergency(&modem, "112") == 0);
    printf("emergency reg=%s call=%s\n", qeaf_cell_reg_name(modem.reg),
           qeaf_cell_call_name(modem.call));

    qeaf_cell_ims_deregister(&modem);
    printf("ims-down ims=%s\n", qeaf_cell_ims_name(modem.ims));
    qeaf_cell_detach_data(&modem);
    printf("detach data=%s\n", qeaf_cell_data_name(modem.data));
    qeaf_cell_remove_sim(&modem);
    printf("remove sim=%s reg=%s\n", qeaf_cell_sim_name(modem.sim),
           qeaf_cell_reg_name(modem.reg));

    /* driver alignment (drv-telephony / drv-audio) */
    printf("modem-steps");
    for(uint8_t step = QEAF_CELL_MODEM_POWER_RAILS;
        step != QEAF_CELL_MODEM_NONE; step = qeaf_cell_modem_next(step))
        printf(" %s", qeaf_cell_modem_step_name(step));
    printf("\n");

    qeaf_cell_call_t call = qeaf_cell_call_init();
    printf("call init state=%s id=%d\n", qeaf_cell_call_name(call.state),
           (int)call.id);
    printf("call dial=%s\n", qeaf_cell_call_name(
        (uint8_t)qeaf_cell_call_handle(&call, QEAF_CELL_EVENT_DIAL, 7)));
    printf("call alerting=%s\n", qeaf_cell_call_name(
        (uint8_t)qeaf_cell_call_handle(&call, QEAF_CELL_EVENT_REMOTE_ALERTING, 7)));
    printf("call accept=%s\n", qeaf_cell_call_name(
        (uint8_t)qeaf_cell_call_handle(&call, QEAF_CELL_EVENT_ACCEPT, 7)));
    printf("call hold=%s\n", qeaf_cell_call_name(
        (uint8_t)qeaf_cell_call_handle(&call, QEAF_CELL_EVENT_HOLD, 7)));
    printf("call resume=%s\n", qeaf_cell_call_name(
        (uint8_t)qeaf_cell_call_handle(&call, QEAF_CELL_EVENT_RESUME, 7)));
    CHECK(qeaf_cell_call_mute(&call, 1) == 0);
    printf("call mute=%u\n", (unsigned)call.muted);
    printf("call hangup=%s\n", qeaf_cell_call_name(
        (uint8_t)qeaf_cell_call_handle(&call, QEAF_CELL_EVENT_HANGUP, 7)));
    printf("call invalid=%d\n",
           qeaf_cell_call_handle(&call, QEAF_CELL_EVENT_ACCEPT, 1));
    printf("call event-name=%s\n",
           qeaf_cell_call_event_name(QEAF_CELL_EVENT_ACCEPT));
    qeaf_cell_call_reset(&call);

    printf("jack 10=%s 100=%s 2000=%s\n",
           qeaf_cell_jack_name(qeaf_cell_jack_classify(10)),
           qeaf_cell_jack_name(qeaf_cell_jack_classify(100)),
           qeaf_cell_jack_name(qeaf_cell_jack_classify(2000)));
    printf("jack-button 50=%d 150=%d 400=%d 600=%d 900=%d\n",
           (int)qeaf_cell_jack_button(50), (int)qeaf_cell_jack_button(150),
           (int)qeaf_cell_jack_button(400), (int)qeaf_cell_jack_button(600),
           (int)qeaf_cell_jack_button(900));
    uint8_t applied = qeaf_cell_apply_jack(&modem, 100);
    printf("jack-apply jack=%s route=%s\n", qeaf_cell_jack_name(applied),
           qeaf_cell_route_name(modem.audio_route));
    printf("qmi uim=%u voice=%u wds=%u wms=%u dms=%u\n",
           (unsigned)QEAF_CELL_QMI_UIM, (unsigned)QEAF_CELL_QMI_VOICE,
           (unsigned)QEAF_CELL_QMI_WDS, (unsigned)QEAF_CELL_QMI_WMS,
           (unsigned)QEAF_CELL_QMI_DMS);
    printf("audio debounce=%u none=%s\n", (unsigned)QEAF_CELL_MBHC_DEBOUNCE_MS,
           qeaf_cell_jack_name(QEAF_CELL_JACK_NONE));
    qeaf_cell_set_audio_route(&modem, QEAF_CELL_ROUTE_SPEAKER);
    printf("audio route speaker=%s\n",
           qeaf_cell_route_name(modem.audio_route));
    printf("sms-encoding gsm7=%s ucs2=%s\n",
           qeaf_cell_sms_encoding_name(QEAF_CELL_SMS_GSM7),
           qeaf_cell_sms_encoding_name(QEAF_CELL_SMS_UCS2));

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
