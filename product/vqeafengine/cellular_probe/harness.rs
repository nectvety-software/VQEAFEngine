// Rust harness for cellular.rs: prints the same shared trace as probe.c.
mod cellular;

use cellular::*;

fn show(buf: &[u8], len: usize) -> &str {
    core::str::from_utf8(&buf[..len]).unwrap_or("?")
}

fn main() {
    let mut text = [0u8; 96];
    let mut digits = [0u8; 16];
    let mut fqdn = [0u8; 96];

    let test = Plmn::new(1, 1, 2);
    let n = test.text(&mut text);
    let d = test.digits(&mut digits);
    let f = test.epdg_fqdn(&mut fqdn);
    println!(
        "plmn text={} digits={} test={} epdg={}",
        show(&text, n),
        show(&digits, d),
        test.is_test() as u8,
        show(&fqdn, f)
    );

    let other = Plmn::new(310, 260, 3);
    let n = other.text(&mut text);
    let d = other.digits(&mut digits);
    let f = other.epdg_fqdn(&mut fqdn);
    println!(
        "plmn2 text={} digits={} test={} epdg={}",
        show(&text, n),
        show(&digits, d),
        other.is_test() as u8,
        show(&fqdn, f)
    );

    println!(
        "names rat={} gen={} reg={} sim={} data={} ims={} call={}",
        rat_name(RAT_NR),
        rat_generation(RAT_NR),
        reg_name(REG_HOME),
        sim_name(SIM_READY),
        data_name(DATA_CONNECTED),
        ims_name(IMS_REGISTERED),
        call_name(CALL_ACTIVE)
    );

    println!(
        "signal {}={}({}) {}={}({}) {}={}({})",
        -75,
        signal_bars(-75),
        signal_label(signal_bars(-75)),
        -105,
        signal_bars(-105),
        signal_label(signal_bars(-105)),
        -125,
        signal_bars(-125),
        signal_label(signal_bars(-125))
    );

    let mut modem = Modem::new(Plmn::new(1, 1, 2));
    println!(
        "init reg={} sim={} data={}",
        reg_name(modem.reg),
        sim_name(modem.sim),
        data_name(modem.data)
    );

    modem.airplane(true);
    println!(
        "airplane reg={} data={} bars={}",
        reg_name(modem.reg),
        data_name(modem.data),
        modem.bars
    );
    modem.airplane(false);

    let _ = modem.insert_sim(true);
    println!("insert pin={}", sim_name(modem.sim));
    let _ = modem.unlock_sim(false);
    println!("wrong-pin sim={}", sim_name(modem.sim));
    let _ = modem.insert_sim(false);
    println!("insert-ready sim={}", sim_name(modem.sim));

    let _ = modem.scan();
    println!("scan reg={}", reg_name(modem.reg));
    let _ = modem.register(test, RAT_LTE);
    println!(
        "register reg={} roaming={} rat={}",
        reg_name(modem.reg),
        modem.roaming as u8,
        rat_name(modem.rat)
    );
    modem.signal(-95, -10, 15);
    println!("signal bars={} label={}", modem.bars, signal_label(modem.bars));

    let a0 = modem.add_apn();
    let a1 = modem.add_apn();
    println!("apn count={} first={} second={}", modem.apn_count, a0, a1);
    let _ = modem.attach_data(a0);
    println!(
        "attach data={} active={}",
        data_name(modem.data),
        modem.apn_active
    );
    let _ = modem.data_connected();
    println!("connected data={}", data_name(modem.data));
    let _ = modem.ims_register(true);
    println!(
        "ims data={} vowifi={}",
        ims_name(modem.ims),
        modem.vowifi as u8
    );
    let _ = modem.ims_registered();
    println!("ims-up ims={}", ims_name(modem.ims));
    let _ = modem.handover(false);
    println!(
        "handover vowifi={} n={}",
        modem.vowifi as u8,
        modem.handovers
    );

    let _ = modem.incoming();
    println!("incoming call={}", call_name(modem.call));
    let _ = modem.answer();
    println!("answer call={}", call_name(modem.call));
    let _ = modem.hold();
    println!("hold call={}", call_name(modem.call));
    let _ = modem.hold();
    println!("unhold call={}", call_name(modem.call));
    modem.hangup();
    println!("hangup call={}", call_name(modem.call));

    let _ = modem.dial();
    println!(
        "dial call={} calls={}",
        call_name(modem.call),
        modem.calls
    );
    modem.hangup();

    let _ = modem.send_sms(12);
    let _ = modem.receive_sms(20);
    println!(
        "sms sent={} received={} up={} down={}",
        modem.sms_sent,
        modem.sms_received,
        modem.bytes_up,
        modem.bytes_down
    );
    modem.tick(1000);
    println!("tick connected_ms={}", modem.connected_ms);

    let _ = modem.register(other, RAT_NR);
    println!(
        "roaming reg={} roaming={}",
        reg_name(modem.reg),
        modem.roaming as u8
    );
    modem.register_denied();
    println!(
        "denied reg={} data={} dropped={}",
        reg_name(modem.reg),
        data_name(modem.data),
        modem.dropped
    );

    let _ = modem.emergency();
    println!(
        "emergency reg={} call={}",
        reg_name(modem.reg),
        call_name(modem.call)
    );

    modem.ims_deregister();
    println!("ims-down ims={}", ims_name(modem.ims));
    modem.detach_data();
    println!("detach data={}", data_name(modem.data));
    modem.remove_sim();
    println!(
        "remove sim={} reg={}",
        sim_name(modem.sim),
        reg_name(modem.reg)
    );

    print!("modem-steps");
    let mut step = MODEM_POWER_RAILS;
    while step != MODEM_NONE {
        print!(" {}", modem_step_name(step));
        step = modem_next(step);
    }
    println!();

    let mut call = Call::new();
    println!("call init state={} id={}", call_name(call.state), call.id);
    println!("call dial={}", call_name(call.handle(EVENT_DIAL, 7) as u8));
    println!(
        "call alerting={}",
        call_name(call.handle(EVENT_REMOTE_ALERTING, 7) as u8)
    );
    println!(
        "call accept={}",
        call_name(call.handle(EVENT_ACCEPT, 7) as u8)
    );
    println!("call hold={}", call_name(call.handle(EVENT_HOLD, 7) as u8));
    println!(
        "call resume={}",
        call_name(call.handle(EVENT_RESUME, 7) as u8)
    );
    let _ = call.set_muted(true);
    println!("call mute={}", call.muted as u8);
    println!(
        "call hangup={}",
        call_name(call.handle(EVENT_HANGUP, 7) as u8)
    );
    println!("call invalid={}", call.handle(EVENT_ACCEPT, 1));
    println!("call event-name={}", event_name(EVENT_ACCEPT));
    call.reset();

    println!(
        "jack 10={} 100={} 2000={}",
        jack_name(jack_classify(10)),
        jack_name(jack_classify(100)),
        jack_name(jack_classify(2000))
    );
    println!(
        "jack-button 50={} 150={} 400={} 600={} 900={}",
        jack_button(50),
        jack_button(150),
        jack_button(400),
        jack_button(600),
        jack_button(900)
    );
    let applied = modem.apply_jack(100);
    println!(
        "jack-apply jack={} route={}",
        jack_name(applied),
        route_name(modem.audio_route)
    );
    println!(
        "qmi uim={} voice={} wds={} wms={} dms={}",
        QMI_UIM, QMI_VOICE, QMI_WDS, QMI_WMS, QMI_DMS
    );
    println!(
        "audio debounce={} none={}",
        MBHC_DEBOUNCE_MS,
        jack_name(JACK_NONE)
    );
    modem.set_audio_route(ROUTE_SPEAKER);
    println!("audio route speaker={}", route_name(modem.audio_route));
    println!(
        "sms-encoding gsm7={} ucs2={}",
        sms_encoding_name(SMS_GSM7),
        sms_encoding_name(SMS_UCS2)
    );

    println!("ALL PASS");
}
