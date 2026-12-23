# Changelog / バージョン履歴

## v0.1.2 — 2026-12-23

- The settings page now names the data sources: tides computed from the JMA tide tables
  (harmonic constants), and wave height and water temperature from Open-Meteo.com (CC BY 4.0).
- README: the author of TidePebble gave permission to publish the app and to use the name
  ([gordonbazeley/tidepebble#1](https://github.com/gordonbazeley/tidepebble/issues/1)), and the
  data sources are credited in the form JMA and Open-Meteo ask for.

---

- 設定画面の注記に出典を追加（潮位は気象庁の潮位表・調和定数を加工して計算、波・水温は Open-Meteo.com（CC BY 4.0））。
- README に、TidePebble の作者から公開とアプリ名の使用の許可を得たこと
  （[gordonbazeley/tidepebble#1](https://github.com/gordonbazeley/tidepebble/issues/1)）を記載し、
  出典を気象庁と Open-Meteo の求める書き方に整理。

## v0.1.1 — 2026-12-21

- The header clock keeps the same size on days other than today. The tidal range line drops
  its space when it would reach the clock (e.g. +26日干満差1.00m).
- New setting "Launch backlight": keep the backlight on for 10 s, 20 s, 30 s or 1 min after the
  app opens, then return to the watch's own setting (default: the watch's setting).

---

- 今日以外の日も、ヘッダーの時計を同じ大きさで表示。干満差の行が時計にかかるときは空白を詰める（例: +26日干満差1.00m）。
- 設定「起動時のバックライト」を追加。アプリを開いてから 10秒・20秒・30秒・1分 だけ点け、その後は時計の設定に戻る（初期値は時計の設定どおり）。

## v0.1.0 — 2026-12-21

First trial version.

- Tides predicted on the phone from JMA harmonic constants for all 239 tide-table stations,
  without a network. High and low water times match JMA's 2026–2027 tables within 10 minutes
  in 99.945% of cases.
- One-day tide graph for any day within ±30 days, and a time-span view around now. Fixed metre
  axis per station, night shading, sunrise and sunset, high and low water labels.
- Tide names (大潮・中潮・小潮・長潮・若潮).
- Now screen: level, rising or falling rate, the next two high and low waters, and an optional
  tide bar and offshore wave height and water temperature (Open-Meteo).
- Three text sizes (long press down). Touch: tap the edges for the previous or next day, drag
  on the graph to read any time.
- Launcher glance with the next high or low water.
- Settings page in Japanese: nearest station by GPS, or choose any of the 239 stations by
  prefecture (works offline).
- Pebble Time 2 (emery) only. All times are in JST.

---

最初の試用版。

- 気象庁の潮位表 全239地点の調和定数から、スマホ上で潮位を推算（ネット不要）。満干時刻は気象庁の 2026〜2027年の表と 99.945% が10分以内で一致。
- 前後30日の1日の潮位グラフと、今を中心にした時間幅表示。縦軸は地点ごとに固定、夜の色分け、日の出・日の入、満潮・干潮の時刻。
- 潮名（大潮・中潮・小潮・長潮・若潮）。
- 「今」画面: 潮位、上げ下げの速さ、次の満潮・干潮2回分。潮位バーと沖の波の高さ・水温（Open-Meteo）は表示を切り替え可能。
- 文字の大きさ3段階（下ボタン長押し）。タッチ操作: 端をタップで前後の日、グラフをなぞって任意の時刻を表示。
- ランチャーのグランスに次の満潮・干潮。
- 日本語の設定画面: GPS で近くの地点、または都道府県から239地点を選択（オフラインで動作）。
- 対象は Pebble Time 2（emery）のみ。時刻はすべて日本時間。
