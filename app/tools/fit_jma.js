#!/usr/bin/env node
/*
 * Least-squares fit of harmonic constants to JMA hourly predictions, for stations where JMA
 * publishes only the main-4 constituents. Uses the same model as tide_harmonic.js (yearly f/u,
 * local-epoch kappa), so a fit to JMA's own predictions reproduces them.
 *
 *   node tools/fit_jma.js <stations_raw.json> <cache dir> <years comma list> <out.json>
 *
 * Stations with source 'jma60' are passed through unchanged; 'main4' stations are replaced by
 * a fit of the 60 JMA constituents (names taken from a jma60 station) and marked 'fit60'.
 */
'use strict';
var fs = require('fs');
var path = require('path');
var tide = require(path.join(__dirname, '..', 'src', 'pkjs', 'tide_harmonic.js'));
var JST = 9 * 3600000;

function readHourly(file) {
  var rows = [];
  fs.readFileSync(file, 'latin1').split(/\r?\n/).forEach(function(line) {
    if (line.length < 136) return;
    var dayMs = Date.UTC(2000 + parseInt(line.substr(72, 2), 10), parseInt(line.substr(74, 2), 10) - 1,
      parseInt(line.substr(76, 2), 10)) - JST;
    for (var i = 0; i < 24; i += 1) rows.push([dayMs + i * 3600000, parseInt(line.substr(i * 3, 3), 10)]);
  });
  return rows;
}

// Solve symmetric positive-definite A x = b (Cholesky).
function solve(A, b) {
  var n = b.length;
  var L = [];
  for (var i = 0; i < n; i += 1) {
    L.push(new Float64Array(n));
    for (var j = 0; j <= i; j += 1) {
      var s = A[i][j];
      for (var k = 0; k < j; k += 1) s -= L[i][k] * L[j][k];
      if (i === j) {
        if (s <= 0) throw new Error('matrix not positive definite at ' + i);
        L[i][i] = Math.sqrt(s);
      } else {
        L[i][j] = s / L[j][j];
      }
    }
  }
  var y = new Float64Array(n);
  for (i = 0; i < n; i += 1) {
    s = b[i];
    for (k = 0; k < i; k += 1) s -= L[i][k] * y[k];
    y[i] = s / L[i][i];
  }
  var x = new Float64Array(n);
  for (i = n - 1; i >= 0; i -= 1) {
    s = y[i];
    for (k = i + 1; k < n; k += 1) s -= L[k][i] * x[k];
    x[i] = s / L[i][i];
  }
  return x;
}

function fit(station, names, rows) {
  var n = 1 + names.length * 2;
  var A = [];
  for (var i = 0; i < n; i += 1) A.push(new Float64Array(n));
  var b = new Float64Array(n);
  var x = new Float64Array(n);
  rows.forEach(function(r) {
    x[0] = 1;
    var bs = tide.basis(names, station.lon, r[0]);
    for (var j = 0; j < bs.length; j += 1) x[j + 1] = bs[j];
    for (var p = 0; p < n; p += 1) {
      if (x[p] === 0) continue;
      b[p] += x[p] * r[1];
      var row = A[p];
      for (var q = 0; q <= p; q += 1) row[q] += x[p] * x[q];
    }
  });
  for (i = 0; i < n; i += 1) for (var q = 0; q < i; q += 1) A[q][i] = A[i][q];
  var sol = solve(A, b);
  var k = [];
  for (i = 0; i < names.length; i += 1) {
    var c = sol[1 + 2 * i];
    var s = sol[2 + 2 * i];
    var kappa = Math.atan2(s, c) * 180 / Math.PI;
    if (kappa < 0) kappa += 360;
    k.push(names[i], Math.round(Math.hypot(c, s) * 100) / 100, Math.round(kappa * 100) / 100);
  }
  // residual RMS
  var test = { lon: station.lon, z0: sol[0], k: k };
  var sq = 0;
  rows.forEach(function(r, idx) {
    if (idx % 3) return;
    var e = tide.series(test, r[0], 1, 3600000)[0] - r[1];
    sq += e * e;
  });
  return { z0fit: sol[0], k: k, rms: Math.sqrt(sq / Math.ceil(rows.length / 3)) };
}

function main() {
  var stations = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
  var cache = process.argv[3];
  var years = process.argv[4].split(',');
  var ref = stations.filter(function(s) { return s.source === 'jma60'; })[0];
  var names = [];
  for (var i = 0; i < ref.k.length; i += 3) names.push(ref.k[i]);
  var out = [];
  stations.forEach(function(st) {
    if (st.source !== 'main4') {
      out.push(st);
      return;
    }
    var rows = [];
    years.forEach(function(y) {
      rows = rows.concat(readHourly(path.join(cache, 'suisan_' + st.id + '_' + y + '.txt')));
    });
    var r = fit(st, names, rows);
    var m2 = r.k.indexOf('M2');
    console.log(st.id + ' ' + st.name + ': rms ' + r.rms.toFixed(2) + ' cm, z0 ' + st.z0 + ' fit ' +
      r.z0fit.toFixed(1) + ', M2 ' + r.k[m2 + 1] + '/' + r.k[m2 + 2] + ' (JMA ' + st.k[1] + '/' + st.k[2] + ')');
    var copy = JSON.parse(JSON.stringify(st));
    copy.k = r.k;
    copy.z0 = Math.round(r.z0fit * 10) / 10;
    copy.source = 'fit60';
    copy.fitRms = Math.round(r.rms * 100) / 100;
    out.push(copy);
  });
  fs.writeFileSync(process.argv[5], JSON.stringify(out));
}

main();
