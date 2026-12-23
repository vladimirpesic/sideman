#!/usr/bin/env python3
"""Exports the transcriber's weights and reference data (plan §8.10.3, §10.3; task P8.1).

Runs only in .github/workflows/transcribe-reference.yml, with the pinned environment of requirements.lock (the single
exception to the standard-library rule for Python tools). Writes:

  engine/transcribe/basic_pitch.weights         every tensor of the pinned ICASSP 2022 model (nmp.onnx) and its graph:
                                                 "SDMNWTS1", a little-endian uint32 index length, the JSON index
                                                 ({source, onnx_sha256, inputs, outputs, nodes, tensors}), then the
                                                 tensors as little-endian float32 (int64 tensors as int64)
  engine/transcribe/basic_pitch.weights.sha256  its SHA-256
  fixtures/transcribe/reference/notes/<song>_<stem>.json
                                                 the reference note events of every pitched fixture stem (basic-pitch's
                                                 inference with its defaults) and their F1 against the fixture's truth
                                                 (pitch exact, onset ±50 ms, offsets ignored, as mir_eval)
  fixtures/transcribe/reference/stages/<song>_<stem>.bin.gz
                                                 for 8 stems: the first window's input and the outputs of every graph
                                                 node up to 400 000 values (the front end and the activations), and the
                                                 stitched note, onset and contour maps of the whole stem
"""

from __future__ import annotations

import gzip
import hashlib
import json
import pathlib
import struct
import sys

import basic_pitch
import librosa
import mir_eval
import numpy as np
import onnx
import onnxruntime
from basic_pitch import ICASSP_2022_MODEL_PATH, inference
from onnx import numpy_helper

ROOT = pathlib.Path(__file__).resolve().parents[2]
PITCHED = ("bass", "guitar", "keyboard", "strings", "synth", "brass", "woodwinds")
STAGE_STEMS = 8
STAGE_LIMIT = 400_000
SAMPLE_RATE = 22_050
WINDOW = 43_844  # 2 s minus one 256-sample hop
OVERLAP = 30 * 256  # 30 overlapping frames


def model_path() -> pathlib.Path:
    path = pathlib.Path(str(ICASSP_2022_MODEL_PATH))
    onnx_path = path.with_suffix(".onnx") if path.suffix != ".onnx" else path
    if not onnx_path.exists():
        onnx_path = path.parent / "nmp.onnx"
    return onnx_path


def attribute(value: onnx.AttributeProto):
    plain = onnx.helper.get_attribute_value(value)
    if isinstance(plain, bytes):
        return plain.decode()
    if isinstance(plain, onnx.TensorProto):
        return numpy_helper.to_array(plain).tolist()
    if isinstance(plain, (list, tuple)):
        return [item.decode() if isinstance(item, bytes) else item for item in plain]
    return plain


def export_weights(path: pathlib.Path, target: pathlib.Path) -> str:
    model = onnx.load(str(path))
    data = bytearray()
    tensors = []
    for initializer in model.graph.initializer:
        array = numpy_helper.to_array(initializer)
        if array.dtype.kind == "f":
            array, dtype = array.astype("<f4"), "float32"
        else:
            array, dtype = array.astype("<i8"), "int64"
        tensors.append({"name": initializer.name, "dtype": dtype, "shape": list(array.shape),
                        "offset": len(data), "count": int(array.size)})
        data += array.tobytes()
    index = {
        "source": f"basic-pitch {basic_pitch.__version__ if hasattr(basic_pitch, '__version__') else '0.4.0'}",
        "onnx_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "inputs": [{"name": item.name, "shape": [d.dim_value or d.dim_param for d in item.type.tensor_type.shape.dim]}
                   for item in model.graph.input],
        "outputs": [item.name for item in model.graph.output],
        "nodes": [{"op": node.op_type, "name": node.name, "inputs": list(node.input), "outputs": list(node.output),
                   "attributes": {a.name: attribute(a) for a in node.attribute}} for node in model.graph.node],
        "tensors": tensors,
    }
    text = json.dumps(index, separators=(",", ":")).encode()
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(b"SDMNWTS1" + struct.pack("<I", len(text)) + text + bytes(data))
    digest = hashlib.sha256(target.read_bytes()).hexdigest()
    target.with_name(target.name + ".sha256").write_text(f"{digest}  {target.name}\n")
    return digest


def truth_notes(song: pathlib.Path, track: str) -> list[dict]:
    truth = json.loads((song / "truth.json").read_text())
    for instrument in truth["instruments"]:
        if instrument["track"] == track:
            return instrument["notes"]
    return []


def f1_score(events, truth) -> float:
    if not events or not truth:
        return 0.0
    estimated = np.array([[e[0], e[1]] for e in events])
    estimated_pitches = np.array([mir_eval.util.midi_to_hz(e[2]) for e in events])
    reference = np.array([[n["onset"], n["offset"]] for n in truth])
    reference_pitches = np.array([mir_eval.util.midi_to_hz(n["pitch"]) for n in truth])
    _, _, f1, _ = mir_eval.transcription.precision_recall_f1_overlap(
        reference, reference_pitches, estimated, estimated_pitches, onset_tolerance=0.05, offset_ratio=None)
    return float(f1)


def write_stages(path: pathlib.Path, tensors: dict[str, np.ndarray]) -> None:
    """Named float32 tensors: a JSON index (name, shape, offset, count) after "SDMNSTG1" and its length, then data."""
    data = bytearray()
    index = []
    for name, array in tensors.items():
        array = np.ascontiguousarray(array, dtype="<f4")
        index.append({"name": name, "shape": list(array.shape), "offset": len(data), "count": int(array.size)})
        data += array.tobytes()
    text = json.dumps(index, separators=(",", ":")).encode()
    path.parent.mkdir(parents=True, exist_ok=True)
    with gzip.open(path, "wb", compresslevel=9) as out:
        out.write(b"SDMNSTG1" + struct.pack("<I", len(text)) + text + bytes(data))


def stage_tensors(path: pathlib.Path, audio_window: np.ndarray) -> dict[str, np.ndarray]:
    """Every node output of the model up to STAGE_LIMIT values for one window."""
    model = onnx.load(str(path))
    known = {output.name for output in model.graph.output}
    for node in model.graph.node:
        for output in node.output:
            if output and output not in known:
                model.graph.output.append(onnx.helper.make_empty_tensor_value_info(output))
                known.add(output)
    session = onnxruntime.InferenceSession(model.SerializeToString(), providers=["CPUExecutionProvider"])
    feed = {session.get_inputs()[0].name: audio_window}
    names = [output.name for output in session.get_outputs()]
    values = session.run(names, feed)
    stages = {"input": audio_window}
    for name, value in zip(names, values):
        array = np.asarray(value)
        if array.dtype.kind == "f" and array.size <= STAGE_LIMIT:
            stages[name] = array
    return stages


def first_window(stem: pathlib.Path) -> np.ndarray:
    """The model's first window of a stem, as basic-pitch makes it: 22 050 Hz mono, half the overlap of zeros in front,
    43 844 samples, shape (1, 43844, 1)."""
    audio, _ = librosa.load(str(stem), sr=SAMPLE_RATE, mono=True)
    padded = np.concatenate([np.zeros(OVERLAP // 2, dtype=np.float32), audio.astype(np.float32)])[:WINDOW]
    padded = np.pad(padded, (0, WINDOW - len(padded)))
    return padded.reshape(1, WINDOW, 1)


def main() -> int:
    path = model_path()
    digest = export_weights(path, ROOT / "engine" / "transcribe" / "basic_pitch.weights")
    print(f"weights: {digest}")
    reference = ROOT / "fixtures" / "transcribe" / "reference"
    staged = 0
    for song in sorted((ROOT / "fixtures" / "songs").iterdir()):
        for stem in sorted((song / "stems").glob("*.wav")):
            if stem.stem not in PITCHED:
                continue
            model_output, _, events = inference.predict(str(stem), str(path))
            truth = truth_notes(song, stem.stem)
            listed = [{"start_s": float(e[0]), "end_s": float(e[1]), "pitch": int(e[2]), "amplitude": float(e[3]),
                       "bends": [int(b) for b in e[4]] if len(e) > 4 and e[4] is not None else []} for e in events]
            out = reference / "notes" / f"{song.name}_{stem.stem}.json"
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_text(json.dumps({"stem": f"{song.name}/{stem.stem}", "f1": f1_score(events, truth),
                                       "events": listed}, indent=1) + "\n")
            if staged < STAGE_STEMS:
                stages = stage_tensors(path, first_window(stem))
                for key in ("note", "onset", "contour"):
                    stages[f"stitched_{key}"] = np.asarray(model_output[key], dtype=np.float32)
                write_stages(reference / "stages" / f"{song.name}_{stem.stem}.bin.gz", stages)
                staged += 1
            print(f"{song.name}/{stem.stem}: {len(events)} notes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
