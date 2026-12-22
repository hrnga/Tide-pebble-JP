/*
 * Tide prediction vs JMA's published tide table (Odawara, December 2026).
 * Run: npm test   (node --test test/)
 *
 * Fixture: fixtures/jma_OD_2026-12.txt = JMA 潮位表 hourly text for Odawara (OD), 2026-12,
 * https://www.data.jma.go.jp/kaiyou/data/db/tide/suisan/txt/2026/OD.txt (Japan Meteorological Agency).
 */
'use strict';
var test = require('node:test');
var assert = require('node:assert');
var fs = require('fs');
var path = require('path');
var tide = require('../src/pkjs/tide_harmonic.js');
var stations = require('../src/pkjs/tide_stations.js');

var JST = 9 * 3600000;

function parseJma(file) {
  return fs.readFileSync(file, 'latin1').split(/\r?\n/).filter(function(l) {
    return l.length >= 136;
  }).map(function(line) {
    var dayMs = Date.UTC(2000 + +line.substr(72, 2), +line.substr(74, 2) - 1, +line.substr(76, 2)) - JST;
    var hourly = [];
    for (var i = 0; i < 24; i += 1) hourly.push(parseInt(line.substr(i * 3, 3), 10));
    var events = [];
    [[80, true], [108, false]].forEach(function(spec) {
      for (var k = 0; k < 4; k += 1) {
        var s = line.substr(spec[0] + k * 7, 7);
        if (s.substr(0, 4) === '9999') continue;
        var hh = parseInt(s.substr(0, 2), 10);
        var mm = parseInt(s.substr(2, 2), 10);
        events.push({ t: dayMs + (hh * 60 + mm) * 60000, h: parseInt(s.substr(4, 3), 10), high: spec[1] });
      }
    });
    return { dayMs: dayMs, hourly: hourly, events: events };
  });
}

var days = parseJma(path.join(__dirname, 'fixtures', 'jma_OD_2026-12.txt'));
var odawara = stations.load().filter(function(s) { return s.id === 'OD'; })[0];

test('station table has all 239 JMA stations and Odawara', function() {
  assert.strictEqual(stations.load().length, 239);
  assert.ok(odawara, 'OD not found');
});

test('hourly heights match JMA within 3 cm', function() {
  days.forEach(function(d) {
    var pred = tide.series(odawara, d.dayMs, 24, 3600000);
    for (var i = 0; i < 24; i += 1) {
      assert.ok(Math.abs(pred[i] - d.hourly[i]) <= 3,
        new Date(d.dayMs + JST).toISOString().slice(0, 10) + ' h' + i + ': ' + pred[i].toFixed(1) + ' vs ' + d.hourly[i]);
    }
  });
});

test('high/low times match JMA within 10 minutes', function() {
  assert.strictEqual(days.length, 31);
  days.forEach(function(d) {
    var mine = tide.extrema(odawara, d.dayMs - 3 * 3600000, d.dayMs + 27 * 3600000);
    d.events.forEach(function(ev) {
      var best = null;
      mine.forEach(function(m) {
        if (m.high === ev.high && (!best || Math.abs(m.t - ev.t) < Math.abs(best.t - ev.t))) best = m;
      });
      assert.ok(best, 'no match');
      var dt = Math.abs(best.t - ev.t) / 60000;
      assert.ok(dt <= 10, new Date(ev.t + JST).toISOString() + ' off by ' + dt.toFixed(1) + ' min');
    });
  });
});
