#!/usr/bin/env python3
"""T8 REAPER acceptance (plan §10.2): drives REAPER with Lua scripts and checks Sideman's REAPER integration.

Stage "bridge" (task P6.2): REAPER builds a project from the fixture songs (a tempo change into 3/4, audio tracks, a
MIDI item with a drum note and a muted note, a muted track, a time selection), loads the ReaperBridge probe
(plugins/tests/reaperprobe, a test-only VST3 and CLAP) on its own track, and the probe reports what every bridge
function returned; REAPER's own answers for the same project are written beside it and the two are compared. The stage
runs once per format: the VST3 reaches REAPER through IReaperHostApplication, the CLAP through REAPER's host
extension (ADR-055); REAPER sees only that format's folder, and the probe is added with the format's prefix.

Usage: acceptance.py [--reaper PATH] [--probe PATH] [--clap-probe PATH] [--formats vst3 clap] [--keep]
  --reaper      REAPER executable (default: SIDEMAN_REAPER_BIN)
  --probe       the probe's .vst3 bundle (default: the dev-linux build)
  --clap-probe  the probe's .clap (default: the dev-linux build; Linux only for now)
  --formats     the formats to check (default: vst3, and clap on Linux)
  --keep        keep the temporary project folders and print their paths
REAPER runs with a temporary resource folder (the user's configuration is not touched) and quits by itself.
Exit status: 0 when every check passed, 1 when one failed, 2 on usage errors.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import platform
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ARTEFACTS = ROOT / "build" / "dev-linux" / "plugins" / "tests" / "SidemanReaperProbe_artefacts" / "Debug"
DEFAULT_PROBE = ARTEFACTS / "VST3" / "Sideman Reaper Probe.vst3"
DEFAULT_CLAP_PROBE = ARTEFACTS / "CLAP" / "Sideman Reaper Probe.clap"
# REAPER's setting for its CLAP folders on this platform (its reaper.ini key).
NOTES_TRACK = "Bass notes (Sideman)"
CLAP_PATH_KEYS = {("Linux", "x86_64"): "clap_path_linux-x86_64", ("Linux", "aarch64"): "clap_path_linux-aarch64"}

LUA = r'''
local media = "@FOLDER@/media"
local folder = "@FOLDER@"
local report_path = folder .. "/report.json"
local function quote(s) return '"' .. tostring(s):gsub('\\', '\\\\'):gsub('"', '\\"') .. '"' end
local function number(x) return string.format("%.12g", x) end

local function add_audio(track, file)
  local item = reaper.AddMediaItemToTrack(track)
  local take = reaper.AddTakeToMediaItem(item)
  local source = reaper.PCM_Source_CreateFromFile(file)
  reaper.SetMediaItemTake_Source(take, source)
  reaper.SetMediaItemInfo_Value(item, "D_POSITION", 0)
  reaper.SetMediaItemInfo_Value(item, "D_LENGTH", (reaper.GetMediaSourceLength(source)))
end

reaper.SetTempoTimeSigMarker(0, -1, 0, -1, -1, 100, 4, 4, false)
reaper.SetTempoTimeSigMarker(0, -1, 9.6, -1, -1, 140, 3, 4, false)
reaper.UpdateTimeline()
local names = {"Drums", "Bass", "Keys MIDI", "Muted guitar", "Sideman"}
for i = 1, #names do
  reaper.InsertTrackAtIndex(i - 1, false)
  reaper.GetSetMediaTrackInfo_String(reaper.GetTrack(0, i - 1), "P_NAME", names[i], true)
end
local drums, bass, keys, guitar, sideman = reaper.GetTrack(0, 0), reaper.GetTrack(0, 1), reaper.GetTrack(0, 2),
  reaper.GetTrack(0, 3), reaper.GetTrack(0, 4)
add_audio(drums, media .. "/drums.wav")
add_audio(bass, media .. "/bass.wav")
add_audio(guitar, media .. "/guitar.wav")
reaper.SetMediaTrackInfo_Value(guitar, "B_MUTE", 1)

local midi = reaper.CreateNewMIDIItemInProj(keys, 0, 20, false)
local take = reaper.GetActiveTake(midi)
local function insert(qn, length, channel, pitch, muted)
  local s = reaper.MIDI_GetPPQPosFromProjQN(take, qn)
  local e = reaper.MIDI_GetPPQPosFromProjQN(take, qn + length)
  reaper.MIDI_InsertNote(take, false, muted, s, e, channel, pitch, 90, true)
end
for _, qn in ipairs({1, 4, 8, 12, 16, 20, 24, 28}) do insert(qn, 1.5, 0, 60 + qn % 12, false) end
insert(6, 1, 9, 36, false)   -- a drum note (channel 10): left out
insert(10, 1, 0, 64, true)   -- a muted note: left out
reaper.MIDI_Sort(take)

local fx = reaper.TrackFX_AddByName(sideman, "@FX@", false, -1)
reaper.GetSet_LoopTimeRange2(0, true, false, 2.0, 12.0, false)
reaper.Main_SaveProject(0, false)

local function expected_notes()
  local list = {}
  local _, count = reaper.MIDI_CountEvts(take)
  for i = 0, count - 1 do
    local _, _, muted, sp, ep, channel, pitch, velocity = reaper.MIDI_GetNote(take, i)
    if not muted and channel ~= 9 then
      local s = math.max(reaper.MIDI_GetProjTimeFromPPQPos(take, sp), 2.0)
      local e = math.min(reaper.MIDI_GetProjTimeFromPPQPos(take, ep), 12.0)
      if e > s then
        list[#list + 1] = string.format('{"pitch": %d, "start_s": %s, "end_s": %s, "velocity": %d}', pitch,
          number(s - 2.0), number(e - 2.0), velocity)
      end
    end
  end
  return "[" .. table.concat(list, ", ") .. "]"
end

local function finish(reported)
  local f = io.open(folder .. "/expected.json", "w")
  local tracks = {}
  for i = 0, reaper.CountTracks(0) - 1 do
    local track = reaper.GetTrack(0, i)
    local _, name = reaper.GetSetMediaTrackInfo_String(track, "P_NAME", "", false)
    tracks[#tracks + 1] = string.format('{"number": %d, "name": %s, "muted": %s, "own": %s}', i + 1, quote(name),
      tostring(reaper.GetMediaTrackInfo_Value(track, "B_MUTE") > 0.5), tostring(track == sideman))
  end
  local _, _, bpm = reaper.TimeMap_GetTimeSigAtTime(0, 11.0)
  f:write('{\n "fx_index": ' .. fx .. ',\n "reported": ' .. tostring(reported) .. ',\n "tracks": [' .. table.concat(tracks, ", ") .. '],\n')
  f:write(' "notes": ' .. expected_notes() .. ',\n')
  f:write(' "bpm_at_11_s": ' .. number(bpm) .. ',\n "seconds_at_qn_24": ' .. number(reaper.TimeMap2_QNToTime(0, 24)) .. ',\n')
  f:write(' "media_path": ' .. quote(reaper.GetProjectPathEx(0, "")) .. ',\n')
  local placed = {}
  for i = 0, reaper.CountTrackMediaItems(sideman) - 1 do
    local item = reaper.GetTrackMediaItem(sideman, i)
    local source = reaper.GetMediaItemTake_Source(reaper.GetActiveTake(item))
    placed[#placed + 1] = string.format('{"position": %s, "length": %s, "file": %s}',
      number(reaper.GetMediaItemInfo_Value(item, "D_POSITION")), number(reaper.GetMediaItemInfo_Value(item, "D_LENGTH")),
      quote(reaper.GetMediaSourceFileName(source, "")))
  end
  f:write(' "placed": [' .. table.concat(placed, ", ") .. '],\n')
  local notes_track = "null"
  for i = 0, reaper.CountTracks(0) - 1 do
    local track = reaper.GetTrack(0, i)
    local _, name = reaper.GetSetMediaTrackInfo_String(track, "P_NAME", "", false)
    if name == "Bass notes (Sideman)" and reaper.CountTrackMediaItems(track) == 1 then
      local item = reaper.GetTrackMediaItem(track, 0)
      local t = reaper.GetActiveTake(item)
      local list = {}
      local _, count = reaper.MIDI_CountEvts(t)
      for n = 0, count - 1 do
        local _, _, _, sp, ep, _, pitch, velocity = reaper.MIDI_GetNote(t, n)
        list[#list + 1] = string.format('{"pitch": %d, "start_s": %s, "end_s": %s, "velocity": %d}', pitch,
          number(reaper.MIDI_GetProjTimeFromPPQPos(t, sp)), number(reaper.MIDI_GetProjTimeFromPPQPos(t, ep)), velocity)
      end
      notes_track = string.format('{"number": %d, "position": %s, "length": %s, "notes": [%s]}', i + 1,
        number(reaper.GetMediaItemInfo_Value(item, "D_POSITION")), number(reaper.GetMediaItemInfo_Value(item, "D_LENGTH")),
        table.concat(list, ", "))
    end
  end
  f:write(' "notes_track": ' .. notes_track .. ',\n')
  f:write(' "last_undo": ' .. quote(reaper.Undo_CanUndo2(0) or "") .. '\n}\n')
  f:close()
  reaper.Main_SaveProject(0, false) -- the project has a file, so this saves without asking, and quitting asks nothing
  reaper.Main_OnCommand(40004, 0) -- quit
end

local started = reaper.time_precise()
local function wait()
  local f = io.open(report_path, "r")
  if f then f:close(); finish(true); return end
  if fx < 0 or reaper.time_precise() - started > 60 then finish(false); return end
  reaper.defer(wait)
end
reaper.defer(wait)
'''


class Checks:
    def __init__(self) -> None:
        self.failed = 0

    def check(self, name: str, passed: bool, detail: str = "") -> None:
        print(f"{'PASS' if passed else 'FAIL'} {name}" + (f": {detail}" if detail and not passed else ""))
        if not passed:
            self.failed += 1


def compare(report: dict, expected: dict, checks: Checks, plugin_format: str) -> None:
    checks.check("the probe is loaded", expected["fx_index"] >= 0, f"TrackFX_AddByName gave {expected['fx_index']}")
    checks.check("the probe reported", expected["reported"])
    if not expected["reported"]:
        return
    checks.check(f"the probe runs as {plugin_format.upper()}", report.get("format") == plugin_format,
                 str(report.get("format")))
    checks.check("REAPER's API is found", report.get("attached") is True)
    features = report.get("features", {})
    for name in ("project", "grab", "notes", "tempo_map", "undo", "place", "place_notes", "transport"):
        checks.check(f"feature {name}", features.get(name) is True)
    # The probe renamed its own track afterwards and added the notes track; REAPER's list is taken after that.
    before = [dict(t) for t in expected["tracks"] if t["name"] != NOTES_TRACK]
    for track in before:
        if track["own"]:
            track["name"] = "Sideman"
    checks.check("tracks, muted and own", report.get("tracks") == before, json.dumps(report.get("tracks")))
    section = report.get("section", {})
    checks.check("section is the time selection",
                 section == {"start_s": 2.0, "end_s": 12.0, "source": "time_selection"}, json.dumps(section))
    grab = report.get("grab", {})
    checks.check("grab reads 10 s of stereo at 48 kHz",
                 grab.get("frames") == 480000 and grab.get("channels") == 2 and grab.get("sample_rate") == 48000,
                 json.dumps(grab))
    checks.check("grab holds the unmuted tracks' audio",
                 grab.get("rms_left", 0) > 0.001 and grab.get("rms_right", 0) > 0.001, json.dumps(grab))
    notes = report.get("notes", [])
    wanted = expected["notes"]
    same = len(notes) == len(wanted) and all(
        a["pitch"] == b["pitch"] and a["velocity"] == b["velocity"] and abs(a["start_s"] - b["start_s"]) < 1e-6
        and abs(a["end_s"] - b["end_s"]) < 1e-6 for a, b in zip(notes, wanted))
    checks.check(f"notes in the section through the tempo map ({len(wanted)}, no drum or muted note)", same,
                 f"{json.dumps(notes)} vs {json.dumps(wanted)}")
    tempo = report.get("tempo", {})
    checks.check("tempo map", tempo.get("markers") == 2 and abs(tempo.get("bpm_at_11_s", 0) - expected["bpm_at_11_s"]) < 1e-9
                 and abs(tempo.get("seconds_at_qn_24", 0) - expected["seconds_at_qn_24"]) < 1e-6, json.dumps(tempo))
    checks.check("project media folder", report.get("media_path") == expected["media_path"],
                 f"{report.get('media_path')} vs {expected['media_path']}")
    place = report.get("place", {})
    placed = expected.get("placed", [])
    checks.check("Place on track puts the take on Sideman's track at its start, copied into the media folder",
                 place.get("ok") is True and len(placed) == 1 and abs(placed[0]["position"] - 2.0) < 1e-9
                 and abs(placed[0]["length"] - 1.0) < 1e-9 and placed[0]["file"] == place.get("path")
                 and pathlib.Path(placed[0]["file"]).parent == pathlib.Path(expected["media_path"]),
                 json.dumps({"place": place, "placed": placed}))
    own_number = next((t["number"] for t in expected["tracks"] if t["own"]), 0)
    notes_track = expected.get("notes_track") or {}
    placed_notes = notes_track.get("notes", [])
    wanted_notes = [(40, 4.0, 4.5, 90), (43, 5.0, 5.75, 100)]
    checks.check("Place notes on new track adds a MIDI item with the notes on a track just below Sideman's",
                 report.get("place_notes", {}).get("ok") is True and notes_track.get("number") == own_number + 1
                 and abs(notes_track.get("position", -1) - 4.0) < 1e-9 and abs(notes_track.get("length", -1) - 2.0) < 1e-9
                 and len(placed_notes) == len(wanted_notes)
                 and all(n["pitch"] == p and abs(n["start_s"] - s) < 1e-6 and abs(n["end_s"] - e) < 1e-6
                         and n["velocity"] == v for n, (p, s, e, v) in zip(placed_notes, wanted_notes)),
                 json.dumps({"place_notes": report.get("place_notes"), "notes_track": notes_track}))
    own = [t for t in expected["tracks"] if t["own"]]
    checks.check("edits in one named undo block",
                 report.get("undo") is True and bool(own) and own[0]["name"] == "Sideman probe"
                 and expected["last_undo"] == "Sideman probe: rename", expected["last_undo"])
    checks.check("the API is refused off the message thread", report.get("off_thread") == "not_message_thread",
                 str(report.get("off_thread")))


def run_stage(reaper: str, plugin: pathlib.Path, plugin_format: str, keep: bool) -> int:
    """The bridge stage with the probe in one format; the number of failed checks."""
    folder = pathlib.Path(tempfile.mkdtemp(prefix=f"sideman-t8-{plugin_format}-"))
    try:
        plugins = folder / "plugins"
        plugins.mkdir()
        if plugin.is_dir():
            shutil.copytree(plugin, plugins / plugin.name)
        else:
            shutil.copy2(plugin, plugins / plugin.name)
        key = "vstpath" if plugin_format == "vst3" else CLAP_PATH_KEYS[(platform.system(), platform.machine())]
        (folder / "reaper.ini").write_text(f"[REAPER]\n{key}={plugins.as_posix()}\n", encoding="utf-8")
        # REAPER opens an empty project that already has its file: saving then never asks for a name.
        (folder / "t8.rpp").write_text('<REAPER_PROJECT 0.1 "7.0" 0\n>\n', encoding="utf-8")
        script = folder / "bridge.lua"
        fx_name = f"{plugin_format.upper()}:Sideman Reaper Probe"
        script.write_text(LUA.replace("@FOLDER@", folder.as_posix()).replace("@FX@", fx_name), encoding="utf-8")
        # The fixture stems are copied, so REAPER's peak files stay in the temporary folder.
        (folder / "media").mkdir()
        for stem in ("drums", "bass", "guitar"):
            shutil.copy2(ROOT / "fixtures" / "songs" / "blues_01" / "stems" / f"{stem}.wav", folder / "media" / f"{stem}.wav")
        environment = dict(os.environ, SIDEMAN_REAPER_PROBE_REPORT=str(folder / "report.json"))
        try:
            subprocess.run([reaper, "-cfgfile", str(folder / "reaper.ini"), "-nosplash", "-newinst",
                            str(folder / "t8.rpp"), str(script)], env=environment, capture_output=True, text=True,
                           timeout=240, check=False)
        except subprocess.TimeoutExpired:
            print(f"FAIL REAPER did not finish the {plugin_format} script within 240 s")
            return 1
        expected_file = folder / "expected.json"
        if not expected_file.exists():
            print(f"FAIL REAPER did not run the {plugin_format} script")
            return 1
        expected = json.loads(expected_file.read_text(encoding="utf-8"))
        report_file = folder / "report.json"
        report = json.loads(report_file.read_text(encoding="utf-8")) if report_file.exists() else {}
        checks = Checks()
        compare(report, expected, checks, plugin_format)
        print(f"acceptance: bridge stage ({plugin_format}), {checks.failed} failed")
        return checks.failed
    finally:
        if keep:
            print(f"acceptance: kept {folder}")
        else:
            shutil.rmtree(folder, ignore_errors=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--reaper", default=os.environ.get("SIDEMAN_REAPER_BIN"))
    parser.add_argument("--probe", default=str(DEFAULT_PROBE))
    parser.add_argument("--clap-probe", default=str(DEFAULT_CLAP_PROBE))
    parser.add_argument("--formats", nargs="+", choices=["vst3", "clap"])
    parser.add_argument("--keep", action="store_true")
    args = parser.parse_args()
    if not args.reaper or not pathlib.Path(args.reaper).is_file():
        print("acceptance: give --reaper or set SIDEMAN_REAPER_BIN", file=sys.stderr)
        return 2
    clap_here = (platform.system(), platform.machine()) in CLAP_PATH_KEYS
    formats = args.formats or (["vst3", "clap"] if clap_here else ["vst3"])
    if "clap" in formats and not clap_here:
        print("acceptance: the CLAP stage knows REAPER's CLAP folder setting on Linux only", file=sys.stderr)
        return 2
    probes = {"vst3": pathlib.Path(args.probe), "clap": pathlib.Path(args.clap_probe)}
    targets = {"vst3": "SidemanReaperProbe_VST3", "clap": "SidemanReaperProbe_CLAP"}
    for plugin_format in formats:
        if not probes[plugin_format].exists():
            print(f"acceptance: the probe {probes[plugin_format]} is not built (target {targets[plugin_format]})",
                  file=sys.stderr)
            return 2
    failed = sum(run_stage(args.reaper, probes[plugin_format], plugin_format, args.keep) for plugin_format in formats)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
