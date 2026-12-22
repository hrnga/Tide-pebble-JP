/*
 * Moon phases and the tide name (潮名) of a JST day.
 *
 * The tide name follows surf-life's calendar (spec: 時計画面仕様 / 潮名の決め方): split the lunar
 * cycle into the four quarters (new → first quarter → full → last quarter → new), take where
 * noon JST of the day falls inside its quarter as a fraction 0–1, and look it up:
 *   new→first, full→last : <0.38 大潮, <0.79 中潮, else 小潮
 *   first→full, last→new : <0.20 小潮, <0.35 長潮, <0.46 若潮, <0.87 中潮, else 大潮
 *
 * Moon longitude: the main terms of Meeus, Astronomical Algorithms ch. 47 (error well under 0.1°,
 * i.e. a few minutes in the phase times, far below what the day-level name needs).
 */
'use strict';

var D2R = Math.PI / 180;
var DAY = 86400000;
var JST = 9 * 3600000;

// Tide name codes, as sent to the watch.
var NAMES = ['大潮', '中潮', '小潮', '長潮', '若潮'];
var OOSHIO = 0;
var NAKASHIO = 1;
var KOSHIO = 2;
var NAGASHIO = 3;
var WAKASHIO = 4;

// Moon minus sun ecliptic longitude, degrees 0–360 (0 = new moon, 90 = first quarter, ...).
function elongation(ms) {
  var T = (ms / DAY + 2440587.5 - 2451545) / 36525;
  var Lp = 218.3164477 + 481267.88123421 * T;
  var Dd = (297.8501921 + 445267.1114034 * T) * D2R;
  var M = (357.5291092 + 35999.0502909 * T) * D2R;
  var Mp = (134.9633964 + 477198.8675055 * T) * D2R;
  var F = (93.2720950 + 483202.0175233 * T) * D2R;
  var moon = Lp + 6.288774 * Math.sin(Mp) + 1.274027 * Math.sin(2 * Dd - Mp) +
    0.658314 * Math.sin(2 * Dd) + 0.213618 * Math.sin(2 * Mp) - 0.185116 * Math.sin(M) -
    0.114332 * Math.sin(2 * F) + 0.058793 * Math.sin(2 * Dd - 2 * Mp) +
    0.057066 * Math.sin(2 * Dd - M - Mp) + 0.053322 * Math.sin(2 * Dd + Mp) +
    0.045758 * Math.sin(2 * Dd - M) - 0.040923 * Math.sin(M - Mp) - 0.034720 * Math.sin(Dd) -
    0.030383 * Math.sin(M + Mp) + 0.015327 * Math.sin(2 * Dd - 2 * F) -
    0.012528 * Math.sin(Mp + 2 * F) + 0.010980 * Math.sin(Mp - 2 * F) +
    0.010675 * Math.sin(4 * Dd - Mp) + 0.010034 * Math.sin(3 * Mp) +
    0.008548 * Math.sin(4 * Dd - 2 * Mp);
  var sun = 280.46646 + 36000.76983 * T + 1.914602 * Math.sin(M) + 0.019993 * Math.sin(2 * M) - 0.00569;
  return (((moon - sun) % 360) + 360) % 360;
}

// Signed angle a - b folded into (-180, 180].
function diff(a, b) {
  return ((a - b + 540) % 360) - 180;
}

// Time when the elongation crosses `angle`, searching from t in direction dir (+1 / -1).
function crossing(t, angle, dir) {
  var step = 6 * 3600000 * dir;
  var a = t;
  var da = diff(elongation(a), angle);
  for (var i = 0; i < 80; i += 1) {
    var b = a + step;
    var db = diff(elongation(b), angle);
    if ((da < 0) !== (db < 0) && Math.abs(da - db) < 90) {
      var lo = Math.min(a, b);
      var hi = Math.max(a, b);
      var dlo = diff(elongation(lo), angle);
      while (hi - lo > 60000) {
        var mid = (lo + hi) / 2;
        if ((diff(elongation(mid), angle) < 0) === (dlo < 0)) lo = mid; else hi = mid;
      }
      return (lo + hi) / 2;
    }
    a = b;
    da = db;
  }
  throw new Error('moon phase not found');
}

// Quarter (0 new→first, 1 first→full, 2 full→last, 3 last→new) and fraction through it at ms.
function quarterAt(ms) {
  var q = Math.floor(elongation(ms) / 90) % 4;
  var start = crossing(ms, q * 90, -1);
  var end = crossing(ms, ((q + 1) % 4) * 90, 1);
  return { q: q, f: (ms - start) / (end - start), start: start, end: end };
}

// Tide name code for a JST day (days since 1970-01-01 JST).
function tideName(jstDay) {
  var x = quarterAt(jstDay * DAY - JST + 12 * 3600000);
  if (x.q % 2 === 0) {
    return x.f < 0.38 ? OOSHIO : x.f < 0.79 ? NAKASHIO : KOSHIO;
  }
  return x.f < 0.20 ? KOSHIO : x.f < 0.35 ? NAGASHIO : x.f < 0.46 ? WAKASHIO : x.f < 0.87 ? NAKASHIO : OOSHIO;
}

module.exports = {
  NAMES: NAMES,
  elongation: elongation,
  quarterAt: quarterAt,
  tideName: tideName
};
