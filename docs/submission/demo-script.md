> ⚠️ **HACKATHON PROTOTYPE — PROOF OF CONCEPT ONLY.**
> MedDesk is **not certified, cleared or approved by any medical or regulatory agency**. It is **not a
> medical device**, has not been clinically validated, and must **not** be used on patients or for any
> clinical decision. It exists only as a proof of concept for the QNX Global Hackathon 2026.

# Demo video script

About three minutes. Check the current hackathon rules for the length limit before editing.
Record every result live; do not paste in output from another run. All instruments are simulators, the
dashboard shows that from the protocol identity, and the narration must say it too.

## Setup (not filmed)

On the target, from the repository copy, with the services built:

```sh
sudo sh scripts/install.sh
sudo /usr/local/meddesk/bin/meddesk-supervisor --config config/system.example.conf --bin /usr/local/meddesk/bin --fault-injection
```

On the computer that records the video:

```sh
ssh -L 8080:127.0.0.1:8080 <target>                       # keep open; dashboard at http://localhost:8080
cd simulators && python -m meddesk_sim --host <target address> --duration 600
```

Sign in with the operator key (`sudo cat data/secrets/operator.key` on the target). **Never show the key
or the terminal that printed it on camera.**

## Scenes

| # | Time | Picture | Action | Narration |
| --- | --- | --- | --- | --- |
| 0 | first 5 s, before the clock starts | Full-screen card | none | Show and read: "Hackathon prototype. Proof of concept only. Not certified or approved by any medical or regulatory agency. Not for clinical use." |
| 1 | 0:00–0:15 | Dashboard, three live streams | none | "What happens when one medical device fails? Should the entire system fail with it?" |
| 2 | 0:15–0:40 | Pi and dashboard | point at the summary line, "Source: simulator" and the processes panel | "MedDesk is a research gateway on QNX and a Raspberry Pi 5. Three simulated instruments, one isolated process for each." |
| 3 | 0:40–1:05 | Dashboard | **Kill** the ECG adapter, then point at its restart count and recovery time | "I kill the ECG process. The supervisor restarts it. SpO₂ and blood pressure never stop. ECG samples sent while it is down are lost, and the gap is visible in the recording." |
| 4 | 1:05–1:25 | Dashboard | **Freeze** the SpO₂ adapter | "A hung process is worse than a dead one. Its value is removed, not frozen on screen, and the supervisor replaces it." |
| 5 | 1:25–1:45 | Dashboard and simulator terminal | restart the simulator with `--ecg-pause 10 25` beforehand, so the ECG goes silent on cue | "Now the instrument itself goes quiet. Within two seconds the number disappears and the stream says unavailable." |
| 6 | 1:45–2:20 | Terminal on the target | run the [priority inheritance example](../codelab/priority-inheritance/) | "Why QNX. A low-priority server, a busy load in between, an urgent client. With QNX native messages the server inherits the client's priority. Over a socket, the same request waits until the load ends." |
| 7 | 2:20–2:45 | Terminal and dashboard | `sudo sh tests/benchmarks/target.sh offline 60`, then `... internet` | "I cut the internet. Acquisition, the dashboard on the local link and local recording carry on." |
| 8 | 2:45–3:00 | Table from [benchmarks.md](../benchmarks.md) | none | "These are measured, including where we are limited. MedDesk is a prototype, not a medical device." |

## Before publishing

- The **load button** in the dashboard runs below every service, so it shows that ordinary busy work does
  not disturb acquisition. A well configured Linux system can do that too; do not present it as the
  reason for QNX. Scene 6 is the QNX difference.
- Do not say "no data loss" about scene 3: it is zero only on the streams that were not killed.
- Check that no key, password, address or personal name is visible in any frame.
- Say only numbers that appear in [benchmarks.md](../benchmarks.md).
