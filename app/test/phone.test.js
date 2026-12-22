/*
 * Phone side (index.js) against a mocked PebbleKit JS environment: what it sends to the watch
 * on hello, on request_day and after the settings page is saved.
 */
'use strict';
var test = require('node:test');
var assert = require('node:assert');
var path = require('path');
var record = require('../src/pkjs/day_record.js');

function setup(opts) {
  var listeners = {};
  var sent = [];
  var store = {};
  var opened = [];
  global.localStorage = {
    getItem: function(k) { return Object.prototype.hasOwnProperty.call(store, k) ? store[k] : null; },
    setItem: function(k, v) { store[k] = String(v); },
    removeItem: function(k) { delete store[k]; }
  };
  Object.defineProperty(global, 'navigator', { configurable: true, writable: true, value: { geolocation: { getCurrentPosition: function(ok, fail) {
    if (opts.position) ok({ coords: { latitude: opts.position[0], longitude: opts.position[1] } });
    else fail(new Error('no fix'));
  } } } });
  global.XMLHttpRequest = function() {};
  global.XMLHttpRequest.prototype = { open: function() {}, send: function() { this.onerror(); } };
  global.Pebble = {
    addEventListener: function(name, fn) { listeners[name] = fn; },
    sendAppMessage: function(dict, ok) { sent.push(dict); setImmediate(ok); },
    openURL: function(url) { opened.push(url); }
  };
  Object.keys(opts.storage || {}).forEach(function(k) { store[k] = opts.storage[k]; });
  var file = path.join(__dirname, '..', 'src', 'pkjs', 'index.js');
  delete require.cache[require.resolve(file)];
  require(file);
  return { listeners: listeners, sent: sent, store: store, opened: opened };
}

function settle() {
  return new Promise(function(r) { setTimeout(r, 1500); });
}

function hello(id, held) {
  return { payload: { hello: [id ? id.charCodeAt(0) : 0, id ? id.charCodeAt(1) : 0, held, 0, 0] } };
}

test('first start with a GPS fix near Odawara: status, station, config, 7 days, done', async function() {
  var env = setup({ position: [35.25, 139.16] });
  env.listeners.appmessage(hello('', 0));
  await settle();
  var keys = env.sent.map(function(d) { return Object.keys(d).join('+'); });
  assert.deepStrictEqual(keys, ['status', 'station+config', 'day', 'day', 'day', 'day', 'day', 'day', 'day', 'status']);
  assert.strictEqual(env.sent[0].status, 1);
  assert.strictEqual(String.fromCharCode(env.sent[1].station[0], env.sent[1].station[1]), 'OD');
  var today = record.jstDayOf(Date.now());
  var days = env.sent.filter(function(d) { return d.day; }).map(function(d) { return record.decode(d.day).jstDay - today; });
  assert.deepStrictEqual(days, [0, 1, -1, 2, -2, 3, -3]);
  assert.strictEqual(env.store.lastStation, 'OD');
});

test('watch already has the 7 days of the same station: station and config only', async function() {
  var env = setup({ position: [35.25, 139.16], storage: { lastStation: 'OD' } });
  env.listeners.appmessage(hello('OD', 7));
  await settle();
  assert.deepStrictEqual(env.sent.map(function(d) { return Object.keys(d).join('+'); }), ['station+config']);
});

test('no position and no previous station: asks for a station', async function() {
  var env = setup({ position: null });
  env.listeners.appmessage(hello('', 0));
  await settle();
  assert.deepStrictEqual(env.sent, [{ status: 3 }]);
});

test('no position: keeps the previous station without a distance', async function() {
  var env = setup({ position: null, storage: { lastStation: 'TK' } });
  env.listeners.appmessage(hello('', 0));
  await settle();
  var st = env.sent[1].station;
  assert.strictEqual(String.fromCharCode(st[0], st[1]), 'TK');
  assert.strictEqual(st[6] | (st[7] << 8), 0xffff);
});

test('request_day inside ±30 days answers one record, outside answers unavailable', async function() {
  var env = setup({ position: null, storage: { lastStation: 'OD' } });
  var today2000 = record.jstDayOf(Date.now()) - record.EPOCH2000;
  env.listeners.appmessage({ payload: { request_day: today2000 + 10 } });
  env.listeners.appmessage({ payload: { request_day: today2000 + 31 } });
  await settle();
  assert.strictEqual(record.decode(env.sent[0].day).jstDay - record.EPOCH2000, today2000 + 10);
  assert.deepStrictEqual(env.sent[1], { status: 4 });
});

test('settings: choosing a station resends everything, display-only changes send config', async function() {
  var env = setup({ position: [35.25, 139.16], storage: { lastStation: 'OD', lastSentStation: 'OD' } });
  var fixed = { mode: 'fixed', stationId: 'TK', startView: 0, spanPast: 6, spanFuture: 17, dragReturn: 30, slack: 30,
    showBar: false, showWave: false, showTemp: false };
  env.listeners.webviewclosed({ response: encodeURIComponent(JSON.stringify(fixed)) });
  await settle();
  assert.strictEqual(env.sent[0].status, 2);
  assert.strictEqual(env.sent.filter(function(d) { return d.day; }).length, 7);
  env.sent.length = 0;
  fixed.showBar = true;
  env.listeners.webviewclosed({ response: encodeURIComponent(JSON.stringify(fixed)) });
  await settle();
  assert.strictEqual(env.sent.length, 1);
  assert.strictEqual(env.sent[0].config[6], 1);
  assert.strictEqual(env.sent[0].config[7], 0);
  fixed.backlight = 30;
  env.sent.length = 0;
  env.listeners.webviewclosed({ response: encodeURIComponent(JSON.stringify(fixed)) });
  await settle();
  assert.strictEqual(env.sent[0].config[7], 30);
});

test('settings page opens as a data: URL with the state and all stations embedded', async function() {
  var env = setup({ position: [35.25, 139.16], storage: { lastStation: 'OD' } });
  env.listeners.showConfiguration();
  await settle();
  var html = decodeURIComponent(env.opened[0].slice('data:text/html;charset=utf-8,'.length));
  assert.ok(html.indexOf('"current":"OD"') > 0);
  assert.ok(html.indexOf('/*STATE*/') < 0 && html.indexOf('/*STATIONS*/') < 0);
  assert.ok(html.indexOf('"小田原"') > 0);
  assert.ok(html.indexOf('fonts.googleapis') < 0);
});
