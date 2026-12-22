#!/usr/bin/env node
/*
 * Compare tide_harmonic.js against JMA's published predictions (suisan txt format).
 *
 *   node tools/verify_jma.js <stations.json> <CODE> <JMA txt> [--from YYYY-MM-DD --days N] [--table]
 *
 * JMA txt line: 24 hourly heights (3 chars each, cm), YYMMDD (2+2+2), station code (2),
 * 4 high waters (hh 2 + mm 2, space padded, + height 3), 4 low waters (same). 9999/999 = none. Times are JST.
 */
'use strict';
var fs = require('fs');
var path = require('path');
var tide = require(path.join(__dirname, '..', 'src', 'pkjs', 'tide_harmonic.js'));

var JST = 9 * 3600000;

function parseJma(file) {
  var days = [];
  fs.readFileSync(file, 'latin1').split(/\r?\n/).forEach(function(line) {
    if (line.length < 136) return;
    var y = 2000 + parseInt(line.substr(72, 2), 10);
    var m = parseInt(line.substr(74, 2), 10);
    var d = parseInt(line.substr(76, 2), 10);
    var dayMs = Date.UTC(y, m - 1, d) - JST; // 00:00 JST
    var hourly = [];
    for (var i = 0; i < 24; i += 1) hourly.push(parseInt(line.substr(i * 3, 3), 10));
    var events = [];
    [[80, true], [108, false]].forEach(function(spec) {
      for (var k = 0; k < 4; k += 1) {
        var s = line.substr(spec[0] + k * 7, 7);
        var hhmm = s.substr(0, 4);
        if (hhmm === '9999') continue;
        // hour and minute are each 2 chars, space padded (" 5 3" = 05:03)
        var hh = parseInt(hhmm.substr(0, 2), 10);
        var mm = parseInt(hhmm.substr(2, 2), 10);
        events.push({
          t: dayMs + (hh * 60 + mm) * 60000,
          h: parseInt(s.substr(4, 3), 10),
          high: spec[1]
        });
      }
    });
    days.push({ dayMs: dayMs, ymd: [y, m, d], hourly: hourly, events: events });
  });
  return days;
}

function fmt(ms) {
  var d = new Date(Math.round(ms / 60000) * 60000 + JST);
  function p(n) { return (n < 10 ? '0' : '') + n; }
  return p(d.getUTCMonth() + 1) + '/' + p(d.getUTCDate()) + ' ' + p(d.getUTCHours()) + ':' + p(d.getUTCMinutes());
}

function arg(name, def) {
  var i = process.argv.indexOf(name);
  return i >= 0 ? process.argv[i + 1] : def;
}

function main() {
  var stations = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
  var code = process.argv[3];
  var station = stations.filter(function(s) { return s.id === code; })[0];
  if (!station) throw new Error('station ' + code + ' not found');
  var days = parseJma(process.argv[4]);
  var from = arg('--from');
  if (from) {
    var p = from.split('-').map(Number);
    var fromMs = Date.UTC(p[0], p[1] - 1, p[2]) - JST;
    days = days.filter(function(d) { return d.dayMs >= fromMs; });
  }
  days = days.slice(0, parseInt(arg('--days', String(days.length)), 10));

  // Hourly heights
  var sq = 0;
  var maxAbs = 0;
  var n = 0;
  days.forEach(function(d) {
    var pred = tide.series(station, d.dayMs, 24, 3600000);
    for (var i = 0; i < 24; i += 1) {
      var e = pred[i] - d.hourly[i];
      sq += e * e;
      maxAbs = Math.max(maxAbs, Math.abs(e));
      n += 1;
    }
  });

  // High/low waters
  var jma = [];
  days.forEach(function(d) { jma = jma.concat(d.events); });
  // Day-sized windows (with margins), like the app's ~30h window, so f/u are evaluated
  // close to each event rather than once for the whole period.
  var mine = [];
  days.forEach(function(d) {
    tide.extrema(station, d.dayMs - 3 * 3600000, d.dayMs + 27 * 3600000).forEach(function(e) {
      if (e.t >= d.dayMs && e.t < d.dayMs + 86400000) mine.push(e);
    });
  });
  var lastDay = days[days.length - 1].dayMs;
  tide.extrema(station, days[0].dayMs - 3 * 3600000, days[0].dayMs).forEach(function(e) { mine.push(e); });
  tide.extrema(station, lastDay + 86400000, lastDay + 27 * 3600000).forEach(function(e) { mine.push(e); });
  var rows = [];
  var dtAbs = [];
  var dhAbs = [];
  jma.forEach(function(ev) {
    var best = null;
    mine.forEach(function(m) {
      if (m.high !== ev.high) return;
      if (!best || Math.abs(m.t - ev.t) < Math.abs(best.t - ev.t)) best = m;
    });
    var dt = best ? Math.round((best.t - ev.t) / 60000) : null;
    var dh = best ? Math.round(best.h) - ev.h : null;
    if (best && Math.abs(dt) < 180) {
      dtAbs.push(Math.abs(dt));
      dhAbs.push(Math.abs(dh));
    }
    rows.push([ev.high ? '満潮' : '干潮', fmt(ev.t), ev.h, best ? fmt(best.t) : '-',
      best ? Math.round(best.h) : '-', dt, dh]);
  });
  rows.sort(function(a, b) { return a[1] < b[1] ? -1 : 1; });

  function stats(a) {
    a = a.slice().sort(function(x, y) { return x - y; });
    var mean = a.reduce(function(s, v) { return s + v; }, 0) / a.length;
    return 'mean ' + mean.toFixed(2) + ', p95 ' + a[Math.floor(a.length * 0.95)] + ', max ' + a[a.length - 1];
  }
  console.log('station ' + station.id + ' ' + station.name + ', constituents ' + station.k.length / 3 +
    ', days ' + days.length);
  console.log('hourly height: RMS ' + Math.sqrt(sq / n).toFixed(2) + ' cm, max ' + maxAbs.toFixed(1) + ' cm');
  console.log('hi/lo events ' + jma.length + ' (matched ' + dtAbs.length + ')');
  console.log('  |dt| min: ' + stats(dtAbs));
  console.log('  |dh| cm : ' + stats(dhAbs));
  if (process.argv.indexOf('--table') >= 0) {
    console.log('\n| 種別 | 気象庁 時刻 | 気象庁 cm | 推算 時刻 | 推算 cm | 時刻差(分) | 高さ差(cm) |');
    console.log('|---|---|---|---|---|---|---|');
    rows.forEach(function(r) { console.log('| ' + r.join(' | ') + ' |'); });
  }
}

main();
