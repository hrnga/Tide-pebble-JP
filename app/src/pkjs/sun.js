/*
 * Sunrise and sunset (minutes after 00:00 JST) for a JST day at a station.
 * NOAA-style low-precision solar position, apparent horizon −0.833° (refraction + solar radius),
 * iterated three times at the event time. Good to about a minute in Japan.
 */
'use strict';

var D2R = Math.PI / 180;
var DAY = 86400000;
var JST = 9 * 3600000;

function solar(ms) {
  var n = ms / DAY + 2440587.5 - 2451545.0;
  var L = (280.460 + 0.9856474 * n) % 360;
  var g = (357.528 + 0.9856003 * n) * D2R;
  var lam = (L + 1.915 * Math.sin(g) + 0.020 * Math.sin(2 * g)) * D2R;
  var eps = (23.439 - 0.0000004 * n) * D2R;
  var dec = Math.asin(Math.sin(eps) * Math.sin(lam));
  var ra = Math.atan2(Math.cos(eps) * Math.sin(lam), Math.cos(lam)) / D2R;
  var eqt = L - ((ra + 360) % 360); // degrees
  if (eqt > 180) eqt -= 360;
  if (eqt < -180) eqt += 360;
  return { dec: dec, eqt: eqt };
}

// jstDay: days since 1970-01-01 JST. Returns [rise, set] in minutes after 00:00 JST.
function riseSet(jstDay, lat, lon) {
  var day0 = jstDay * DAY - JST;
  return [-1, 1].map(function(sign) {
    var minutes = 12 * 60;
    for (var it = 0; it < 3; it += 1) {
      var s = solar(day0 + minutes * 60000);
      var cosH = (Math.sin(-0.833 * D2R) - Math.sin(lat * D2R) * Math.sin(s.dec)) /
        (Math.cos(lat * D2R) * Math.cos(s.dec));
      var hourAngle = Math.acos(Math.max(-1, Math.min(1, cosH))) / D2R; // degrees
      var noonJst = 12 + 9 - lon / 15 - s.eqt / 15; // hours after 00:00 JST
      minutes = (noonJst + sign * hourAngle / 15) * 60;
    }
    return Math.round(minutes);
  });
}

module.exports = { riseSet: riseSet };
