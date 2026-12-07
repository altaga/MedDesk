import type { Snapshot } from "../api";
import { instrumentState, INSTRUMENTS, signalOf, sourceOf, type Instrument } from "../instruments";
import { formatMs } from "../useEvents";
import type { History } from "../useHistory";
import type { WaveStore } from "../waveStore";
import { Motion } from "./Motion";
import { Status } from "./Status";
import { Trend } from "./Trend";
import { Waveform } from "./Waveform";

const WORDS = { receiving: "Receiving", unavailable: "Unavailable", "no-data": "No data" } as const;

function Header({ snapshot, instrument }: { snapshot: Snapshot | null; instrument: Instrument }) {
  const state = instrumentState(snapshot, instrument);
  const source = sourceOf(snapshot, instrument);
  return (
    <header>
      <h2>{instrument.label}</h2>
      <Status tone={state === "receiving" ? "ok" : state === "unavailable" ? "bad" : "wait"}>{WORDS[state]}</Status>
      {/* Where the data comes from is declared by the instrument protocol itself. */}
      {source && <span className="source">Source: {source.simulated ? "simulator" : "instrument"}</span>}
    </header>
  );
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

function age(ms: number): string {
  return ms < 2000 ? "just now" : `${Math.round(ms / 1000)} s ago`;
}

/** Each stream shows the process that owns it, so a fault and its recovery are visible where it matters. */
function Adapter({ snapshot, instrument, history }: { snapshot: Snapshot | null; instrument: Instrument; history: History }) {
  const service = snapshot?.services.find((s) => s.name === instrument.service);
  const seen = history.lastReceived[instrument.id];
  const silent = snapshot && instrumentState(snapshot, instrument) !== "receiving" && seen !== undefined
    ? Math.floor((performance.now() - seen) / 1000) : null;
  return (
    <footer className="adapter">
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

export function Streams({ snapshot, wave, history }: { snapshot: Snapshot | null; wave: WaveStore; history: History }) {
  const [ecg, spo2, nibp, motion] = INSTRUMENTS;
  const rate = signalOf(snapshot, "heart_rate");
  const saturation = signalOf(snapshot, "spo2");
  const systolic = signalOf(snapshot, "nibp_systolic");
  const high = whole(systolic?.value);
  const low = whole(signalOf(snapshot, "nibp_diastolic")?.value);
  const pressure = high && low ? `${high}/${low}` : null;
  const ecgState = instrumentState(snapshot, ecg);

  const spo2State = instrumentState(snapshot, spo2);

  return (
    <div className="monitor">
      <section className="panel row" data-param="ecg" data-state={ecgState}>
        <Header snapshot={snapshot} instrument={ecg} />
        <div className="visual">
          <div className="trace">
            <Waveform store={wave} label={`ECG waveform, last 6 seconds: ${WORDS[ecgState].toLowerCase()}`} />
            {ecgState !== "receiving" && (
              <p className="veil">{ecgState === "no-data" ? "Waiting for ECG data…" : "ECG data unavailable"}</p>
            )}
          </div>
          <p className="caption">Last 6 s · vertical lines every 1 s · bar marks 1 mV · not a calibrated ECG</p>
        </div>
        <div className="numeric">
          <Value param="HR" unit="bpm" text={whole(rate?.value)} />
          {snapshot && <Trend points={history.trends.heart_rate} label="Heart rate" unit="bpm" current={ecgState === "receiving"} />}
        </div>
        <Adapter snapshot={snapshot} instrument={ecg} history={history} />
      </section>
      <section className="panel row" data-param="spo2" data-state={spo2State}>
        <Header snapshot={snapshot} instrument={spo2} />
        <div className="visual">
          {snapshot && <Trend points={history.trends.spo2} label="Oxygen saturation" unit="%" current={spo2State === "receiving"} />}
        </div>
        <div className="numeric">
          <Value param="SpO₂" unit="%" text={whole(saturation?.value)} />
          <p className="caption">Oxygen saturation</p>
        </div>
        <Adapter snapshot={snapshot} instrument={spo2} history={history} />
      </section>
      <section className="panel row" data-param="motion" data-state={instrumentState(snapshot, motion)}>
        <Header snapshot={snapshot} instrument={motion} />
        <Motion snapshot={snapshot} />
        <Adapter snapshot={snapshot} instrument={motion} history={history} />
      </section>
      <section className="panel row compact" data-param="nibp" data-state={instrumentState(snapshot, nibp)}>
        <Header snapshot={snapshot} instrument={nibp} />
        <div className="visual">
          <p className="caption">
            Non-invasive, systolic over diastolic{pressure && systolic ? ` · measured ${age(systolic.age_ms)}` : ""}
          </p>
        </div>
        <div className="numeric">
          <Value param="NIBP" unit="mmHg" text={pressure} />
        </div>
        <Adapter snapshot={snapshot} instrument={nibp} history={history} />
      </section>
      <p className="caption legend">Motion is movement of the wireless sensor, not a vital sign.</p>
    </div>
  );
}
