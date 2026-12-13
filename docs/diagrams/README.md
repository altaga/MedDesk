# Diagrams

[`make.py`](make.py), with [`wiring.py`](wiring.py) and [`story.py`](story.py), draws every diagram from the numbers in the firmware, the configuration and the benchmarks. The
SVG is the master; the PNG is for pages that only take images.

| File | Shows |
| --- | --- |
| [connection](connection.png) | The whole set, wired |
| [wiring-ecg](wiring-ecg.png) | ECG 3 Click to TTGO, wire by wire |
| [wiring-spo2](wiring-spo2.png) | MAX30100 to TTGO, wire by wire |
| [architecture](architecture.png) | Processes, priorities and messages |
| [priority-inheritance](priority-inheritance.png) | Native message against sockets, queues and pipes under load |
| [recovery](recovery.png) | What happens after an adapter is killed |
| [ecg-signal](ecg-signal.png) | The ECG from the electrodes to the USB line |
| [spo2-light](spo2-light.png) | How two lights become a percentage |
| [instrument-states](instrument-states.png) | What each state means and what to do |
| [fixed-priority](fixed-priority.png) | Why the supervisor has a fixed priority |
| [kill-freeze](kill-freeze.png) | How a crash and a hang are noticed |
| [restart-linux-qnx](restart-linux-qnx.png) | Restart times on both systems |
| [web-path](web-path.png) | How a remote browser receives the readings |
| [signed-update](signed-update.png) | Checks on a new firmware |
| [diary](diary.png) | Build dates, from the commits |
