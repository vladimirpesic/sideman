#!/usr/bin/env python3
"""Record REAPER's own tempo-map conversions for HostContext's tests (task P6.1, plan §10.2 T1).

For each case below, REAPER builds a project with the case's tempo and time-signature markers, saves it as
fixtures/reaper/tempo_maps/<case>.rpp, and writes fixtures/reaper/tempo_maps/<case>.json: the markers as REAPER
reports them (GetTempoTimeSigMarker), and REAPER's conversions on a grid (TimeMap2_QNToTime, TimeMap2_timeToQN,
TimeMap_GetTimeSigAtTime, TimeMap2_timeToBeats). The plugin's TempoMap must reproduce them.

Usage: record_tempo_maps.py [--reaper PATH]
  --reaper  REAPER executable (default: SIDEMAN_REAPER_BIN)
REAPER runs once, with a temporary resource folder (the user's configuration is not touched), and quits.
Exit status: 0 when every case was recorded, 1 when REAPER failed, 2 on usage errors.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "fixtures" / "reaper" / "tempo_maps"

# Markers: (time in seconds, bpm, numerator or 0 for no change, denominator or 0, gradual change to the next marker).
CASES = {
    "constant_120": [(0.0, 120.0, 4, 4, False)],
    "step_100_140_waltz": [(0.0, 100.0, 4, 4, False), (9.6, 140.0, 3, 4, False)],
    "ramp_90_150": [(0.0, 90.0, 4, 4, True), (16.0, 150.0, 0, 0, False)],
    "odd_metres": [(0.0, 96.0, 6, 8, False), (7.5, 96.0, 7, 8, False), (14.0, 120.0, 5, 4, False),
                   (24.0, 120.0, 12, 8, False)],
    "ramps_and_steps": [(0.0, 128.0, 4, 4, False), (7.5, 128.0, 0, 0, True), (15.0, 100.0, 2, 4, False),
                        (19.8, 160.0, 4, 4, True), (30.0, 80.0, 0, 0, False)],
}

LUA = r'''
local out_dir = "@OUT@"
local cases = @CASES@
local function json_number(x)
  if x ~= x or x == math.huge or x == -math.huge then return "null" end
  return string.format("%.12g", x)
end
local function bool(b) if b then return "true" else return "false" end end
for _, case in ipairs(cases) do
  reaper.Main_OnCommand(40859, 0) -- new project tab
  for _, m in ipairs(case.markers) do
    reaper.SetTempoTimeSigMarker(0, -1, m[1], -1, -1, m[2], m[3], m[4], m[5])
  end
  reaper.UpdateTimeline()
  reaper.Main_SaveProjectEx(0, out_dir .. "/" .. case.name .. ".rpp", 0)
  local f = io.open(out_dir .. "/" .. case.name .. ".json", "w")
  f:write('{\n "case": "' .. case.name .. '",\n "reaper": "' .. reaper.GetAppVersion() .. '",\n "markers": [\n')
  local n = reaper.CountTempoTimeSigMarkers(0)
  for i = 0, n - 1 do
    local _, timepos, measurepos, beatpos, bpm, num, den, linear = reaper.GetTempoTimeSigMarker(0, i)
    f:write(string.format('  {"seconds": %s, "measure": %d, "beat": %s, "bpm": %s, "numerator": %d, "denominator": %d, "linear": %s}%s\n',
      json_number(timepos), measurepos, json_number(beatpos), json_number(bpm), num, den, bool(linear), i < n - 1 and "," or ""))
  end
  f:write(' ],\n "quarter_notes": [\n')
  local first = true
  for qn = 0, 96, 0.75 do
    if not first then f:write(",\n") end
    first = false
    f:write(string.format('  {"qn": %s, "seconds": %s}', json_number(qn), json_number(reaper.TimeMap2_QNToTime(0, qn))))
  end
  f:write('\n ],\n "times": [\n')
  first = true
  for t = 0, 45, 0.37 do
    if not first then f:write(",\n") end
    first = false
    local qn = reaper.TimeMap2_timeToQN(0, t)
    local num, den, bpm = reaper.TimeMap_GetTimeSigAtTime(0, t)
    local beats, measures, cml, fullbeats, cdenom = reaper.TimeMap2_timeToBeats(0, t)
    f:write(string.format('  {"seconds": %s, "qn": %s, "bpm": %s, "numerator": %d, "denominator": %d, "measure": %d, "beat_in_measure": %s}',
      json_number(t), json_number(qn), json_number(bpm), num, den, measures, json_number(beats)))
  end
  f:write('\n ]\n}\n')
  f:close()
  reaper.Main_OnCommand(40860, 0) -- close project tab
end
local done = io.open(out_dir .. "/.recorded", "w")
done:write("ok\n")
done:close()
reaper.Main_OnCommand(40004, 0) -- quit
'''


def lua_cases() -> str:
    parts = []
    for name, markers in CASES.items():
        rows = ", ".join("{%r, %r, %d, %d, %s}" % (t, b, n, d, "true" if lin else "false")
                         for t, b, n, d, lin in markers)
        parts.append('{name = "%s", markers = {%s}}' % (name, rows))
    return "{" + ", ".join(parts) + "}"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--reaper", default=os.environ.get("SIDEMAN_REAPER_BIN"))
    args = parser.parse_args()
    if not args.reaper or not pathlib.Path(args.reaper).is_file():
        print("record_tempo_maps: give --reaper or set SIDEMAN_REAPER_BIN", file=sys.stderr)
        return 2
    OUT.mkdir(parents=True, exist_ok=True)
    marker = OUT / ".recorded"
    marker.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(prefix="sideman-reaper-") as temporary:
        folder = pathlib.Path(temporary)
        (folder / "reaper.ini").write_text("", encoding="utf-8")
        script = folder / "record.lua"
        script.write_text(LUA.replace("@OUT@", OUT.as_posix()).replace("@CASES@", lua_cases()), encoding="utf-8")
        result = subprocess.run([args.reaper, "-cfgfile", str(folder / "reaper.ini"), "-nosplash", "-newinst", "-new",
                                 str(script)], capture_output=True, text=True, timeout=300, check=False)
    if not marker.exists():
        print("record_tempo_maps: REAPER did not finish the script\n" + result.stderr[-2000:], file=sys.stderr)
        return 1
    marker.unlink()
    for name in CASES:
        data = json.loads((OUT / f"{name}.json").read_text(encoding="utf-8"))
        print(f"record_tempo_maps: {name}: {len(data['markers'])} markers, {len(data['quarter_notes'])} + "
              f"{len(data['times'])} conversions")
    return 0


if __name__ == "__main__":
    sys.exit(main())
