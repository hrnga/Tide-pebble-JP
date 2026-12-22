/*
 * Tide Pebble JP — phone side (PebbleKit JS).
 *
 * Computes tides offline from JMA harmonic constants and sends them to the watch as day records
 * (day_record.js). Protocol (implementation plan: 通信):
 *   phone → watch: station, day, config, marine (byte arrays), status (int)
 *   watch → phone: hello [station id 2 bytes, days held in today±3, today (days since 2000) u16],
 *                  request_day (days since 2000)
 */
'use strict';

var stations = require('./stations.js');
var record = require('./day_record.js');
var marine = require('./marine.js');

var WINDOW_DAYS = 3;
var REMOTE_DAYS = 30;
var STATUS = { DONE: 0, CALCULATING: 1, UPDATING: 2, NO_STATION: 3, DAY_UNAVAILABLE: 4 };
var DEFAULTS = {
  mode: 'gps',          // 'gps' = nearest station to the phone, 'fixed' = stationId
  stationId: null,
  startView: 0,         // 0 one day, 1 time span
  spanPast: 6,
  spanFuture: 17,
  dragReturn: 30,       // seconds
  slack: 30,            // minutes either side of high/low shown as 潮止まり
  showBar: false,
  showWave: false,
  showTemp: false,
  backlight: 0          // seconds the backlight stays on at launch; 0 = watch setting
};

// ---- storage --------------------------------------------------------------------------------

function loadJson(key) {
  try {
    return JSON.parse(localStorage.getItem(key) || 'null');
  } catch (e) {
    return null;
  }
}

function loadSettings() {
  var s = loadJson('settings') || {};
  var out = {};
  Object.keys(DEFAULTS).forEach(function(k) { out[k] = s[k] === undefined ? DEFAULTS[k] : s[k]; });
  return out;
}

function saveSettings(s) {
  localStorage.setItem('settings', JSON.stringify(s));
}

// ---- encoding -------------------------------------------------------------------------------

function u16(out, v) {
  v &= 0xffff;
  out.push(v & 0xff, (v >> 8) & 0xff);
}

function encodeStation(st, km) {
  var out = [st.id.charCodeAt(0), st.id.charCodeAt(1)];
  u16(out, st.axisLo);
  u16(out, st.axisHi);
  u16(out, km == null ? 0xffff : Math.round(km));
  var name = st.nameEn.slice(0, 31);
  out.push(name.length);
  for (var i = 0; i < name.length; i += 1) out.push(name.charCodeAt(i) & 0x7f);
  return out;
}

function encodeConfig(s) {
  var out = [s.startView, s.spanPast, s.spanFuture];
  u16(out, s.dragReturn);
  out.push(s.slack, (s.showBar ? 1 : 0) | (s.showWave ? 2 : 0) | (s.showTemp ? 4 : 0), s.backlight);
  return out;
}

function encodeMarine(m) {
  var out = [];
  u16(out, m.wave == null ? 0xffff : Math.round(m.wave * 100));
  u16(out, m.temp == null ? 0x8000 : Math.round(m.temp * 10));
  var sec = Math.floor(m.fetchedMs / 1000);
  out.push(sec & 0xff, (sec >>> 8) & 0xff, (sec >>> 16) & 0xff, (sec >>> 24) & 0xff);
  return out;
}

// ---- sending --------------------------------------------------------------------------------

var s_queue = [];
var s_sending = false;

function send(dict) {
  s_queue.push({ dict: dict, tries: 0 });
  pump();
}

function pump() {
  if (s_sending || !s_queue.length) return;
  s_sending = true;
  var item = s_queue[0];
  Pebble.sendAppMessage(item.dict, function() {
    s_queue.shift();
    s_sending = false;
    setTimeout(pump, 60);
  }, function() {
    item.tries += 1;
    if (item.tries >= 4) s_queue.shift();
    s_sending = false;
    setTimeout(pump, 400);
  });
}

// ---- station --------------------------------------------------------------------------------

function getPosition(maxAgeMs, done) {
  if (!navigator.geolocation) {
    done(null);
    return;
  }
  navigator.geolocation.getCurrentPosition(function(p) {
    var pos = { lat: p.coords.latitude, lon: p.coords.longitude };
    localStorage.setItem('lastPos', JSON.stringify(pos));
    done(pos);
  }, function() {
    done(null);
  }, { enableHighAccuracy: false, timeout: 15000, maximumAge: maxAgeMs });
}

// done(station|null, km|null)
function resolveStation(settings, done) {
  getPosition(30 * 60000, function(pos) {
    var st = null;
    var km = null;
    if (settings.mode === 'fixed' && settings.stationId) {
      st = stations.byId(settings.stationId);
      if (st && pos) km = stations.distanceKm(st, pos.lat, pos.lon);
    } else if (pos) {
      var n = stations.nearest(pos.lat, pos.lon);
      st = n.station;
      km = n.km;
    }
    if (!st) {
      // No position: keep using the last station (spec: 設定画面 / うまくいかないとき).
      st = stations.byId(localStorage.getItem('lastStation'));
    }
    if (st) localStorage.setItem('lastStation', st.id);
    done(st, km);
  });
}

function sendWindow(st, km, settings, status) {
  var today = record.jstDayOf(Date.now());
  if (status !== null) send({ status: status });
  send({ station: encodeStation(st, km), config: encodeConfig(settings) });
  // Today first, then outward, so the main screen can draw as soon as possible.
  [0, 1, -1, 2, -2, 3, -3].forEach(function(o) {
    send({ day: record.build(st, today + o) });
  });
  send({ status: STATUS.DONE });
  localStorage.setItem('lastSentDay', String(today));
  localStorage.setItem('lastSentStation', st.id);
}

function sendMarine(st, settings) {
  if (!settings.showWave && !settings.showTemp) return;
  marine.fetchMarine(st.lat, st.lon, function(m) {
    send({ marine: encodeMarine(m) });
  });
}

// ---- watch requests -------------------------------------------------------------------------

function onHello(bytes) {
  var watchStation = bytes[0] ? String.fromCharCode(bytes[0], bytes[1]) : '';
  var held = bytes[2];
  var settings = loadSettings();
  resolveStation(settings, function(st, km) {
    if (!st) {
      send({ status: STATUS.NO_STATION });
      return;
    }
    if (st.id !== watchStation || held < 2 * WINDOW_DAYS + 1) {
      sendWindow(st, km, settings, watchStation ? (st.id !== watchStation ? STATUS.UPDATING : null) : STATUS.CALCULATING);
    } else {
      // Same station and the watch has all 7 days: refresh the distance and settings only.
      send({ station: encodeStation(st, km), config: encodeConfig(settings) });
    }
    sendMarine(st, settings);
  });
}

function onRequestDay(day2000) {
  var day = day2000 + record.EPOCH2000;
  var today = record.jstDayOf(Date.now());
  var st = stations.byId(localStorage.getItem('lastStation'));
  if (!st || Math.abs(day - today) > REMOTE_DAYS) {
    send({ status: STATUS.DAY_UNAVAILABLE });
    return;
  }
  send({ day: record.build(st, day) });
}

Pebble.addEventListener('ready', function() {
  console.log('Tide Pebble JP ready');
});

Pebble.addEventListener('appmessage', function(e) {
  var p = e.payload;
  if (p.hello !== undefined) onHello(p.hello);
  if (p.request_day !== undefined) onRequestDay(p.request_day);
});

// ---- settings page --------------------------------------------------------------------------

Pebble.addEventListener('showConfiguration', function() {
  var html = require('./settings-html.js');
  getPosition(10 * 60000, function(pos) {
    if (!pos) pos = loadJson('lastPos');
    var state = {
      settings: loadSettings(),
      position: pos,
      current: localStorage.getItem('lastStation'),
      positionFresh: !!pos
    };
    var json = JSON.stringify(state).replace(/[<>&\u2028\u2029]/g, function(ch) {
      return '\\u' + ('0000' + ch.charCodeAt(0).toString(16)).slice(-4);
    });
    Pebble.openURL('data:text/html;charset=utf-8,' +
      encodeURIComponent(html.replace('/*STATE*/null', json)));
  });
});

Pebble.addEventListener('webviewclosed', function(e) {
  if (!e || !e.response) return;
  var next;
  try {
    next = JSON.parse(decodeURIComponent(e.response));
  } catch (err) {
    return;
  }
  if (!next || typeof next !== 'object') return;
  var prev = loadSettings();
  var settings = {};
  Object.keys(DEFAULTS).forEach(function(k) { settings[k] = next[k] === undefined ? prev[k] : next[k]; });
  saveSettings(settings);
  var stationChanged = settings.mode !== prev.mode || settings.stationId !== prev.stationId;
  resolveStation(settings, function(st, km) {
    if (!st) {
      send({ status: STATUS.NO_STATION });
      return;
    }
    var lastSent = localStorage.getItem('lastSentStation');
    if (stationChanged || lastSent !== st.id) {
      sendWindow(st, km, settings, STATUS.UPDATING);
    } else {
      send({ config: encodeConfig(settings) });
    }
    var marineOn = (settings.showWave && !prev.showWave) || (settings.showTemp && !prev.showTemp);
    if (marineOn) sendMarine(st, settings);
  });
});
