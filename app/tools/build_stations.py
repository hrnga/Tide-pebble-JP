#!/usr/bin/env python3
"""Build the tide-station table from JMA's tide-table pages.

    python3 -I tools/build_stations.py --year 2026 --cache <dir> --out <stations.json> [--only OD,TK]

Sources (気象庁 潮位表):
  English name : https://www.data.jma.go.jp/kaiyou/db/tide/suisan/suisan.php?stn=XX&... (page title)
  station list : https://www.data.jma.go.jp/kaiyou/db/tide/suisan/station.php?ys=YEAR
                 (MSL above datum, main-4 constituents, link to the 60-constituent table)
  60 constituents: https://www.data.jma.go.jp/kaiyou/db/tide/suisan/harms60.php?stn=XX&year=YEAR&tyear=YEAR
                 ("遅角は現地子午線を基準にしています" = local-epoch kappa)

Downloads are cached in --cache so reruns don't hit the network.
"""
import argparse
import html
import json
import os
import re
import time
import urllib.request

BASE = 'https://www.data.jma.go.jp/kaiyou/db/tide/suisan/'
GREEK = {'σ': 'sigma', 'ρ': 'rho', 'χ': 'chi', 'π': 'pi', 'ψ': 'psi', 'φ': 'phi',
         'θ': 'theta', 'μ': 'mu', 'ν': 'nu', 'λ': 'lambda'}


def fetch(url, cache_path):
    if os.path.exists(cache_path):
        with open(cache_path, encoding='utf-8') as f:
            return f.read()
    req = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0'})
    data = urllib.request.urlopen(req, timeout=30).read().decode('utf-8', 'replace')
    with open(cache_path, 'w', encoding='utf-8') as f:
        f.write(data)
    time.sleep(0.5)
    return data


def cells(row):
    return [html.unescape(re.sub(r'<[^>]+>', '', c)).strip()
            for c in re.findall(r'<t[dh][^>]*>(.*?)</t[dh]>', row, re.S)]


def dm(text):
    m = re.match(r"(\d+)゜(\d+)'", text)
    return int(m.group(1)) + int(m.group(2)) / 60.0


def parse_station_list(page):
    out = []
    for row in re.findall(r'<tr[^>]*>(.*?)</tr>', page, re.S):
        c = cells(row)
        if len(c) < 16 or not c[0].isdigit():
            continue
        # [no, code, name, lat, lon, MSL-datum, MSL elev, datum elev, M2 H, M2 k, S2 H, S2 k, K1 H, K1 k, O1 H, O1 k, ...]
        st = {'id': c[1], 'name': c[2], 'lat': round(dm(c[3]), 4), 'lon': round(dm(c[4]), 4),
              'z0': float(c[5]), 'has60': 'harms60.php' in row,
              'main4': [['M2', float(c[8]), float(c[9])], ['S2', float(c[10]), float(c[11])],
                        ['K1', float(c[12]), float(c[13])], ['O1', float(c[14]), float(c[15])]]}
        out.append(st)
    return out


def parse_harms60(page):
    lon = None
    m = re.search(r'(\d+)度\s*(\d+)分\s*(\d+)秒', page)
    if m:
        lon = int(m.group(1)) + int(m.group(2)) / 60.0 + int(m.group(3)) / 3600.0
    consts = []
    for row in re.findall(r'<tr[^>]*>(.*?)</tr>', page, re.S):
        c = cells(row)
        if len(c) != 4 or not re.match(r'^[\d.]+$', c[1]):
            continue
        name = re.sub(r'\s*\(.*\)$', '', c[0]).replace(' ', '')
        for g, latin in GREEK.items():
            name = name.replace(g, latin)
        consts.append([name, float(c[1]), float(c[2]), float(c[3])])
    return lon, consts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--year', type=int, default=2026)
    ap.add_argument('--cache', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--only', default='')
    ap.add_argument('--suisan-years', default='',
                    help='also download JMA hourly prediction txt for these years (comma list)')
    args = ap.parse_args()
    os.makedirs(args.cache, exist_ok=True)

    page = fetch(BASE + 'station.php?ys=%d' % args.year,
                 os.path.join(args.cache, 'station%d.html' % args.year))
    stations = parse_station_list(page)
    only = set(filter(None, args.only.split(',')))
    result = []
    for st in stations:
        if only and st['id'] not in only:
            continue
        entry = {'id': st['id'], 'name': st['name'], 'lat': st['lat'], 'lon': st['lon'],
                 'z0': st['z0'], 'source': 'main4', 'k': []}
        # English (romanized) name from the station's tide-table page title: 小田原（ODAWARA）
        sp = fetch(BASE + 'suisan.php?stn=%s&ys=%d&ms=1&ds=1&ye=%d&me=1&de=1' % (st['id'], args.year, args.year),
                   os.path.join(args.cache, 'suisan_%s_%d.html' % (st['id'], args.year)))
        m = re.search(r'<title>[^<]*（([^）<]+)）</title>', sp)
        entry['nameEn'] = m.group(1).strip() if m else st['id']
        if st['has60']:
            hp = fetch(BASE + 'harms60.php?stn=%s&year=%d&tyear=%d' % (st['id'], args.year, args.year),
                       os.path.join(args.cache, 'harms60_%s_%d.html' % (st['id'], args.year)))
            lon, consts = parse_harms60(hp)
            if lon:
                entry['lon'] = round(lon, 5)
            entry['source'] = 'jma60'
            entry['speeds'] = {c[0]: c[1] for c in consts}
            for name, _speed, amp, kappa in consts:
                entry['k'] += [name, amp, kappa]
        else:
            for name, amp, kappa in st['main4']:
                entry['k'] += [name, amp, kappa]
        result.append(entry)
    for year in filter(None, args.suisan_years.split(',')):
        for st in result:
            path = os.path.join(args.cache, 'suisan_%s_%s.txt' % (st['id'], year))
            if not os.path.exists(path):
                url = 'https://www.data.jma.go.jp/kaiyou/data/db/tide/suisan/txt/%s/%s.txt' % (year, st['id'])
                req = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0'})
                with open(path, 'wb') as f:
                    f.write(urllib.request.urlopen(req, timeout=30).read())
                time.sleep(0.5)
    with open(args.out, 'w', encoding='utf-8') as f:
        json.dump(result, f, ensure_ascii=False)
    print('stations: %d (jma60: %d)' % (len(result), sum(1 for r in result if r['source'] == 'jma60')))


if __name__ == '__main__':
    main()
