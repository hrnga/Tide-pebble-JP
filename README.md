# Tide Pebble JP

A tide app for the Pebble Time 2 (emery) for anglers in Japan. Tides are predicted on the phone from
the Japan Meteorological Agency (JMA) harmonic constants for all 239 JMA tide-table stations, so they
work without a network and can be checked against JMA's published tide tables.

Pebble Time 2（emery）向けの日本の釣り人のための潮汐アプリです。気象庁の潮位表 全239地点の調和定数から
スマホ上で潮位を推算するので、ネットがなくても表示でき、気象庁の潮位表と数字で照合できます。

Version: **v0.1.2** — version history / バージョン履歴: [CHANGELOG.md](CHANGELOG.md)

## Screens / 画面

| 1日表示（今日）<br>Day view (today) | 時間幅表示<br>Time-span view | グラフをなぞる<br>Dragging on the graph |
| :---: | :---: | :---: |
| ![1日表示（今日）](screenshots/emery_1_day_today.png) | ![時間幅表示](screenshots/emery_2_time_span.png) | ![グラフをなぞる](screenshots/emery_3_drag.png) |
| **ほかの日の1日表示<br>Day view (another day)** | **「今」画面<br>Now screen** | |
| ![ほかの日の1日表示](screenshots/emery_4_day_other.png) | ![「今」画面](screenshots/emery_5_now_all.png) | |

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

- Tides: computed from the Japan Meteorological Agency tide tables (harmonic constants, 2026).
  出典：気象庁ホームページ（https://www.data.jma.go.jp/kaiyou/db/tide/suisan/）の潮位表・調和定数を加工して作成
- Wave height and sea temperature: [Weather data by Open-Meteo.com](https://open-meteo.com/),
  licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)
- Tide names: following surf-life's tide calendars — https://surf-life.blue/
- Font: Noto Sans CJK JP (SIL Open Font License 1.1), subset in `app/resources/fonts`

## Acknowledgements / 謝辞

The idea and screen layout were inspired by [TidePebble](https://github.com/gordonbazeley/tidepebble)
by Gordon Bazeley. Tide Pebble JP is written from scratch and does not use its code. Gordon kindly
gave permission to publish this app and to use the name
([gordonbazeley/tidepebble#1](https://github.com/gordonbazeley/tidepebble/issues/1), December 2026).
Thank you for the original app.

画面の着想は [TidePebble](https://github.com/gordonbazeley/tidepebble)(Gordon Bazeley 氏)から得ています。
本アプリはそのコードを使わずに新しく書いています。公開とアプリ名の使用は、2026年12月に Gordon 氏から許可をいただきました
（[gordonbazeley/tidepebble#1](https://github.com/gordonbazeley/tidepebble/issues/1)）。

## License

MIT License (see `LICENSE`)
