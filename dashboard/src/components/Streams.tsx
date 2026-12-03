import type { Snapshot } from "../api";
import { instrumentState, INSTRUMENTS, signalOf, sourceOf, type Instrument } from "../instruments";
import type { WaveStore } from "../waveStore";
import { Status } from "./Status";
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

export function Streams({ snapshot, wave }: { snapshot: Snapshot | null; wave: WaveStore }) {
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
        <div className="below">
          <span className="caption">Heart rate</span>
          <Value unit="bpm" text={whole(rate?.value)} />
        </div>
      </section>
      <section className="panel" data-state={instrumentState(snapshot, spo2)}>
        <Header snapshot={snapshot} instrument={spo2} />
        <Value unit="%" text={whole(saturation?.value)} />
        <p className="caption">Oxygen saturation</p>
      </section>
      <section className="panel" data-state={instrumentState(snapshot, nibp)}>
        <Header snapshot={snapshot} instrument={nibp} />
        <Value unit="mmHg" text={pressure} />
        <p className="caption">
          Non-invasive, systolic over diastolic{pressure && systolic ? ` · measured ${age(systolic.age_ms)}` : ""}
        </p>
      </section>
    </div>
  );
}
