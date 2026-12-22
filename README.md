# Tide Pebble JP

A tide app for the Pebble Time 2 (emery) for anglers in Japan. Tides are predicted on the phone from
the Japan Meteorological Agency (JMA) harmonic constants for all 239 JMA tide-table stations, so they
work without a network and can be checked against JMA's published tide tables.

Pebble Time 2（emery）向けの日本の釣り人のための潮汐アプリです。気象庁の潮位表 全239地点の調和定数から
スマホ上で潮位を推算するので、ネットがなくても表示でき、気象庁の潮位表と数字で照合できます。

Version: **v0.1.1** (trial build before checks on a real watch / 実機確認前の試用版)

## Features / 機能

- One-day tide graph (±30 days) and a time-span view around now, fixed metre axis per station,
  night shading, sunrise/sunset, high/low times. 1日の潮位グラフ（前後30日）と今を中心にした時間幅表示。
- Tide names (大潮・中潮・小潮・長潮・若潮) following surf-life's calendar.
- Now screen: level, rising/falling and cm/h, next two high/low waters, optional tide bar and
  offshore wave height / water temperature (Open-Meteo).
- Three text sizes (long press down), touch: tap the edges for the previous/next day, drag on the
  graph to read any time.
- Launcher glance with the next high/low water.
- Settings page (Japanese): nearest station by GPS or choose one of the 239 stations by prefecture.

## Build / ビルド

```
cd app
npm test                       # Node tests (calculation, records, phone side)
scripts/emulator.sh            # pebble build + install on the emery emulator, then logs
node tools/build_settings.js   # after editing src/pkjs/settings.html
```

`JMA_CACHE=<dir> npm test` also checks every station against JMA's 2026–2027 tables (slow).
Station data is rebuilt each year with `tools/build_stations.py`, `tools/fit_jma.js`,
`tools/gen_stations_js.js` and `tools/build_station_meta.js`.

## Data sources / 出典

- Tides: 気象庁 潮位表 (Japan Meteorological Agency tide tables), harmonic constants 2026 —
  https://www.data.jma.go.jp/kaiyou/db/tide/suisan/
- Wave height and sea temperature: Open-Meteo Marine API — https://open-meteo.com/
- Tide names: following surf-life's tide calendars — https://surf-life.blue/
- Font: Noto Sans CJK JP (SIL Open Font License 1.1), subset in `app/resources/fonts`

## Acknowledgements / 謝辞

The idea and screen layout were inspired by [TidePebble](https://github.com/gordonbazeley/tidepebble)
by Gordon Bazeley. Tide Pebble JP is written from scratch and does not use its code. Thank you for
the original app.

画面の着想は [TidePebble](https://github.com/gordonbazeley/tidepebble)(Gordon Bazeley 氏)から得ています。
本アプリはそのコードを使わずに新しく書いています。

## License

MIT License (see `LICENSE`)
