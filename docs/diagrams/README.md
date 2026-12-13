# Diagrams

[`make.py`](make.py), with [`wiring.py`](wiring.py), draws every diagram from the numbers in the firmware, the configuration and the benchmarks. The
SVG is the master; the PNG is for pages that only take images.

| File | Shows |
| --- | --- |
| [connection](connection.png) | The whole set, wired |
| [wiring-ecg](wiring-ecg.png) | ECG 3 Click to TTGO, wire by wire |
| [wiring-spo2](wiring-spo2.png) | MAX30100 to TTGO, wire by wire |
| [architecture](architecture.png) | Processes, priorities and messages |
| [priority-inheritance](priority-inheritance.png) | Native message against sockets, queues and pipes under load |
| [recovery](recovery.png) | What happens after an adapter is killed |
