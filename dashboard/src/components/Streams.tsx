import type { Snapshot } from "../api";
import { instrumentState, INSTRUMENTS, signalOf, sourceOf, type Instrument } from "../instruments";
import { formatMs } from "../useEvents";
import type { History } from "../useHistory";
import type { WaveStore } from "../waveStore";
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

function Value({ text, unit }: { text: string | null; unit: string }) {
  return (
    <p className="reading" data-empty={text === null}>
      <span className="number">{text ?? "—"}</span>
      <span className="unit">{unit}</span>
    </p>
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
  const [ecg, spo2, nibp] = INSTRUMENTS;
  const rate = signalOf(snapshot, "heart_rate");
  const saturation = signalOf(snapshot, "spo2");
  const systolic = signalOf(snapshot, "nibp_systolic");
  const high = whole(systolic?.value);
  const low = whole(signalOf(snapshot, "nibp_diastolic")?.value);
  const pressure = high && low ? `${high}/${low}` : null;
  const ecgState = instrumentState(snapshot, ecg);

  return (
    <div className="streams">
      <section className="panel ecg" data-state={ecgState}>
        <Header snapshot={snapshot} instrument={ecg} />
        <div className="trace">
          <Waveform store={wave} label={`ECG waveform, last 6 seconds: ${WORDS[ecgState].toLowerCase()}`} />
          {ecgState !== "receiving" && (
            <p className="veil">{ecgState === "no-data" ? "Waiting for ECG data…" : "ECG data unavailable"}</p>
          )}
        </div>
        <p className="caption">Last 6 s · vertical lines every 1 s · bar marks 1 mV · not a calibrated ECG</p>
        <div className="below">
          <div className="rate">
            <span className="caption">Heart rate</span>
            {snapshot && <Trend points={history.trends.heart_rate} label="Heart rate" unit="bpm" current={ecgState === "receiving"} />}
          </div>
          <Value unit="bpm" text={whole(rate?.value)} />
        </div>
        <Adapter snapshot={snapshot} instrument={ecg} history={history} />
      </section>
      <section className="panel" data-state={instrumentState(snapshot, spo2)}>
        <Header snapshot={snapshot} instrument={spo2} />
        <Value unit="%" text={whole(saturation?.value)} />
        <p className="caption">Oxygen saturation</p>
        {snapshot && (
          <Trend points={history.trends.spo2} label="Oxygen saturation" unit="%"
            current={instrumentState(snapshot, spo2) === "receiving"} />
        )}
        <Adapter snapshot={snapshot} instrument={spo2} history={history} />
      </section>
      <section className="panel" data-state={instrumentState(snapshot, nibp)}>
        <Header snapshot={snapshot} instrument={nibp} />
        <Value unit="mmHg" text={pressure} />
        <p className="caption">
          Non-invasive, systolic over diastolic{pressure && systolic ? ` · measured ${age(systolic.age_ms)}` : ""}
        </p>
        <Adapter snapshot={snapshot} instrument={nibp} history={history} />
      </section>
    </div>
  );
}
