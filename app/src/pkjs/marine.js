/*
 * Offshore wave height and sea surface temperature from the Open-Meteo Marine API
 * (https://open-meteo.com/en/docs/marine-weather-api), the hourly value closest to now.
 * Needs the network; failures give null values and never affect the tide data.
 */
'use strict';

var MARINE_API = 'https://marine-api.open-meteo.com/v1/marine';

// onDone({ wave: metres|null, temp: °C|null, fetchedMs })
function fetchMarine(lat, lon, onDone) {
  var done = false;
  function finish(wave, temp) {
    if (done) return;
    done = true;
    onDone({ wave: wave, temp: temp, fetchedMs: Date.now() });
  }
  var request = new XMLHttpRequest();
  request.open('GET', MARINE_API + '?latitude=' + encodeURIComponent(lat) +
    '&longitude=' + encodeURIComponent(lon) +
    '&hourly=wave_height,sea_surface_temperature&forecast_days=1&timezone=GMT&timeformat=unixtime', true);
  request.timeout = 15000;
  request.onload = function() {
    try {
      var hourly = JSON.parse(request.responseText).hourly;
      var nowSec = Date.now() / 1000;
      var best = 0;
      for (var i = 0; i < hourly.time.length; i += 1) {
        if (Math.abs(hourly.time[i] - nowSec) < Math.abs(hourly.time[best] - nowSec)) best = i;
      }
      var wave = hourly.wave_height[best];
      var temp = hourly.sea_surface_temperature[best];
      finish(typeof wave === 'number' ? wave : null, typeof temp === 'number' ? temp : null);
    } catch (e) {
      finish(null, null);
    }
  };
  request.onerror = request.ontimeout = function() { finish(null, null); };
  request.send();
}

module.exports = { fetchMarine: fetchMarine };
