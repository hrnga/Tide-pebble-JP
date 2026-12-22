/*
 * One JST day of tide data for the watch, as a byte array (implementation plan: データ設計).
 *
 *   offset size
 *   0      2    day: days since 2000-01-01 (JST), uint16 LE
 *   2      1    tide name code 0–4 (大 中 小 長 若, see moon.js)
 *   3      2    sunrise, minutes after 00:00 JST, uint16 LE
 *   5      2    sunset,  minutes after 00:00 JST, uint16 LE
 *   7      2    height at 00:00, cm, int16 LE
 *   9      144  height steps every 10 minutes, cm, int8 (145 points 00:00 … 24:00)
 *   153    1    number of high/low waters n (0–8)
 *   154    4*n  each: uint16 LE minute after 00:00 | 0x8000 if high water; int16 LE height cm
 *
 * Heights are rounded to whole cm before differencing, so the watch reconstructs them exactly.
 * High/low times are rounded to the minute (as JMA's table) and belong to the day they round into.
 */
'use strict';

var tide = require('./tide_harmonic.js');
var moon = require('./moon.js');
var sun = require('./sun.js');

var DAY = 86400000;
var JST = 9 * 3600000;
var EPOCH2000 = 10957; // days from 1970-01-01 to 2000-01-01
var STEPS = 144;
var MAX_EVENTS = 8;
var HEADER = 154;

function jstDayOf(ms) {
  return Math.floor((ms + JST) / DAY);
}

function dayStartMs(jstDay) {
  return jstDay * DAY - JST;
}

function put16(out, v) {
  v &= 0xffff;
  out.push(v & 0xff, (v >> 8) & 0xff);
}

// High/low waters of the day: [{ minute, h (cm, integer), high }].
function dayEvents(station, jstDay) {
  var start = dayStartMs(jstDay);
  return tide.extrema(station, start - 3600000, start + 25 * 3600000).map(function(e) {
    return { minute: Math.round((e.t - start) / 60000), h: Math.round(e.h), high: e.high };
  }).filter(function(e) {
    return e.minute >= 0 && e.minute < 1440;
  });
}

function build(station, jstDay) {
  var start = dayStartMs(jstDay);
  var heights = tide.series(station, start, STEPS + 1, 600000).map(Math.round);
  var events = dayEvents(station, jstDay);
  if (events.length > MAX_EVENTS) throw new Error(station.id + ' day ' + jstDay + ': ' + events.length + ' events');
  var rs = sun.riseSet(jstDay, station.lat, station.lon);
  var out = [];
  put16(out, jstDay - EPOCH2000);
  out.push(moon.tideName(jstDay));
  put16(out, rs[0]);
  put16(out, rs[1]);
  put16(out, heights[0]);
  for (var i = 1; i <= STEPS; i += 1) {
    var d = heights[i] - heights[i - 1];
    if (d < -128 || d > 127) throw new Error(station.id + ' day ' + jstDay + ': step ' + d + ' cm');
    out.push(d & 0xff);
  }
  out.push(events.length);
  events.forEach(function(e) {
    put16(out, e.minute | (e.high ? 0x8000 : 0));
    put16(out, e.h);
  });
  return out;
}

// Inverse of build(), for tests and tools.
function decode(bytes) {
  function u16(o) { return bytes[o] | (bytes[o + 1] << 8); }
  function s16(o) { var v = u16(o); return v >= 0x8000 ? v - 0x10000 : v; }
  var heights = [s16(7)];
  for (var i = 0; i < STEPS; i += 1) {
    var d = bytes[9 + i];
    heights.push(heights[i] + (d >= 128 ? d - 256 : d));
  }
  var events = [];
  for (var k = 0; k < bytes[153]; k += 1) {
    var w = u16(HEADER + k * 4);
    events.push({ minute: w & 0x7fff, high: (w & 0x8000) !== 0, h: s16(HEADER + k * 4 + 2) });
  }
  return {
    jstDay: u16(0) + EPOCH2000,
    tideName: bytes[2],
    sunrise: u16(3),
    sunset: u16(5),
    heights: heights,
    events: events
  };
}

module.exports = {
  EPOCH2000: EPOCH2000,
  jstDayOf: jstDayOf,
  dayStartMs: dayStartMs,
  dayEvents: dayEvents,
  build: build,
  decode: decode
};
