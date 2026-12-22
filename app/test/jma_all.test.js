/*
 * All stations vs JMA's 2026 and 2027 tide tables (high/low times within ±10 minutes on ≥99.9%).
 * Slow (several minutes) and needs the JMA text files, so it runs only when JMA_CACHE is set:
 *
 *   JMA_CACHE=<dir with suisan_<ID>_<YEAR>.txt> npm test
 *
 * (tools/build_stations.py --suisan-years 2026,2027 downloads them.)
 */
'use strict';
var test = require('node:test');
var assert = require('node:assert');
var fs = require('fs');
var path = require('path');
var stations = require('../src/pkjs/stations.js');
var record = require('../src/pkjs/day_record.js');

var cache = process.env.JMA_CACHE;

test('high/low times of all stations, 2026–2027, within ±10 minutes of JMA', { skip: !cache && 'JMA_CACHE not set' }, function() {
  var total = 0;
  var ok = 0;
  stations.list().forEach(function(st) {
    [2026, 2027].forEach(function(year) {
      var file = path.join(cache, 'suisan_' + st.id + '_' + year + '.txt');
      fs.readFileSync(file, 'latin1').split(/\r?\n/).forEach(function(line) {
        if (line.length < 136) return;
        var day = Math.floor(Date.UTC(2000 + +line.substr(72, 2), +line.substr(74, 2) - 1, +line.substr(76, 2)) / 86400000);
        var mine = record.dayEvents(st, day - 1).map(function(e) { return { m: e.minute - 1440, high: e.high }; })
          .concat(record.dayEvents(st, day).map(function(e) { return { m: e.minute, high: e.high }; }))
          .concat(record.dayEvents(st, day + 1).map(function(e) { return { m: e.minute + 1440, high: e.high }; }));
        [[80, true], [108, false]].forEach(function(spec) {
          for (var k = 0; k < 4; k += 1) {
            var s = line.substr(spec[0] + k * 7, 7);
            if (s.substr(0, 4) === '9999') continue;
            var m = +s.substr(0, 2) * 60 + +s.substr(2, 2);
            total += 1;
            if (mine.some(function(e) { return e.high === spec[1] && Math.abs(e.m - m) <= 10; })) ok += 1;
          }
        });
      });
    });
  });
  console.log('matched ' + ok + ' / ' + total + ' (' + (100 * ok / total).toFixed(3) + '%)');
  assert.ok(ok / total >= 0.999);
});
