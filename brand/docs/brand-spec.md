# MedDesk brand specification

Status: draft v0.1. Name is provisional (see [naming.md](naming.md)).

## 1. Identity

- **Product:** a fault-tolerant, vendor-neutral gateway that collects data from medical instruments on a real-time OS.
- **Positioning line (draft):** "Instruments keep talking when one of them fails." Do not use medical outcome claims.
- **Not a medical device.** Every public surface that shows data must say so. See the project's safety scope.

## 2. Logo architecture

- **Type:** combination mark. The symbol is a ring with an ECG-style pulse. The wordmark is set beside it.
- **Why:** the symbol works alone at 16 px (favicon) and 48 dp (launcher). The combination mark builds name recognition.
- **Files:**
  - [`assets/logo/meddesk-mark.svg`](../assets/logo/meddesk-mark.svg): symbol, adapts to dark mode.
  - [`assets/logo/favicon.svg`](../assets/logo/favicon.svg): heavier strokes for small sizes, adapts to dark mode.
  - [`assets/logo/meddesk-lockup.svg`](../assets/logo/meddesk-lockup.svg): symbol + wordmark. Wordmark is live text; outline it before release.

### Construction

- 64 × 64 grid. Ring radius 28, stroke 4 (favicon: radius 27, stroke 6).
- Pulse baseline at y = 34. Peak at y = 24, trough at y = 44.
- The pulse is drawn with optical intent: it does not touch the ring.
- Clear space: keep an empty margin of at least 1/4 of the symbol's width on every side.

### Optical calibration

- The pulse is not mathematically centred; its sharp peak is shifted slightly right so the mass looks balanced. Verify visually at 16 px, 48 px and 512 px before release.

## 3. Color

Tokens (sRGB hex):

| Token | Light | Dark |
| --- | --- | --- |
| `ink` (text, pulse) | `#0F2A2E` on `paper` | `#F7F9F8` on `ink` |
| `paper` (background) | `#F7F9F8` | `#0F2A2E` |
| `accent` (ring) | `#0B6E6C` | `#4FC3BE` |
| `muted` (secondary text) | `#4A6366` | `#9DB5B7` |

Contrast, computed from these hex values (WCAG 2.x relative luminance):

- ink on paper: 14.28:1
- accent on paper: 5.74:1 (passes 4.5:1 for text and 3:1 for graphics)
- muted on paper: 6.08:1
- accent (dark) on ink: 7.10:1
- muted (dark) on ink: 6.99:1

The logo itself is a graphic: the ring needs 3:1 against its background. Both values pass.

Not used on purpose: default blue, grey cards, glassmorphism, gradients.

## 4. Typography

- Wordmark: a single geometric sans at 600 weight. Final font to be chosen and licensed before outlining. The SVG uses a system stack as a placeholder.
- UI text: system font stack. Tabular figures for numeric readings.

## 5. Usage rules

- Do not rotate, stretch, recolour or add effects to the mark.
- Do not place the logo next to a clinical symbol or a red cross. It must not look like an emergency or certified device.
- Minimum size: symbol 16 px; lockup 120 px wide.
- Use the favicon version below 32 px.

## 6. Icon and app set (to produce from the master)

| Target | Spec | Status |
| --- | --- | --- |
| Favicon | `favicon.svg` + `favicon.ico` (16/24/32/48 px) | SVG done; `.ico` not generated |
| Apple touch icon | 180 × 180 px, opaque | Not generated |
| PWA | 192 and 512 px, maskable with 80% safe zone | Not generated |
| Google Play | 512 × 512 px, 32-bit PNG, no transparency, ≤ 1024 KB | Not generated |
| Android adaptive | 108 dp layers, mark inside 66 dp safe zone | Not generated |
| iOS / macOS | 1024 × 1024 px opaque; dark and tinted variants | Not generated |

Generate these only from a vector master. Do not pre-round corners or add shadows: the stores and OS apply their own masks.

## 7. Governance and IP

- Logo files are the master; do not edit the SVG in a product repository. Change it here and version it.
- Human design authorship is documented in this repository's history. AI-generated artwork is not used as the final logo without a documented human creative contribution.
- Trademark filings: plan joint filings in Nice Class 9 (downloadable clients, firmware, on-premises software) and Class 42 (SaaS, web and API services). Do this after the name is cleared.
- Open-source code licence does not protect the name or logo. Publish a separate trademark policy when the project goes public.

## 8. Audit

Run the static checker before every release:

```powershell
python "C:\Users\VAI\.claude\skills\enterprise-brand-identity-svg\scripts\brand_svg_audit.py" "C:\Users\VAI\Github\MedDesk\brand"
```

The checker does not verify optical calibration, rendered contrast in both themes, store crops, or trademark status. Those need manual review.
