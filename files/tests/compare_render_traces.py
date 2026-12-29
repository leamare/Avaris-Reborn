#!/usr/bin/env python3
import argparse
import json
import math
import sys
import tempfile
import unittest
from pathlib import Path

DRAW_FIELDS = (
    "material", "primitive", "pass", "shader", "vertexShader",
    "blend", "sourceBlend", "destinationBlend", "blendOperation",
    "depthTest", "depthWrite", "alphaTest", "alphaRef", "colorWrite",
    "cullMode", "stencilTest", "stencilCompare", "stencilReference",
    "layer", "lightmapScale", "opacityScale", "distortionAmount",
    "shaderColor", "viewport", "tint", "transform", "primitiveCount",
    "sourceFirstIndex", "sourceIndexCount", "sourceFirstVertex", "sourceVertexCount",
    "sourceIndicesHash",
)
OPTIONAL_DRAW_FIELDS = ("indexMin", "indexMax", "indexOutOfRange")
TEXTURE_FIELDS = (
    "texture", "texture2", "maskTexture", "lightmapTexture", "specularTexture",
    "selfIlluminationTexture", "specularMaskTexture", "opacityTexture", "reflectionCubeTexture",
)
STREAM_FIELDS = ("stride", "layout", "bytes", "hash")


def load_trace(filename, selected_frame=None):
    frames = {}
    with Path(filename).open(encoding="utf-8") as source:
        for line_number, line in enumerate(source, 1):
            try:
                event = json.loads(line)
            except json.JSONDecodeError as error:
                raise ValueError(f"{filename}:{line_number}: {error}") from error
            frame = event.get("frame")
            if frame is None or (selected_frame is not None and frame != selected_frame):
                continue
            frames.setdefault(frame, []).append(event)
    return frames


def values_equal(reference, candidate):
    if isinstance(reference, float) or isinstance(candidate, float):
        if reference is None or candidate is None:
            return reference is candidate
        return math.isclose(reference, candidate, rel_tol=1e-6, abs_tol=1e-6)
    if isinstance(reference, list) and isinstance(candidate, list):
        return len(reference) == len(candidate) and all(
            values_equal(left, right) for left, right in zip(reference, candidate)
        )
    return reference == candidate


def compare_traces(reference, candidate, limit=100):
    limit = max(1, limit)
    differences = []
    common_draws = 0

    def report(message):
        if len(differences) < limit:
            differences.append(message)

    frames = set(reference) | set(candidate)
    if not frames:
        report("no frame evidence in either trace")
    for frame in sorted(frames):
        if frame not in reference:
            report(f"frame {frame}: missing from reference")
            continue
        if frame not in candidate:
            report(f"frame {frame}: missing from candidate")
            continue
        reference_events = reference[frame]
        candidate_events = candidate[frame]
        reference_draws = {event["draw"]: event for event in reference_events if event.get("event") == "draw"}
        candidate_draws = {event["draw"]: event for event in candidate_events if event.get("event") == "draw"}
        for label, events, draws in (
            ("reference", reference_events, reference_draws),
            ("candidate", candidate_events, candidate_draws),
        ):
            starts = [event for event in events if event.get("event") == "frame"]
            ends = [event for event in events if event.get("event") == "endFrame"]
            if len(starts) != 1:
                report(f"frame {frame}: {label} has {len(starts)} frame-start records")
            if len(ends) != 1:
                report(f"frame {frame}: {label} has {len(ends)} frame-end records")
            elif ends[0].get("draws") != len(draws):
                report(f"frame {frame}: {label} end count {ends[0].get('draws')} != {len(draws)} records")
        common_draws += len(set(reference_draws) & set(candidate_draws))
        if len(reference_draws) != len(candidate_draws):
            report(f"frame {frame}: draw count {len(reference_draws)} != {len(candidate_draws)}")
        for draw_id in sorted(set(reference_draws) | set(candidate_draws)):
            if draw_id not in reference_draws:
                report(f"frame {frame} draw {draw_id}: missing from reference")
                continue
            if draw_id not in candidate_draws:
                report(f"frame {frame} draw {draw_id}: missing from candidate")
                continue
            reference_draw = reference_draws[draw_id]
            candidate_draw = candidate_draws[draw_id]
            for field in DRAW_FIELDS + OPTIONAL_DRAW_FIELDS:
                if field in OPTIONAL_DRAW_FIELDS and (field not in reference_draw or field not in candidate_draw):
                    continue
                if not values_equal(reference_draw.get(field), candidate_draw.get(field)):
                    report(
                        f"frame {frame} draw {draw_id} {field}: "
                        f"{reference_draw.get(field)!r} != {candidate_draw.get(field)!r}"
                    )
            reference_textures = sorted(
                reference_draw.get(field) for field in TEXTURE_FIELDS if reference_draw.get(field)
            )
            candidate_textures = sorted(
                candidate_draw.get(field) for field in TEXTURE_FIELDS if candidate_draw.get(field)
            )
            if reference_textures != candidate_textures:
                report(
                    f"frame {frame} draw {draw_id} texture set: "
                    f"{reference_textures!r} != {candidate_textures!r}"
                )
        reference_streams = {
            (event["draw"], event["stream"]): event
            for event in reference_events if event.get("event") == "stream"
        }
        candidate_streams = {
            (event["draw"], event["stream"]): event
            for event in candidate_events if event.get("event") == "stream"
        }
        for key in sorted(set(reference_streams) | set(candidate_streams)):
            if key not in reference_streams:
                report(f"frame {frame} draw {key[0]} stream {key[1]}: missing from reference")
                continue
            if key not in candidate_streams:
                report(f"frame {frame} draw {key[0]} stream {key[1]}: missing from candidate")
                continue
            stream = reference_streams[key]
            other = candidate_streams[key]
            for field in STREAM_FIELDS:
                if stream.get(field) != other.get(field):
                    report(
                        f"frame {frame} draw {key[0]} stream {key[1]} {field}: "
                        f"{stream.get(field)!r} != {other.get(field)!r}"
                    )
    if common_draws == 0:
        report("no common draw evidence")
    return differences


def compare_files(reference, candidate, frame=None, limit=100):
    return compare_traces(load_trace(reference, frame), load_trace(candidate, frame), limit)


def fixture_draw():
    values = {field: 0 for field in DRAW_FIELDS}
    values.update({
        "event": "draw", "frame": 0, "draw": 0, "material": "Package.Material",
        "texture": "Package.Texture", "texture2": "Package.Secondary", "primitive": 4, "shader": 74,
        "vertexShader": "0000000000000000", "sourceBlend": 5,
        "destinationBlend": 6, "blendOperation": 1, "depthTest": 1,
        "colorWrite": 1, "alphaRef": 0.25, "lightmapScale": 2.0,
        "opacityScale": 1.0, "shaderColor": [1.0, 0.5, 0.25, 1.0],
        "viewport": [0, 0, 1280, 720], "tint": [1.0, 1.0, 1.0, 1.0],
        "transform": [1.0 if index % 5 == 0 else 0.0 for index in range(16)],
        "primitiveCount": 2, "sourceIndicesHash": "0123456789abcdef",
        "verticesHash": "backend-specific", "indicesHash": "backend-specific",
    })
    return values


class CompareRenderTraceTests(unittest.TestCase):
    def setUp(self):
        self.start = {"event": "frame", "backend": "test", "frame": 0, "viewportFrame": 1}
        self.end = {"event": "endFrame", "frame": 0, "draws": 1}
        self.draw = fixture_draw()
        self.stream = {
            "event": "stream", "frame": 0, "draw": 0, "stream": 0,
            "stride": 24, "layout": "0:2;", "bytes": 72,
            "hash": "af63dc4c8601ec8c",
        }
        self.stage = {
            "event": "materialStage", "frame": 0, "draw": 0, "pass": 0,
            "stage": 0, "texture": "Package.Texture", "colorOp": 4,
        }

    def compare(self, candidate_draw=None, candidate_stream=None):
        candidate_draw = candidate_draw or self.draw.copy()
        candidate_stream = candidate_stream or self.stream.copy()
        reference = {0: [self.start, self.draw, self.stream, self.stage, self.end]}
        candidate = {0: [self.start, candidate_draw, candidate_stream, self.end]}
        return compare_traces(reference, candidate)

    def test_identical_common_records_ignore_backend_details(self):
        self.assertEqual(self.compare(), [])

    def test_float_tolerance_and_backend_hashes(self):
        candidate = self.draw.copy()
        candidate["transform"] = self.draw["transform"].copy()
        candidate["transform"][0] += 1e-8
        candidate["verticesHash"] = "different-backend-value"
        self.assertEqual(self.compare(candidate), [])

    def test_stream_hash_mismatch_is_reported(self):
        candidate = self.stream.copy()
        candidate["hash"] = "0000000000000000"
        differences = self.compare(candidate_stream=candidate)
        self.assertEqual(len(differences), 1)
        self.assertIn("stream 0 hash", differences[0])

    def test_blend_and_material_mismatches_are_reported(self):
        candidate = self.draw.copy()
        candidate["sourceBlend"] = 2
        candidate["material"] = "Package.Other"
        differences = self.compare(candidate)
        self.assertEqual(len(differences), 2)
        self.assertTrue(any("sourceBlend" in difference for difference in differences))
        self.assertTrue(any("material" in difference for difference in differences))

    def test_missing_frame_is_reported(self):
        differences = compare_traces({0: [self.start, self.draw, self.end]}, {})
        self.assertTrue(any("missing from candidate" in difference for difference in differences))

    def test_empty_and_drawless_traces_fail(self):
        self.assertIn("no frame evidence", compare_traces({}, {})[0])
        events = [self.start, {"event": "endFrame", "frame": 0, "draws": 0}]
        self.assertTrue(any("no common draw evidence" in difference for difference in compare_traces({0: events}, {0: events})))

    def test_missing_end_record_fails(self):
        reference = {0: [self.start, self.draw, self.stream, self.end]}
        candidate = {0: [self.start, self.draw, self.stream]}
        self.assertTrue(any("frame-end" in difference for difference in compare_traces(reference, candidate)))

    def test_generated_index_range_mismatch_is_reported(self):
        self.draw.update({"indexMin": 4, "indexMax": 9, "indexOutOfRange": 0})
        candidate = self.draw.copy()
        candidate["indexOutOfRange"] = 2
        differences = self.compare(candidate)
        self.assertTrue(any("indexOutOfRange" in difference for difference in differences))

    def test_one_sided_generated_index_metadata_is_ignored(self):
        candidate = self.draw.copy()
        candidate.update({"indexMin": 0, "indexMax": 3, "indexOutOfRange": 0})
        self.assertEqual(self.compare(candidate), [])

    def test_generated_index_range_mismatch_is_reported_when_both_present(self):
        self.draw.update({"indexMin": 0, "indexMax": 3, "indexOutOfRange": 0})
        candidate = self.draw.copy()
        candidate["indexMax"] = 4
        differences = self.compare(candidate)
        self.assertTrue(any("indexMax" in difference for difference in differences))

    def test_source_index_selection_mismatch_is_reported(self):
        candidate = self.draw.copy()
        candidate["sourceFirstIndex"] = 3
        candidate["sourceIndexCount"] = 9
        differences = self.compare(candidate)
        self.assertEqual(len(differences), 2)
        self.assertTrue(any("sourceFirstIndex" in difference for difference in differences))
        self.assertTrue(any("sourceIndexCount" in difference for difference in differences))

    def test_secondary_texture_mismatch_is_reported(self):
        candidate = self.draw.copy()
        candidate["texture2"] = "Package.OtherTexture"
        differences = self.compare(candidate)
        self.assertEqual(len(differences), 1)
        self.assertIn("texture set", differences[0])

    def test_texture_slot_reordering_uses_the_multiset(self):
        candidate = self.draw.copy()
        candidate["texture"], candidate["texture2"] = candidate["texture2"], candidate["texture"]
        self.assertEqual(self.compare(candidate), [])

    def test_jsonl_file_comparison(self):
        with tempfile.TemporaryDirectory() as directory:
            reference = Path(directory) / "reference.jsonl"
            candidate = Path(directory) / "candidate.jsonl"
            records = [self.start, self.draw, self.stream, self.end]
            reference.write_text("".join(json.dumps(record) + "\n" for record in records))
            candidate.write_text("".join(json.dumps(record) + "\n" for record in records))
            self.assertEqual(compare_files(reference, candidate), [])


def main():
    parser = argparse.ArgumentParser(description="Compare the JSONL traces of two renderers")
    parser.add_argument("reference", nargs="?", help="trace of the renderer to compare with")
    parser.add_argument("candidate", nargs="?", help="Vulkan trace")
    parser.add_argument("--frame", type=int, help="compare only this zero-based trace frame")
    parser.add_argument("--max-differences", type=int, default=100)
    parser.add_argument("--self-test", action="store_true")
    arguments = parser.parse_args()
    if arguments.self_test:
        suite = unittest.defaultTestLoader.loadTestsFromTestCase(CompareRenderTraceTests)
        result = unittest.TextTestRunner(verbosity=2).run(suite)
        return 0 if result.wasSuccessful() else 1
    if not arguments.reference or not arguments.candidate:
        parser.error("reference and candidate are required unless --self-test is used")
    try:
        differences = compare_files(
            arguments.reference, arguments.candidate, arguments.frame, arguments.max_differences
        )
    except (OSError, ValueError, KeyError) as error:
        print(f"trace comparison error: {error}", file=sys.stderr)
        return 2
    for difference in differences:
        print(difference)
    if differences:
        print(f"FAIL: {len(differences)} reported difference(s)")
        return 1
    print("PASS: common draw state and original stream records match")
    return 0


if __name__ == "__main__":
    sys.exit(main())
