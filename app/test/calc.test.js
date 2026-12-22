/*
 * Phase 1 calculations: tide names, sunrise/sunset, day records, axis range.
 * Run: npm test
 */
'use strict';
var test = require('node:test');
var assert = require('node:assert');
var fs = require('fs');
var path = require('path');
var moon = require('../src/pkjs/moon.js');
var sun = require('../src/pkjs/sun.js');
var stations = require('../src/pkjs/stations.js');
var record = require('../src/pkjs/day_record.js');
var tide = require('../src/pkjs/tide_harmonic.js');

var DAY = 86400000;
function jstDay(y, m, d) { return Math.floor(Date.UTC(y, m - 1, d) / DAY); }
function hm(min) { return Math.floor(min / 60) + ':' + ('0' + (min % 60)).slice(-2); }

test('tide names match surf-life (2026-12 … 2027-12) on at least 97% of days', function() {
  var code = { O: 0, N: 1, K: 2, L: 3, W: 4 };
  var cut = [[0.38, 0.79], [0.20, 0.35, 0.46, 0.87]];
  var total = 0;
  var bad = [];
  fs.readFileSync(path.join(__dirname, 'fixtures', 'surf_life_names.txt'), 'utf8').split('\n').forEach(function(line) {
    if (!/^\d{4}-\d\d /.test(line)) return;
    var y = +line.slice(0, 4);
    var m = +line.slice(5, 7);
    line.slice(8).trim().split('').forEach(function(c, i) {
      var day = jstDay(y, m, i + 1);
      total += 1;
      if (moon.tideName(day) !== code[c]) {
        var x = moon.quarterAt(day * DAY - 9 * 3600000 + 12 * 3600000);
        var near = Math.min.apply(null, cut[x.q % 2].map(function(v) { return Math.abs(v - x.f); }));
        bad.push({ date: y + '-' + m + '-' + (i + 1), near: near });
      }
    });
  });
  assert.strictEqual(total, 396);
  assert.ok((total - bad.length) / total >= 0.97, bad.length + ' mismatches');
  bad.forEach(function(b) {
    assert.ok(b.near <= 0.03, b.date + ' is ' + b.near.toFixed(3) + ' from a cut');
  });
});

test('Odawara 2026-12-20 is 若潮, 12-24 … 12-26 are 大潮', function() {
  assert.strictEqual(moon.NAMES[moon.tideName(jstDay(2026, 12, 20))], '若潮');
  [24, 25, 26].forEach(function(d) {
    assert.strictEqual(moon.NAMES[moon.tideName(jstDay(2026, 12, d))], '大潮');
  });
});

test('sunrise and sunset', function() {
  var od = stations.byId('OD');
  assert.deepStrictEqual(sun.riseSet(jstDay(2026, 12, 20), od.lat, od.lon).map(hm), ['6:47', '16:34']);
  // Tokyo (35.6895, 139.6917), National Astronomical Observatory of Japan: 2026-06-21 4:25 / 19:00,
  // 2026-12-22 6:47 / 16:32. Allow ±2 minutes.
  [[2026, 6, 21, 4 * 60 + 25, 19 * 60], [2026, 12, 22, 6 * 60 + 47, 16 * 60 + 32]].forEach(function(c) {
    var rs = sun.riseSet(jstDay(c[0], c[1], c[2]), 35.6895, 139.6917);
    assert.ok(Math.abs(rs[0] - c[3]) <= 2 && Math.abs(rs[1] - c[4]) <= 2, c.slice(0, 3).join('-') + ' ' + rs.map(hm));
  });
});

test('station list: 239 stations in 39 prefectures, axis range as in the spec', function() {
  var list = stations.list();
  assert.strictEqual(list.length, 239);
  var prefs = {};
  list.forEach(function(s) { prefs[s.pref] = (prefs[s.pref] || 0) + 1; });
  assert.strictEqual(Object.keys(prefs).length, 39);
  assert.strictEqual(prefs['北海道'], 30);
  function axis(id) { var s = stations.byId(id); return [s.axisLo, s.axisHi]; }
  assert.deepStrictEqual(axis('OD'), [-50, 200]);
  assert.deepStrictEqual(axis('TK'), [-50, 250]);
  list.forEach(function(s) {
    assert.ok(s.axisLo < 0, s.id + ' axis low not below 0');
    var span = s.axisHi - s.axisLo;
    assert.ok(span >= 100 && span <= 600, s.id + ' span ' + span);
  });
});

test('day records of every station (one day per month of 2026): size, steps, exact curve, axis', function() {
  stations.list().forEach(function(st) {
    for (var m = 1; m <= 12; m += 1) {
      var day = jstDay(2026, m, 1 + ((m * 7) % 28));
      var bytes = record.build(st, day);
      assert.ok(bytes.length <= 256, st.id + ' ' + bytes.length + ' bytes');
      var r = record.decode(bytes);
      assert.strictEqual(r.jstDay, day);
      var exact = tide.series(st, record.dayStartMs(day), 145, 600000);
      for (var i = 0; i < 145; i += 1) {
        assert.ok(Math.abs(r.heights[i] - exact[i]) <= 1, st.id + ' point ' + i);
        assert.ok(r.heights[i] >= st.axisLo && r.heights[i] <= st.axisHi, st.id + ' outside axis');
      }
      assert.ok(r.events.length >= 1 && r.events.length <= 8);
      assert.ok(r.sunrise > 3 * 60 && r.sunrise < 8 * 60 && r.sunset > 15 * 60 && r.sunset < 20 * 60);
    }
  });
});

test('Odawara 2026-12-20 record matches the JMA table', function() {
  var r = record.decode(record.build(stations.byId('OD'), jstDay(2026, 12, 20)));
  var line = fs.readFileSync(path.join(__dirname, 'fixtures', 'jma_OD_2026-12.txt'), 'latin1').split(/\r?\n/)[19];
  var jma = [];
  [[80, true], [108, false]].forEach(function(spec) {
    for (var k = 0; k < 4; k += 1) {
      var s = line.substr(spec[0] + k * 7, 7);
      if (s.substr(0, 4) === '9999') continue;
      jma.push({ minute: +s.substr(0, 2) * 60 + +s.substr(2, 2), h: +s.substr(4, 3), high: spec[1] });
    }
  });
  jma.sort(function(a, b) { return a.minute - b.minute; });
  assert.strictEqual(r.events.length, jma.length);
  r.events.forEach(function(e, i) {
    assert.strictEqual(e.high, jma[i].high);
    assert.ok(Math.abs(e.minute - jma[i].minute) <= 10);
    assert.ok(Math.abs(e.h - jma[i].h) <= 3);
  });
});
