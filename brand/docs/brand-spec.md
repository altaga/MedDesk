# MedDesk brand specification

Status: draft v0.2. Name is provisional (see [naming.md](naming.md)).

## 1. Identity

- **Product:** a fault-tolerant, vendor-neutral gateway that collects data from medical instruments on a real-time OS.
- **Positioning line (draft):** "Instruments keep talking when one of them fails." Do not use medical outcome claims.
- **Not a medical device.** Every public surface that shows data must say so. See the project's safety scope.

## 2. Logo architecture

- **Type:** combination mark. Three separate solid pieces read as one M; the wordmark "MedDesk" sits beside it.
- **Why this shape:** each piece stands on its own, like the isolated processes of the product. The middle piece takes the accent colour.
- **Files** (in [`assets/logo/`](../assets/logo/)):
  - `meddesk-mark.svg` and `meddesk-lockup.svg`: follow the light or dark preference.
  - `meddesk-mark-on-dark.svg` and `meddesk-lockup-on-dark.svg`: fixed light-on-dark, for surfaces that are always dark (the dashboard).
  - `favicon.svg`: wider middle piece and larger gaps, so the three pieces stay separate at 16 px.

### Construction

- 64 x 64 grid. Outer pieces 14 wide with a sloped top (from y = 9 down to y = 21); middle piece 14 wide with a V from y = 29.5 to 35.5; baseline y = 55; gaps of 5.
- In the lockup the mark spans the cap height of the wordmark and shares its baseline. Gap to the wordmark: 0.28 em.
- Clear space: keep an empty margin of at least 1/4 of the mark's width on every side.

## 3. Color

Tokens (sRGB hex):

| Token | Light | Dark |
| --- | --- | --- |
| `ink` (text, logo) | `#0F2A2E` on `paper` | `#F7F9F8` on `ink` |
| `paper` (background) | `#F7F9F8` | `#0F2A2E` |
| `accent` (middle piece) | `#0B6E6C` | `#4FC3BE` |
| `muted` (secondary text) | `#4A6366` | `#9DB5B7` |

Contrast, computed from these hex values (WCAG 2.x relative luminance):

- ink on paper: 14.28:1
- accent on paper: 5.74:1 (passes 4.5:1 for text and 3:1 for graphics)
- muted on paper: 6.08:1
- accent (dark) on ink: 7.10:1
- muted (dark) on ink: 6.99:1

The logo itself is a graphic: every piece needs 3:1 against its background. All values pass.

Not used on purpose: default blue, grey cards, glassmorphism, gradients.

## 4. Typography

- Wordmark: Sora SemiBold (600), tracking -0.015 em, converted to paths. No font file is shipped with the logo.
- Sora is licensed under the SIL Open Font License 1.1 (source: `ofl/sora` in the Google Fonts repository).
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
