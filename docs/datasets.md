# Public datasets

No dataset is included in this repository. The replay tool reads files that you download yourself.

The current ECG and SpO₂ adapters read USB boards and no longer accept the replay; it was used with the earlier
TCP adapters.

## BIDMC PPG and Respiration Dataset (PhysioNet) 1.0.0

- Page: <https://physionet.org/content/bidmc/1.0.0/> (DOI 10.13026/C2208R)
- License stated on the page: Open Data Commons Attribution License v1.0. Attribution is required.
- Cite the original publication: Pimentel, M. A. F. et al., "Towards a Robust Estimation of Respiratory
  Rate from Pulse Oximeters", *IEEE Transactions on Biomedical Engineering* 64(8), 1914–1923,
  doi:10.1109/TBME.2016.2613124.
- Cite PhysioNet as the dataset page asks.
- Signals are sampled at 125 Hz and physiological parameters (heart rate, SpO₂) at 1 Hz. Each recording
  has `bidmc_##_Signals.csv` and `bidmc_##_Numerics.csv`; the full dataset is about 208 MB, one
  recording a few MB. It has no blood pressure.

Replay:

```sh
cd tests/simulators
python -m meddesk_sim.replay --host <gateway> --signals bidmc_01_Signals.csv --numerics bidmc_01_Numerics.csv
```

### Checked with a real record

On 2026-12-03, record `bidmc01` (`bidmc_01_Signals.csv`, `bidmc_01_Numerics.csv`) was replayed to the
Raspberry Pi for 482 s:

- The expected columns are present. The record header gives lead II in millivolts.
- Past 100 s the signal file prints times with so few digits that consecutive samples repeat a time. The
  replay therefore requires evenly spaced samples and uses that grid.
- 60 249 ECG samples and their heart rates, and 469 SpO₂ values, were recorded; compared one by one with
  the file, none differed. The replay starts the file again when it ends.
- Where the file has no SpO₂ value nothing is sent, and the stream was marked unavailable.

This checks the data path, not any clinical property. Replayed data is declared simulated.
