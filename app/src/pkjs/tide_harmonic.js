/*
 * Astronomical tide prediction from harmonic constants (ES5, runs in PebbleKit JS and Node).
 *
 *   eta(t) = Z0 + sum f * H * cos(V(t) + u + p * lambda - kappa)
 *
 * - V(t): Schureman equilibrium argument at Greenwich for time t (UT), evaluated directly
 *   from the mean longitudes T, s, h, p, p1 at t (so V0 + sigma*t is implicit).
 * - f, u: Schureman nodal factor / correction, evaluated from the lunar node N at t.
 * - kappa: JMA "遅角" referenced to the local meridian (local epoch). The local equilibrium
 *   argument is V_G + p * lambda_east, where p is the species number (coefficient of T).
 * - Z0 and H are in cm above the tide-table datum (潮位表基準面), so results compare
 *   directly with JMA tide tables.
 */
(function(root) {
  var D2R = Math.PI / 180;

  // Schureman argument coefficients on [T, s, h, p, p1] plus a constant phase (deg),
  // and the nodal-correction family. Compound constituents are listed as combinations.
  var BASE = {
    Sa: [[0, 0, 1, 0, 0], 0, 'none'],
    Ssa: [[0, 0, 2, 0, 0], 0, 'none'],
    Mm: [[0, 1, 0, -1, 0], 0, 'Mm'],
    Mf: [[0, 2, 0, 0, 0], 0, 'Mf'],
    '2Q1': [[1, -4, 1, 2, 0], 90, 'O1'],
    sigma1: [[1, -4, 3, 0, 0], 90, 'O1'],
    Q1: [[1, -3, 1, 1, 0], 90, 'O1'],
    rho1: [[1, -3, 3, -1, 0], 90, 'O1'],
    O1: [[1, -2, 1, 0, 0], 90, 'O1'],
    M1: [[1, -1, 1, 0, 0], -90, 'M1'],
    chi1: [[1, -1, 3, -1, 0], -90, 'J1'],
    pi1: [[1, 0, -2, 0, 1], 90, 'none'],
    P1: [[1, 0, -1, 0, 0], 90, 'none'],
    S1: [[1, 0, 0, 0, 0], 0, 'none'],
    K1: [[1, 0, 1, 0, 0], -90, 'K1'],
    psi1: [[1, 0, 2, 0, -1], -90, 'none'],
    phi1: [[1, 0, 3, 0, 0], -90, 'none'],
    theta1: [[1, 1, -1, 1, 0], -90, 'J1'],
    J1: [[1, 1, 1, -1, 0], -90, 'J1'],
    OO1: [[1, 2, 1, 0, 0], -90, 'OO1'],
    '2N2': [[2, -4, 2, 2, 0], 0, 'M2'],
    mu2: [[2, -4, 4, 0, 0], 0, 'M2'],
    N2: [[2, -3, 2, 1, 0], 0, 'M2'],
    nu2: [[2, -3, 4, -1, 0], 0, 'M2'],
    M2: [[2, -2, 2, 0, 0], 0, 'M2'],
    lambda2: [[2, -1, 0, 1, 0], 180, 'M2'],
    L2: [[2, -1, 2, -1, 0], 180, 'L2'],
    T2: [[2, 0, -1, 0, 1], 0, 'none'],
    S2: [[2, 0, 0, 0, 0], 0, 'none'],
    R2: [[2, 0, 1, 0, -1], 180, 'none'],
    K2: [[2, 0, 2, 0, 0], 0, 'K2'],
    M3: [[3, -3, 3, 0, 0], 0, 'M3']
  };

  var COMPOUND = {
    MSf: { S2: 1, M2: -1 },
    MP1: { M2: 1, P1: -1 },
    SO1: { S2: 1, O1: -1 },
    OQ2: { O1: 1, Q1: 1 },
    MNS2: { M2: 1, N2: 1, S2: -1 },
    OP2: { O1: 1, P1: 1 },
    MKS2: { M2: 1, K2: 1, S2: -1 },
    MSN2: { M2: 1, S2: 1, N2: -1 },
    KJ2: { K1: 1, J1: 1 },
    '2SM2': { S2: 2, M2: -1 },
    MO3: { M2: 1, O1: 1 },
    SO3: { S2: 1, O1: 1 },
    MK3: { M2: 1, K1: 1 },
    SK3: { S2: 1, K1: 1 },
    MN4: { M2: 1, N2: 1 },
    M4: { M2: 2 },
    SN4: { S2: 1, N2: 1 },
    MS4: { M2: 1, S2: 1 },
    MK4: { M2: 1, K2: 1 },
    S4: { S2: 2 },
    SK4: { S2: 1, K2: 1 },
    '2MN6': { M2: 2, N2: 1 },
    M6: { M2: 3 },
    MSN6: { M2: 1, S2: 1, N2: 1 },
    '2MS6': { M2: 2, S2: 1 },
    '2MK6': { M2: 2, K2: 1 },
    '2SM6': { S2: 2, M2: 1 },
    MSK6: { M2: 1, S2: 1, K2: 1 }
  };

  // Mean-longitude rates in deg/hour, used for speed checks.
  var RATES = [15, 0.5490165, 0.0410686, 0.0046418, 0.0000020];

  function resolve(name) {
    if (BASE[name]) {
      return { coef: BASE[name][0].slice(), phase: BASE[name][1], nodal: [[BASE[name][2], 1]] };
    }
    var parts = COMPOUND[name];
    if (!parts) {
      throw new Error('Unknown constituent ' + name);
    }
    var out = { coef: [0, 0, 0, 0, 0], phase: 0, nodal: [] };
    for (var key in parts) {
      if (!parts.hasOwnProperty(key)) continue;
      var n = parts[key];
      var b = resolve(key);
      for (var i = 0; i < 5; i += 1) out.coef[i] += n * b.coef[i];
      out.phase += n * b.phase;
      for (var j = 0; j < b.nodal.length; j += 1) out.nodal.push([b.nodal[j][0], n * b.nodal[j][1]]);
    }
    return out;
  }

  var s_cache = {};
  function constituent(name) {
    if (!s_cache[name]) {
      var c = resolve(name);
      c.speed = 0;
      for (var i = 0; i < 5; i += 1) c.speed += c.coef[i] * RATES[i];
      s_cache[name] = c;
    }
    return s_cache[name];
  }

  // Mean longitudes (deg) at unix ms. T = hour angle of the mean sun at Greenwich.
  function astro(ms) {
    var jd = ms / 86400000 + 2440587.5;
    var c = (jd - 2451545.0) / 36525;
    var utHours = ((ms / 3600000) % 24 + 24) % 24;
    return {
      T: 180 + 15 * utHours,
      s: 218.3164477 + 481267.88123421 * c,
      h: 280.46646 + 36000.76983 * c,
      p: 83.3532465 + 4069.0137287 * c,
      N: 125.04452 - 1934.136261 * c,
      p1: 282.93768 + 1.71946 * c
    };
  }

  // Schureman nodal factors f and corrections u (deg) for each family.
  function nodal(a) {
    var N = a.N * D2R;
    var I = Math.acos(0.91370 - 0.03569 * Math.cos(N));
    var nu = Math.asin(0.08968 * Math.sin(N) / Math.sin(I));
    var xi = N - 2 * Math.atan2(0.64412 * Math.sin(N / 2), Math.cos(N / 2)) - nu;
    var sinI = Math.sin(I);
    var sin2I = Math.sin(2 * I);
    var cosHalf = Math.cos(I / 2);
    var nup = Math.atan2(sin2I * Math.sin(nu), sin2I * Math.cos(nu) + 0.3347);
    var nupp2 = Math.atan2(sinI * sinI * Math.sin(2 * nu), sinI * sinI * Math.cos(2 * nu) + 0.0727);
    var P = a.p * D2R - xi;
    var tanHalf2 = Math.pow(Math.tan(I / 2), 2);
    var invRa = Math.sqrt(1 - 12 * tanHalf2 * Math.cos(2 * P) + 36 * tanHalf2 * tanHalf2);
    var R = Math.atan2(Math.sin(2 * P), 1 / (6 * tanHalf2) - Math.cos(2 * P));
    // M1 (Doodson/IHO form, matches JMA): f cos u = 2cos p + 0.4cos(p-N), f sin u = sin p + 0.2sin(p-N)
    var pr = a.p * D2R;
    var m1c = 2 * Math.cos(pr) + 0.4 * Math.cos(pr - N);
    var m1s = Math.sin(pr) + 0.2 * Math.sin(pr - N);
    var fO1 = sinI * cosHalf * cosHalf / 0.3800;
    var fM2 = Math.pow(cosHalf, 4) / 0.9154;
    var uM2 = 2 * xi - 2 * nu;
    return {
      none: [1, 0],
      Mm: [(2 / 3 - sinI * sinI) / 0.5021, 0],
      Mf: [sinI * sinI / 0.1578, -2 * xi],
      O1: [fO1, 2 * xi - nu],
      M1: [Math.sqrt(m1c * m1c + m1s * m1s), Math.atan2(m1s, m1c)],
      J1: [sin2I / 0.7214, -nu],
      OO1: [sinI * Math.pow(Math.sin(I / 2), 2) / 0.0164, -2 * xi - nu],
      K1: [Math.sqrt(0.8965 * sin2I * sin2I + 0.6001 * sin2I * Math.cos(nu) + 0.1006), -nup],
      M2: [fM2, uM2],
      K2: [Math.sqrt(19.0444 * Math.pow(sinI, 4) + 2.7702 * sinI * sinI * Math.cos(2 * nu) + 0.0981), -nupp2],
      L2: [fM2 * invRa, uM2 - R],
      M3: [Math.pow(fM2, 1.5), 1.5 * uM2]
    };
  }

  // JMA keeps f and u constant through each calendar year (verified against its tables:
  // the M1 phase jumps at New Year), evaluated at the year's reference instant below.
  var JST_MS = 9 * 3600000;
  var NODAL_REF = { month: 6, day: 2 }; // 0-based month: July 2, 00:00 JST

  function yearOf(ms) {
    return new Date(ms + JST_MS).getUTCFullYear();
  }

  // Per-station terms for one calendar year (JST), cached on the station object.
  function termsFor(station, ms) {
    var year = yearOf(ms);
    if (!station._terms) station._terms = {};
    if (!station._terms[year]) {
      station._terms[year] = prepare(station, Date.UTC(year, NODAL_REF.month, NODAL_REF.day) - JST_MS);
    }
    return station._terms[year];
  }

  // V is evaluated exactly at each time; f/u at refMs.
  function prepare(station, refMs) {
    var nod = nodal(astro(refMs));
    var terms = [];
    var k = station.k;
    for (var i = 0; i < k.length; i += 3) {
      var c = constituent(k[i]);
      var f = 1;
      var u = 0;
      for (var j = 0; j < c.nodal.length; j += 1) {
        var fu = nod[c.nodal[j][0]];
        var n = c.nodal[j][1];
        f *= Math.pow(fu[0], Math.abs(n));
        u += n * fu[1];
      }
      terms.push({
        coef: c.coef,
        amp: f * k[i + 1],
        // constant part of the angle (rad): phase + u + p*lambda - kappa
        off: (c.phase + c.coef[0] * station.lon - k[i + 2]) * D2R + u,
        w: c.speed * D2R / 3600000 // rad per ms
      });
    }
    return terms;
  }

  function angles(a) {
    return [a.T * D2R, a.s * D2R, a.h * D2R, a.p * D2R, a.p1 * D2R];
  }

  function evalAt(station, ms, wantSlope) {
    var terms = termsFor(station, ms);
    var g = angles(astro(ms));
    var z = station.z0;
    var dz = 0;
    for (var i = 0; i < terms.length; i += 1) {
      var t = terms[i];
      var ang = t.off + t.coef[0] * g[0] + t.coef[1] * g[1] + t.coef[2] * g[2] +
        t.coef[3] * g[3] + t.coef[4] * g[4];
      z += t.amp * Math.cos(ang);
      if (wantSlope) dz -= t.amp * t.w * Math.sin(ang);
    }
    return wantSlope ? [z, dz] : z;
  }

  // Heights (cm above datum) at startMs + i * stepMs.
  function series(station, startMs, count, stepMs) {
    var out = [];
    for (var i = 0; i < count; i += 1) out.push(evalAt(station, startMs + i * stepMs, false));
    return out;
  }

  // High/low waters in [startMs, endMs): scan slope at a coarse step, bisect each sign change
  // of the slope to ~1 s. Returns [{t: ms, h: cm, high: bool}].
  function extrema(station, startMs, endMs, stepMs) {
    stepMs = stepMs || 6 * 60000;
    var out = [];
    var t0 = startMs;
    var d0 = evalAt(station, t0, true)[1];
    for (var t1 = startMs + stepMs; t1 <= endMs; t1 += stepMs) {
      var d1 = evalAt(station, t1, true)[1];
      if ((d0 > 0 && d1 <= 0) || (d0 < 0 && d1 >= 0)) {
        var lo = t0;
        var hi = t1;
        var dlo = d0;
        while (hi - lo > 1000) {
          var mid = (lo + hi) / 2;
          var dm = evalAt(station, mid, true)[1];
          if ((dlo > 0) === (dm > 0)) {
            lo = mid;
            dlo = dm;
          } else {
            hi = mid;
          }
        }
        var te = Math.round((lo + hi) / 2);
        out.push({ t: te, h: evalAt(station, te, false), high: d0 > 0 });
      }
      t0 = t1;
      d0 = d1;
    }
    return out;
  }

  function distanceKm(lat1, lon1, lat2, lon2) {
    var dLat = (lat2 - lat1) * D2R;
    var dLon = (lon2 - lon1) * D2R;
    var a = Math.sin(dLat / 2) * Math.sin(dLat / 2) +
      Math.cos(lat1 * D2R) * Math.cos(lat2 * D2R) * Math.sin(dLon / 2) * Math.sin(dLon / 2);
    return 12742 * Math.atan2(Math.sqrt(a), Math.sqrt(1 - a));
  }

  function nearestStation(stations, lat, lon) {
    var best = null;
    var bestKm = Infinity;
    for (var i = 0; i < stations.length; i += 1) {
      var km = distanceKm(lat, lon, stations[i].lat, stations[i].lon);
      if (km < bestKm) {
        bestKm = km;
        best = stations[i];
      }
    }
    return best ? { station: best, km: bestKm } : null;
  }

  // For least-squares fitting (tools only): per constituent [f cos A, f sin A] at ms, where
  // H cos(A - kappa) = H cos(kappa) * f cos A + H sin(kappa) * f sin A.
  var s_basisStations = {};
  function basis(names, lon, ms) {
    var key = lon + ':' + names.join(',');
    if (!s_basisStations[key]) {
      var k = [];
      for (var i = 0; i < names.length; i += 1) k.push(names[i], 1, 0);
      s_basisStations[key] = { lon: lon, z0: 0, k: k };
    }
    var terms = termsFor(s_basisStations[key], ms);
    var g = angles(astro(ms));
    var out = [];
    for (var j = 0; j < terms.length; j += 1) {
      var t = terms[j];
      var ang = t.off + t.coef[0] * g[0] + t.coef[1] * g[1] + t.coef[2] * g[2] +
        t.coef[3] * g[3] + t.coef[4] * g[4];
      out.push(t.amp * Math.cos(ang), t.amp * Math.sin(ang));
    }
    return out;
  }

  var api = {
    basis: basis,
    series: series,
    extrema: extrema,
    nearestStation: nearestStation,
    distanceKm: distanceKm,
    constituent: constituent,
    names: function() {
      return Object.keys(BASE).concat(Object.keys(COMPOUND));
    }
  };
  if (typeof module !== 'undefined' && module.exports) {
    module.exports = api;
  } else {
    root.TideHarmonic = api;
  }
}(this));
