/*
 * Station list for the app: harmonic constants (tide_stations.js) joined with the prefecture and
 * graph axis range (station_meta.js), plus lookup helpers.
 */
'use strict';

var tide = require('./tide_harmonic.js');
var table = require('./tide_stations.js');
var meta = require('./station_meta.js');

var s_list = null;
var s_byId = null;

function list() {
  if (s_list) return s_list;
  s_byId = {};
  s_list = table.load().map(function(st) {
    var m = meta[st.id];
    st.pref = m[0];
    st.axisLo = m[1];
    st.axisHi = m[2];
    s_byId[st.id] = st;
    return st;
  });
  return s_list;
}

function byId(id) {
  list();
  return s_byId[id] || null;
}

// { station, km } of the station nearest to lat/lon.
function nearest(lat, lon) {
  return tide.nearestStation(list(), lat, lon);
}

function distanceKm(station, lat, lon) {
  return tide.distanceKm(lat, lon, station.lat, station.lon);
}

module.exports = {
  year: table.year,
  list: list,
  byId: byId,
  nearest: nearest,
  distanceKm: distanceKm
};
