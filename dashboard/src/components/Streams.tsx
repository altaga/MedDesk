import type { Snapshot } from "../api";
import { conditionOf, CONDITIONS, hintOf, instrumentState, INSTRUMENTS, isFault, signalOf, sourceOf, type Instrument } from "../instruments";
import { formatMs } from "../useEvents";
import type { History } from "../useHistory";
import type { Link } from "../useLive";
import type { Waves } from "../waveStore";
import { Motion } from "./Motion";
import { Status } from "./Status";
import { Trend } from "./Trend";
import { Waveform } from "./Waveform";

function Header({ snapshot, instrument }: { snapshot: Snapshot | null; instrument: Instrument }) {
  const { word, tone } = CONDITIONS[conditionOf(snapshot, instrument)];
  const source = sourceOf(snapshot, instrument);
  return (
    <header>
      <h2>{instrument.label}</h2>
      {snapshot && <Status tone={tone}>{word}</Status>}
      {/* Where the data comes from is declared by the instrument protocol itself. */}
      {source && <span className="source">Source: {source.simulated ? "simulator" : "instrument"}</span>}
    </header>
  );
}

/** How the row looks: a fault is outlined, a bad signal keeps its curve readable. */
function look(snapshot: Snapshot | null, instrument: Instrument) {
  const condition = conditionOf(snapshot, instrument);
  return condition === "ok" || condition === "bad_signal" ? "receiving" : isFault(condition) ? "unavailable" : "no-data";
}

function Value({ text, unit, param }: { text: string | null; unit: string; param: string }) {
  return (
    <>
      <span className="param">{param} <span className="unit">{unit}</span></span>
      <p className="reading" data-empty={text === null}>
        <span className="number">{text ?? "—"}</span>
        <span className="hidden"> {unit}</span>
      </p>
    </>
  );
}

function whole(value: number | null | undefined): string | null {
  return value === null || value === undefined ? null : value.toFixed(0);
}

/** Each stream shows the process that owns it, so a fault and its recovery are visible where it matters. */
function Adapter({ snapshot, instrument, history }: { snapshot: Snapshot | null; instrument: Instrument; history: History }) {
  if (!snapshot) return null;     // nothing to say about the adapter until the gateway answers
  const service = snapshot.services.find((s) => s.name === instrument.service);
  const seen = history.lastReceived[instrument.id];
  const silent = instrumentState(snapshot, instrument) !== "receiving" && seen !== undefined
    ? Math.floor((performance.now() - seen) / 1000) : null;
  const hint = hintOf(conditionOf(snapshot, instrument), instrument);
  return (
    <footer className="adapter">
      {hint && <span className="hint">{hint}</span>}
      {silent !== null && silent > 0 && <span className="silent">No current data for {silent} s</span>}
      {service ? (
        <span className="caption">
          Adapter {service.state} · {service.restarts === 1 ? "1 restart" : `${service.restarts} restarts`}
          {service.last_recovery_ms !== null && ` · last recovery ${formatMs(service.last_recovery_ms)}`}
        </span>
      ) : <span className="caption">Adapter status unknown</span>}
    </footer>
  );
}

/** What a curve shows when there is nothing to draw: the gateway's silence first, then the instrument's state. */
function veil(snapshot: Snapshot | null, link: Link, condition: keyof typeof CONDITIONS, ok: string): string {
  if (!snapshot) return link === "lost" ? "No current data" : "Waiting for the gateway…";
  return condition === "ok" ? ok : CONDITIONS[condition].word;
}

export function Streams({ snapshot, link, waves, history }:
  { snapshot: Snapshot | null; link: Link; waves: Waves; history: History }) {
  const [ecg, spo2, motion] = INSTRUMENTS;
  const rate = signalOf(snapshot, "heart_rate");
  const saturation = signalOf(snapshot, "spo2");
  const heart = conditionOf(snapshot, ecg);
  const pulse = conditionOf(snapshot, spo2);
  const current = (name: "ecg_waveform" | "pleth_waveform") => {
    const signal = signalOf(snapshot, name);
    return !!signal && signal.quality !== "unavailable";
  };
  const beating = current("ecg_waveform") && heart !== "no_device";
  const pulsing = current("pleth_waveform") && pulse === "ok";

  return (
    <div className="monitor">
      <section className="panel row" data-param="ecg" data-state={look(snapshot, ecg)}>
        <Header snapshot={snapshot} instrument={ecg} />
        <div className="visual">
          <div className="trace" data-current={beating}>
            <Waveform curve="ecg" store={waves.ecg} label={`ECG waveform, last 6 seconds: ${beating ? "receiving" : "not current"}`} />
            {!beating && <p className="veil">{veil(snapshot, link, heart, "Waiting for ECG data…")}</p>}
          </div>
          <p className="caption">Last 6 s · grid lines 1 s apart · not a calibrated ECG</p>
        </div>
        <div className="numeric">
          <Value param="HR" unit="bpm" text={whole(rate?.value)} />
          {snapshot && <Trend points={history.trends.heart_rate} label="Heart rate" unit="bpm" current={heart === "ok"} />}
        </div>
        <Adapter snapshot={snapshot} instrument={ecg} history={history} />
      </section>
      <section className="panel row" data-param="spo2" data-state={look(snapshot, spo2)}>
        <Header snapshot={snapshot} instrument={spo2} />
        <div className="visual">
          <div className="trace" data-current={pulsing}>
            <Waveform curve="pleth" store={waves.pleth}
              label={`Pulse waveform, last 6 seconds: ${pulsing ? "receiving" : "not current"}`} />
            {!pulsing && <p className="veil">{veil(snapshot, link, pulse, "No pulse waveform from the sensor")}</p>}
          </div>
          <p className="caption">Pulse waveform, last 6 s · relative sensor units · not calibrated</p>
        </div>
        <div className="numeric">
          <Value param="SpO₂" unit="%" text={whole(saturation?.value)} />
          <p className="caption">Oxygen saturation</p>
        </div>
        <Adapter snapshot={snapshot} instrument={spo2} history={history} />
      </section>
      <section className="panel row" data-param="motion" data-state={look(snapshot, motion)}>
        <Header snapshot={snapshot} instrument={motion} />
        <Motion snapshot={snapshot} />
        <Adapter snapshot={snapshot} instrument={motion} history={history} />
      </section>
      <p className="caption legend">Motion is movement of the wireless sensor, not a vital sign. The movement model runs on the sensor; its output is shown as is and is not an assessment.</p>
    </div>
  );
}
