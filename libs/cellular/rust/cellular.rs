//! cellular.rs - `no_std` reference for `qeaf_cellular.h`.
//!
//! Mirrors the portable mobile-network model: PLMN formatting and the 3GPP
//! ePDG FQDN, RAT/registration/SIM/data/IMS/call names, RSRP bars, and the
//! modem state machine (SIM, network selection, packet data, IMS, calls,
//! SMS, airplane mode, counters). Text fields such as APN names and eSIM
//! profiles stay in the C header; this reference keeps the state machine.

pub const TEST_MCC: u16 = 1;
pub const TEST_MNC: u16 = 1;

pub const RAT_NONE: u8 = 0;
pub const RAT_GSM: u8 = 1;
pub const RAT_UMTS: u8 = 2;
pub const RAT_LTE: u8 = 3;
pub const RAT_NR: u8 = 4;

pub const REG_DEREGISTERED: u8 = 0;
pub const REG_SEARCHING: u8 = 1;
pub const REG_HOME: u8 = 2;
pub const REG_ROAMING: u8 = 3;
pub const REG_DENIED: u8 = 4;
pub const REG_EMERGENCY: u8 = 5;

pub const SIM_ABSENT: u8 = 0;
pub const SIM_PIN_REQUIRED: u8 = 1;
pub const SIM_PUK_REQUIRED: u8 = 2;
pub const SIM_READY: u8 = 3;
pub const SIM_BLOCKED: u8 = 4;

pub const DATA_DISCONNECTED: u8 = 0;
pub const DATA_CONNECTING: u8 = 1;
pub const DATA_CONNECTED: u8 = 2;
pub const DATA_SUSPENDED: u8 = 3;

pub const IMS_DOWN: u8 = 0;
pub const IMS_REGISTERING: u8 = 1;
pub const IMS_REGISTERED: u8 = 2;

pub const CALL_IDLE: u8 = 0;
pub const CALL_DIALING: u8 = 1;
pub const CALL_RINGING: u8 = 2;
pub const CALL_ACTIVE: u8 = 3;
pub const CALL_HOLD: u8 = 4;
pub const CALL_ALERTING: u8 = 5;
pub const CALL_DISCONNECTED: u8 = 6;

#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Plmn {
    pub mcc: u16,
    pub mnc: u16,
    pub mnc_digits: u8,
}

fn put_padded(out: &mut [u8], at: usize, value: u16, digits: usize) -> usize {
    let mut value = value;
    let mut tmp = [b'0'; 5];
    let digits = if digits == 0 || digits > 5 { 1 } else { digits };
    let mut i = digits;
    while i > 0 {
        i -= 1;
        tmp[i] = b'0' + (value % 10) as u8;
        value /= 10;
    }
    let mut pos = at;
    let mut i = 0;
    while i < digits {
        if let Some(slot) = out.get_mut(pos) {
            *slot = tmp[i];
            pos += 1;
        }
        i += 1;
    }
    pos
}

impl Plmn {
    pub fn new(mcc: u16, mnc: u16, mnc_digits: u8) -> Self {
        Plmn { mcc, mnc, mnc_digits: if mnc_digits == 3 { 3 } else { 2 } }
    }

    pub fn is_test(&self) -> bool {
        self.mcc == TEST_MCC && self.mnc == TEST_MNC
    }

    pub fn same_network(&self, other: &Self) -> bool {
        self.mcc == other.mcc && self.mnc == other.mnc
    }

    /// Writes "001-01"; returns the number of bytes written.
    pub fn text(&self, out: &mut [u8]) -> usize {
        let mut pos = put_padded(out, 0, self.mcc, 3);
        if let Some(slot) = out.get_mut(pos) {
            *slot = b'-';
            pos += 1;
        }
        put_padded(out, pos, self.mnc, if self.mnc_digits == 3 { 3 } else { 2 })
    }

    /// Writes "00101"; returns the number of bytes written.
    pub fn digits(&self, out: &mut [u8]) -> usize {
        let pos = put_padded(out, 0, self.mcc, 3);
        put_padded(out, pos, self.mnc, if self.mnc_digits == 3 { 3 } else { 2 })
    }

    /// Writes the 3GPP ePDG FQDN, always with a three-digit MNC.
    pub fn epdg_fqdn(&self, out: &mut [u8]) -> usize {
        let mut pos = 0;
        for part in ["epdg.epc.mnc"] {
            for &byte in part.as_bytes() {
                if let Some(slot) = out.get_mut(pos) {
                    *slot = byte;
                    pos += 1;
                }
            }
        }
        pos = put_padded(out, pos, self.mnc, 3);
        for &byte in ".mcc".as_bytes() {
            if let Some(slot) = out.get_mut(pos) {
                *slot = byte;
                pos += 1;
            }
        }
        pos = put_padded(out, pos, self.mcc, 3);
        for &byte in ".pub.3gppnetwork.org".as_bytes() {
            if let Some(slot) = out.get_mut(pos) {
                *slot = byte;
                pos += 1;
            }
        }
        pos
    }
}

pub fn rat_name(rat: u8) -> &'static str {
    match rat {
        RAT_GSM => "GSM",
        RAT_UMTS => "UMTS",
        RAT_LTE => "LTE",
        RAT_NR => "NR",
        _ => "none",
    }
}

pub fn rat_generation(rat: u8) -> i32 {
    match rat {
        RAT_GSM => 2,
        RAT_UMTS => 3,
        RAT_LTE => 4,
        RAT_NR => 5,
        _ => 0,
    }
}

pub fn reg_name(reg: u8) -> &'static str {
    match reg {
        REG_SEARCHING => "searching",
        REG_HOME => "home",
        REG_ROAMING => "roaming",
        REG_DENIED => "denied",
        REG_EMERGENCY => "emergency",
        _ => "deregistered",
    }
}

pub fn sim_name(sim: u8) -> &'static str {
    match sim {
        SIM_PIN_REQUIRED => "pin-required",
        SIM_PUK_REQUIRED => "puk-required",
        SIM_READY => "ready",
        SIM_BLOCKED => "blocked",
        _ => "absent",
    }
}

pub fn data_name(data: u8) -> &'static str {
    match data {
        DATA_CONNECTING => "connecting",
        DATA_CONNECTED => "connected",
        DATA_SUSPENDED => "suspended",
        _ => "disconnected",
    }
}

pub fn ims_name(ims: u8) -> &'static str {
    match ims {
        IMS_REGISTERING => "registering",
        IMS_REGISTERED => "registered",
        _ => "down",
    }
}

pub fn call_name(call: u8) -> &'static str {
    match call {
        CALL_DIALING => "dialing",
        CALL_RINGING => "ringing",
        CALL_ACTIVE => "active",
        CALL_HOLD => "hold",
        CALL_ALERTING => "alerting",
        CALL_DISCONNECTED => "disconnected",
        _ => "idle",
    }
}

pub fn signal_bars(rsrp_dbm: i32) -> i32 {
    if rsrp_dbm >= -80 {
        5
    } else if rsrp_dbm >= -90 {
        4
    } else if rsrp_dbm >= -100 {
        3
    } else if rsrp_dbm >= -110 {
        2
    } else if rsrp_dbm >= -120 {
        1
    } else {
        0
    }
}

pub fn signal_label(bars: i32) -> &'static str {
    if bars >= 4 {
        "good"
    } else if bars >= 2 {
        "fair"
    } else if bars >= 1 {
        "weak"
    } else {
        "none"
    }
}

#[derive(Clone, Copy)]
pub struct Modem {
    pub home: Plmn,
    pub serving: Plmn,
    pub rat: u8,
    pub reg: u8,
    pub sim: u8,
    pub data: u8,
    pub ims: u8,
    pub call: u8,
    pub vowifi: bool,
    pub roaming: bool,
    pub airplane: bool,
    pub bars: i32,
    pub rsrp_dbm: i32,
    pub rsrq_db: i32,
    pub sinr_db: i32,
    pub apn_count: i32,
    pub apn_active: i32,
    pub sms_sent: u32,
    pub sms_received: u32,
    pub calls: u32,
    pub dropped: u32,
    pub handovers: u32,
    pub connected_ms: u64,
    pub bytes_up: u32,
    pub bytes_down: u32,
    pub audio_route: u8,
}

impl Modem {
    pub fn new(home: Plmn) -> Self {
        Modem {
            home,
            serving: Plmn::new(0, 0, 2),
            rat: RAT_NONE,
            reg: REG_DEREGISTERED,
            sim: SIM_ABSENT,
            data: DATA_DISCONNECTED,
            ims: IMS_DOWN,
            call: CALL_IDLE,
            vowifi: false,
            roaming: false,
            airplane: false,
            bars: 0,
            rsrp_dbm: -140,
            rsrq_db: 0,
            sinr_db: 0,
            apn_count: 0,
            apn_active: -1,
            sms_sent: 0,
            sms_received: 0,
            calls: 0,
            dropped: 0,
            handovers: 0,
            connected_ms: 0,
            bytes_up: 0,
            bytes_down: 0,
            audio_route: ROUTE_EARPIECE,
        }
    }

    pub fn radio_off(&mut self) {
        self.serving = Plmn::new(0, 0, 2);
        self.reg = REG_DEREGISTERED;
        self.rat = RAT_NONE;
        self.bars = 0;
        self.data = DATA_DISCONNECTED;
        self.ims = IMS_DOWN;
        self.vowifi = false;
        self.call = CALL_IDLE;
        self.apn_active = -1;
    }

    pub fn airplane(&mut self, enabled: bool) {
        self.airplane = enabled;
        if enabled {
            self.radio_off();
        }
    }

    pub fn insert_sim(&mut self, pin_required: bool) -> i32 {
        self.sim = if pin_required { SIM_PIN_REQUIRED } else { SIM_READY };
        0
    }

    pub fn unlock_sim(&mut self, pin_correct: bool) -> i32 {
        if self.sim != SIM_PIN_REQUIRED {
            return -1;
        }
        if !pin_correct {
            self.sim = SIM_PUK_REQUIRED;
            return -1;
        }
        self.sim = SIM_READY;
        0
    }

    pub fn remove_sim(&mut self) {
        self.sim = SIM_ABSENT;
        self.radio_off();
    }

    pub fn scan(&mut self) -> i32 {
        if self.sim != SIM_READY || self.airplane {
            return -1;
        }
        self.reg = REG_SEARCHING;
        self.serving = Plmn::new(0, 0, 2);
        0
    }

    pub fn register(&mut self, plmn: Plmn, rat: u8) -> i32 {
        if self.sim != SIM_READY || self.airplane {
            return -1;
        }
        self.serving = plmn;
        self.rat = rat;
        self.roaming = !plmn.same_network(&self.home);
        self.reg = if self.roaming { REG_ROAMING } else { REG_HOME };
        self.reg as i32
    }

    pub fn register_denied(&mut self) {
        self.reg = REG_DENIED;
        self.data = DATA_DISCONNECTED;
        self.ims = IMS_DOWN;
        self.vowifi = false;
        if self.call != CALL_IDLE {
            self.dropped += 1;
            self.call = CALL_IDLE;
        }
    }

    pub fn signal(&mut self, rsrp_dbm: i32, rsrq_db: i32, sinr_db: i32) {
        self.rsrp_dbm = rsrp_dbm;
        self.rsrq_db = rsrq_db;
        self.sinr_db = sinr_db;
        self.bars = signal_bars(rsrp_dbm);
    }

    pub fn add_apn(&mut self) -> i32 {
        let index = self.apn_count;
        self.apn_count += 1;
        index
    }

    pub fn attach_data(&mut self, index: i32) -> i32 {
        if index < 0 || index >= self.apn_count {
            return -1;
        }
        if self.reg != REG_HOME && self.reg != REG_ROAMING {
            return -1;
        }
        self.apn_active = index;
        self.data = DATA_CONNECTING;
        0
    }

    pub fn data_connected(&mut self) -> i32 {
        if self.data != DATA_CONNECTING {
            return -1;
        }
        self.data = DATA_CONNECTED;
        0
    }

    pub fn detach_data(&mut self) {
        self.apn_active = -1;
        self.data = DATA_DISCONNECTED;
        self.ims = IMS_DOWN;
        self.vowifi = false;
    }

    pub fn ims_register(&mut self, vowifi: bool) -> i32 {
        if self.data != DATA_CONNECTED {
            return -1;
        }
        self.ims = IMS_REGISTERING;
        self.vowifi = vowifi;
        0
    }

    pub fn ims_registered(&mut self) -> i32 {
        if self.ims != IMS_REGISTERING {
            return -1;
        }
        self.ims = IMS_REGISTERED;
        0
    }

    pub fn ims_deregister(&mut self) {
        self.ims = IMS_DOWN;
        self.vowifi = false;
        self.call = CALL_IDLE;
    }

    pub fn handover(&mut self, to_vowifi: bool) -> i32 {
        if self.ims != IMS_REGISTERED {
            return -1;
        }
        self.vowifi = to_vowifi;
        self.handovers += 1;
        0
    }

    pub fn dial(&mut self) -> i32 {
        if self.ims != IMS_REGISTERED || self.call != CALL_IDLE {
            return -1;
        }
        self.call = CALL_DIALING;
        self.calls += 1;
        0
    }

    pub fn incoming(&mut self) -> i32 {
        if self.call != CALL_IDLE {
            return -1;
        }
        self.call = CALL_RINGING;
        0
    }

    pub fn answer(&mut self) -> i32 {
        if self.call != CALL_RINGING {
            return -1;
        }
        self.call = CALL_ACTIVE;
        0
    }

    pub fn hold(&mut self) -> i32 {
        match self.call {
            CALL_ACTIVE => self.call = CALL_HOLD,
            CALL_HOLD => self.call = CALL_ACTIVE,
            _ => return -1,
        }
        0
    }

    pub fn hangup(&mut self) {
        self.call = CALL_IDLE;
    }

    pub fn emergency(&mut self) -> i32 {
        if self.call != CALL_IDLE {
            return -1;
        }
        self.reg = REG_EMERGENCY;
        self.call = CALL_DIALING;
        self.calls += 1;
        0
    }

    pub fn send_sms(&mut self, bytes: u32) -> i32 {
        if self.ims != IMS_REGISTERED || self.data != DATA_CONNECTED {
            return -1;
        }
        self.sms_sent += 1;
        self.bytes_up += bytes;
        0
    }

    pub fn receive_sms(&mut self, bytes: u32) -> i32 {
        if self.sim != SIM_READY {
            return -1;
        }
        self.sms_received += 1;
        self.bytes_down += bytes;
        0
    }

    pub fn tick(&mut self, dt_ms: u32) {
        if self.data == DATA_CONNECTED && !self.airplane {
            self.connected_ms += dt_ms as u64;
        }
    }

    pub fn set_audio_route(&mut self, route: u8) {
        if route <= ROUTE_BLUETOOTH {
            self.audio_route = route;
        }
    }

    pub fn apply_jack(&mut self, ohm: u32) -> u8 {
        let jack = jack_classify(ohm);
        if jack == JACK_HEADSET || jack == JACK_HEADPHONE {
            self.audio_route = ROUTE_HEADSET;
        } else {
            self.audio_route = ROUTE_EARPIECE;
        }
        jack
    }
}

// ===========================================================================
// OS driver alignment (drv-telephony / drv-audio on the Redmi Note 7 Pro)
// ===========================================================================

pub const QMI_UIM: u8 = 0x0b;
pub const QMI_VOICE: u8 = 0x09;
pub const QMI_WDS: u8 = 0x01;
pub const QMI_WMS: u8 = 0x05;
pub const QMI_DMS: u8 = 0x02;

pub const MODEM_POWER_RAILS: u8 = 0;
pub const MODEM_LOAD_FIRMWARE: u8 = 1;
pub const MODEM_AUTH_RESET: u8 = 2;
pub const MODEM_WAIT_READY: u8 = 3;
pub const MODEM_GLINK_EDGE: u8 = 4;
pub const MODEM_QMI_SERVICES: u8 = 5;
pub const MODEM_ONLINE: u8 = 6;
pub const MODEM_NONE: u8 = 0xff;

pub fn modem_step_name(step: u8) -> &'static str {
    match step {
        MODEM_POWER_RAILS => "power-rails",
        MODEM_LOAD_FIRMWARE => "load-firmware",
        MODEM_AUTH_RESET => "auth-reset",
        MODEM_WAIT_READY => "wait-ready",
        MODEM_GLINK_EDGE => "glink-edge",
        MODEM_QMI_SERVICES => "qmi-services",
        MODEM_ONLINE => "online",
        _ => "none",
    }
}

pub fn modem_next(step: u8) -> u8 {
    if step >= MODEM_ONLINE {
        MODEM_NONE
    } else {
        step + 1
    }
}

pub const EVENT_DIAL: u8 = 0;
pub const EVENT_INCOMING: u8 = 1;
pub const EVENT_REMOTE_ALERTING: u8 = 2;
pub const EVENT_REMOTE_ANSWERED: u8 = 3;
pub const EVENT_ACCEPT: u8 = 4;
pub const EVENT_REJECT: u8 = 5;
pub const EVENT_HANGUP: u8 = 6;
pub const EVENT_HOLD: u8 = 7;
pub const EVENT_RESUME: u8 = 8;
pub const EVENT_REMOTE_HANGUP: u8 = 9;

#[derive(Clone, Copy)]
pub struct Call {
    pub state: u8,
    pub muted: bool,
    pub id: i32,
}

impl Call {
    pub fn new() -> Self {
        Call { state: CALL_IDLE, muted: false, id: -1 }
    }

    /// Same transition table as drv-telephony::Call::handle.
    pub fn handle(&mut self, event: u8, call_id: u8) -> i32 {
        let state = self.state;
        let next = match (state, event) {
            (CALL_IDLE, EVENT_DIAL) => {
                self.id = call_id as i32;
                CALL_DIALING
            }
            (CALL_IDLE, EVENT_INCOMING) => {
                self.id = call_id as i32;
                CALL_ALERTING
            }
            (CALL_DIALING, EVENT_REMOTE_ALERTING) => CALL_ALERTING,
            (CALL_DIALING, EVENT_REMOTE_ANSWERED)
            | (CALL_DIALING, EVENT_ACCEPT)
            | (CALL_ALERTING, EVENT_REMOTE_ANSWERED)
            | (CALL_ALERTING, EVENT_ACCEPT) => CALL_ACTIVE,
            (CALL_ALERTING, EVENT_REJECT) => CALL_DISCONNECTED,
            (CALL_ACTIVE, EVENT_HOLD) => CALL_HOLD,
            (CALL_HOLD, EVENT_RESUME) => CALL_ACTIVE,
            (CALL_DIALING, EVENT_HANGUP)
            | (CALL_DIALING, EVENT_REMOTE_HANGUP)
            | (CALL_ALERTING, EVENT_HANGUP)
            | (CALL_ALERTING, EVENT_REMOTE_HANGUP)
            | (CALL_ACTIVE, EVENT_HANGUP)
            | (CALL_ACTIVE, EVENT_REMOTE_HANGUP)
            | (CALL_HOLD, EVENT_HANGUP)
            | (CALL_HOLD, EVENT_REMOTE_HANGUP) => CALL_DISCONNECTED,
            (CALL_DISCONNECTED, _) => CALL_DISCONNECTED,
            _ => return -1,
        };
        self.state = next;
        next as i32
    }

    pub fn set_muted(&mut self, muted: bool) -> i32 {
        if self.state != CALL_ACTIVE {
            return -1;
        }
        self.muted = muted;
        0
    }

    pub fn reset(&mut self) {
        self.state = CALL_IDLE;
        self.id = -1;
        self.muted = false;
    }
}

pub fn event_name(event: u8) -> &'static str {
    match event {
        EVENT_DIAL => "dial",
        EVENT_INCOMING => "incoming",
        EVENT_REMOTE_ALERTING => "remote-alerting",
        EVENT_REMOTE_ANSWERED => "remote-answered",
        EVENT_ACCEPT => "accept",
        EVENT_REJECT => "reject",
        EVENT_HANGUP => "hangup",
        EVENT_HOLD => "hold",
        EVENT_RESUME => "resume",
        EVENT_REMOTE_HANGUP => "remote-hangup",
        _ => "unknown",
    }
}

pub const JACK_NONE: u8 = 0;
pub const JACK_HEADPHONE: u8 = 1;
pub const JACK_HEADSET: u8 = 2;
pub const JACK_LINE_OUT: u8 = 3;
pub const MBHC_DEBOUNCE_MS: u32 = 500;

pub fn jack_classify(ohm: u32) -> u8 {
    if ohm <= 30 {
        JACK_LINE_OUT
    } else if ohm < 1500 {
        JACK_HEADSET
    } else {
        JACK_HEADPHONE
    }
}

pub fn jack_button(ohm: u32) -> i32 {
    const BANDS: [(u32, u32); 4] = [(0, 70), (100, 200), (300, 450), (550, 750)];
    for (index, (low, high)) in BANDS.iter().enumerate() {
        if ohm >= *low && ohm <= *high {
            return index as i32;
        }
    }
    -1
}

pub fn jack_name(jack: u8) -> &'static str {
    match jack {
        JACK_HEADPHONE => "headphone",
        JACK_HEADSET => "headset",
        JACK_LINE_OUT => "line-out",
        _ => "none",
    }
}

pub const ROUTE_EARPIECE: u8 = 0;
pub const ROUTE_SPEAKER: u8 = 1;
pub const ROUTE_HEADSET: u8 = 2;
pub const ROUTE_BLUETOOTH: u8 = 3;

pub fn route_name(route: u8) -> &'static str {
    match route {
        ROUTE_SPEAKER => "speaker",
        ROUTE_HEADSET => "headset",
        ROUTE_BLUETOOTH => "bluetooth",
        _ => "earpiece",
    }
}

pub const SMS_GSM7: u8 = 0;
pub const SMS_UCS2: u8 = 1;

pub fn sms_encoding_name(encoding: u8) -> &'static str {
    if encoding == SMS_UCS2 { "ucs2" } else { "gsm7" }
}
